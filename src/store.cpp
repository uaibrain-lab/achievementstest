#include "arara/achievements/store.hpp"
#include <sqlite3.h>
#include <mutex>
#include <stdexcept>
#include <limits>
namespace arara::achievements {
namespace {
[[noreturn]] void fail(sqlite3* db) { throw std::runtime_error(sqlite3_errmsg(db)); }
void exec(sqlite3* db, const char* sql) {
    if (sqlite3_exec(db, sql, nullptr, nullptr, nullptr) != SQLITE_OK) fail(db);
}
class Statement {
    sqlite3* db_;
    sqlite3_stmt* s_ = nullptr;
public:
    Statement(sqlite3* db,const char* sql):db_(db) {
        if(sqlite3_prepare_v2(db,sql,-1,&s_,nullptr)!=SQLITE_OK) fail(db);
    }
    ~Statement(){sqlite3_finalize(s_);}
    void bind(int i,const std::string& v){
        if(v.size()>static_cast<std::size_t>(std::numeric_limits<int>::max()))
            throw std::invalid_argument("text too large");
        if(sqlite3_bind_text(s_,i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT)!=SQLITE_OK)fail(db_);
    }
    void bind(int i,std::int64_t v){if(sqlite3_bind_int64(s_,i,v)!=SQLITE_OK)fail(db_);}
    bool row(){int r=sqlite3_step(s_);if(r==SQLITE_ROW)return true;if(r==SQLITE_DONE)return false;fail(db_);}
    void run(){if(row())throw std::runtime_error("unexpected result row");}
    std::string str(int i) const {auto p=sqlite3_column_text(s_,i);return p?std::string(reinterpret_cast<const char*>(p),sqlite3_column_bytes(s_,i)):std::string();}
    std::int64_t num(int i) const {return sqlite3_column_int64(s_,i);}
};
void required(const std::string& v){if(v.empty()||v.size()>512||v.find('\0')!=std::string::npos)throw std::invalid_argument("invalid identifier");}
bool native_source(const std::string& platform,const std::string& source){
    return (platform=="xbox360"&&source=="xenia") ||
           (platform=="ps3"&&source=="ps3-native") ||
           (platform=="ps4"&&source=="ps4-native") ||
           (platform=="switch"&&source=="switch-native");
}
}
struct Store::Impl {
    sqlite3* db=nullptr;
    mutable std::mutex mutex;
    explicit Impl(const std::string& path) {
        if(path.empty()||path.find('\0')!=std::string::npos)throw std::invalid_argument("invalid database path");
        if(sqlite3_open_v2(path.c_str(),&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_FULLMUTEX,nullptr)!=SQLITE_OK){
            if(db)sqlite3_close(db);
            throw std::runtime_error("cannot open achievement database");
        }
        try {
            sqlite3_busy_timeout(db,5000);
            exec(db,"PRAGMA foreign_keys=ON; PRAGMA synchronous=FULL;");
            int version;
            {Statement s(db,"PRAGMA user_version");if(!s.row())throw std::runtime_error("missing schema version");version=static_cast<int>(s.num(0));}
            if(version>1)throw std::runtime_error("unsupported newer achievement schema");
            if(version==0) exec(db,R"SQL(
BEGIN IMMEDIATE;
CREATE TABLE IF NOT EXISTS profiles(id TEXT PRIMARY KEY NOT NULL, name TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS games(id TEXT PRIMARY KEY NOT NULL, platform TEXT NOT NULL, title TEXT NOT NULL, artwork TEXT NOT NULL, installed INTEGER NOT NULL DEFAULT 0 CHECK(installed IN(0,1)));
CREATE TABLE IF NOT EXISTS definitions(game_id TEXT NOT NULL REFERENCES games(id), id TEXT NOT NULL, source TEXT NOT NULL, title TEXT NOT NULL, description TEXT NOT NULL, icon TEXT NOT NULL, tier TEXT NOT NULL, points INTEGER NOT NULL CHECK(points>=0), secret INTEGER NOT NULL CHECK(secret IN(0,1)), native_event INTEGER NOT NULL CHECK(native_event IN(0,1)), PRIMARY KEY(game_id,id));
CREATE TABLE IF NOT EXISTS unlocks(profile_id TEXT NOT NULL REFERENCES profiles(id), game_id TEXT NOT NULL, achievement_id TEXT NOT NULL, unlocked_at INTEGER NOT NULL CHECK(unlocked_at>0), title TEXT NOT NULL, tier TEXT NOT NULL, icon TEXT NOT NULL, points INTEGER NOT NULL, PRIMARY KEY(profile_id,game_id,achievement_id), FOREIGN KEY(game_id,achievement_id) REFERENCES definitions(game_id,id));
CREATE INDEX IF NOT EXISTS unlock_history ON unlocks(profile_id,unlocked_at DESC);
PRAGMA user_version=1;
COMMIT;
)SQL");
        } catch (...) {sqlite3_close(db);throw;}
    }
    ~Impl(){sqlite3_close(db);}
};
Store::Store(const std::string& path):impl_(std::make_unique<Impl>(path)){}
Store::~Store()=default;
void Store::create_profile(const std::string& id,const std::string& name){
    required(id);required(name);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement s(impl_->db,"INSERT INTO profiles(id,name) VALUES(?,?)");
    s.bind(1,id);s.bind(2,name);s.run();
}
void Store::upsert_game(const Game& g){
    required(g.id);required(g.platform);required(g.title);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement s(impl_->db,"INSERT INTO games(id,platform,title,artwork) VALUES(?,?,?,?) ON CONFLICT(id) DO UPDATE SET title=excluded.title,artwork=excluded.artwork WHERE games.platform=excluded.platform");
    s.bind(1,g.id);s.bind(2,g.platform);s.bind(3,g.title);s.bind(4,g.artwork);s.run();
    if(!sqlite3_changes(impl_->db))throw std::invalid_argument("game platform mismatch");
}
void Store::set_installed(const std::string& id,bool installed){
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement s(impl_->db,"UPDATE games SET installed=? WHERE id=?");
    s.bind(1,installed?1:0);s.bind(2,id);s.run();
    if(!sqlite3_changes(impl_->db))throw std::invalid_argument("unknown game");
}
void Store::upsert_definition(const Definition& d){
    required(d.game_id);required(d.id);required(d.source);required(d.title);
    if(d.points<0)throw std::invalid_argument("negative points");
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if(d.native_event){
        Statement game(impl_->db,"SELECT platform FROM games WHERE id=?");
        game.bind(1,d.game_id);
        if(!game.row()||!native_source(game.str(0),d.source))throw std::invalid_argument("unsupported native source");
    }
    Statement s(impl_->db,"INSERT INTO definitions(game_id,id,source,title,description,icon,tier,points,secret,native_event) VALUES(?,?,?,?,?,?,?,?,?,?) ON CONFLICT(game_id,id) DO UPDATE SET title=excluded.title,description=excluded.description,icon=excluded.icon,tier=excluded.tier,points=excluded.points,secret=excluded.secret,native_event=excluded.native_event WHERE definitions.source=excluded.source");
    s.bind(1,d.game_id);s.bind(2,d.id);s.bind(3,d.source);s.bind(4,d.title);s.bind(5,d.description);s.bind(6,d.icon);s.bind(7,d.tier);s.bind(8,d.points);s.bind(9,d.secret?1:0);s.bind(10,d.native_event?1:0);s.run();
    if(!sqlite3_changes(impl_->db))throw std::invalid_argument("achievement source mismatch");
}
UnlockResult Store::record_native_unlock(const std::string& p,const std::string& g,const std::string& source,const std::string& a,std::int64_t timestamp){
    required(p);required(g);required(source);required(a);
    if(timestamp<=0)throw std::invalid_argument("invalid timestamp");
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;
    // Single atomic insert; history captures the metadata at the time of unlock.
    Statement s(db,"INSERT INTO unlocks(profile_id,game_id,achievement_id,unlocked_at,title,tier,icon,points) SELECT ?,game_id,id,?,title,tier,icon,points FROM definitions WHERE game_id=? AND id=? AND source=? AND native_event=1 ON CONFLICT(profile_id,game_id,achievement_id) DO NOTHING");
    s.bind(1,p);s.bind(2,timestamp);s.bind(3,g);s.bind(4,a);s.bind(5,source);s.run();
    if(sqlite3_changes(db))return UnlockResult::unlocked;
    Statement q(db,"SELECT 1 FROM unlocks u JOIN definitions d ON d.game_id=u.game_id AND d.id=u.achievement_id WHERE u.profile_id=? AND u.game_id=? AND u.achievement_id=? AND d.source=? AND d.native_event=1");
    q.bind(1,p);q.bind(2,g);q.bind(3,a);q.bind(4,source);
    return q.row()?UnlockResult::already_unlocked:UnlockResult::unsupported;
}
std::vector<Unlock> Store::history(const std::string& p) const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement s(impl_->db,"SELECT game_id,achievement_id,title,tier,icon,unlocked_at,points FROM unlocks WHERE profile_id=? ORDER BY unlocked_at DESC,game_id,achievement_id");
    s.bind(1,p);std::vector<Unlock> result;
    while(s.row())result.push_back({s.str(0),s.str(1),s.str(2),s.str(3),s.str(4),s.num(5),static_cast<int>(s.num(6))});
    return result;
}
std::vector<GameProgress> Store::games(const std::string& p) const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement s(impl_->db,"SELECT g.id,g.title,g.platform,g.artwork,g.installed,(SELECT COUNT(*) FROM definitions d WHERE d.game_id=g.id),(SELECT COUNT(*) FROM unlocks u WHERE u.game_id=g.id AND u.profile_id=?) FROM games g WHERE g.installed=1 OR EXISTS(SELECT 1 FROM unlocks u WHERE u.game_id=g.id AND u.profile_id=?) ORDER BY g.title,g.id");
    s.bind(1,p);s.bind(2,p);std::vector<GameProgress> result;
    while(s.row())result.push_back({s.str(0),s.str(1),s.str(2),s.str(3),s.num(4)!=0,static_cast<int>(s.num(5)),static_cast<int>(s.num(6))});
    return result;
}
}
