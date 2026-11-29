#pragma once
#include "AccountApi.h"
#include "services/MenuService.h"
#include <sqlite3.h>
#include <cstdint>
#include <memory>
#include <map>
#include <stdexcept>
#include <string>

namespace nb {
// C++ port of TV2 CartService, ShippingInfo and CheckoutService rules.
// SQLite stores customer carts and immutable checkout snapshots.
class CommerceApi {
    struct DbClose { void operator()(sqlite3* p) const { if(p) sqlite3_close(p); } };
    struct StmtClose { void operator()(sqlite3_stmt* p) const { if(p) sqlite3_finalize(p); } };
    using Stmt=std::unique_ptr<sqlite3_stmt,StmtClose>;
    std::unique_ptr<sqlite3,DbClose> db;
    MenuService& menu;
    AccountApi& accounts;
    struct Conflict : std::runtime_error { using std::runtime_error::runtime_error; };
    struct Missing : std::runtime_error { using std::runtime_error::runtime_error; };
    void check(int rc) { if(rc!=SQLITE_OK) throw std::runtime_error("Commerce database error"); }
    void exec(const char* sql) { check(sqlite3_exec(db.get(),sql,nullptr,nullptr,nullptr)); }
    Stmt prepare(const char* sql) {
        sqlite3_stmt* raw=nullptr; int rc=sqlite3_prepare_v2(db.get(),sql,-1,&raw,nullptr);
        Stmt s(raw); check(rc); return s;
    }
    void bind(const Stmt& s,int i,int n) { check(sqlite3_bind_int(s.get(),i,n)); }
    void bind(const Stmt& s,int i,const std::string& v) { check(sqlite3_bind_text(s.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT)); }
    void done(const Stmt& s) { if(sqlite3_step(s.get())!=SQLITE_DONE) throw std::runtime_error("Commerce write failed"); }
    static std::string col(const Stmt& s,int n) {
        auto* v=sqlite3_column_text(s.get(),n);
        if(!v) throw std::runtime_error("Invalid commerce row");
        return std::string(reinterpret_cast<const char*>(v),sqlite3_column_bytes(s.get(),n));
    }
    static Response reply(const Request& req,http::status code,const json::value& value) {
        Response res{code,req.version()}; res.set(http::field::content_type,"application/json; charset=utf-8");
        res.set(http::field::cache_control,"no-store"); res.keep_alive(false);
        res.body()=json::serialize(value); res.prepare_payload(); return res;
    }
    static json::object body(const Request& req) {
        const std::string ct(req[http::field::content_type]);
        if(ct!="application/json" && ct!="application/json; charset=utf-8") throw std::invalid_argument("JSON body required");
        boost::system::error_code ec; auto v=json::parse(req.body(),ec);
        if(ec || !v.is_object()) throw std::invalid_argument("Invalid JSON object");
        return v.as_object();
    }
    static std::string field(const json::object& b,const char* key,size_t max,bool optional=false) {
        auto* v=b.if_contains(key);
        if(!v && optional) return {};
        if(!v || !v->is_string()) throw std::invalid_argument(std::string("Invalid field: ")+key);
        std::string s(v->as_string());
        if(s.size()>max || s.find('\0')!=std::string::npos ||
           (!optional && s.find_first_not_of(" \r\n\t")==std::string::npos))
            throw std::invalid_argument(std::string("Invalid field: ")+key);
        return s;
    }
    static int quantity(const json::object& b,bool allowZero) {
        auto* v=b.if_contains("quantity");
        if(!v || !v->is_int64() || v->as_int64()<(allowZero?0:1) || v->as_int64()>99)
            throw std::invalid_argument("Quantity must be within allowed range (max 99)");
        return static_cast<int>(v->as_int64());
    }
    static std::string code(const json::object& b) {
        auto c=field(b,"code",20);
        if(c.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_")!=std::string::npos)
            throw std::invalid_argument("Invalid product code");
        return c;
    }
    // Browse TV1 catalog without incrementing dish views.
    std::map<std::string,Product> catalog() {
        std::map<std::string,Product> result;
        for(int page=1;;++page) {
            auto p=menu.browseMenu(std::nullopt,parseSortKey(""),page);
            for(const auto& d:p.items) result.emplace(d.code,d);
            if(page>=p.total_pages) break;
        }
        return result;
    }
    // Guest credentials are independent, random 256-bit bearer secrets.
    static std::string guestKey(const Request& req) {
        std::string key(req["X-Guest-Cart"]);
        if(key.size()!=64 || key.find_first_not_of("0123456789abcdef")!=std::string::npos)
            throw std::invalid_argument("Invalid guest cart key");
        return key;
    }
    void bindOwner(const Stmt& s,int position,int user,const std::string& guest) {
        if(user>0)bind(s,position,user);else bind(s,position,guest);
    }
    int existing(int user,const std::string& c,const std::string& guest={}) {
        auto s=prepare(user>0?"SELECT quantity FROM api_cart WHERE user_id=? AND code=?":"SELECT quantity FROM api_guest_cart WHERE guest_key=? AND code=?");
        bindOwner(s,1,user,guest); bind(s,2,c); int rc=sqlite3_step(s.get());
        if(rc==SQLITE_ROW) return sqlite3_column_int(s.get(),0);
        if(rc==SQLITE_DONE) return 0;
        throw std::runtime_error("Cart read failed");
    }
    void put(int user,const std::string& c,int qty,const std::string& note,bool add,const std::string& guest={}) {
        if(qty==0) {
            auto s=prepare(user>0?"DELETE FROM api_cart WHERE user_id=? AND code=?":"DELETE FROM api_guest_cart WHERE guest_key=? AND code=?");
            bindOwner(s,1,user,guest); bind(s,2,c); done(s); return;
        }
        auto s=prepare(user>0?(add?
            "INSERT INTO api_cart(user_id,code,quantity,note) VALUES(?,?,?,?) ON CONFLICT(user_id,code) DO UPDATE SET quantity=excluded.quantity,note=CASE WHEN excluded.note='' THEN api_cart.note ELSE excluded.note END":
            "UPDATE api_cart SET quantity=? WHERE user_id=? AND code=?"):(add?
            "INSERT INTO api_guest_cart(guest_key,code,quantity,note) VALUES(?,?,?,?) ON CONFLICT(guest_key,code) DO UPDATE SET quantity=excluded.quantity,note=CASE WHEN excluded.note='' THEN api_guest_cart.note ELSE excluded.note END,touched_at=CURRENT_TIMESTAMP":
            "UPDATE api_guest_cart SET quantity=?,touched_at=CURRENT_TIMESTAMP WHERE guest_key=? AND code=?"));
        if(add) { bindOwner(s,1,user,guest); bind(s,2,c); bind(s,3,qty); bind(s,4,note); }
        else { bind(s,1,qty); bindOwner(s,2,user,guest); bind(s,3,c); }
        done(s);
    }
    json::object cart(int user,const std::map<std::string,Product>& products,const std::string& guest={}) {
        auto s=prepare(user>0?"SELECT code,quantity,note FROM api_cart WHERE user_id=? ORDER BY code":"SELECT code,quantity,note FROM api_guest_cart WHERE guest_key=? ORDER BY code"); bindOwner(s,1,user,guest);
        json::array items; int count=0; int64_t subtotal=0; bool available=true; int rc;
        while((rc=sqlite3_step(s.get()))==SQLITE_ROW) {
            auto c=col(s,0); int qty=sqlite3_column_int(s.get(),1); auto note=col(s,2);
            auto it=products.find(c); bool ok=it!=products.end() && it->second.status=="AVAILABLE";
            std::string name=it==products.end()?c:it->second.name;
            int64_t price=it==products.end()?0:it->second.price;
            int64_t unit=it==products.end()?0:it->second.final_price;
            int64_t discount=it==products.end()?0:it->second.discount;
            int64_t line=unit*qty;
            items.push_back(json::object{{"code",c},{"name",name},{"price",price},{"discount",discount},{"final_price",unit},{"quantity",qty},{"line_total",line},{"note",note},{"available",ok}});
            count+=qty; subtotal+=line; available=available&&ok;
        }
        if(rc!=SQLITE_DONE) throw std::runtime_error("Cart read failed");
        return {{"items",std::move(items)},{"total_quantity",count},{"subtotal",subtotal},{"can_checkout",available&&count>0}};
    }
    json::object mergeGuest(int uid,const std::string& guest) {
        auto products=catalog();
        exec("BEGIN IMMEDIATE");
        try {
            json::array capped;
            auto pending=cart(0,products,guest);
            for(const auto& item:pending.at("items").as_array()) {
                const auto& d=item.as_object();
                auto c=std::string(d.at("code").as_string());
                int qty=existing(uid,c)+static_cast<int>(d.at("quantity").as_int64());
                if(qty>99){capped.push_back(json::object{{"code",c},{"excess",qty-99}});qty=99;}
                // Preserve unavailable items for explicit removal; prices are always recalculated.
                put(uid,c,qty,std::string(d.at("note").as_string()),true);
            }
            {auto s=prepare("DELETE FROM api_guest_cart WHERE guest_key=?");bind(s,1,guest);done(s);}
            auto result=cart(uid,products);result["capped_items"]=std::move(capped);
            exec("COMMIT");return result;
        }catch(...){sqlite3_exec(db.get(),"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
    static const json::object& locations() {
        static const auto data=json::parse(u8"{\"TP. H\u1ed3 Ch\u00ed Minh\":{\"Qu\u1eadn 1\":[\"Ph\u01b0\u1eddng B\u1ebfn Ngh\u00e9\",\"Ph\u01b0\u1eddng B\u1ebfn Th\u00e0nh\",\"Ph\u01b0\u1eddng \u0110a Kao\"],\"Qu\u1eadn 3\":[\"Ph\u01b0\u1eddng V\u00f5 Th\u1ecb S\u00e1u\",\"Ph\u01b0\u1eddng 1\",\"Ph\u01b0\u1eddng 2\"],\"TP. Th\u1ee7 \u0110\u1ee9c\":[\"Ph\u01b0\u1eddng Linh Trung\",\"Ph\u01b0\u1eddng Th\u1ea3o \u0110i\u1ec1n\",\"Ph\u01b0\u1eddng Hi\u1ec7p B\u00ecnh Ch\u00e1nh\"]},\"H\u00e0 N\u1ed9i\":{\"Qu\u1eadn Ho\u00e0n Ki\u1ebfm\":[\"Ph\u01b0\u1eddng H\u00e0ng B\u1ea1c\",\"Ph\u01b0\u1eddng Tr\u00e0ng Ti\u1ec1n\",\"Ph\u01b0\u1eddng H\u00e0ng Gai\"],\"Qu\u1eadn C\u1ea7u Gi\u1ea5y\":[\"Ph\u01b0\u1eddng D\u1ecbch V\u1ecdng\",\"Ph\u01b0\u1eddng Mai D\u1ecbch\",\"Ph\u01b0\u1eddng Ngh\u0129a T\u00e2n\"]},\"\u0110\u00e0 N\u1eb5ng\":{\"Qu\u1eadn H\u1ea3i Ch\u00e2u\":[\"Ph\u01b0\u1eddng Th\u1ea1ch Thang\",\"Ph\u01b0\u1eddng H\u1ea3i Ch\u00e2u 1\"]}}").as_object();
        return data;
    }
    static json::object checkout(const json::object& input,const json::object& basket) {
        if(!basket.at("can_checkout").as_bool()) throw Conflict("Cart is empty or contains unavailable dishes");
        auto name=field(input,"recipient",100), phone=field(input,"phone",20);
        auto delivery=field(input,"delivery",20), payment=field(input,"payment",20);
        auto note=field(input,"note",500,true);
        if(phone.size()<9 || phone.size()>11 || phone[0]!='0' || phone.find_first_not_of("0123456789")!=std::string::npos)
            throw std::invalid_argument("Phone must start with 0 and contain 9-11 digits");
        if(delivery!="STANDARD" && delivery!="EXPRESS" && delivery!="PICKUP") throw std::invalid_argument("Invalid delivery method");
        if(payment!="CASH" && payment!="ONLINE") throw std::invalid_argument("Invalid payment method");
        auto simulation=field(input,"simulation",20,true);
        if(payment=="ONLINE" && simulation!="success" && simulation!="failed") throw std::invalid_argument("Select simulated payment result");
        int64_t subtotal=basket.at("subtotal").as_int64(), fee=0;
        std::string address="Pickup at restaurant";
        if(delivery!="PICKUP") {
            auto province=field(input,"province",100), district=field(input,"district",100), ward=field(input,"ward",100), street=field(input,"street",250);
            const auto* city=locations().if_contains(province);
            if(!city) throw std::invalid_argument("Unsupported province");
            const auto* area=city->as_object().if_contains(district);
            bool valid=false;
            if(area) for(const auto& w:area->as_array()) if(std::string(w.as_string())==ward) valid=true;
            if(!valid) throw std::invalid_argument("District or ward does not match province");
            bool inner=province==u8"TP. H\u1ed3 Ch\u00ed Minh" || province==u8"H\u00e0 N\u1ed9i";
            fee=delivery=="STANDARD"?(subtotal>=300000?0:(inner?15000:30000)):(inner?30000:50000);
            address=street+", "+ward+", "+district+", "+province;
        }
        return {{"recipient_name",name},{"phone",phone},{"full_address",address},{"delivery_type",delivery},
                {"payment_method",payment},{"payment_status",payment=="CASH"?"UNPAID":(simulation=="success"?"PAID":"FAILED")},
                {"payment_simulated",payment=="ONLINE"},{"status","NEW"},{"note",note},{"subtotal",subtotal},
                {"shipping_fee",fee},{"total_amount",subtotal+fee},{"items",basket.at("items")}};
    }
    static bool validStatus(const std::string& s) {
        return s=="NEW" || s=="CONFIRMED" || s=="IN_TRANSIT" || s=="COMPLETED" || s=="CANCELED";
    }
    // Allocate inside the checkout write transaction. Use the restaurant's UTC+7 day.
    std::string nextOrderId() {
        std::string prefix;
        {auto s=prepare("SELECT strftime('%Y%m%d','now','+7 hours')");
         if(sqlite3_step(s.get())!=SQLITE_ROW)throw std::runtime_error("Order date unavailable");
         prefix="ORD-"+col(s,0)+"-";}
        int number=0;
        {auto s=prepare("SELECT COALESCE(MAX(CAST(substr(order_id,14) AS INTEGER)),0) FROM api_orders WHERE substr(order_id,1,13)=? AND length(order_id)=17 AND substr(order_id,14) NOT GLOB '*[^0-9]*'");
         bind(s,1,prefix);
         if(sqlite3_step(s.get())!=SQLITE_ROW)throw std::runtime_error("Order number unavailable");
         number=sqlite3_column_int(s.get(),0)+1;}
        if(number>9999)throw Conflict("Daily order number limit reached; try tomorrow");
        auto digits=std::to_string(number);
        return prefix+std::string(4-digits.size(),'0')+digits;
    }
    static bool validOrderId(const std::string& id) {
        return id.size()>4 && id.size()<=64 && id.compare(0,4,"ORD-")==0 &&
            id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-")==std::string::npos;
    }
    json::object readOrder(int uid,const std::string& id) {
        auto s=prepare("SELECT o.payload,o.created_at,a.email FROM api_orders o JOIN api_accounts a ON a.id=o.user_id WHERE o.order_id=? AND (?=0 OR o.user_id=?)");
        bind(s,1,id); bind(s,2,uid); bind(s,3,uid); int rc=sqlite3_step(s.get());
        if(rc==SQLITE_DONE) throw Missing("Order not found");
        if(rc!=SQLITE_ROW) throw std::runtime_error("Order read failed");
        auto data=json::parse(col(s,0)).as_object(); data["created_at"]=col(s,1);
        if(uid==0) data["customer_email"]=col(s,2);
        if(data.at("status").as_string()=="CANCELLED") data["status"]="CANCELED";
        return data;
    }
    static std::string decodeSearch(const std::string& value) {
        std::string out;
        auto hex=[](char c)->int {
            if(c>='0'&&c<='9') return c-'0';
            if(c>='a'&&c<='f') return c-'a'+10;
            if(c>='A'&&c<='F') return c-'A'+10;
            return -1;
        };
        for(size_t i=0;i<value.size();++i) {
            char c=value[i];
            if(c=='%') {
                if(i+2>=value.size() || hex(value[i+1])<0 || hex(value[i+2])<0)
                    throw std::invalid_argument("Invalid query encoding");
                c=static_cast<char>(hex(value[i+1])*16+hex(value[i+2])); i+=2;
            } else if(c=='+') c=' ';
            out+=c;
        }
        return out;
    }
    // Customer history is owner scoped; uid=0 is reserved for authorized admin routes.
    json::object orderHistory(int uid,const std::string& path) {
        std::string status,q; int page=1;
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
            if(kv.first=="status") { status=kv.second; if(!status.empty()&&!validStatus(status)) throw std::invalid_argument("Invalid status"); }
            else if(kv.first=="q") {
                q=decodeSearch(kv.second);
                const std::string allowed=uid==0?"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-@._+":"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-";
                if(q.size()>100 || q.find_first_not_of(allowed)!=std::string::npos)
                    throw std::invalid_argument(uid==0?"Search by order code or email":"Search by order code");
            } else if(kv.first=="page") {
                const auto& n=kv.second;
                if(n.empty()||n.size()>7||n.find_first_not_of("0123456789")!=std::string::npos)
                    throw std::invalid_argument("Invalid page");
                page=std::stoi(n);
                if(page<1) throw std::invalid_argument("Invalid page");
            } else throw std::invalid_argument("Unknown history parameter");
        }
        const std::string where=" FROM api_orders o JOIN api_accounts a ON a.id=o.user_id WHERE (?=0 OR o.user_id=?) AND (?='' OR CASE json_extract(o.payload,'$.status') WHEN 'CANCELLED' THEN 'CANCELED' ELSE json_extract(o.payload,'$.status') END=?) AND (instr(lower(o.order_id),lower(?))>0 OR (?=0 AND instr(lower(a.email),lower(?))>0))";
        auto filters=[&](const Stmt& s){bind(s,1,uid);bind(s,2,uid);bind(s,3,status);bind(s,4,status);bind(s,5,q);bind(s,6,uid);bind(s,7,q);};
        int total=0;
        { auto s=prepare(("SELECT COUNT(*)"+where).c_str()); filters(s);
          if(sqlite3_step(s.get())!=SQLITE_ROW) throw std::runtime_error("Order count failed");
          total=sqlite3_column_int(s.get(),0); }
        auto s=prepare(("SELECT o.order_id,o.created_at,o.payload,a.email"+where+" ORDER BY o.created_at DESC,o.rowid DESC LIMIT 20 OFFSET ?").c_str());
        filters(s); bind(s,8,(page-1)*20);
        json::array items; int rc;
        while((rc=sqlite3_step(s.get()))==SQLITE_ROW) {
            auto o=json::parse(col(s,2)).as_object();
            auto state=std::string(o.at("status").as_string());
            if(state=="CANCELLED") state="CANCELED";
            json::object item{{"order_id",col(s,0)},{"created_at",col(s,1)},{"status",state},
                {"total_amount",o.at("total_amount")},{"payment_method",o.at("payment_method")},
                {"payment_status",o.at("payment_status")},{"payment_simulated",o.at("payment_simulated")},
                {"can_cancel",state=="NEW"}};
            if(uid==0) item["customer_email"]=col(s,3);
            items.push_back(std::move(item));
        }
        if(rc!=SQLITE_DONE) throw std::runtime_error("Order history read failed");
        return {{"items",std::move(items)},{"page",page},{"total_items",total},{"total_pages",(total+19)/20}};
    }
    json::object cancelOrder(int uid,const std::string& id) {
        exec("BEGIN IMMEDIATE");
        try {
            auto order=readOrder(uid,id);
            // Match TV3/TV4 OrderService: only NEW orders may be canceled.
            if(order.at("status").as_string()!="NEW") throw Conflict("Only NEW orders can be canceled");
            order["status"]="CANCELED";
            // Retain payment history. ONLINE is simulated; no real refund is performed.
            { auto s=prepare("SELECT CURRENT_TIMESTAMP");
              if(sqlite3_step(s.get())!=SQLITE_ROW) throw std::runtime_error("Time read failed");
              order["canceled_at"]=col(s,0); }
            auto s=prepare("UPDATE api_orders SET payload=? WHERE order_id=? AND user_id=?");
            bind(s,1,json::serialize(order));bind(s,2,id);bind(s,3,uid);done(s);
            if(sqlite3_changes(db.get())!=1) throw std::runtime_error("Order update failed");
            exec("COMMIT");
            return order;
        } catch(...) { sqlite3_exec(db.get(),"ROLLBACK",nullptr,nullptr,nullptr); throw; }
    }
    static bool allowedTransition(const std::string& from,const std::string& to) {
        return (from=="NEW" && (to=="CONFIRMED" || to=="CANCELED")) ||
            (from=="CONFIRMED" && (to=="IN_TRANSIT" || to=="CANCELED")) ||
            (from=="IN_TRANSIT" && to=="COMPLETED");
    }
    json::object adminUpdate(const std::string& id,const json::object& input,int adminId) {
        auto next=field(input,"status",20);
        auto expected=field(input,"expected_status",20);
        if(!validStatus(next)||!validStatus(expected)) throw std::invalid_argument("Invalid status");
        exec("BEGIN IMMEDIATE");
        try {
            auto order=readOrder(0,id);
            auto current=std::string(order.at("status").as_string());
            if(current!=expected) throw Conflict("Order status changed; reload before updating");
            if(!allowedTransition(current,next)) throw Conflict("Invalid order status transition");
            if(next!="CANCELED" && order.at("payment_method").as_string()=="ONLINE" && order.at("payment_status").as_string()!="PAID")
                throw Conflict("Failed online payment: cancel the order instead");
            if(next=="COMPLETED") {
                // Completion is terminal; transaction + expected_status prevent double counting.
                for(const auto& item:order.at("items").as_array()){
                    const auto& d=item.as_object();
                    auto s=prepare("UPDATE products SET sold=sold+? WHERE code=?");
                    bind(s,1,static_cast<int>(d.at("quantity").as_int64()));
                    bind(s,2,std::string(d.at("code").as_string()));done(s);
                    if(sqlite3_changes(db.get())!=1)throw Conflict("Ordered dish missing from catalog");
                }
            }
            order["status"]=next;
            { auto s=prepare("SELECT CURRENT_TIMESTAMP");
              if(sqlite3_step(s.get())!=SQLITE_ROW) throw std::runtime_error("Time read failed");
              order["updated_at"]=col(s,0);
              if(next=="CANCELED") order["canceled_at"]=col(s,0); }
            // Email belongs to the current account, not the immutable checkout snapshot.
            order.erase("customer_email");
            { auto s=prepare("UPDATE api_orders SET payload=? WHERE order_id=?");
              bind(s,1,json::serialize(order));bind(s,2,id);done(s);
              if(sqlite3_changes(db.get())!=1) throw std::runtime_error("Order update failed"); }
            { auto s=prepare("INSERT INTO api_order_status_log(order_id,admin_id,old_status,new_status) VALUES(?,?,?,?)");
              bind(s,1,id);bind(s,2,adminId);bind(s,3,current);bind(s,4,next);done(s); }
            auto updated=readOrder(0,id);
            exec("COMMIT"); return updated;
        } catch(...) { sqlite3_exec(db.get(),"ROLLBACK",nullptr,nullptr,nullptr); throw; }
    }
    json::object confirmCash(const std::string& id,int adminId) {
        exec("BEGIN IMMEDIATE");
        try {
            auto order=readOrder(0,id);
            auto status=order.at("status").as_string();
            if(order.at("payment_method").as_string()!="CASH" || order.at("payment_status").as_string()!="UNPAID" ||
               (status!="IN_TRANSIT" && status!="COMPLETED"))
                throw Conflict("Cash can only be confirmed once for an in-transit or completed order");
            order["payment_status"]="PAID";
            {auto s=prepare("SELECT CURRENT_TIMESTAMP");if(sqlite3_step(s.get())!=SQLITE_ROW)throw std::runtime_error("Time read failed");
             order["paid_at"]=col(s,0);}
            order.erase("customer_email");
            {auto s=prepare("UPDATE api_orders SET payload=? WHERE order_id=?");bind(s,1,json::serialize(order));bind(s,2,id);done(s);
             if(sqlite3_changes(db.get())!=1)throw std::runtime_error("Payment update failed");}
            {auto s=prepare("INSERT INTO api_cash_payment_log(order_id,admin_id) VALUES(?,?)");bind(s,1,id);bind(s,2,adminId);done(s);}
            auto result=readOrder(0,id);exec("COMMIT");return result;
        }catch(...){sqlite3_exec(db.get(),"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
    Response adminOrders(const Request& req,int adminId) {
        const std::string path(req.target()), prefix="/api/admin/orders/";
        if(path=="/api/admin/orders" || path.compare(0,18,"/api/admin/orders?")==0) {
            if(req.method()!=http::verb::get) return reply(req,http::status::method_not_allowed,json::object{{"error","GET required"}});
            return reply(req,http::status::ok,orderHistory(0,path));
        }
        if(path.compare(0,prefix.size(),prefix)!=0) throw Missing("Unknown admin order route");
        auto id=path.substr(prefix.size()); const std::string paymentSuffix="/payment";
        bool payment=id.size()>paymentSuffix.size() && id.compare(id.size()-paymentSuffix.size(),paymentSuffix.size(),paymentSuffix)==0;
        if(payment){
            id.resize(id.size()-paymentSuffix.size());
            if(!validOrderId(id))throw Missing("Order not found");
            if(req.method()!=http::verb::post)return reply(req,http::status::method_not_allowed,json::object{{"error","POST required"}});
            return reply(req,http::status::ok,confirmCash(id,adminId));
        }
        const std::string suffix="/status";
        bool update=id.size()>suffix.size() && id.compare(id.size()-suffix.size(),suffix.size(),suffix)==0;
        if(update) id.resize(id.size()-suffix.size());
        if(!validOrderId(id)) throw Missing("Order not found");
        if(update && req.method()==http::verb::patch) return reply(req,http::status::ok,adminUpdate(id,body(req),adminId));
        if(!update && req.method()==http::verb::get) return reply(req,http::status::ok,readOrder(0,id));
        return reply(req,http::status::method_not_allowed,json::object{{"error",update?"PATCH required":"GET required"}});
    }
public:
    CommerceApi(const std::string& path,MenuService& service,AccountApi& account):menu(service),accounts(account) {
        sqlite3* raw=nullptr; int rc=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,nullptr);
        db.reset(raw); check(rc); check(sqlite3_busy_timeout(db.get(),3000));
        exec("PRAGMA foreign_keys=ON");
        exec("CREATE TABLE IF NOT EXISTS api_cart(user_id INTEGER NOT NULL REFERENCES api_accounts(id),code TEXT NOT NULL,quantity INTEGER NOT NULL CHECK(quantity BETWEEN 1 AND 99),note TEXT NOT NULL DEFAULT '',PRIMARY KEY(user_id,code))");
        exec("CREATE TABLE IF NOT EXISTS api_orders(order_id TEXT PRIMARY KEY,user_id INTEGER NOT NULL REFERENCES api_accounts(id),created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,payload TEXT NOT NULL)");
        exec("CREATE INDEX IF NOT EXISTS api_orders_user ON api_orders(user_id)");
        exec("CREATE TABLE IF NOT EXISTS api_guest_cart(guest_key TEXT NOT NULL,code TEXT NOT NULL,quantity INTEGER NOT NULL CHECK(quantity BETWEEN 1 AND 99),note TEXT NOT NULL DEFAULT '',touched_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,PRIMARY KEY(guest_key,code))");
        exec("CREATE TABLE IF NOT EXISTS api_cash_payment_log(order_id TEXT PRIMARY KEY REFERENCES api_orders(order_id),admin_id INTEGER NOT NULL REFERENCES api_accounts(id),paid_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP)");
        exec("CREATE TABLE IF NOT EXISTS api_order_status_log(id INTEGER PRIMARY KEY,order_id TEXT NOT NULL REFERENCES api_orders(order_id),admin_id INTEGER NOT NULL REFERENCES api_accounts(id),old_status TEXT NOT NULL,new_status TEXT NOT NULL,changed_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP)");
    }
    Response handle(const Request& req) {
        auto error=[&](http::status status,const std::string& s){return reply(req,status,json::object{{"error",s}});};
        try {
            const auto* u=accounts.authenticatedUser(req);
            std::string path(req.target()),guest;
            int uid=u?u->id:0;
            if(!u){
                if(!req[http::field::authorization].empty() || req["X-Guest-Cart"].empty() ||
                   (path!="/api/cart" && path!="/api/cart/items"))
                    return error(http::status::unauthorized,"Sign in required");
                guest=guestKey(req);
                exec("DELETE FROM api_guest_cart WHERE touched_at < datetime('now','-7 days')");
            }
            if(path=="/api/admin/orders" || path.compare(0,18,"/api/admin/orders?")==0 || path.compare(0,18,"/api/admin/orders/")==0) {
                if(!u || u->role!="admin") return error(http::status::forbidden,"Administrator account required");
                return adminOrders(req,uid);
            }
            if(u && u->role!="customer") return error(http::status::forbidden,"Customer account required");
            auto method=req.method();
            if(path=="/api/cart/merge" && method==http::verb::post) {
                if(!u)return error(http::status::unauthorized,"Sign in required");
                exec("DELETE FROM api_guest_cart WHERE touched_at < datetime('now','-7 days')");
                return reply(req,http::status::ok,mergeGuest(uid,guestKey(req)));
            }
            if(path=="/api/checkout/locations" && method==http::verb::get) return reply(req,http::status::ok,locations());
            if(path=="/api/orders" || path.compare(0,12,"/api/orders?")==0) {
                if(method!=http::verb::get) return error(http::status::method_not_allowed,"GET required");
                return reply(req,http::status::ok,orderHistory(uid,path));
            }
            const std::string prefix="/api/orders/";
            if(path.compare(0,prefix.size(),prefix)==0) {
                auto id=path.substr(prefix.size());
                const std::string suffix="/cancel";
                bool cancel=id.size()>suffix.size() && id.compare(id.size()-suffix.size(),suffix.size(),suffix)==0;
                if(cancel) id.resize(id.size()-suffix.size());
                if(!validOrderId(id)) throw Missing("Order not found");
                if(cancel && method==http::verb::post) return reply(req,http::status::ok,cancelOrder(uid,id));
                if(!cancel && method==http::verb::get) return reply(req,http::status::ok,readOrder(uid,id));
                return error(http::status::method_not_allowed,cancel?"POST required":"GET required");
            }
            if(path=="/api/cart" && method==http::verb::get) return reply(req,http::status::ok,cart(uid,catalog(),guest));
            if(path=="/api/cart/items" && (method==http::verb::post || method==http::verb::patch || method==http::verb::delete_)) {
                auto b=body(req); auto c=code(b); auto products=catalog(); int old=existing(uid,c,guest);
                if(method==http::verb::post) {
                    auto it=products.find(c);
                    if(it==products.end() || it->second.status!="AVAILABLE") throw Conflict("Dish unavailable");
                    int qty=old+quantity(b,false);
                    if(qty>99) throw std::invalid_argument("Maximum 99 per dish");
                    put(uid,c,qty,field(b,"note",250,true),true,guest);
                } else {
                    if(!old) throw Missing("Dish not in cart");
                    int qty=method==http::verb::delete_?0:quantity(b,true);
                    if(qty>old) {
                        auto it=products.find(c);
                        if(it==products.end() || it->second.status!="AVAILABLE") throw Conflict("Dish unavailable");
                    }
                    put(uid,c,qty,"",false,guest);
                }
                return reply(req,http::status::ok,cart(uid,products,guest));
            }
            if((path=="/api/checkout/quote" || path=="/api/checkout") && method==http::verb::post) {
                auto b=body(req); auto products=catalog();
                if(path=="/api/checkout/quote") return reply(req,http::status::ok,checkout(b,cart(uid,products)));
                exec("BEGIN IMMEDIATE");
                try {
                    auto order=checkout(b,cart(uid,products));
                    if(const auto* expected=b.if_contains("expected_total")) {
                        if(!expected->is_int64() || expected->as_int64()!=order.at("total_amount").as_int64())
                            throw Conflict("Order total changed; calculate again before placing order");
                    }
                    auto id=nextOrderId(); order["order_id"]=id;
                    order["transaction_id"]=nullptr;
                    if(order.at("payment_status").as_string()=="PAID") order["transaction_id"]="SIM-"+randomHex(16);
                    { auto s=prepare("INSERT INTO api_orders(order_id,user_id,payload) VALUES(?,?,?)");
                      bind(s,1,id); bind(s,2,uid); bind(s,3,json::serialize(order)); done(s); }
                    { auto s=prepare("DELETE FROM api_cart WHERE user_id=?"); bind(s,1,uid); done(s); }
                    exec("COMMIT");
                    return reply(req,http::status::created,order);
                } catch(...) { sqlite3_exec(db.get(),"ROLLBACK",nullptr,nullptr,nullptr); throw; }
            }
            return error(http::status::not_found,"Unknown commerce route or method");
        } catch(const Missing& e) { return error(http::status::not_found,e.what()); }
          catch(const Conflict& e) { return error(http::status::conflict,e.what()); }
          catch(const std::invalid_argument& e) { return error(http::status::bad_request,e.what()); }
          catch(const std::exception&) { return error(http::status::internal_server_error,"Unable to process cart or checkout"); }
    }
};
}
