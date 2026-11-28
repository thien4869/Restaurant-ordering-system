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
    std::map<std::string,Session> sessions;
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
            if(it->second.expires<=Clock::now() || !repo.findByEmail(it->second.email)) it=sessions.erase(it); else ++it;
        }
    }
    User* user(const Request& req) {
        auto it=sessions.find(token(req));
        if(it==sessions.end() || it->second.expires<=Clock::now()) return nullptr;
        return repo.findByEmail(it->second.email);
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
            if(path=="/api/account/register" && req.method()==http::verb::post) {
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
            if(path=="/api/account/login" && req.method()==http::verb::post) {
                auto b=body(req); auto email=field(b,"email",100), password=field(b,"password",128), role=field(b,"role",20);
                if(role!="customer" && role!="admin") throw std::invalid_argument("Invalid role");
                Auth auth; std::string message;
                bool ok=role=="admin"?service.adminLogin(email,password,auth,message):service.login(email,password,auth,message);
                if(!ok) return error(http::status::unauthorized,"Incorrect email, password or role");
                if(sessions.size()>=512) return error(http::status::service_unavailable,"Session limit reached");
                auto key=randomHex(32); sessions.emplace(key,Session{auth.user()->email,Clock::now()+std::chrono::hours(1)});
                return reply(req,http::status::ok,json::object{{"token",key},{"expires_in",3600},{"user",publicUser(*auth.user())}});
            }
            if(path=="/api/account/logout" && req.method()==http::verb::post) {
                if(!user(req)) return error(http::status::unauthorized,"Sign in required");
                sessions.erase(token(req)); return reply(req,http::status::ok,json::object{{"status","ok"}});
            }
            if(path=="/api/account/me" && (req.method()==http::verb::get || req.method()==http::verb::patch)) {
                auto* u=user(req); if(!u) return error(http::status::unauthorized,"Sign in required");
                if(req.method()==http::verb::get) return reply(req,http::status::ok,publicUser(*u));
                if(u->role!="customer") return error(http::status::forbidden,"Customer account required");
                auto b=body(req); auto name=field(b,"name",100), phone=field(b,"phone",20); validateProfile(name,phone);
                const auto oldName=u->name, oldPhone=u->phone, email=u->email;
                Auth auth; auth.login(*u); std::string message;
                if(!service.updateProfile(auth,name,phone,message)) return error(http::status::bad_request,message);
                try { store.updateProfile(email,name,phone); }
                catch (...) { repo.updateUser(email,oldName,oldPhone); throw; }
                return reply(req,http::status::ok,publicUser(*auth.user()));
            }
            if(path=="/api/account/register" || path=="/api/account/login" || path=="/api/account/logout" || path=="/api/account/me") {
                auto res=error(http::status::method_not_allowed,"Method not allowed"); res.set(http::field::allow,path=="/api/account/me"?"GET, PATCH":"POST"); return res;
            }
            return error(http::status::not_found,"Not found");
        } catch(const std::invalid_argument& e) { return error(http::status::bad_request,e.what()); }
          catch(const std::exception&) { return error(http::status::internal_server_error,"Unable to process account request"); }
    }
};
}
