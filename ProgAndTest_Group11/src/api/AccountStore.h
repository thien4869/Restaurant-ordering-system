#pragma once
#include <sqlite3.h>
#include <memory>
#include <stdexcept>
#include <string>
#include "../repositories/UserRepository.h"

namespace nb {
// API-only persistent storage, separate from the TV1/TV5 reference schema.
class AccountStore {
    struct DbClose { void operator()(sqlite3* p) const { if(p) sqlite3_close(p); } };
    struct StmtClose { void operator()(sqlite3_stmt* p) const { if(p) sqlite3_finalize(p); } };
    std::unique_ptr<sqlite3,DbClose> db;
    using Stmt = std::unique_ptr<sqlite3_stmt,StmtClose>;
    void check(int rc) const {
        if(rc!=SQLITE_OK) throw std::runtime_error("Account database operation failed");
    }
    Stmt prepare(const char* sql) const {
        sqlite3_stmt* raw=nullptr;
        int rc=sqlite3_prepare_v2(db.get(),sql,-1,&raw,nullptr);
        Stmt stmt(raw); check(rc); return stmt;
    }
    void bind(sqlite3_stmt* stmt,int n,const std::string& value) const {
        check(sqlite3_bind_text(stmt,n,value.data(),static_cast<int>(value.size()),SQLITE_TRANSIENT));
    }
    static std::string column(sqlite3_stmt* stmt,int n) {
        auto* ptr=sqlite3_column_text(stmt,n);
        if(!ptr) throw std::runtime_error("Invalid account record");
        return std::string(reinterpret_cast<const char*>(ptr),sqlite3_column_bytes(stmt,n));
    }
    void write(sqlite3_stmt* stmt) const {
        if(sqlite3_step(stmt)!=SQLITE_DONE || sqlite3_changes(db.get())!=1)
            throw std::runtime_error("Account database write failed");
    }
public:
    explicit AccountStore(const std::string& path) {
        sqlite3* raw=nullptr;
        int rc=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,nullptr);
        db.reset(raw); check(rc);
        check(sqlite3_busy_timeout(db.get(),3000));
        check(sqlite3_exec(db.get(),
            "CREATE TABLE IF NOT EXISTS api_accounts("
            "id INTEGER PRIMARY KEY CHECK(id>0 AND id<2147483647),"
            "email TEXT NOT NULL COLLATE NOCASE UNIQUE,"
            "name TEXT NOT NULL,phone TEXT NOT NULL,password_hash TEXT NOT NULL,"
            "role TEXT NOT NULL CHECK(role IN ('customer','admin')))",
            nullptr,nullptr,nullptr));
        check(sqlite3_exec(db.get(),"PRAGMA foreign_keys=ON",nullptr,nullptr,nullptr));
        check(sqlite3_exec(db.get(),
            "CREATE TABLE IF NOT EXISTS api_deleted_accounts(user_id INTEGER PRIMARY KEY REFERENCES api_accounts(id),admin_id INTEGER NOT NULL REFERENCES api_accounts(id),deleted_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP)",
            nullptr,nullptr,nullptr));
        check(sqlite3_exec(db.get(),"CREATE TABLE IF NOT EXISTS api_profile_addresses(user_id INTEGER PRIMARY KEY REFERENCES api_accounts(id),address TEXT NOT NULL)",nullptr,nullptr,nullptr));
        check(sqlite3_exec(db.get(),"CREATE TABLE IF NOT EXISTS api_recovery_codes(user_id INTEGER PRIMARY KEY REFERENCES api_accounts(id),code_hash TEXT NOT NULL)",nullptr,nullptr,nullptr));
    }
    std::string recoveryHash(int id) const {
        auto s=prepare("SELECT code_hash FROM api_recovery_codes WHERE user_id=?");
        check(sqlite3_bind_int(s.get(),1,id));
        int rc=sqlite3_step(s.get());
        if(rc==SQLITE_DONE)return {};
        if(rc!=SQLITE_ROW)throw std::runtime_error("Recovery read failed");
        return column(s.get(),0);
    }
    void setRecoveryHash(int id,const std::string& hash) const {
        auto s=prepare("INSERT INTO api_recovery_codes(user_id,code_hash) VALUES(?,?) ON CONFLICT(user_id) DO UPDATE SET code_hash=excluded.code_hash");
        check(sqlite3_bind_int(s.get(),1,id));bind(s.get(),2,hash);write(s.get());
    }
    void changePassword(int id,const std::string& hash) const {
        check(sqlite3_exec(db.get(),"BEGIN IMMEDIATE",nullptr,nullptr,nullptr));
        try {
            {auto s=prepare("UPDATE api_accounts SET password_hash=? WHERE id=?");
             bind(s.get(),1,hash);check(sqlite3_bind_int(s.get(),2,id));write(s.get());}
            {auto s=prepare("DELETE FROM api_recovery_codes WHERE user_id=?");
             check(sqlite3_bind_int(s.get(),1,id));
             if(sqlite3_step(s.get())!=SQLITE_DONE)throw std::runtime_error("Recovery cleanup failed");}
            check(sqlite3_exec(db.get(),"COMMIT",nullptr,nullptr,nullptr));
        }catch(...){sqlite3_exec(db.get(),"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
    std::string address(int id) const {
        auto stmt=prepare("SELECT address FROM api_profile_addresses WHERE user_id=?");
        check(sqlite3_bind_int(stmt.get(),1,id));
        int rc=sqlite3_step(stmt.get());
        if(rc==SQLITE_DONE) return {};
        if(rc!=SQLITE_ROW) throw std::runtime_error("Address read failed");
        return column(stmt.get(),0);
    }
    void updateWithAddress(const User& u,const std::string* address) const {
        check(sqlite3_exec(db.get(),"BEGIN IMMEDIATE",nullptr,nullptr,nullptr));
        try {
            updateProfile(u.email,u.name,u.phone);
            if(address) {
                auto stmt=prepare("INSERT INTO api_profile_addresses(user_id,address) VALUES(?,?) ON CONFLICT(user_id) DO UPDATE SET address=excluded.address");
                check(sqlite3_bind_int(stmt.get(),1,u.id));bind(stmt.get(),2,*address);write(stmt.get());
            }
            check(sqlite3_exec(db.get(),"COMMIT",nullptr,nullptr,nullptr));
        }catch(...) {sqlite3_exec(db.get(),"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
    bool deleted(int id) const {
        auto s=prepare("SELECT 1 FROM api_deleted_accounts WHERE user_id=?");
        check(sqlite3_bind_int(s.get(),1,id));
        int rc=sqlite3_step(s.get());
        if(rc==SQLITE_ROW) return true;
        if(rc==SQLITE_DONE) return false;
        throw std::runtime_error("Account status read failed");
    }
    void disable(int id,int adminId) const {
        // Keep identity for historical orders and prevent reuse of its email/ID.
        auto s=prepare("INSERT INTO api_deleted_accounts(user_id,admin_id) VALUES(?,?)");
        check(sqlite3_bind_int(s.get(),1,id)); check(sqlite3_bind_int(s.get(),2,adminId)); write(s.get());
    }
    void load(UserRepository& repo) const {
        auto stmt=prepare("SELECT id,email,name,phone,password_hash,role FROM api_accounts ORDER BY id");
        int rc;
        while((rc=sqlite3_step(stmt.get()))==SQLITE_ROW) {
            User u; u.id=sqlite3_column_int(stmt.get(),0);
            u.email=column(stmt.get(),1); u.name=column(stmt.get(),2); u.phone=column(stmt.get(),3);
            u.passwordHash=column(stmt.get(),4); u.role=column(stmt.get(),5);
            if(!repo.restore(u)) throw std::runtime_error("Invalid persisted account identity");
        }
        if(rc!=SQLITE_DONE) throw std::runtime_error("Account database read failed");
    }
    void insert(const User& u) const {
        auto stmt=prepare("INSERT INTO api_accounts(id,email,name,phone,password_hash,role) VALUES(?,?,?,?,?,?)");
        check(sqlite3_bind_int(stmt.get(),1,u.id));
        bind(stmt.get(),2,u.email); bind(stmt.get(),3,u.name); bind(stmt.get(),4,u.phone);
        bind(stmt.get(),5,u.passwordHash); bind(stmt.get(),6,u.role); write(stmt.get());
    }
    void updateProfile(const std::string& email,const std::string& name,const std::string& phone) const {
        auto stmt=prepare("UPDATE api_accounts SET name=?,phone=? WHERE email=? AND role='customer'");
        bind(stmt.get(),1,name); bind(stmt.get(),2,phone); bind(stmt.get(),3,email); write(stmt.get());
    }
};
}
