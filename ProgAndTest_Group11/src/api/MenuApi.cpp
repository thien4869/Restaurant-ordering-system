#include <boost/beast/http.hpp>
#include <boost/beast/core.hpp>
#include <boost/asio.hpp>
#include <boost/json/src.hpp>
#include <fstream>
#include <filesystem>
#include <cstdlib>
#include "AccountApi.h"
#include <sstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include "common/database/SqliteDatabase.h"
#include "repositories/MenuRepository.h"
#include "services/MenuService.h"
#include "CommerceApi.h"
#include "DishAdminApi.h"

namespace http = boost::beast::http;
namespace json = boost::json;
using tcp = boost::asio::ip::tcp;
using Request = http::request<http::string_body>;
using Response = http::response<http::string_body>;

static std::string readSql(const std::string& name) {
    std::ifstream f(std::string(TV1_SOURCE_DIR) + "/database/" + name);
    if (!f) throw std::runtime_error("Cannot open SQL: " + name);
    std::ostringstream s; s << f.rdbuf(); return s.str();
}
static void initialize(SqliteDatabase& db) {
    db.begin();
    try {
        if (db.query("SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='categories'").at(0).at(0) == "0") {
            db.runMySqlScript(readSql("schema_tv5_reference.sql"));
            db.runScript(readSql("seed_categories.sql"));
            db.runScript(readSql("seed_menu.sql"));
        }
        db.commit();
    } catch (...) { db.rollback(); throw; }
}
static json::array categories(const std::vector<Category>& cs) {
    json::array a; for (const auto& c : cs) a.push_back(json::object{{"id",c.id},{"name",c.name}}); return a;
}
static json::object product(const Product& p) {
    return {{"code",p.code},{"name",p.name},{"category_id",p.category_id},{"category_name",p.category_name},
        {"price",p.price},{"discount",p.discount},{"final_price",p.final_price},{"status",p.status},
        {"image",p.image},{"description",p.description},{"detail",p.detail},{"views",p.views},{"sold",p.sold}};
}
static json::object pageJson(const DishPage& p) {
    json::array a; for (const auto& d : p.items) a.push_back(product(d));
    return {{"items",std::move(a)},{"page",p.page},{"total_pages",p.total_pages},{"total_items",p.total_items},
        {"categories",categories(p.categories)},{"message",p.message}};
}
static int hex(char c) {
    if(c>='0'&&c<='9') return c-'0'; if(c>='a'&&c<='f') return c-'a'+10; if(c>='A'&&c<='F') return c-'A'+10;
    throw std::invalid_argument("Invalid URL encoding");
}
static std::string decode(const std::string& s) {
    std::string out; for (size_t i=0;i<s.size();++i) {
        char c=s[i]; if(c=='%') { if(i+2>=s.size()) throw std::invalid_argument("Invalid URL encoding"); c=static_cast<char>(hex(s[i+1])*16+hex(s[i+2])); i+=2; }
        else if(c=='+') c=' ';
        if(static_cast<unsigned char>(c)<32 || c==127) throw std::invalid_argument("Invalid URL character"); out+=c;
    } return out;
}
static std::map<std::string,std::string> params(const std::string& s) {
    std::map<std::string,std::string> m; std::istringstream in(s); std::string part;
    while(std::getline(in,part,'&')) { auto pos=part.find('='); if(pos==std::string::npos) throw std::invalid_argument("Invalid query");
        if(!m.emplace(decode(part.substr(0,pos)),decode(part.substr(pos+1))).second) throw std::invalid_argument("Duplicate query parameter"); }
    return m;
}
static int positive(const std::string& s) {
    if(s.empty()||s.size()>9||s.find_first_not_of("0123456789")!=std::string::npos) throw std::invalid_argument("Expected positive integer");
    int n=std::stoi(s); if(n<1) throw std::invalid_argument("Expected positive integer"); return n;
}
static Response reply(const Request& req,http::status code,const json::value& value) {
    Response res{code,req.version()}; res.set(http::field::content_type,"application/json; charset=utf-8");
    res.set(http::field::cache_control,"no-store"); res.keep_alive(false); res.body()=json::serialize(value); res.prepare_payload(); return res;
}
static Response route(MenuService& service,const Request& req) {
    auto error=[&](http::status s,const std::string& msg){return reply(req,s,json::object{{"error",msg}});};
    if(req.method()!=http::verb::get) { auto res=error(http::status::method_not_allowed,"GET required"); res.set(http::field::allow,"GET"); return res; }
    try {
        std::string target(req.target()); if(target.size()>4096) return error(http::status::uri_too_long,"URL too long");
        auto q=target.find('?'); auto path=target.substr(0,q); auto p=params(q==std::string::npos?"":target.substr(q+1));
        if(path=="/api/health") return reply(req,http::status::ok,json::object{{"status","ok"}});
        if(path=="/api/categories") return reply(req,http::status::ok,categories(service.getCategories()));
        if(path=="/api/menu") {
            for(const auto& kv:p) if(kv.first!="q"&&kv.first!="category_id"&&kv.first!="page"&&kv.first!="sort") throw std::invalid_argument("Unknown parameter");
            int page=p.count("page")?positive(p.at("page")):1;
            auto sort=parseSortKey(p["sort"]); std::optional<int> category;
            if(p.count("category_id")) category=positive(p.at("category_id"));
            if(!p["q"].empty() && category) throw std::invalid_argument("Search and category cannot be combined yet");
            auto result=p["q"].empty()?service.browseMenu(category,sort,page):service.searchDishes(p["q"],sort,page);
            return reply(req,http::status::ok,pageJson(result));
        }
        const std::string prefix="/api/menu/";
        if(path.compare(0,prefix.size(),prefix)==0) {
            auto code=decode(path.substr(prefix.size()));
            if(code.empty()||code.size()>20||code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_")!=std::string::npos) throw std::invalid_argument("Invalid dish code");
            return reply(req,http::status::ok,product(service.getDetail(code)));
        }
        return error(http::status::not_found,"Not found");
    } catch(const DishNotFoundError&) { return error(http::status::not_found,"Dish not found"); }
      catch(const std::invalid_argument& e) { return error(http::status::bad_request,e.what()); }
      catch(const std::exception& e) { std::cerr << e.what() << '\n'; return error(http::status::internal_server_error,"Unable to process request"); }
}
// Serve only integrated menu/account pages and their static assets.
static Response web(const Request& req) {
    auto fail=[&](){return reply(req,http::status::not_found,json::object{{"error","Page not available in API preview"}});};
    if(req.method()!=http::verb::get) return fail();
    std::string path(req.target()); path=path.substr(0,path.find('?'));
    const std::string home="/src/presentation/customer/home/home.html";
    const std::string menu="/src/presentation/customer/menu/menu.html";
    const std::string detail="/src/presentation/customer/menu/dish_detail.html";
    const std::string info="/src/presentation/customer/info/store_info.html";
    if(path=="/" || path=="/index.html") {
        Response res{http::status::found,req.version()}; res.set(http::field::location,home); res.keep_alive(false); res.prepare_payload(); return res;
    }
    const std::string assets="/src/presentation/assets/";
    std::string type;
    const std::string account="/src/presentation/customer/account/";
    const bool accountHtml=path==account+"login.html" || path==account+"register.html" || path==account+"profile.html" || path==account+"forgot_password.html";
    const bool commerceHtml=path=="/src/presentation/customer/cart/cart.html" ||
        path=="/src/presentation/customer/checkout/checkout.html" ||
        path=="/src/presentation/customer/checkout/order_confirmation.html" ||
        path=="/src/presentation/customer/orders/history.html" ||
        path=="/src/presentation/customer/orders/order_detail.html";
    const bool dishesHtml=path=="/src/presentation/admin/dishes/manage_dishes.html";
    const bool usersHtml=path=="/src/presentation/admin/users/manage_users.html";
    const bool adminHtml=path=="/src/presentation/admin/orders/manage_orders.html" || path=="/src/presentation/admin/orders/order_detail.html" || usersHtml;
    const bool customerHtml=path==home || path==menu || path==detail || path==info || accountHtml || commerceHtml;
    bool html=customerHtml || adminHtml || dishesHtml;
    if(html) type="text/html; charset=utf-8";
    else if(path==assets+"css/style.css" || path==assets+"css/group11.css") type="text/css; charset=utf-8";
    else if(path==assets+"js/app.js" || path==assets+"js/account-api.js" || path==assets+"js/commerce-api.js" || path==assets+"js/admin-orders-api.js" || path==assets+"js/admin-users-api.js" || path==assets+"js/admin-dishes-api.js" || path==assets+"js/home-api.js" || path==assets+"js/customer-nav-api.js") type="application/javascript; charset=utf-8";
    else if(path.compare(0,(assets+"img/").size(),assets+"img/")==0) {
        auto name=path.substr((assets+"img/").size());
        if(name.size()<5 || name.substr(name.size()-4)!=".jpg" || name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-")!=std::string::npos || name.find("..")!=std::string::npos) return fail();
        type="image/jpeg";
    } else return fail();
    auto root=std::filesystem::canonical(std::filesystem::current_path()/"src/presentation");
    auto file=std::filesystem::weakly_canonical(std::filesystem::current_path()/(dishesHtml?"src/presentation/admin/dishes/manage_dishes_live.html":path.substr(1)));
    auto rel=file.lexically_relative(root);
    if(rel.empty() || *rel.begin()==".." || !std::filesystem::is_regular_file(file)) return fail();
    std::ifstream in(file,std::ios::binary); if(!in) return fail();
    std::ostringstream content; content<<in.rdbuf();
    Response res{http::status::ok,req.version()}; res.set(http::field::content_type,type); res.set(http::field::cache_control,"no-store");
    res.set("X-Content-Type-Options","nosniff"); res.keep_alive(false); res.body()=content.str();
    if(dishesHtml || path==home || path==info) {
        res.set("Content-Security-Policy","default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'");
    } else if(accountHtml || commerceHtml || adminHtml) {
        // In server mode never load the localStorage demo account handlers.
        auto start=res.body().find("<script src=\"../../assets/js/app.js\">");
        auto last=res.body().find("<script src=\"../../assets/js/group11.js\">");
        if(start==std::string::npos || last==std::string::npos || last<start) throw std::runtime_error("Missing account script marker");
        auto end=res.body().find("</script>",last);
        if(end==std::string::npos) throw std::runtime_error("Missing account script end");
        res.body().replace(start,end+9-start,accountHtml?"<script src=\"../../assets/js/account-api.js\"></script>":usersHtml?"<script src=\"../../assets/js/admin-users-api.js\"></script>":adminHtml?"<script src=\"../../assets/js/admin-orders-api.js\"></script>":"<script src=\"../../assets/js/commerce-api.js\"></script>");
        // Never submit credentials as a URL query if JavaScript cannot load.
        if(accountHtml && path!=account+"profile.html") {
            const std::string formMarker="<form class=\"web-form\" id=\"accountForm\">";
            auto form=res.body().find(formMarker);
            if(form==std::string::npos) throw std::runtime_error("Missing account form");
            const std::string endpoint=path==account+"login.html"?"login":path==account+"forgot_password.html"?"recover":"register";
            res.body().replace(form,formMarker.size(),"<form class=\"web-form\" id=\"accountForm\" method=\"post\" action=\"/api/account/"+endpoint+"\">");
        }
        if(commerceHtml && path.find("/checkout/checkout.html")!=std::string::npos) {
            const std::string marker="<form class=\"web-form\" id=\"checkoutForm\">";
            auto pos=res.body().find(marker);
            if(pos==std::string::npos) throw std::runtime_error("Missing checkout form");
            res.body().replace(pos,marker.size(),"<form class=\"web-form\" id=\"checkoutForm\" method=\"post\" action=\"/api/checkout\">");
        }
        auto demo=res.body().find("<div class=\"demo-note\">");
        if(demo!=std::string::npos) {
            auto endDemo=res.body().find("</div>",demo);
            if(endDemo==std::string::npos) throw std::runtime_error("Missing demo note end");
            res.body().erase(demo,endDemo+6-demo);
        }
        res.set("Content-Security-Policy","default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'");
    } else if(html) {
        auto marker=res.body().find("<script src=\"../../assets/js/app.js\"></script>");
        if(marker==std::string::npos) throw std::runtime_error("Missing web script marker");
        res.body().insert(marker,"<script>window.NUTRIBITE_API_MODE=true;</script>\n<script src=\"../../assets/js/commerce-api.js\"></script>\n");
    }
    if(customerHtml) {
        // One shared footer for live customer pages; old demo footer remains in source only.
        std::ifstream footer(root/"customer/shared/footer.html",std::ios::binary);
        if(!footer) throw std::runtime_error("Missing customer footer");
        std::ostringstream fragment; fragment<<footer.rdbuf();
        auto old=res.body().find("<footer class=\"web-footer\">");
        if(old!=std::string::npos) {
            auto end=res.body().find("</footer>",old);
            if(end==std::string::npos) throw std::runtime_error("Missing footer end");
            res.body().replace(old,end+9-old,fragment.str());
        } else {
            auto end=res.body().find("</body>");
            if(end==std::string::npos) throw std::runtime_error("Missing body end");
            res.body().insert(end,fragment.str()+"\n");
        }
        auto bodyEnd=res.body().find("</body>");
        if(bodyEnd==std::string::npos) throw std::runtime_error("Missing body end");
        res.body().insert(bodyEnd,"<script src=\"../../assets/js/customer-nav-api.js\"></script>\n");
        if(path==menu || path==detail) {
            auto head=res.body().find("</head>");
            if(head==std::string::npos) throw std::runtime_error("Missing head end");
            res.body().insert(head,"<link rel=\"stylesheet\" href=\"../../assets/css/group11.css\">\n");
        }
    }
    res.prepare_payload(); return res;
}
static void selfTest(MenuService& service) {
    auto get=[&](const std::string& path){return route(service,Request{http::verb::get,path,11});};
    auto require=[](bool ok){if(!ok) throw std::runtime_error("API self-test failed");};
    require(get("/api/health").result()==http::status::ok);
    require(json::parse(get("/api/categories").body()).as_array().size()==4);
    auto menu=json::parse(get("/api/menu").body()).as_object();
    require(menu.at("total_items").as_int64()==24 && menu.at("items").as_array().size()==20);
    auto search=json::parse(get("/api/menu?q=pho+bo").body()).as_object();
    require(search.at("total_items").as_int64()==1 && search.at("items").as_array().at(0).as_object().at("code").as_string()=="MN11");
    auto detail=json::parse(get("/api/menu/MN06").body()).as_object(); require(detail.at("final_price").as_int64()==79200);
    require(get("/api/menu/MN07").result()==http::status::not_found);
    require(get("/api/menu?page=0").result()==http::status::bad_request);
    require(get("/api/menu?q=%ZZ").result()==http::status::bad_request);
    require(route(service,Request{http::verb::post,"/api/menu",11}).result()==http::status::method_not_allowed);
    std::cout << "Menu API self-test PASS\n";
}
int main(int argc,char** argv) {
    try {
        bool test=argc>1 && std::string(argv[1])=="--self-test";
        const std::string databasePath=test?":memory:":(argc>1?argv[1]:"restaurant_menu.db");
        SqliteDatabase db(databasePath); initialize(db);
        MenuRepository repo(db); MenuService service(repo);
        if(test) { selfTest(service); return 0; }
        const char* adminPassword=std::getenv("NUTRIBITE_ADMIN_PASSWORD");
        nb::AccountApi accounts(databasePath,adminPassword?adminPassword:"");
        nb::CommerceApi commerce(databasePath,service,accounts);
        nb::DishAdminApi dishes(databasePath,accounts);
        int port=argc>2?positive(argv[2]):8080; if(port>65535) throw std::invalid_argument("Invalid port");
        const char* configuredBind=std::getenv("NUTRIBITE_BIND_ADDRESS");
        const std::string bindAddress=configuredBind?configuredBind:"127.0.0.1";
        if(bindAddress!="127.0.0.1" && bindAddress!="0.0.0.0") throw std::invalid_argument("Unsupported bind address");
        boost::asio::io_context io; tcp::acceptor acceptor(io,{boost::asio::ip::make_address(bindAddress),static_cast<unsigned short>(port)});
        std::cout << "Menu API listening on http://" << bindAddress << ":" << port << std::endl;
        for(;;) {
            tcp::socket socket(io); acceptor.accept(socket); boost::beast::flat_buffer buffer;
            http::request_parser<http::string_body> parser; parser.body_limit(3*1024*1024); parser.header_limit(8192);
            boost::system::error_code ec; http::read(socket,buffer,parser,ec);
            if(!ec) {
                auto& req=parser.get();
                try {
                    const bool dishRoute=req.target()=="/api/admin/dishes" || req.target().starts_with("/api/admin/dishes?") || req.target().starts_with("/api/admin/dishes/");
                    auto res=(!dishRoute && req.body().size()>4096)?reply(req,http::status::payload_too_large,json::object{{"error","Request body too large"}}):
                        dishRoute?dishes.handle(req):req.target().starts_with("/api/dish-images/")?dishes.image(req):
                        (req.target().starts_with("/api/account/") || req.target()=="/api/admin/users" || req.target().starts_with("/api/admin/users?") || req.target().starts_with("/api/admin/users/"))?accounts.handle(req):
                        (req.target()=="/api/cart" || req.target().starts_with("/api/cart/") || req.target()=="/api/checkout" || req.target().starts_with("/api/checkout/") || req.target()=="/api/orders" || req.target().starts_with("/api/orders?") || req.target().starts_with("/api/orders/") || req.target()=="/api/admin/orders" || req.target().starts_with("/api/admin/orders?") || req.target().starts_with("/api/admin/orders/"))?commerce.handle(req):
                        req.target().starts_with("/api/")?route(service,req):web(req);
                    http::write(socket,res,ec);
                } catch(const std::exception& e) {
                    std::cerr << e.what() << '\n';
                    auto res=reply(req,http::status::internal_server_error,json::object{{"error","Unable to serve page"}});
                    http::write(socket,res,ec);
                }
            }
            socket.shutdown(tcp::socket::shutdown_both,ec);
        }
    } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
