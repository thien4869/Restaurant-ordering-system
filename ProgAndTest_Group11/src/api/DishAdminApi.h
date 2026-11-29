#pragma once
#include "AccountApi.h"
#include <sqlite3.h>
#include <filesystem>
#include <cstdint>
#include <memory>
#include <map>
#include <vector>

namespace nb {
// TV1 catalog persistence adapter. Use the same products/categories tables as MenuService.
class DishAdminRepository {
    struct DbClose { void operator()(sqlite3* p)const{if(p)sqlite3_close(p);} };
    struct StmtClose { void operator()(sqlite3_stmt* p)const{if(p)sqlite3_finalize(p);} };
    using Stmt=std::unique_ptr<sqlite3_stmt,StmtClose>;
    std::unique_ptr<sqlite3,DbClose> db;
    void check(int rc){if(rc!=SQLITE_OK)throw std::runtime_error("Dish database error");}
    void exec(const char* sql){check(sqlite3_exec(db.get(),sql,nullptr,nullptr,nullptr));}
    Stmt prepare(const std::string& sql){
        sqlite3_stmt* raw=nullptr;int rc=sqlite3_prepare_v2(db.get(),sql.c_str(),-1,&raw,nullptr);
        Stmt s(raw);check(rc);return s;
    }
    void bind(const Stmt& s,int i,const std::string& v){check(sqlite3_bind_text(s.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT));}
    void bind(const Stmt& s,int i,int64_t v){check(sqlite3_bind_int64(s.get(),i,v));}
    void done(const Stmt& s){if(sqlite3_step(s.get())!=SQLITE_DONE)throw std::runtime_error("Dish write failed");}
    static std::string col(const Stmt& s,int i){
        const auto* t=sqlite3_column_text(s.get(),i);
        return t?std::string(reinterpret_cast<const char*>(t),sqlite3_column_bytes(s.get(),i)):std::string();
    }
    static int64_t num(const Stmt& s,int i){return sqlite3_column_int64(s.get(),i);}
    bool exists(const std::string& sql,const std::string& value){
        auto s=prepare(sql);bind(s,1,value);int rc=sqlite3_step(s.get());
        if(rc==SQLITE_ROW)return true;
        if(rc==SQLITE_DONE)return false;
        throw std::runtime_error("Dish lookup failed");
    }
    bool table(const std::string& name){return exists("SELECT 1 FROM sqlite_master WHERE type='table' AND name=?",name);}
    static const char* columns(){
        return "SELECT p.code,p.name,p.category_id,c.name,p.price,p.discount,p.status,p.image,p.description,p.detail,p.views,p.sold FROM products p JOIN categories c ON p.category_id=c.category_id";
    }
    static json::object dish(const Stmt& s){
        auto price=num(s,4),discount=num(s,5);
        return {{"code",col(s,0)},{"name",col(s,1)},{"category_id",num(s,2)},{"category_name",col(s,3)},
            {"price",price},{"discount",discount},{"final_price",(price*(100-discount)+50)/100},
            {"status",col(s,6)},{"image",col(s,7)},{"description",col(s,8)},{"detail",col(s,9)},
            {"views",num(s,10)},{"sold",num(s,11)}};
    }
public:
    struct Missing:std::runtime_error{using std::runtime_error::runtime_error;};
    struct Conflict:std::runtime_error{using std::runtime_error::runtime_error;};
    explicit DishAdminRepository(const std::string& path){
        sqlite3* raw=nullptr;int rc=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READWRITE,nullptr);
        db.reset(raw);check(rc);check(sqlite3_busy_timeout(db.get(),3000));exec("PRAGMA foreign_keys=ON");
        // Validate actual live schema before any mutations.
        prepare(std::string(columns())+" LIMIT 0");
        exec("CREATE TABLE IF NOT EXISTS api_dish_images(filename TEXT PRIMARY KEY,mime TEXT NOT NULL,content BLOB NOT NULL)");
    }
    json::array categories(){
        auto s=prepare("SELECT category_id,name FROM categories ORDER BY category_id");json::array a;int rc;
        while((rc=sqlite3_step(s.get()))==SQLITE_ROW)a.push_back(json::object{{"id",num(s,0)},{"name",col(s,1)}});
        if(rc!=SQLITE_DONE)throw std::runtime_error("Category read failed");return a;
    }
    json::object get(const std::string& code){
        auto s=prepare(std::string(columns())+" WHERE p.code=?");bind(s,1,code);
        int rc=sqlite3_step(s.get());if(rc==SQLITE_DONE)throw Missing("Dish not found");
        if(rc!=SQLITE_ROW)throw std::runtime_error("Dish read failed");return dish(s);
    }
    json::object list(const std::string& q,const std::string& status,int category,int page){
        const std::string where=" WHERE (?='' OR instr(lower(p.code),lower(?))>0 OR instr(lower(p.name),lower(?))>0) AND (?='' OR p.status=?) AND (?=0 OR p.category_id=?)";
        auto filters=[&](const Stmt& s){bind(s,1,q);bind(s,2,q);bind(s,3,q);bind(s,4,status);bind(s,5,status);bind(s,6,category);bind(s,7,category);};
        int64_t total=0;
        {auto s=prepare("SELECT COUNT(*) FROM products p"+where);filters(s);
         if(sqlite3_step(s.get())!=SQLITE_ROW)throw std::runtime_error("Dish count failed");total=num(s,0);}
        auto s=prepare(std::string(columns())+where+" ORDER BY p.code LIMIT 20 OFFSET ?");
        filters(s);bind(s,8,static_cast<int64_t>(page-1)*20);
        json::array items;int rc;while((rc=sqlite3_step(s.get()))==SQLITE_ROW)items.push_back(dish(s));
        if(rc!=SQLITE_DONE)throw std::runtime_error("Dish list failed");
        return {{"items",std::move(items)},{"categories",categories()},{"page",page},{"total_items",total},{"total_pages",(total+19)/20}};
    }
    static bool uploaded(const std::string& name){
        return name.size()==41 && name.compare(0,5,"live_")==0 &&
            name.substr(5,32).find_first_not_of("0123456789abcdef")==std::string::npos &&
            (name.substr(37)==".jpg" || name.substr(37)==".png");
    }
    bool readImage(const std::string& name,std::string& mime,std::string& content){
        if(!uploaded(name))return false;
        auto s=prepare("SELECT mime,content FROM api_dish_images WHERE filename=?");bind(s,1,name);
        int rc=sqlite3_step(s.get());if(rc==SQLITE_DONE)return false;
        if(rc!=SQLITE_ROW)throw std::runtime_error("Image read failed");
        mime=col(s,0);const void* ptr=sqlite3_column_blob(s.get(),1);int size=sqlite3_column_bytes(s.get(),1);
        if(!ptr||size<=0)throw std::runtime_error("Invalid image");content.assign(static_cast<const char*>(ptr),size);return true;
    }
    void removeImage(const std::string& name){
        if(!uploaded(name))return;
        auto s=prepare("DELETE FROM api_dish_images WHERE filename=? AND NOT EXISTS(SELECT 1 FROM products WHERE image=?)");
        bind(s,1,name);bind(s,2,name);done(s);
    }
    json::object save(const std::string& code,const json::object& data,bool create,
                      const std::string& image,const std::string& mime,const std::string& bytes,bool changeImage){
        exec("BEGIN IMMEDIATE");
        try{
            auto cat=data.at("category_id").as_int64();
            {auto s=prepare("SELECT 1 FROM categories WHERE category_id=?");bind(s,1,cat);
             int rc=sqlite3_step(s.get());if(rc==SQLITE_DONE)throw std::invalid_argument("Unknown category");
             if(rc!=SQLITE_ROW)throw std::runtime_error("Category lookup failed");}
            std::string old;
            if(create){
                if(exists("SELECT 1 FROM products WHERE upper(code)=upper(?)",code))throw Conflict("Dish ID already exists");
            }else old=std::string(get(code).at("image").as_string());
            auto selected=changeImage?image:old;
            if(!bytes.empty()){
                auto s=prepare("INSERT INTO api_dish_images(filename,mime,content) VALUES(?,?,?)");
                bind(s,1,image);bind(s,2,mime);check(sqlite3_bind_blob(s.get(),3,bytes.data(),static_cast<int>(bytes.size()),SQLITE_TRANSIENT));done(s);
            }
            {auto s=prepare(create?
                "INSERT INTO products(name,category_id,price,discount,status,image,description,detail,code,views,sold) VALUES(?,?,?,?,?,?,?,?,?,0,0)":
                "UPDATE products SET name=?,category_id=?,price=?,discount=?,status=?,image=?,description=?,detail=? WHERE code=?");
             bind(s,1,std::string(data.at("name").as_string()));bind(s,2,cat);bind(s,3,data.at("price").as_int64());
             bind(s,4,data.at("discount").as_int64());bind(s,5,std::string(data.at("status").as_string()));bind(s,6,selected);
             bind(s,7,std::string(data.at("description").as_string()));bind(s,8,std::string(data.at("detail").as_string()));bind(s,9,code);done(s);
             if(sqlite3_changes(db.get())!=1)throw std::runtime_error("Dish save failed");}
            if(old!=selected)removeImage(old);
            auto result=get(code);exec("COMMIT");return result;
        }catch(...){sqlite3_exec(db.get(),"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
    json::object erase(const std::string& code){
        exec("BEGIN IMMEDIATE");
        try{
            auto d=get(code);
            // Preserve orders in both the original schema and the integrated API.
            bool referenced=d.at("sold").as_int64()>0 ||
                (table("order_details")&&exists("SELECT 1 FROM order_details WHERE product_code=? LIMIT 1",code)) ||
                (table("api_orders")&&exists("SELECT 1 FROM api_orders o,json_each(o.payload,'$.items') i WHERE json_extract(i.value,'$.code')=? LIMIT 1",code)) ||
                (table("cart_items")&&exists("SELECT 1 FROM cart_items WHERE product_code=? LIMIT 1",code)) ||
                (table("api_cart")&&exists("SELECT 1 FROM api_cart WHERE code=? LIMIT 1",code)) ||
                (table("api_guest_cart")&&exists("SELECT 1 FROM api_guest_cart WHERE code=? AND touched_at>=datetime('now','-7 days') LIMIT 1",code));
            if(referenced){
                auto s=prepare("UPDATE products SET status='DISCONTINUED' WHERE code=?");bind(s,1,code);done(s);
                exec("COMMIT");return {{"code",code},{"action","discontinued"}};
            }
            {auto s=prepare("DELETE FROM products WHERE code=?");bind(s,1,code);done(s);}
            removeImage(std::string(d.at("image").as_string()));
            exec("COMMIT");return {{"code",code},{"action","deleted"}};
        }catch(...){sqlite3_exec(db.get(),"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
};

class DishAdminApi {
    DishAdminRepository repo;
    AccountApi& accounts;
    static Response reply(const Request& req,http::status status,const json::value& data){
        Response res{status,req.version()};res.set(http::field::content_type,"application/json; charset=utf-8");
        res.set(http::field::cache_control,"no-store");res.keep_alive(false);res.body()=json::serialize(data);res.prepare_payload();return res;
    }
    static std::string decode(const std::string& input){
        std::string s;
        auto digit=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;};
        for(size_t i=0;i<input.size();++i){char c=input[i];if(c=='%'){
            if(i+2>=input.size()||digit(input[i+1])<0||digit(input[i+2])<0)throw std::invalid_argument("Invalid query encoding");
            c=static_cast<char>(digit(input[i+1])*16+digit(input[i+2]));i+=2;
        }else if(c=='+')c=' ';if(static_cast<unsigned char>(c)<32||c==127)throw std::invalid_argument("Invalid query");s+=c;}
        return s;
    }
    static int positive(const std::string& s){
        if(s.empty()||s.size()>8||s.find_first_not_of("0123456789")!=std::string::npos)throw std::invalid_argument("Invalid number");
        int n=std::stoi(s);if(n<=0)throw std::invalid_argument("Invalid number");return n;
    }
    static bool status(const std::string& s){return s=="AVAILABLE"||s=="SOLD_OUT"||s=="DISCONTINUED";}
    static std::string code(std::string s){
        if(s.empty()||s.size()>20||s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_")!=std::string::npos)
            throw std::invalid_argument("Invalid dish ID");
        std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});return s;
    }
    static std::string text(const json::object& b,const char* key,size_t max,bool required=true){
        const auto* v=b.if_contains(key);if(!v||!v->is_string())throw std::invalid_argument(std::string("Invalid field: ")+key);
        std::string s(v->as_string());size_t chars=0;for(unsigned char c:s)if((c&0xc0)!=0x80)++chars;
        if(chars>max||s.find('\0')!=std::string::npos||(required&&s.find_first_not_of(" \r\n\t")==std::string::npos))
            throw std::invalid_argument(std::string("Invalid field: ")+key);return s;
    }
    static int64_t integer(const json::object& b,const char* key,int64_t min,int64_t max){
        auto* v=b.if_contains(key);if(!v||!v->is_int64()||v->as_int64()<min||v->as_int64()>max)
            throw std::invalid_argument(std::string("Invalid integer: ")+key);return v->as_int64();
    }
    static json::object body(const Request& req){
        if(req[http::field::content_type]!="application/json")throw std::invalid_argument("JSON required");
        boost::system::error_code ec;auto v=json::parse(req.body(),ec);
        if(ec||!v.is_object())throw std::invalid_argument("Invalid JSON");return v.as_object();
    }
    static std::string imageBytes(const std::string& value,std::string& mime,std::string& filename){
        const std::string jpg="data:image/jpeg;base64,",png="data:image/png;base64,";
        size_t offset=0;
        if(value.compare(0,jpg.size(),jpg)==0){mime="image/jpeg";offset=jpg.size();}
        else if(value.compare(0,png.size(),png)==0){mime="image/png";offset=png.size();}
        else throw std::invalid_argument("Use JPG or PNG");
        auto b64=value.substr(offset);
        if(b64.empty()||b64.size()>2796204||b64.size()%4||b64.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")!=std::string::npos)
            throw std::invalid_argument("Invalid image or larger than 2 MB");
        size_t pad=(b64.back()=='=')+(b64.size()>1&&b64[b64.size()-2]=='=');
        if(b64.find('=')<b64.size()-pad)throw std::invalid_argument("Invalid image encoding");
        std::string data(b64.size()/4*3,'\0');
        int n=EVP_DecodeBlock(reinterpret_cast<unsigned char*>(&data[0]),reinterpret_cast<const unsigned char*>(b64.data()),static_cast<int>(b64.size()));
        if(n<0||static_cast<size_t>(n)<pad)throw std::invalid_argument("Invalid image encoding");data.resize(static_cast<size_t>(n)-pad);
        if(data.size()>2*1024*1024)throw std::invalid_argument("Image larger than 2 MB");
        bool valid=mime=="image/jpeg"?data.size()>4&&data.compare(0,3,"\xff\xd8\xff")==0&&data.compare(data.size()-2,2,"\xff\xd9")==0:
            data.size()>=33&&data.compare(0,8,"\x89PNG\r\n\x1a\n")==0&&data.compare(12,4,"IHDR")==0;
        if(!valid)throw std::invalid_argument("Invalid JPG/PNG signature");
        filename="live_"+randomHex(16)+(mime=="image/jpeg"?".jpg":".png");return data;
    }
public:
    DishAdminApi(const std::string& path,AccountApi& a):repo(path),accounts(a){}
    Response image(const Request& req){
        const std::string prefix="/api/dish-images/";std::string target(req.target()),mime,bytes;
        if(req.method()!=http::verb::get||target.compare(0,prefix.size(),prefix)!=0||!repo.readImage(target.substr(prefix.size()),mime,bytes))
            return reply(req,http::status::not_found,json::object{{"error","Image not found"}});
        Response res{http::status::ok,req.version()};res.set(http::field::content_type,mime);
        res.set("X-Content-Type-Options","nosniff");res.set(http::field::cache_control,"public, max-age=86400");res.keep_alive(false);
        res.body()=std::move(bytes);res.prepare_payload();return res;
    }
    Response handle(const Request& req){
        auto error=[&](http::status s,const std::string& message){return reply(req,s,json::object{{"error",message}});};
        try{
            const auto* user=accounts.authenticatedUser(req);
            if(!user)return error(http::status::unauthorized,"Sign in required");
            if(user->role!="admin")return error(http::status::forbidden,"Administrator account required");
            const std::string target(req.target()),prefix="/api/admin/dishes/";
            auto sep=target.find('?');auto path=target.substr(0,sep);
            bool collection=path=="/api/admin/dishes";
            if(collection&&req.method()==http::verb::get){
                std::string q,state;int category=0,page=1;std::map<std::string,std::string> params;
                if(sep!=std::string::npos)for(size_t i=sep+1;i<target.size();){
                    auto end=target.find('&',i);auto part=target.substr(i,end==std::string::npos?end:end-i);auto eq=part.find('=');
                    if(eq==std::string::npos||!params.emplace(part.substr(0,eq),decode(part.substr(eq+1))).second)throw std::invalid_argument("Invalid query");
                    if(end==std::string::npos)break;i=end+1;}
                for(const auto& kv:params){
                    if(kv.first=="q"){q=kv.second;if(q.size()>600)throw std::invalid_argument("Search too long");}
                    else if(kv.first=="status"){state=kv.second;if(!state.empty()&&!status(state))throw std::invalid_argument("Invalid status");}
                    else if(kv.first=="category_id"){if(!kv.second.empty())category=positive(kv.second);}
                    else if(kv.first=="page")page=positive(kv.second);else throw std::invalid_argument("Unknown parameter");
                }
                return reply(req,http::status::ok,repo.list(q,state,category,page));
            }
            std::string id;
            if(!collection){if(path.compare(0,prefix.size(),prefix)!=0||sep!=std::string::npos)throw DishAdminRepository::Missing("Unknown dish route");id=code(path.substr(prefix.size()));}
            if(!collection&&req.method()==http::verb::get)return reply(req,http::status::ok,repo.get(id));
            if(!collection&&req.method()==http::verb::delete_)return reply(req,http::status::ok,repo.erase(id));
            bool create=collection&&req.method()==http::verb::post;
            if(!create&&(collection||req.method()!=http::verb::patch))return error(http::status::method_not_allowed,"Method not allowed");
            auto b=body(req);if(create)id=code(text(b,"code",20));
            else if(b.if_contains("code"))throw std::invalid_argument("Dish ID cannot be changed");
            auto name=text(b,"name",150),state=text(b,"status",20);
            if(!status(state))throw std::invalid_argument("Invalid status");
            auto cat=integer(b,"category_id",1,2147483647),price=integer(b,"price",0,999999999999LL),discount=integer(b,"discount",0,100);
            auto description=text(b,"description",255,false),detail=text(b,"detail",2000,false);
            json::object data{{"name",name},{"status",state},{"category_id",cat},{"price",price},{"discount",discount},{"description",description},{"detail",detail}};
            std::string image,mime,bytes;bool change=create;
            if(auto* v=b.if_contains("image_data")){
                if(!v->is_string())throw std::invalid_argument("Invalid image");
                change=true;std::string value(v->as_string());if(!value.empty())bytes=imageBytes(value,mime,image);
            }
            return reply(req,create?http::status::created:http::status::ok,repo.save(id,data,create,image,mime,bytes,change));
        }catch(const DishAdminRepository::Missing& e){return error(http::status::not_found,e.what());}
         catch(const DishAdminRepository::Conflict& e){return error(http::status::conflict,e.what());}
         catch(const std::invalid_argument& e){return error(http::status::bad_request,e.what());}
         catch(const std::exception&){return error(http::status::internal_server_error,"Unable to manage dish");}
    }
};
}
