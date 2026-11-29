#pragma once
#include <boost/beast/http.hpp>
#include <boost/json.hpp>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include "../services/AccountService.h"
#include "../services/UserAdminService.h"
#include "AccountStore.h"

namespace nb {
namespace http = boost::beast::http;
namespace json = boost::json;
using Request = http::request<http::string_body>;
using Response = http::response<http::string_body>;

inline std::string hex(const unsigned char* data, size_t size) {
    const char* alphabet = "0123456789abcdef";
    std::string result;
    for (size_t i=0; i<size; ++i) { result += alphabet[data[i] >> 4]; result += alphabet[data[i] & 15]; }
    return result;
}
inline std::string randomHex(size_t size) {
    std::array<unsigned char,32> bytes{};
    if (size > bytes.size() || RAND_bytes(bytes.data(), static_cast<int>(size)) != 1)
        throw std::runtime_error("Secure random generator failed");
    return hex(bytes.data(), size);
}
inline std::string derive(const std::string& password, const std::string& salt) {
    std::array<unsigned char,32> bytes{};
    if (PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()),
            reinterpret_cast<const unsigned char*>(salt.data()), static_cast<int>(salt.size()),
            600000, EVP_sha256(), static_cast<int>(bytes.size()), bytes.data()) != 1)
        throw std::runtime_error("Password derivation failed");
    return hex(bytes.data(), bytes.size());
}
inline std::string hashPassword(const std::string& password) {
    auto salt = randomHex(16);
    return salt + ":" + derive(password, salt);
}
inline bool verifyPassword(const std::string& password, const std::string& encoded) {
    if (encoded.size()!=97 || encoded[32]!=':') return false;
    auto digest = derive(password, encoded.substr(0,32));
    return CRYPTO_memcmp(digest.data(), encoded.data()+33, digest.size()) == 0;
}

class AccountApi {
    using Clock = std::chrono::steady_clock;
    struct Session { std::string email; Clock::time_point expires; };
    AccountStore store;
    UserRepository repo;
    AccountService service{repo, hashPassword, verifyPassword};
    UserAdminService adminService{repo};
    std::map<std::string,Session> sessions;
    struct Attempts {int failures=0;Clock::time_point expires;};
    std::map<std::string,Attempts> attempts;
    static std::string normalized(std::string value) {
        for(auto& ch:value)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return value;
    }
    bool throttled(const std::string& key) {
        auto now=Clock::now();
        for(auto it=attempts.begin();it!=attempts.end();)
            if(it->second.expires<=now)it=attempts.erase(it);else ++it;
        auto it=attempts.find(key);
        return it==attempts.end()?attempts.size()>=4096:it->second.failures>=5;
    }
    void failed(const std::string& key) {
        auto it=attempts.find(key);
        if(it==attempts.end())attempts.emplace(key,Attempts{1,Clock::now()+std::chrono::seconds(60)});
        else if(++it->second.failures==5)it->second.expires=Clock::now()+std::chrono::seconds(60);
    }
    static Response limited(const Request& req) {
        auto res=reply(req,http::status::too_many_requests,json::object{{"error","Too many attempts. Try again in 60 seconds."}});
        res.set(http::field::retry_after,"60");return res;
    }
    static bool verifyOrDummy(const std::string& value,const std::string& hash) {
        if(!hash.empty())return verifyPassword(value,hash);
        // Comparable derivation cost for missing accounts/codes.
        (void)derive(value,std::string(32,'0'));return false;
    }
    void revoke(const std::string& email) {
        for(auto it=sessions.begin();it!=sessions.end();)
            if(it->second.email==email)it=sessions.erase(it);else ++it;
    }
    void setPassword(User& u,const std::string& password) {
        auto hash=hashPassword(password);store.changePassword(u.id,hash);
        u.passwordHash=std::move(hash);revoke(u.email);
    }
    static Response reply(const Request& req, http::status status, const json::value& data) {
        Response res{status, req.version()}; res.set(http::field::content_type,"application/json; charset=utf-8");
        res.set(http::field::cache_control,"no-store"); res.keep_alive(false); res.body()=json::serialize(data); res.prepare_payload(); return res;
    }
    static json::object publicUser(const User& u) {
        return {{"id",u.id},{"email",u.email},{"name",u.name},{"phone",u.phone},{"role",u.role}};
    }
    static json::object body(const Request& req) {
        const std::string ct(req[http::field::content_type]);
        if (ct != "application/json" && ct != "application/json; charset=utf-8") throw std::invalid_argument("JSON body required");
        boost::system::error_code ec;
        auto value=json::parse(req.body(),ec);
        if (ec || !value.is_object()) throw std::invalid_argument("Invalid JSON object");
        return value.as_object();
    }
    static std::string field(const json::object& obj, const char* name, size_t max) {
        const auto* v=obj.if_contains(name);
        if(!v || !v->is_string()) throw std::invalid_argument(std::string("Missing field: ")+name);
        std::string s(v->as_string());
        if(s.empty() || s.size()>max || s.find('\0')!=std::string::npos) throw std::invalid_argument(std::string("Invalid field: ")+name);
        return s;
    }
    static void validateProfile(const std::string& name,const std::string& phone) {
        if(name.find_first_not_of(" \t\r\n")==std::string::npos || phone.size()<9 || phone.size()>11 || phone[0]!='0' || phone.find_first_not_of("0123456789")!=std::string::npos)
            throw std::invalid_argument("Name and phone (9-11 digits, starting with 0) required");
    }
    static std::string token(const Request& req) {
        std::string header(req[http::field::authorization]);
        if(header.size()!=71 || header.compare(0,7,"Bearer ")!=0) return {};
        return header.substr(7);
    }
    void prune() {
        for(auto it=sessions.begin();it!=sessions.end();) {
            const auto* u=repo.findByEmail(it->second.email);
            if(it->second.expires<=Clock::now() || !u || store.deleted(u->id)) it=sessions.erase(it); else ++it;
        }
    }
    User* user(const Request& req) {
        auto it=sessions.find(token(req));
        if(it==sessions.end() || it->second.expires<=Clock::now()) return nullptr;
        auto* u=repo.findByEmail(it->second.email);
        return u && !store.deleted(u->id)?u:nullptr;
    }
    static std::string decodeQuery(const std::string& value) {
        std::string out;
        auto digit=[](char c)->int {
            if(c>='0'&&c<='9')return c-'0';
            if(c>='a'&&c<='f')return c-'a'+10;
            if(c>='A'&&c<='F')return c-'A'+10;
            return -1;
        };
        for(size_t i=0;i<value.size();++i) {
            char c=value[i];
            if(c=='%') {
                if(i+2>=value.size()||digit(value[i+1])<0||digit(value[i+2])<0)
                    throw std::invalid_argument("Invalid query encoding");
                c=static_cast<char>(digit(value[i+1])*16+digit(value[i+2]));i+=2;
            } else if(c=='+') c=' ';
            if(static_cast<unsigned char>(c)<32 || c==127) throw std::invalid_argument("Invalid search text");
            out+=c;
        }
        if(out.size()>100) throw std::invalid_argument("Search too long");
        return out;
    }
    static int positiveInt(const std::string& n) {
        if(n.empty() || n.size()>9 || n.find_first_not_of("0123456789")!=std::string::npos)
            throw std::invalid_argument("Invalid positive integer");
        int value=std::stoi(n);
        if(value<1) throw std::invalid_argument("Invalid positive integer");
        return value;
    }
    json::object usersPage(const Auth& auth,const std::string& path) {
        std::string q; int page=1;
        std::map<std::string,std::string> params;
        auto pos=path.find('?');
        if(pos!=std::string::npos) {
            size_t start=pos+1;
            while(start<path.size()) {
                auto end=path.find('&',start);
                auto part=path.substr(start,end==std::string::npos?end:end-start);
                auto eq=part.find('=');
                if(eq==std::string::npos || !params.emplace(part.substr(0,eq),part.substr(eq+1)).second)
                    throw std::invalid_argument("Invalid query");
                if(end==std::string::npos) break;
                start=end+1;
            }
        }
        for(const auto& kv:params) {
            if(kv.first=="q")q=decodeQuery(kv.second);
            else if(kv.first=="page")page=positiveInt(kv.second);
            else throw std::invalid_argument("Unknown users parameter");
        }
        // Reuse TV5 list/search; apply visibility before pagination.
        auto users=q.empty()?adminService.getAllUsers(auth):adminService.searchUsers(auth,q);
        users.erase(std::remove_if(users.begin(),users.end(),[&](const User& u){return store.deleted(u.id);}),users.end());
        std::sort(users.begin(),users.end(),[](const User& a,const User& b){return a.id<b.id;});
        constexpr size_t limit=10;
        size_t total=users.size(),start=static_cast<size_t>(page-1)*limit;
        json::array items;
        for(size_t i=start;i<total && i-start<limit;++i) items.push_back(publicUser(users[i]));
        return {{"items",std::move(items)},{"page",page},{"page_size",limit},{"total_items",total},{"total_pages",(total+limit-1)/limit}};
    }
    json::object profileUser(const User& u) {
        auto result=publicUser(u);result["address"]=store.address(u.id);return result;
    }
    Response registerCustomer(const Request& req,bool byAdmin) {
        auto error=[&](http::status code,const std::string& message){return reply(req,code,json::object{{"error",message}});};
        if(byAdmin) {
            auto b=body(req);
            if(auto* role=b.if_contains("role");role && (!role->is_string()||role->as_string()!="customer"))
                throw std::invalid_argument("Only customer accounts may be created");
        }
        auto b=body(req); auto name=field(b,"name",100), phone=field(b,"phone",20), email=field(b,"email",100);
        auto password=field(b,"password",128), confirm=field(b,"confirm",128); validateProfile(name,phone);
        if(email.find_first_of(" \t\r\n")!=std::string::npos || email.find('@')!=email.rfind('@')) throw std::invalid_argument("Invalid email");
        std::transform(email.begin(),email.end(),email.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        if(email=="admin@demo.com" || repo.emailExists(email)) return error(http::status::conflict,"Email already registered or reserved");
        std::string message;
        if(!service.registerUser(name,email,password,confirm,phone,message)) return error(http::status::bad_request,message);
        try { store.insert(*repo.findByEmail(email)); }
        catch (...) { repo.deleteUser(email); throw; }
        return reply(req,http::status::created,publicUser(*repo.findByEmail(email)));
    }
    Response manageUsers(const Request& req,const std::string& path) {
        auto error=[&](http::status code,const std::string& message){return reply(req,code,json::object{{"error",message}});};
        const auto* actor=user(req);
        if(!actor) return error(http::status::unauthorized,"Sign in required");
        if(actor->role!="admin") return error(http::status::forbidden,"Administrator account required");
        Auth auth;auth.login(*actor);
        if(path=="/api/admin/users" || path.compare(0,17,"/api/admin/users?")==0) {
            if(path=="/api/admin/users" && req.method()==http::verb::post)return registerCustomer(req,true);
            if(req.method()!=http::verb::get)return error(http::status::method_not_allowed,"GET or POST required");
            return reply(req,http::status::ok,usersPage(auth,path));
        }
        const std::string prefix="/api/admin/users/";
        if(path.compare(0,prefix.size(),prefix)!=0)return error(http::status::not_found,"Unknown user route");
        int id=positiveInt(path.substr(prefix.size()));
        auto all=adminService.getAllUsers(auth);
        auto it=std::find_if(all.begin(),all.end(),[&](const User& u){return u.id==id;});
        if(it==all.end() || store.deleted(id))return error(http::status::not_found,"User not found");
        if(req.method()==http::verb::get)return reply(req,http::status::ok,publicUser(*it));
        if(req.method()!=http::verb::patch && req.method()!=http::verb::delete_)
            return error(http::status::method_not_allowed,"GET, PATCH or DELETE required");
        if(it->role!="customer")return error(http::status::forbidden,"Administrator accounts are protected");
        if(req.method()==http::verb::patch) {
            auto b=body(req);
            for(const auto& kv:b)if(kv.key()!="name" && kv.key()!="phone")
                throw std::invalid_argument("Only name and phone may be edited");
            auto name=field(b,"name",100),phone=field(b,"phone",20);
            validateProfile(name,phone);
            if(!adminService.updateUser(auth,it->email,name,phone))
                return error(http::status::not_found,"User not found");
            try {store.updateProfile(it->email,name,phone);}
            catch(...) {repo.updateUser(it->email,it->name,it->phone);throw;}
            return reply(req,http::status::ok,publicUser(*repo.findByEmail(it->email)));
        }
        // Soft deletion deliberately differs from TV5's in-memory erase:
        // historical orders retain a stable customer identity.
        store.disable(id,actor->id);
        prune();
        return reply(req,http::status::ok,json::object{{"status","deleted"},{"id",id}});
    }
public:
    const User* authenticatedUser(const Request& req) { prune(); return user(req); }
    // No hard-coded administrator password. Optional local bootstrap only.
    explicit AccountApi(const std::string& databasePath, const std::string& adminPassword = {}) : store(databasePath) {
        store.load(repo);
        if(!adminPassword.empty() && !repo.emailExists("admin@demo.com")) {
            if(adminPassword.size()<12 || adminPassword.size()>128) throw std::invalid_argument("Admin password must be 12-128 bytes");
            User admin; admin.name="Administrator"; admin.email="admin@demo.com"; admin.phone="0900000000";
            admin.role="admin"; admin.passwordHash=hashPassword(adminPassword);
            if(!repo.add(admin)) throw std::runtime_error("Admin bootstrap failed");
            store.insert(*repo.findByEmail(admin.email));
        }
    }
    Response handle(const Request& req) {
        auto error=[&](http::status status,const std::string& message){return reply(req,status,json::object{{"error",message}});};
        const std::string path(req.target());
        try {
            prune();
            if(path=="/api/admin/users" || path.compare(0,17,"/api/admin/users?")==0 || path.compare(0,17,"/api/admin/users/")==0)
                return manageUsers(req,path);
            if(path=="/api/account/register" && req.method()==http::verb::post) {
                return registerCustomer(req,false);
            }
            if(path=="/api/account/login" && req.method()==http::verb::post) {
                auto b=body(req); auto email=field(b,"email",100), password=field(b,"password",128), role=field(b,"role",20);
                if(role!="customer" && role!="admin") throw std::invalid_argument("Invalid role");
                email=normalized(email);
                const auto attemptKey="login:"+email;
                if(throttled(attemptKey))return limited(req);
                const auto* candidate=repo.findByEmail(email);
                bool eligible=candidate && !store.deleted(candidate->id) && candidate->role==role;
                bool ok=verifyOrDummy(password,eligible?candidate->passwordHash:std::string{});
                if(!ok){failed(attemptKey);return error(http::status::unauthorized,"Incorrect email, password or role");}
                attempts.erase(attemptKey);
                Auth auth;auth.login(*candidate);
                if(sessions.size()>=512) return error(http::status::service_unavailable,"Session limit reached");
                auto key=randomHex(32); sessions.emplace(key,Session{auth.user()->email,Clock::now()+std::chrono::hours(1)});
                return reply(req,http::status::ok,json::object{{"token",key},{"expires_in",3600},{"user",publicUser(*auth.user())}});
            }
            if((path=="/api/account/password" || path=="/api/account/recovery-code") && req.method()==http::verb::post) {
                auto* u=user(req);if(!u)return error(http::status::unauthorized,"Sign in required");
                auto b=body(req);auto current=field(b,"current_password",128);
                const auto attemptKey="password:"+normalized(u->email);
                if(throttled(attemptKey))return limited(req);
                if(!verifyPassword(current,u->passwordHash)){failed(attemptKey);return error(http::status::forbidden,"Incorrect current password");}
                attempts.erase(attemptKey);
                if(path=="/api/account/recovery-code") {
                    if(u->role!="customer")return error(http::status::forbidden,"Customer account required");
                    auto code=randomHex(32);store.setRecoveryHash(u->id,hashPassword(code));
                    return reply(req,http::status::ok,json::object{{"recovery_code",code}});
                }
                auto password=field(b,"password",128),confirm=field(b,"confirm",128);
                if(password.size()<8 || password!=confirm)throw std::invalid_argument("New password must contain at least 8 characters and match confirmation");
                setPassword(*u,password);
                return reply(req,http::status::ok,json::object{{"status","password_changed"}});
            }
            if(path=="/api/account/recover" && req.method()==http::verb::post) {
                auto b=body(req);auto email=normalized(field(b,"email",100)),code=field(b,"recovery_code",64);
                auto password=field(b,"password",128),confirm=field(b,"confirm",128);
                if(code.size()!=64 || code.find_first_not_of("0123456789abcdef")!=std::string::npos)
                    throw std::invalid_argument("Recovery code must contain 64 lowercase hexadecimal characters");
                if(password.size()<8 || password!=confirm)throw std::invalid_argument("New password must contain at least 8 characters and match confirmation");
                const auto attemptKey="recover:"+email;
                if(throttled(attemptKey))return limited(req);
                auto* u=repo.findByEmail(email);
                bool eligible=u && u->role=="customer" && !store.deleted(u->id);
                if(!verifyOrDummy(code,eligible?store.recoveryHash(u->id):std::string{})){
                    failed(attemptKey);return error(http::status::unauthorized,"Invalid email or recovery code");
                }
                setPassword(*u,password);attempts.erase(attemptKey);attempts.erase("login:"+email);
                return reply(req,http::status::ok,json::object{{"status","password_changed"}});
            }
            if(path=="/api/account/logout" && req.method()==http::verb::post) {
                if(!user(req)) return error(http::status::unauthorized,"Sign in required");
                sessions.erase(token(req)); return reply(req,http::status::ok,json::object{{"status","ok"}});
            }
            if(path=="/api/account/me" && (req.method()==http::verb::get || req.method()==http::verb::patch)) {
                auto* u=user(req); if(!u) return error(http::status::unauthorized,"Sign in required");
                if(req.method()==http::verb::get) return reply(req,http::status::ok,profileUser(*u));
                if(u->role!="customer") return error(http::status::forbidden,"Customer account required");
                auto b=body(req); auto name=field(b,"name",100), phone=field(b,"phone",20); validateProfile(name,phone);
                std::string address;const std::string* newAddress=nullptr;
                if(auto* value=b.if_contains("address")) {
                    if(!value->is_string())throw std::invalid_argument("Invalid address");
                    address=std::string(value->as_string());
                    if(address.size()>750||address.find('\0')!=std::string::npos)throw std::invalid_argument("Invalid address");
                    newAddress=&address;
                }
                const auto oldName=u->name, oldPhone=u->phone, email=u->email;
                Auth auth; auth.login(*u); std::string message;
                if(!service.updateProfile(auth,name,phone,message)) return error(http::status::bad_request,message);
                try { store.updateWithAddress(*auth.user(),newAddress); }
                catch (...) { repo.updateUser(email,oldName,oldPhone); throw; }
                return reply(req,http::status::ok,profileUser(*auth.user()));
            }
            if(path=="/api/account/register" || path=="/api/account/login" || path=="/api/account/logout" || path=="/api/account/me" || path=="/api/account/password" || path=="/api/account/recovery-code" || path=="/api/account/recover") {
                auto res=error(http::status::method_not_allowed,"Method not allowed"); res.set(http::field::allow,path=="/api/account/me"?"GET, PATCH":"POST"); return res;
            }
            return error(http::status::not_found,"Not found");
        } catch(const std::invalid_argument& e) { return error(http::status::bad_request,e.what()); }
          catch(const std::exception&) { return error(http::status::internal_server_error,"Unable to process account request"); }
    }
};
}
