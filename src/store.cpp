#include "arara/achievements/store.hpp"
#include <sqlite3.h>
#include <mutex>
#include <stdexcept>
#include <limits>
#include <set>
#include <map>
#include <tuple>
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
    void blob(int i,const std::vector<std::uint8_t>& v){
        if(v.size()>static_cast<std::size_t>(std::numeric_limits<int>::max()))throw std::invalid_argument("blob too large");
        if(sqlite3_bind_blob(s_,i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT)!=SQLITE_OK)fail(db_);
    }
    std::vector<std::uint8_t> blob(int i) const{
        auto p=static_cast<const std::uint8_t*>(sqlite3_column_blob(s_,i));
        auto n=sqlite3_column_bytes(s_,i);
        return n>0&&p?std::vector<std::uint8_t>(p,p+n):std::vector<std::uint8_t>();
    }
    bool row(){int r=sqlite3_step(s_);if(r==SQLITE_ROW)return true;if(r==SQLITE_DONE)return false;fail(db_);}
    void run(){if(row())throw std::runtime_error("unexpected result row");}
    std::string str(int i) const {auto p=sqlite3_column_text(s_,i);return p?std::string(reinterpret_cast<const char*>(p),sqlite3_column_bytes(s_,i)):std::string();}
    std::int64_t num(int i) const {return sqlite3_column_int64(s_,i);}
};
void required(const std::string& v){if(v.empty()||v.size()>512||v.find('\0')!=std::string::npos)throw std::invalid_argument("invalid identifier");}
class Transaction {
    sqlite3* db_;
    bool done_ = false;
public:
    explicit Transaction(sqlite3* db):db_(db){exec(db_,"BEGIN IMMEDIATE");}
    ~Transaction(){if(!done_)sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);}
    void commit(){exec(db_,"COMMIT");done_=true;}
    Transaction(const Transaction&)=delete;
    Transaction& operator=(const Transaction&)=delete;
};
std::string normalized_alias(const std::string& kind,const std::string& value){
    required(kind);required(value);
    if(kind=="sha256"||kind=="md5"||kind=="ra-hash"){
        const std::size_t length=kind=="sha256"?64:32;
        if(value.size()!=length)throw std::invalid_argument("invalid hash length");
        std::string v=value;
        for(char& c:v){
            if(c>='A'&&c<='F')c=static_cast<char>(c-'A'+'a');
            if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))throw std::invalid_argument("invalid hash");
        }
        return v;
    }
    // Serial alone is not a revision identity. The adapter supplies an exact
    // serial+region+revision key, or a platform-native title/set identifier.
    if(kind=="release"||kind=="native-title"||kind=="native-set")return value;
    throw std::invalid_argument("unknown alias kind");
}
bool native_source(const std::string& platform,const std::string& source){
    return (platform=="ps2"&&source=="arara-ps2") ||
           (platform=="xbox360"&&source=="xenia") ||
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
            Transaction migration(db);
            int version;
            {Statement s(db,"PRAGMA user_version");if(!s.row())throw std::runtime_error("missing schema version");version=static_cast<int>(s.num(0));}
            if(version>9)throw std::runtime_error("unsupported newer achievement schema");
            if(version==0) exec(db,R"SQL(
CREATE TABLE IF NOT EXISTS profiles(id TEXT PRIMARY KEY NOT NULL, name TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS games(id TEXT PRIMARY KEY NOT NULL, platform TEXT NOT NULL, title TEXT NOT NULL, artwork TEXT NOT NULL, installed INTEGER NOT NULL DEFAULT 0 CHECK(installed IN(0,1)));
CREATE TABLE IF NOT EXISTS definitions(game_id TEXT NOT NULL REFERENCES games(id), id TEXT NOT NULL, source TEXT NOT NULL, title TEXT NOT NULL, description TEXT NOT NULL, icon TEXT NOT NULL, tier TEXT NOT NULL, points INTEGER NOT NULL CHECK(points>=0), secret INTEGER NOT NULL CHECK(secret IN(0,1)), native_event INTEGER NOT NULL CHECK(native_event IN(0,1)), PRIMARY KEY(game_id,id));
CREATE TABLE IF NOT EXISTS unlocks(profile_id TEXT NOT NULL REFERENCES profiles(id), game_id TEXT NOT NULL, achievement_id TEXT NOT NULL, unlocked_at INTEGER NOT NULL CHECK(unlocked_at>0), title TEXT NOT NULL, tier TEXT NOT NULL, icon TEXT NOT NULL, points INTEGER NOT NULL, PRIMARY KEY(profile_id,game_id,achievement_id), FOREIGN KEY(game_id,achievement_id) REFERENCES definitions(game_id,id));
CREATE INDEX IF NOT EXISTS unlock_history ON unlocks(profile_id,unlocked_at DESC);
PRAGMA user_version=1;
)SQL");
            if(version<2)exec(db,R"SQL(
CREATE TABLE game_aliases(platform TEXT NOT NULL, kind TEXT NOT NULL, value TEXT NOT NULL, game_id TEXT NOT NULL REFERENCES games(id), PRIMARY KEY(platform,kind,value));
CREATE TABLE played_sessions(id TEXT NOT NULL, profile_id TEXT NOT NULL REFERENCES profiles(id), game_id TEXT NOT NULL REFERENCES games(id), started_at INTEGER NOT NULL CHECK(started_at>0), active_seconds INTEGER NOT NULL CHECK(active_seconds>=0), PRIMARY KEY(profile_id,id));
CREATE INDEX played_game ON played_sessions(profile_id,game_id);
PRAGMA user_version=2;
)SQL");
            if(version<3)exec(db,R"SQL(
CREATE TABLE images(key TEXT PRIMARY KEY NOT NULL, width INTEGER NOT NULL CHECK(width BETWEEN 1 AND 512), height INTEGER NOT NULL CHECK(height BETWEEN 1 AND 512), rgba BLOB NOT NULL CHECK(length(rgba)=width*height*4));
CREATE INDEX image_dimensions ON images(width,height);
ALTER TABLE profiles ADD COLUMN avatar TEXT NOT NULL DEFAULT '';
PRAGMA user_version=3;
)SQL");
            if(version<4)exec(db,R"SQL(
CREATE TABLE counters(profile_id TEXT NOT NULL REFERENCES profiles(id), game_id TEXT NOT NULL, achievement_id TEXT NOT NULL, current INTEGER NOT NULL CHECK(current>=0), target INTEGER NOT NULL CHECK(target>0 AND current<=target), PRIMARY KEY(profile_id,game_id,achievement_id), FOREIGN KEY(game_id,achievement_id) REFERENCES definitions(game_id,id));
PRAGMA user_version=4;
)SQL");
            if(version<5)exec(db,R"SQL(
CREATE TABLE active_profile(singleton INTEGER PRIMARY KEY CHECK(singleton=1),profile_id TEXT NOT NULL REFERENCES profiles(id));
CREATE TABLE legacy_origins(origin TEXT PRIMARY KEY NOT NULL,profile_id TEXT NOT NULL REFERENCES profiles(id));
CREATE TABLE legacy_play(origin TEXT NOT NULL REFERENCES legacy_origins(origin),game_id TEXT NOT NULL REFERENCES games(id),seconds INTEGER NOT NULL CHECK(seconds>=0),launches INTEGER NOT NULL CHECK(launches>=0),last_played INTEGER NOT NULL CHECK(last_played>=0),PRIMARY KEY(origin,game_id));
CREATE VIEW all_play AS SELECT profile_id,game_id,active_seconds AS seconds,1 AS launches,started_at AS recent FROM played_sessions
UNION ALL SELECT o.profile_id,l.game_id,l.seconds,l.launches,l.last_played FROM legacy_play l JOIN legacy_origins o ON o.origin=l.origin;
PRAGMA user_version=5;
)SQL");
            if(version<6)exec(db,R"SQL(
CREATE TABLE live_session(singleton INTEGER PRIMARY KEY CHECK(singleton=1),
id TEXT NOT NULL,profile_id TEXT NOT NULL REFERENCES profiles(id),
game_id TEXT NOT NULL REFERENCES games(id),started_at INTEGER NOT NULL CHECK(started_at>0),
active_seconds INTEGER NOT NULL CHECK(active_seconds BETWEEN 0 AND 31536000));
PRAGMA user_version=6;
)SQL");
            if(version<7)exec(db,R"SQL(
ALTER TABLE profiles ADD COLUMN identity_revision INTEGER NOT NULL DEFAULT 1 CHECK(identity_revision>0);
CREATE TABLE native_identities(profile_id TEXT NOT NULL REFERENCES profiles(id),
platform TEXT NOT NULL CHECK(platform IN('switch','xbox360')),
account TEXT NOT NULL,PRIMARY KEY(profile_id,platform),UNIQUE(platform,account));
CREATE TRIGGER identity_display_revision AFTER UPDATE OF name,avatar ON profiles
WHEN OLD.name<>NEW.name OR OLD.avatar<>NEW.avatar
BEGIN UPDATE profiles SET identity_revision=identity_revision+1 WHERE id=NEW.id; END;
PRAGMA user_version=7;
)SQL");
            if(version<8)exec(db,R"SQL(
CREATE TABLE native_account_owners(
platform TEXT NOT NULL CHECK(platform IN('switch','xbox360')),
account TEXT NOT NULL,profile_id TEXT NOT NULL REFERENCES profiles(id),
PRIMARY KEY(platform,account));
INSERT INTO native_account_owners(platform,account,profile_id)
SELECT platform,account,profile_id FROM native_identities;
PRAGMA user_version=8;
)SQL");
            if(version<9)exec(db,R"SQL(
DELETE FROM counters WHERE EXISTS(
    SELECT 1 FROM unlocks u WHERE u.profile_id=counters.profile_id
    AND u.game_id=counters.game_id AND u.achievement_id=counters.achievement_id);
CREATE TRIGGER clear_completed_counter AFTER INSERT ON unlocks
BEGIN
    DELETE FROM counters WHERE profile_id=NEW.profile_id
    AND game_id=NEW.game_id AND achievement_id=NEW.achievement_id;
END;
PRAGMA user_version=9;
)SQL");
            migration.commit();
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
namespace {
constexpr std::int64_t max_image_bytes=512LL*1024*1024;
bool asset_key(const std::string& key){
    if(key.size()!=38||key.compare(0,6,"asset:")!=0)return false;
    for(std::size_t i=6;i<key.size();++i){
        char c=key[i];if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    }
    return true;
}
void validate_image(const Image& img){
    if(img.width<1||img.width>512||img.height<1||img.height>512||
       img.rgba.size()!=static_cast<std::size_t>(img.width)*img.height*4)
        throw std::invalid_argument("invalid RGBA image");
}
void require_asset(sqlite3* db,const std::string& key){
    if(key.empty())return;
    if(!asset_key(key))throw std::invalid_argument("invalid asset key");
    Statement q(db,"SELECT 1 FROM images WHERE key=?");q.bind(1,key);
    if(!q.row())throw std::invalid_argument("unknown asset");
}
}
std::vector<ProfileInfo> Store::profiles() const{
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement q(impl_->db,"SELECT id,name,avatar FROM profiles ORDER BY name,id");
    std::vector<ProfileInfo> out;while(q.row())out.push_back({q.str(0),q.str(1),q.str(2)});
    return out;
}
std::optional<std::string> Store::active_profile() const{
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement q(impl_->db,"SELECT profile_id FROM active_profile WHERE singleton=1");
    if(q.row())return q.str(0);return std::nullopt;
}
namespace {
void require_idle_profile_change(sqlite3* db){
    Statement q(db,"SELECT 1 FROM live_session WHERE singleton=1");
    if(q.row())throw std::logic_error("profile change during live session");
}
void select_profile_locked(sqlite3* db,const std::string& id){
    Statement q(db,"INSERT INTO active_profile(singleton,profile_id) VALUES(1,?) ON CONFLICT(singleton) DO UPDATE SET profile_id=excluded.profile_id");
    q.bind(1,id);q.run();
}
}
void Store::select_profile(const std::string& id){
    required(id);std::lock_guard<std::mutex> lock(impl_->mutex);
    Transaction tx(impl_->db);require_idle_profile_change(impl_->db);
    select_profile_locked(impl_->db,id);tx.commit();
}
void Store::create_and_select_profile(const std::string& id,const std::string& name){
    required(id);required(name);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);require_idle_profile_change(db);
    Statement q(db,"INSERT INTO profiles(id,name) VALUES(?,?)");
    q.bind(1,id);q.bind(2,name);q.run();
    select_profile_locked(db,id);tx.commit();
}
namespace {
std::string canonical_account(const NativeIdentity& native){
    const auto length=native.platform=="switch"?32u:native.platform=="xbox360"?16u:0u;
    if(!length||native.account.size()!=length)throw std::invalid_argument("unsupported native identity");
    auto out=native.account;bool nonzero=false;
    for(auto& ch:out){
        if(ch>='A'&&ch<='F')ch=static_cast<char>(ch-'A'+'a');
        if(!((ch>='0'&&ch<='9')||(ch>='a'&&ch<='f')))throw std::invalid_argument("invalid native account");
        nonzero|=ch!='0';
    }
    if(!nonzero)throw std::invalid_argument("null native account");
    return out;
}
void require_reviewed_identity(sqlite3* db,const std::string& profile,
    const std::optional<std::int64_t>& revision){
    if(!revision)return; // trusted non-interactive callers
    Statement q(db,"SELECT p.identity_revision FROM profiles p JOIN active_profile a ON a.profile_id=p.id WHERE a.singleton=1 AND p.id=?");
    q.bind(1,profile);
    if(!q.row()||q.num(0)!=*revision)throw std::invalid_argument("stale identity confirmation");
}
void reserve_native_account(sqlite3* db,const std::string& profile,
    const std::string& platform,const std::string& account){
    {
        Statement q(db,"SELECT profile_id FROM native_account_owners WHERE platform=? AND account=?");
        q.bind(1,platform);q.bind(2,account);
        if(q.row()){
            if(q.str(0)!=profile)throw std::invalid_argument("native account belongs to another profile");
            return;
        }
    }
    Statement q(db,"INSERT INTO native_account_owners(platform,account,profile_id) VALUES(?,?,?)");
    q.bind(1,platform);q.bind(2,account);q.bind(3,profile);q.run();
}
void bump_identity(sqlite3* db,const std::string& profile){
    Statement q(db,"UPDATE profiles SET identity_revision=identity_revision+1 WHERE id=?");
    q.bind(1,profile);q.run();
}
}
std::optional<IdentitySnapshot> Store::active_identity() const{
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);IdentitySnapshot out;
    {
        Statement q(db,"SELECT p.id,p.name,p.avatar,p.identity_revision FROM profiles p JOIN active_profile a ON a.profile_id=p.id WHERE a.singleton=1");
        if(!q.row()){tx.commit();return {};}
        out.profile={q.str(0),q.str(1),q.str(2)};out.revision=q.num(3);
    }
    if(!out.profile.avatar.empty()){
        require_asset(db,out.profile.avatar);
        Statement q(db,"SELECT width,height,rgba FROM images WHERE key=?");q.bind(1,out.profile.avatar);
        if(!q.row())throw std::runtime_error("missing profile avatar");
        Image img{static_cast<int>(q.num(0)),static_cast<int>(q.num(1)),q.blob(2)};
        validate_image(img);out.avatar_pixels=std::move(img);
    }
    {
        Statement q(db,"SELECT platform,account FROM native_identities WHERE profile_id=? ORDER BY platform");
        q.bind(1,out.profile.id);while(q.row())out.native.push_back({q.str(0),q.str(1)});
    }
    tx.commit();return out;
}
void Store::bind_native_identity(const std::string& profile,const NativeIdentity& native,
    std::optional<std::int64_t> expected_revision){
    required(profile);const auto account=canonical_account(native);
    std::lock_guard<std::mutex> lock(impl_->mutex);auto db=impl_->db;
    Transaction tx(db);require_idle_profile_change(db);
    require_reviewed_identity(db,profile,expected_revision);
    reserve_native_account(db,profile,native.platform,account);
    {
        Statement q(db,"SELECT account FROM native_identities WHERE profile_id=? AND platform=?");
        q.bind(1,profile);q.bind(2,native.platform);
        if(q.row()){
            if(q.str(0)!=account)throw std::invalid_argument("native identity already bound");
            tx.commit();return;
        }
    }
    Statement q(db,"INSERT INTO native_identities(profile_id,platform,account) VALUES(?,?,?)");
    q.bind(1,profile);q.bind(2,native.platform);q.bind(3,account);q.run();
    bump_identity(db,profile);tx.commit();
}
bool Store::unbind_native_identity(const std::string& profile,const NativeIdentity& expected,
    std::optional<std::int64_t> expected_revision){
    required(profile);const auto account=canonical_account(expected);
    std::lock_guard<std::mutex> lock(impl_->mutex);auto db=impl_->db;
    Transaction tx(db);require_idle_profile_change(db);
    require_reviewed_identity(db,profile,expected_revision);
    // Keep the owner reservation even after detach: native saves may exist.
    Statement q(db,"DELETE FROM native_identities WHERE profile_id=? AND platform=? AND account=?");
    q.bind(1,profile);q.bind(2,expected.platform);q.bind(3,account);q.run();
    const bool removed=sqlite3_changes(db)!=0;
    if(removed)bump_identity(db,profile);
    tx.commit();return removed;
}
namespace {
void write_legacy(sqlite3* db,const std::string& p,const std::vector<LegacyPlay>& rows){
    if(rows.size()>50000)throw std::invalid_argument("too many legacy rows");
    std::map<std::string,std::vector<const LegacyPlay*>> groups;
    std::set<std::pair<std::string,std::string>> seen;
    for(const auto& r:rows){
        required(r.origin);required(r.game_id);
        if(r.seconds<0||r.seconds>3153600000LL||r.launches<0||r.launches>10000000||
           r.last_played<=0||!seen.emplace(r.origin,r.game_id).second)throw std::invalid_argument("invalid legacy row");
        groups[r.origin].push_back(&r);
    }
    for(const auto& group:groups){
        bool existing=false;
        {
            Statement q(db,"SELECT profile_id FROM legacy_origins WHERE origin=?");q.bind(1,group.first);
            if(q.row()){existing=true;if(q.str(0)!=p)throw std::invalid_argument("legacy origin belongs to another profile");}
        }
        if(existing){
            Statement q(db,"SELECT COUNT(*) FROM legacy_play WHERE origin=?");q.bind(1,group.first);
            if(!q.row()||q.num(0)!=static_cast<std::int64_t>(group.second.size()))throw std::invalid_argument("legacy snapshot changed");
        }else{
            Statement q(db,"INSERT INTO legacy_origins(origin,profile_id) VALUES(?,?)");q.bind(1,group.first);q.bind(2,p);q.run();
        }
        for(const auto* r:group.second){
            if(existing){
                Statement q(db,"SELECT seconds,launches,last_played FROM legacy_play WHERE origin=? AND game_id=?");
                q.bind(1,r->origin);q.bind(2,r->game_id);
                if(!q.row()||q.num(0)!=r->seconds||q.num(1)!=r->launches||q.num(2)!=r->last_played)throw std::invalid_argument("legacy snapshot conflict");
            }else{
                Statement q(db,"INSERT INTO legacy_play(origin,game_id,seconds,launches,last_played) VALUES(?,?,?,?,?)");
                q.bind(1,r->origin);q.bind(2,r->game_id);q.bind(3,r->seconds);q.bind(4,r->launches);q.bind(5,r->last_played);q.run();
            }
        }
    }
}
}
void Store::import_legacy(const std::string& p,const std::vector<LegacyPlay>& rows){
    required(p);std::lock_guard<std::mutex> lock(impl_->mutex);
    Transaction tx(impl_->db);write_legacy(impl_->db,p,rows);tx.commit();
}
void Store::rename_profile(const std::string& id,const std::string& name,
    std::optional<std::int64_t> expected_revision){
    required(id);required(name);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Transaction tx(impl_->db);require_idle_profile_change(impl_->db);
    require_reviewed_identity(impl_->db,id,expected_revision);
    Statement q(impl_->db,"UPDATE profiles SET name=? WHERE id=?");q.bind(1,name);q.bind(2,id);q.run();
    if(!sqlite3_changes(impl_->db))throw std::invalid_argument("unknown profile");
    tx.commit();
}
namespace {
std::string put_image_locked(sqlite3* db,const Image& img){
    validate_image(img);
    // Exact byte deduplication, scoped to same dimensions; no hash collision risk.
    std::string existing;
    {
        Statement q(db,"SELECT key FROM images WHERE width=? AND height=? AND rgba=? LIMIT 1");
        q.bind(1,img.width);q.bind(2,img.height);q.blob(3,img.rgba);
        if(q.row())existing=q.str(0);
    }
    if(!existing.empty())return existing;
    {
        Statement q(db,"SELECT COALESCE(SUM(length(rgba)),0) FROM images");
        if(!q.row()||q.num(0)>max_image_bytes-static_cast<std::int64_t>(img.rgba.size()))
            throw std::runtime_error("image storage limit reached");
    }
    std::string key;
    {
        Statement q(db,"SELECT 'asset:'||lower(hex(randomblob(16)))");
        if(!q.row())throw std::runtime_error("asset key generation failed");
        key=q.str(0);
    }
    Statement q(db,"INSERT INTO images(key,width,height,rgba) VALUES(?,?,?,?)");
    q.bind(1,key);q.bind(2,img.width);q.bind(3,img.height);q.blob(4,img.rgba);q.run();
    return key;
}
}
std::string Store::put_image(const Image& img){
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Transaction tx(impl_->db);
    auto key=put_image_locked(impl_->db,img);
    tx.commit();return key;
}
std::optional<Image> Store::image(const std::string& key) const{
    if(!asset_key(key))return std::nullopt;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement q(impl_->db,"SELECT width,height,rgba FROM images WHERE key=?");q.bind(1,key);
    if(!q.row())return std::nullopt;
    Image img{static_cast<int>(q.num(0)),static_cast<int>(q.num(1)),q.blob(2)};
    validate_image(img);return img;
}
void Store::set_avatar(const std::string& id,const std::string& key){
    required(id);std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);require_idle_profile_change(db);require_asset(db,key);
    Statement q(db,"UPDATE profiles SET avatar=? WHERE id=?");q.bind(1,key);q.bind(2,id);q.run();
    if(!sqlite3_changes(db))throw std::invalid_argument("unknown profile");
    tx.commit();
}
std::string Store::set_reviewed_avatar(const std::string& id,
    std::int64_t expected_revision,const Image& img){
    required(id);validate_image(img);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);
    require_idle_profile_change(db);
    require_reviewed_identity(db,id,expected_revision);
    auto key=put_image_locked(db,img);
    Statement q(db,"UPDATE profiles SET avatar=? WHERE id=?");
    q.bind(1,key);q.bind(2,id);q.run();
    if(!sqlite3_changes(db))throw std::invalid_argument("unknown profile");
    tx.commit();return key;
}
void Store::set_game_artwork(const std::string& id,const std::string& key){
    required(id);std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;require_asset(db,key);
    Statement q(db,"UPDATE games SET artwork=? WHERE id=?");q.bind(1,key);q.bind(2,id);q.run();
    if(!sqlite3_changes(db))throw std::invalid_argument("unknown game");
}
void Store::set_achievement_icon(const std::string& game,const std::string& id,const std::string& key){
    required(game);required(id);std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);require_asset(db,key);
    {
        Statement q(db,"UPDATE definitions SET icon=? WHERE game_id=? AND id=?");q.bind(1,key);q.bind(2,game);q.bind(3,id);q.run();
        if(!sqlite3_changes(db))throw std::invalid_argument("unknown achievement");
    }
    if(!key.empty()){
        // Backfill missing historical images, but retain already captured artwork.
        Statement q(db,"UPDATE unlocks SET icon=? WHERE game_id=? AND achievement_id=? AND icon=''");q.bind(1,key);q.bind(2,game);q.bind(3,id);q.run();
    }
    tx.commit();
}
namespace {
void write_game(sqlite3* db,const Game& g){
    required(g.id);required(g.platform);required(g.title);
    Statement s(db,"INSERT INTO games(id,platform,title,artwork) VALUES(?,?,?,?) ON CONFLICT(id) DO UPDATE SET title=excluded.title,artwork=CASE WHEN excluded.artwork='' THEN games.artwork ELSE excluded.artwork END WHERE games.platform=excluded.platform");
    s.bind(1,g.id);s.bind(2,g.platform);s.bind(3,g.title);s.bind(4,g.artwork);s.run();
    if(!sqlite3_changes(db))throw std::invalid_argument("game platform mismatch");
}
}
void Store::upsert_game(const Game& g){
    std::lock_guard<std::mutex> lock(impl_->mutex);
    write_game(impl_->db,g);
}
void Store::set_installed(const std::string& id,bool installed){
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement s(impl_->db,"UPDATE games SET installed=? WHERE id=?");
    s.bind(1,installed?1:0);s.bind(2,id);s.run();
    if(!sqlite3_changes(impl_->db))throw std::invalid_argument("unknown game");
}
namespace {
void write_definition(sqlite3* db,const Definition& d,bool metadata_only){
    required(d.game_id);required(d.id);required(d.source);required(d.title);
    if(d.points<0)throw std::invalid_argument("negative points");
    if(metadata_only&&d.native_event)throw std::invalid_argument("metadata cannot enable native events");
    if(d.native_event){
        Statement game(db,"SELECT platform FROM games WHERE id=?");
        game.bind(1,d.game_id);
        if(!game.row()||!native_source(game.str(0),d.source))throw std::invalid_argument("unsupported native source");
    }
    Statement s(db,"INSERT INTO definitions(game_id,id,source,title,description,icon,tier,points,secret,native_event) VALUES(?,?,?,?,?,?,?,?,?,?) ON CONFLICT(game_id,id) DO UPDATE SET title=excluded.title,description=excluded.description,icon=CASE WHEN excluded.icon='' THEN definitions.icon ELSE excluded.icon END,tier=excluded.tier,points=excluded.points,secret=excluded.secret,native_event=CASE WHEN ? THEN definitions.native_event ELSE excluded.native_event END WHERE definitions.source=excluded.source");
    s.bind(1,d.game_id);s.bind(2,d.id);s.bind(3,d.source);s.bind(4,d.title);s.bind(5,d.description);s.bind(6,d.icon);s.bind(7,d.tier);s.bind(8,d.points);s.bind(9,d.secret?1:0);s.bind(10,d.native_event?1:0);s.bind(11,metadata_only?1:0);s.run();
    if(!sqlite3_changes(db))throw std::invalid_argument("achievement source mismatch");
}
void write_alias(sqlite3* db,const GameAlias& a){
    required(a.platform);required(a.game_id);
    auto v=normalized_alias(a.kind,a.value);
    Statement s(db,"INSERT INTO game_aliases(platform,kind,value,game_id) SELECT ?,?,?,id FROM games WHERE id=? AND platform=? ON CONFLICT(platform,kind,value) DO UPDATE SET game_id=excluded.game_id WHERE game_aliases.game_id=excluded.game_id");
    s.bind(1,a.platform);s.bind(2,a.kind);s.bind(3,v);s.bind(4,a.game_id);s.bind(5,a.platform);s.run();
    if(!sqlite3_changes(db))throw std::invalid_argument("unknown game, platform mismatch or conflicting alias");
}
}
void Store::upsert_definition(const Definition& d){
    std::lock_guard<std::mutex> lock(impl_->mutex);
    write_definition(impl_->db,d,false);
}
void Store::add_alias(const GameAlias& a){
    std::lock_guard<std::mutex> lock(impl_->mutex);
    write_alias(impl_->db,a);
}
std::optional<std::string> Store::resolve_game(const std::string& platform,const std::string& kind,const std::string& value) const{
    required(platform);auto v=normalized_alias(kind,value);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement s(impl_->db,"SELECT game_id FROM game_aliases WHERE platform=? AND kind=? AND value=?");
    s.bind(1,platform);s.bind(2,kind);s.bind(3,v);
    if(s.row())return s.str(0);
    return std::nullopt;
}
void Store::import_metadata(const MetadataCatalog& catalog){
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Transaction tx(impl_->db);
    for(const auto& g:catalog.games)write_game(impl_->db,g);
    for(const auto& a:catalog.aliases)write_alias(impl_->db,a);
    for(const auto& d:catalog.definitions)write_definition(impl_->db,d,true);
    tx.commit();
}
namespace {
void validate_session(const PlayedSession& p){
    required(p.id);required(p.profile_id);required(p.game_id);
    if(p.started_at<=0||p.active_seconds<0||p.active_seconds>31536000)
        throw std::invalid_argument("invalid session");
}
std::optional<PlayedSession> read_live(sqlite3* db){
    Statement q(db,"SELECT id,profile_id,game_id,started_at,active_seconds FROM live_session WHERE singleton=1");
    if(!q.row())return {};
    return PlayedSession{q.str(0),q.str(1),q.str(2),q.num(3),q.num(4)};
}
void verify_live(const PlayedSession& actual,const PlayedSession& requested){
    if(actual.id!=requested.id||actual.profile_id!=requested.profile_id||
       actual.game_id!=requested.game_id||actual.started_at!=requested.started_at||
       requested.active_seconds<actual.active_seconds)
        throw std::invalid_argument("live session identity or duration conflict");
}
void insert_completed(sqlite3* db,const PlayedSession& p){
    Statement q(db,"INSERT INTO played_sessions(id,profile_id,game_id,started_at,active_seconds) VALUES(?,?,?,?,?) ON CONFLICT(profile_id,id) DO UPDATE SET id=excluded.id WHERE played_sessions.game_id=excluded.game_id AND played_sessions.started_at=excluded.started_at AND played_sessions.active_seconds=excluded.active_seconds");
    q.bind(1,p.id);q.bind(2,p.profile_id);q.bind(3,p.game_id);q.bind(4,p.started_at);q.bind(5,p.active_seconds);q.run();
    if(!sqlite3_changes(db))throw std::invalid_argument("session identity conflict");
}
}
void Store::begin_live_session(const PlayedSession& p,const std::optional<NativeIdentity>& native){
    validate_session(p);if(p.active_seconds!=0)throw std::invalid_argument("nonzero initial duration");
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);
    {
        Statement q(db,"SELECT 1 FROM played_sessions WHERE profile_id=? AND id=?");
        q.bind(1,p.profile_id);q.bind(2,p.id);if(q.row())throw std::invalid_argument("completed session ID reused");
    }
    if(read_live(db))throw std::logic_error("live session already exists");
    // Admission and profile selection share this transaction/mutex. A stale
    // host snapshot must never attribute a new session to another player.
    // Keep explicit-profile standalone clients compatible until they select one.
    {
        Statement selected(db,"SELECT profile_id FROM active_profile WHERE singleton=1");
        if(selected.row()&&selected.str(0)!=p.profile_id)
            throw std::invalid_argument("session profile is not active");
    }
    if(native){
        const auto account=canonical_account(*native);
        Statement binding(db,"SELECT 1 FROM native_identities n JOIN games g ON g.platform=n.platform WHERE n.profile_id=? AND n.platform=? AND n.account=? AND g.id=?");
        binding.bind(1,p.profile_id);binding.bind(2,native->platform);
        binding.bind(3,account);binding.bind(4,p.game_id);
        if(!binding.row())throw std::invalid_argument("native session account not bound to profile");
    }
    Statement q(db,"INSERT INTO live_session(singleton,id,profile_id,game_id,started_at,active_seconds) VALUES(1,?,?,?,?,0)");
    q.bind(1,p.id);q.bind(2,p.profile_id);q.bind(3,p.game_id);q.bind(4,p.started_at);q.run();tx.commit();
}
void Store::checkpoint_live_session(const PlayedSession& p){
    validate_session(p);std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);
    auto actual=read_live(db);
    if(!actual)throw std::logic_error("no live session");
    verify_live(*actual,p);
    Statement q(db,"UPDATE live_session SET active_seconds=? WHERE singleton=1");
    q.bind(1,p.active_seconds);q.run();tx.commit();
}
void Store::finish_live_session(const PlayedSession& p){
    validate_session(p);std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);
    auto actual=read_live(db);
    if(!actual)throw std::logic_error("no live session");
    verify_live(*actual,p);
    insert_completed(db,p);exec(db,"DELETE FROM live_session WHERE singleton=1");tx.commit();
}
bool Store::recover_live_session(){
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);
    auto actual=read_live(db);
    if(!actual){tx.commit();return false;}
    insert_completed(db,*actual);exec(db,"DELETE FROM live_session WHERE singleton=1");tx.commit();return true;
}
void Store::record_session(const PlayedSession& p){
    required(p.id);required(p.profile_id);required(p.game_id);
    if(p.started_at<=0||p.active_seconds<0||p.active_seconds>31536000)throw std::invalid_argument("invalid session");
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);
    auto live=read_live(db);
    if(live&&live->profile_id==p.profile_id&&live->id==p.id)throw std::invalid_argument("live session identity conflict");
    insert_completed(db,p);tx.commit();
}
bool Store::can_start_native_session(const std::string& p,const std::string& g,const std::string& source) const{
    required(p);required(g);required(source);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement q(impl_->db,"SELECT platform FROM games WHERE id=? AND EXISTS(SELECT 1 FROM profiles WHERE id=?)");
    q.bind(1,g);q.bind(2,p);
    return q.row()&&native_source(q.str(0),source);
}
bool Store::record_native_progress(const std::string& p,const std::string& g,const std::string& source,
    const std::string& a,std::int64_t current,std::int64_t target){
    required(p);required(g);required(source);required(a);
    if(target<=0||current<0||current>target)throw std::invalid_argument("invalid counter");
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;
    Statement q(db,"INSERT INTO counters(profile_id,game_id,achievement_id,current,target) SELECT ?,game_id,id,?,? FROM definitions WHERE game_id=? AND id=? AND source=? AND native_event=1 AND NOT EXISTS(SELECT 1 FROM unlocks WHERE profile_id=? AND game_id=? AND achievement_id=?) ON CONFLICT(profile_id,game_id,achievement_id) DO UPDATE SET current=MAX(counters.current,excluded.current) WHERE counters.target=excluded.target");
    q.bind(1,p);q.bind(2,current);q.bind(3,target);q.bind(4,g);q.bind(5,a);q.bind(6,source);q.bind(7,p);q.bind(8,g);q.bind(9,a);q.run();
    return sqlite3_changes(db)!=0;
}
std::vector<CounterProgress> Store::progress(const std::string& p,const std::string& g) const{
    std::lock_guard<std::mutex> lock(impl_->mutex);
    Statement q(impl_->db,"SELECT c.achievement_id,c.current,c.target FROM counters c JOIN definitions d ON d.game_id=c.game_id AND d.id=c.achievement_id WHERE c.profile_id=? AND c.game_id=? AND d.native_event=1 AND NOT EXISTS(SELECT 1 FROM unlocks u WHERE u.profile_id=c.profile_id AND u.game_id=c.game_id AND u.achievement_id=c.achievement_id) ORDER BY c.achievement_id");
    q.bind(1,p);q.bind(2,g);std::vector<CounterProgress> out;
    while(q.row())out.push_back({q.str(0),q.num(1),q.num(2)});
    return out;
}
UnlockResult Store::record_native_unlock(const std::string& p,const std::string& g,const std::string& source,const std::string& a,std::int64_t timestamp,Unlock* committed){
    required(p);required(g);required(source);required(a);
    if(timestamp<=0)throw std::invalid_argument("invalid timestamp");
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;
    Transaction tx(db);
    // Commit the historical snapshot before exposing it to notification consumers.
    Statement s(db,"INSERT INTO unlocks(profile_id,game_id,achievement_id,unlocked_at,title,tier,icon,points) SELECT ?,game_id,id,?,title,tier,icon,points FROM definitions WHERE game_id=? AND id=? AND source=? AND native_event=1 ON CONFLICT(profile_id,game_id,achievement_id) DO NOTHING");
    s.bind(1,p);s.bind(2,timestamp);s.bind(3,g);s.bind(4,a);s.bind(5,source);s.run();
    if(sqlite3_changes(db)){
        Unlock snapshot;
        if(committed){
            Statement saved(db,"SELECT game_id,achievement_id,title,tier,icon,unlocked_at,points FROM unlocks WHERE profile_id=? AND game_id=? AND achievement_id=?");
            saved.bind(1,p);saved.bind(2,g);saved.bind(3,a);
            if(!saved.row())throw std::runtime_error("missing committed unlock");
            snapshot={saved.str(0),saved.str(1),saved.str(2),saved.str(3),saved.str(4),saved.num(5),static_cast<int>(saved.num(6))};
        }
        tx.commit();
        if(committed)*committed=std::move(snapshot);
        return UnlockResult::unlocked;
    }
    Statement q(db,"SELECT 1 FROM unlocks u JOIN definitions d ON d.game_id=u.game_id AND d.id=u.achievement_id WHERE u.profile_id=? AND u.game_id=? AND u.achievement_id=? AND d.source=? AND d.native_event=1");
    q.bind(1,p);q.bind(2,g);q.bind(3,a);q.bind(4,source);
    auto result=q.row()?UnlockResult::already_unlocked:UnlockResult::unsupported;
    tx.commit();return result;
}
ProfileSnapshot Store::export_profile(const std::string& p) const{
    required(p);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;
    Transaction tx(db);
    ProfileSnapshot out;out.profile_id=p;
    std::set<std::string> collected_assets;
    std::size_t asset_bytes=0;
    auto collect=[&](const std::string& key)->std::string{
        // Old unverified display strings are not portable asset references.
        if(!asset_key(key))return {};
        if(collected_assets.count(key))return key;
        Statement q(db,"SELECT width,height,rgba FROM images WHERE key=?");q.bind(1,key);
        if(!q.row())throw std::runtime_error("missing referenced image");
        Image img{static_cast<int>(q.num(0)),static_cast<int>(q.num(1)),q.blob(2)};
        validate_image(img);
        if(img.rgba.size()>48u*1024u*1024u-asset_bytes)throw std::runtime_error("profile image export exceeds 48 MiB");
        asset_bytes+=img.rgba.size();collected_assets.insert(key);
        out.assets.push_back({key,std::move(img)});return key;
    };
    {
        Statement q(db,"SELECT name,avatar FROM profiles WHERE id=?");q.bind(1,p);
        if(!q.row())throw std::invalid_argument("unknown profile");
        out.name=q.str(0);out.avatar=collect(q.str(1));
    }
    // Only titles actually played or earned, never the entire installed library.
    const char* related="SELECT game_id FROM unlocks WHERE profile_id=? UNION SELECT game_id FROM all_play WHERE profile_id=? UNION SELECT game_id FROM counters WHERE profile_id=?";
    {
        auto sql=std::string("SELECT id,platform,title,artwork FROM games WHERE id IN (")+related+") ORDER BY id";
        Statement q(db,sql.c_str());q.bind(1,p);q.bind(2,p);q.bind(3,p);
        while(q.row())out.catalog.games.push_back({q.str(0),q.str(1),q.str(2),collect(q.str(3))});
    }
    {
        auto sql=std::string("SELECT platform,kind,value,game_id FROM game_aliases WHERE game_id IN (")+related+") ORDER BY platform,kind,value";
        Statement q(db,sql.c_str());q.bind(1,p);q.bind(2,p);q.bind(3,p);
        while(q.row())out.catalog.aliases.push_back({q.str(0),q.str(1),q.str(2),q.str(3)});
    }
    {
        auto sql=std::string("SELECT game_id,id,source,title,description,tier,points,secret,icon FROM definitions WHERE game_id IN (")+related+") ORDER BY game_id,id";
        Statement q(db,sql.c_str());q.bind(1,p);q.bind(2,p);q.bind(3,p);
        while(q.row())out.catalog.definitions.push_back({q.str(0),q.str(1),q.str(2),q.str(3),q.str(4),collect(q.str(8)),q.str(5),static_cast<int>(q.num(6)),q.num(7)!=0,false});
    }
    {
        Statement q(db,"SELECT game_id,achievement_id,title,tier,unlocked_at,points,icon FROM unlocks WHERE profile_id=? ORDER BY game_id,achievement_id");
        q.bind(1,p);while(q.row())out.unlocks.push_back({q.str(0),q.str(1),q.str(2),q.str(3),collect(q.str(6)),q.num(4),static_cast<int>(q.num(5))});
    }
    {
        Statement q(db,"SELECT id,game_id,started_at,active_seconds FROM played_sessions WHERE profile_id=? ORDER BY id");
        q.bind(1,p);while(q.row())out.sessions.push_back({q.str(0),p,q.str(1),q.num(2),q.num(3)});
    }
    {
        Statement q(db,"SELECT l.origin,l.game_id,l.seconds,l.launches,l.last_played FROM legacy_play l JOIN legacy_origins o ON o.origin=l.origin WHERE o.profile_id=? ORDER BY l.origin,l.game_id");
        q.bind(1,p);while(q.row())out.legacy.push_back({q.str(0),q.str(1),q.num(2),q.num(3),q.num(4)});
    }
    {
        Statement q(db,"SELECT game_id,achievement_id,current,target FROM counters WHERE profile_id=? ORDER BY game_id,achievement_id");
        q.bind(1,p);while(q.row())out.counters.push_back({q.str(0),q.str(1),q.num(2),q.num(3)});
    }
    tx.commit();return out;
}
ImportSummary Store::import_profile(const ProfileSnapshot& data){
    required(data.profile_id);required(data.name);
    auto bounded=[](const std::string& v){if(v.size()>16384||v.find('\0')!=std::string::npos)throw std::invalid_argument("invalid profile text");};
    constexpr std::size_t max_records=500000;
    std::size_t count=0;
    for(auto n:{data.catalog.games.size(),data.catalog.aliases.size(),data.catalog.definitions.size(),data.unlocks.size(),data.sessions.size(),data.legacy.size(),data.assets.size(),data.counters.size()}){
        if(n>max_records-count)throw std::invalid_argument("too many profile records");count+=n;
    }
    std::set<std::string> asset_ids,used_assets;
    std::size_t asset_bytes=0;
    for(const auto& a:data.assets){
        validate_image(a.image);
        if(!asset_key(a.key)||!asset_ids.insert(a.key).second||a.image.rgba.size()>48u*1024u*1024u-asset_bytes)
            throw std::invalid_argument("invalid backup image");
        asset_bytes+=a.image.rgba.size();
    }
    auto ref=[&](const std::string& key){
        if(key.empty())return;
        if(!asset_ids.count(key))throw std::invalid_argument("missing backup image reference");
        used_assets.insert(key);
    };
    ref(data.avatar);
    std::map<std::string,std::string> game_ids;
    std::set<std::pair<std::string,std::string>> def_ids,unlock_ids;
    std::set<std::tuple<std::string,std::string,std::string>> alias_ids;
    std::set<std::string> session_ids;
    for(const auto& g:data.catalog.games){
        required(g.id);required(g.platform);required(g.title);
        ref(g.artwork);
        if(!game_ids.emplace(g.id,g.platform).second)throw std::invalid_argument("invalid backup game");
    }
    for(const auto& a:data.catalog.aliases){
        required(a.platform);required(a.game_id);auto v=normalized_alias(a.kind,a.value);
        auto g=game_ids.find(a.game_id);
        if(g==game_ids.end()||g->second!=a.platform||!alias_ids.emplace(a.platform,a.kind,v).second)throw std::invalid_argument("invalid backup alias");
    }
    for(const auto& d:data.catalog.definitions){
        required(d.id);required(d.source);required(d.title);bounded(d.description);bounded(d.tier);
        ref(d.icon);
        if(d.native_event||d.points<0||!game_ids.count(d.game_id)||!def_ids.emplace(d.game_id,d.id).second)throw std::invalid_argument("invalid backup definition");
    }
    for(const auto& u:data.unlocks){
        required(u.title);bounded(u.tier);
        ref(u.icon);
        if(u.points<0||u.unlocked_at<=0||!def_ids.count({u.game_id,u.achievement_id})||!unlock_ids.emplace(u.game_id,u.achievement_id).second)throw std::invalid_argument("invalid backup unlock");
    }
    for(const auto& p:data.sessions){
        required(p.id);
        if(p.profile_id!=data.profile_id||!game_ids.count(p.game_id)||p.started_at<=0||p.active_seconds<0||p.active_seconds>31536000||!session_ids.insert(p.id).second)throw std::invalid_argument("invalid backup session");
    }
    std::set<std::pair<std::string,std::string>> counter_ids;
    for(const auto& c:data.counters)
        if(c.current<0||c.target<=0||c.current>c.target||!def_ids.count({c.game_id,c.achievement_id})||
           !counter_ids.emplace(c.game_id,c.achievement_id).second)
            throw std::invalid_argument("invalid backup counter");
    if(used_assets!=asset_ids)throw std::invalid_argument("unreferenced backup image");
    for(const auto& l:data.legacy)if(!game_ids.count(l.game_id))throw std::invalid_argument("foreign legacy game");
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);ImportSummary result;
    // Approval and live-session admission must be mutually exclusive even
    // if the host's earlier UI check has become stale.
    require_idle_profile_change(db);
    // Never trust a foreign asset key to identify existing local bytes.
    std::map<std::string,std::string> remap;
    for(const auto& a:data.assets)remap.emplace(a.key,put_image_locked(db,a.image));
    auto local=[&](const std::string& key){return key.empty()?std::string{}:remap.at(key);};
    {
        Statement q(db,"INSERT INTO profiles(id,name) VALUES(?,?) ON CONFLICT(id) DO NOTHING");
        q.bind(1,data.profile_id);q.bind(2,data.name);q.run();result.created_profile=sqlite3_changes(db)!=0;
    }
    if(result.created_profile&&!data.avatar.empty()){
        Statement q(db,"UPDATE profiles SET avatar=? WHERE id=?");q.bind(1,local(data.avatar));q.bind(2,data.profile_id);q.run();
    }
    for(const auto& g:data.catalog.games){
        Statement q(db,"SELECT platform FROM games WHERE id=?");q.bind(1,g.id);
        if(q.row()){if(q.str(0)!=g.platform)throw std::invalid_argument("backup game platform conflict");}
        else {auto copy=g;copy.artwork=local(g.artwork);write_game(db,copy);}
        if(!g.artwork.empty()){
            Statement a(db,"UPDATE games SET artwork=? WHERE id=? AND artwork=''");a.bind(1,local(g.artwork));a.bind(2,g.id);a.run();
        }
    }
    // User backup aliases are deliberately not trusted for automatic game matching.
    // The host's verified catalog/native adapter restores those mappings.
    for(const auto& d:data.catalog.definitions){
        Statement q(db,"SELECT source FROM definitions WHERE game_id=? AND id=?");q.bind(1,d.game_id);q.bind(2,d.id);
        if(q.row()){if(q.str(0)!=d.source)throw std::invalid_argument("backup definition source conflict");}
        else {auto copy=d;copy.icon=local(d.icon);write_definition(db,copy,true);}
        if(!d.icon.empty()){
            Statement a(db,"UPDATE definitions SET icon=? WHERE game_id=? AND id=? AND icon=''");a.bind(1,local(d.icon));a.bind(2,d.game_id);a.bind(3,d.id);a.run();
        }
    }
    for(const auto& u:data.unlocks){
        Statement q(db,"INSERT INTO unlocks(profile_id,game_id,achievement_id,unlocked_at,title,tier,icon,points) VALUES(?,?,?,?,?,?,?,?) ON CONFLICT(profile_id,game_id,achievement_id) DO NOTHING");
        q.bind(1,data.profile_id);q.bind(2,u.game_id);q.bind(3,u.achievement_id);q.bind(4,u.unlocked_at);q.bind(5,u.title);q.bind(6,u.tier);q.bind(7,local(u.icon));q.bind(8,u.points);q.run();
        result.new_unlocks+=sqlite3_changes(db)!=0;
        if(!u.icon.empty()){
            Statement a(db,"UPDATE unlocks SET icon=? WHERE profile_id=? AND game_id=? AND achievement_id=? AND icon=''");
            a.bind(1,local(u.icon));a.bind(2,data.profile_id);a.bind(3,u.game_id);a.bind(4,u.achievement_id);a.run();
        }
    }
    for(const auto& p:data.sessions){
        Statement q(db,"SELECT game_id,started_at,active_seconds FROM played_sessions WHERE profile_id=? AND id=?");q.bind(1,p.profile_id);q.bind(2,p.id);
        if(q.row()){
            if(q.str(0)!=p.game_id||q.num(1)!=p.started_at||q.num(2)!=p.active_seconds)throw std::invalid_argument("backup session conflict");
        }else{
            Statement insert(db,"INSERT INTO played_sessions(id,profile_id,game_id,started_at,active_seconds) VALUES(?,?,?,?,?)");
            insert.bind(1,p.id);insert.bind(2,p.profile_id);insert.bind(3,p.game_id);insert.bind(4,p.started_at);insert.bind(5,p.active_seconds);insert.run();++result.new_sessions;
        }
    }
    // Data-only counters never grant a trophy or enable a definition.
    // Existing target wins on mismatch; compatible progress merges by maximum.
    for(const auto& c:data.counters){
        // Permanent unlocks win over older transient counters, including
        // legacy v3 snapshots that contain both for the same achievement.
        Statement q(db,"INSERT INTO counters(profile_id,game_id,achievement_id,current,target) SELECT ?,?,?,?,? WHERE NOT EXISTS(SELECT 1 FROM unlocks WHERE profile_id=? AND game_id=? AND achievement_id=?) ON CONFLICT(profile_id,game_id,achievement_id) DO UPDATE SET current=MAX(counters.current,excluded.current) WHERE counters.target=excluded.target");
        q.bind(1,data.profile_id);q.bind(2,c.game_id);q.bind(3,c.achievement_id);q.bind(4,c.current);q.bind(5,c.target);
        q.bind(6,data.profile_id);q.bind(7,c.game_id);q.bind(8,c.achievement_id);q.run();
    }
    write_legacy(db,data.profile_id,data.legacy);
    tx.commit();return result;
}
Recap Store::recap(const std::string& p) const{
    required(p);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);Recap out;
    {
        Statement q(db,"SELECT id,name,avatar FROM profiles WHERE id=?");q.bind(1,p);
        if(!q.row())throw std::invalid_argument("unknown profile");
        out.profile={q.str(0),q.str(1),q.str(2)};
    }
    {
        Statement q(db,"SELECT COALESCE(SUM(seconds),0),COALESCE(SUM(launches),0),COUNT(DISTINCT CASE WHEN seconds>0 THEN game_id END) FROM all_play WHERE profile_id=?");
        q.bind(1,p);
        if(q.row()){out.seconds=q.num(0);out.sessions=q.num(1);out.games_played=q.num(2);}
    }
    {
        Statement q(db,"SELECT COALESCE(MIN(started_at),0),COALESCE(MAX(active_seconds),0) FROM played_sessions WHERE profile_id=? AND active_seconds>0");
        q.bind(1,p);if(q.row()){out.first_played=q.num(0);out.longest_session=q.num(1);}
    }
    {
        Statement q(db,R"SQL(WITH play AS (SELECT game_id,SUM(seconds) seconds,SUM(launches) sessions FROM all_play WHERE profile_id=? GROUP BY game_id HAVING SUM(seconds)>0),
awards AS (SELECT game_id,COUNT(*) n FROM unlocks WHERE profile_id=? GROUP BY game_id)
SELECT g.id,g.title,g.platform,g.artwork,p.seconds,p.sessions,COALESCE(a.n,0) FROM play p JOIN games g ON g.id=p.game_id LEFT JOIN awards a ON a.game_id=p.game_id ORDER BY p.seconds DESC,g.id LIMIT 5)SQL");
        q.bind(1,p);q.bind(2,p);
        while(q.row())out.top_games.push_back({q.str(0),q.str(1),q.str(2),q.str(3),q.num(4),q.num(5),q.num(6)});
    }
    {
        Statement q(db,"SELECT g.platform,SUM(s.seconds) FROM all_play s JOIN games g ON g.id=s.game_id WHERE s.profile_id=? AND s.seconds>0 GROUP BY g.platform ORDER BY 2 DESC,g.platform");
        q.bind(1,p);while(q.row())out.platforms.push_back({q.str(0),q.num(1)});
    }
    {
        Statement q(db,R"SQL(SELECT COUNT(*),COALESCE(SUM(CASE WHEN g.platform='xbox360' AND d.source='xenia' THEN u.points ELSE 0 END),0),COALESCE(SUM(CASE WHEN u.tier='platinum' THEN 1 ELSE 0 END),0)
FROM unlocks u JOIN games g ON g.id=u.game_id JOIN definitions d ON d.game_id=u.game_id AND d.id=u.achievement_id WHERE u.profile_id=?)SQL");
        q.bind(1,p);if(q.row()){out.earned=q.num(0);out.gamerscore=q.num(1);out.platinum=q.num(2);}
    }
    for(bool first:{true,false}){
        const char* sql=first?
            "SELECT game_id,achievement_id,title,tier,icon,unlocked_at,points FROM unlocks WHERE profile_id=? ORDER BY unlocked_at,game_id,achievement_id LIMIT 1":
            "SELECT game_id,achievement_id,title,tier,icon,unlocked_at,points FROM unlocks WHERE profile_id=? ORDER BY unlocked_at DESC,game_id,achievement_id LIMIT 1";
        Statement q(db,sql);q.bind(1,p);
        if(q.row()){
            Unlock u{q.str(0),q.str(1),q.str(2),q.str(3),q.str(4),q.num(5),static_cast<int>(q.num(6))};
            if(first)out.first_unlock=std::move(u);else out.last_unlock=std::move(u);
        }
    }
    tx.commit();return out;
}
HubSnapshot Store::hub(const std::string& p) const{
    required(p);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto db=impl_->db;Transaction tx(db);HubSnapshot result;
    {
        Statement q(db,"SELECT id,name,avatar FROM profiles WHERE id=?");q.bind(1,p);
        if(!q.row())throw std::invalid_argument("unknown profile");
        result.profile={q.str(0),q.str(1),q.str(2)};
    }
    {
        Statement q(db,R"SQL(
WITH earned AS (SELECT game_id,COUNT(*) n,MAX(unlocked_at) recent FROM unlocks WHERE profile_id=? GROUP BY game_id),
played AS (SELECT game_id,SUM(seconds) seconds,MAX(recent) recent FROM all_play WHERE profile_id=? GROUP BY game_id),
defs AS (SELECT d.game_id,COUNT(*) total,
SUM(CASE WHEN d.native_event=1 OR u.achievement_id IS NOT NULL THEN 1 ELSE 0 END) eligible,
SUM(CASE WHEN u.achievement_id IS NOT NULL THEN 1 ELSE 0 END) earned
FROM definitions d LEFT JOIN unlocks u ON u.game_id=d.game_id AND u.achievement_id=d.id AND u.profile_id=? GROUP BY d.game_id)
SELECT g.id,g.title,g.platform,g.artwork,g.installed,COALESCE(d.total,0),COALESCE(e.n,0),
COALESCE(p.seconds,0),COALESCE(d.eligible,0),COALESCE(d.earned,0),
MAX(COALESCE(e.recent,0),COALESCE(p.recent,0))
FROM games g LEFT JOIN earned e ON e.game_id=g.id LEFT JOIN played p ON p.game_id=g.id
LEFT JOIN defs d ON d.game_id=g.id
WHERE g.installed=1 OR e.game_id IS NOT NULL OR p.game_id IS NOT NULL
ORDER BY 11 DESC,g.title,g.id
)SQL");q.bind(1,p);q.bind(2,p);q.bind(3,p);
        while(q.row()){
            GameSummary g;
            g.game={q.str(0),q.str(1),q.str(2),q.str(3),q.num(4)!=0,static_cast<int>(q.num(5)),static_cast<int>(q.num(6)),q.num(7)};
            g.eligible=static_cast<int>(q.num(8));g.eligible_earned=static_cast<int>(q.num(9));
            g.metadata_only=g.game.total-g.eligible;g.last_activity=q.num(10);
            result.games.push_back(std::move(g));
        }
    }
    {
        Statement q(db,R"SQL(SELECT COUNT(*),
COALESCE(SUM(CASE WHEN g.platform='xbox360' AND d.source='xenia' THEN u.points ELSE 0 END),0),
COALESCE(SUM(CASE WHEN u.tier='bronze' THEN 1 ELSE 0 END),0),
COALESCE(SUM(CASE WHEN u.tier='silver' THEN 1 ELSE 0 END),0),
COALESCE(SUM(CASE WHEN u.tier='gold' THEN 1 ELSE 0 END),0),
COALESCE(SUM(CASE WHEN u.tier='platinum' THEN 1 ELSE 0 END),0)
FROM unlocks u JOIN games g ON g.id=u.game_id
JOIN definitions d ON d.game_id=u.game_id AND d.id=u.achievement_id WHERE u.profile_id=?)SQL");
        q.bind(1,p);if(q.row()){result.earned=q.num(0);result.gamerscore=q.num(1);result.bronze=q.num(2);result.silver=q.num(3);result.gold=q.num(4);result.platinum=q.num(5);}
    }
    {
        Statement q(db,"SELECT COALESCE(SUM(seconds),0) FROM all_play WHERE profile_id=?");q.bind(1,p);
        if(q.row())result.played_seconds=q.num(0);
    }
    tx.commit();return result;
}
std::vector<AchievementRow> Store::achievement_rows(const std::string& p,const std::string& g,bool reveal) const{
    required(p);required(g);
    std::lock_guard<std::mutex> lock(impl_->mutex);auto db=impl_->db;
    Statement q(db,R"SQL(SELECT d.id,COALESCE(u.title,d.title),d.description,COALESCE(u.icon,d.icon),COALESCE(u.tier,d.tier),
d.source,COALESCE(u.points,d.points),u.achievement_id IS NOT NULL,d.secret,d.native_event,COALESCE(u.unlocked_at,0),
COALESCE(c.current,0),COALESCE(c.target,0)
FROM definitions d LEFT JOIN unlocks u ON u.game_id=d.game_id AND u.achievement_id=d.id AND u.profile_id=?
LEFT JOIN counters c ON c.game_id=d.game_id AND c.achievement_id=d.id AND c.profile_id=?
WHERE d.game_id=? AND EXISTS(SELECT 1 FROM profiles WHERE id=?)
ORDER BY (u.achievement_id IS NOT NULL) DESC,COALESCE(u.unlocked_at,0) DESC,d.id)SQL");
    q.bind(1,p);q.bind(2,p);q.bind(3,g);q.bind(4,p);
    std::vector<AchievementRow> rows;
    while(q.row()){
        AchievementRow r{q.str(0),q.str(1),q.str(2),q.str(3),q.str(4),q.str(5),static_cast<int>(q.num(6)),q.num(7)!=0,q.num(8)!=0,q.num(9)!=0,q.num(10),q.num(11),q.num(12)};
        if(r.earned){r.current=0;r.target=0;}
        if(r.hidden&&!r.earned&&!reveal){r.title.clear();r.description.clear();r.icon.clear();r.tier.clear();r.points=0;r.current=0;r.target=0;}
        rows.push_back(std::move(r));
    }
    return rows;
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
    Statement s(impl_->db,"SELECT g.id,g.title,g.platform,g.artwork,g.installed,(SELECT COUNT(*) FROM definitions d WHERE d.game_id=g.id),(SELECT COUNT(*) FROM unlocks u WHERE u.game_id=g.id AND u.profile_id=?), (SELECT COALESCE(SUM(seconds),0) FROM all_play p WHERE p.game_id=g.id AND p.profile_id=?) FROM games g WHERE g.installed=1 OR EXISTS(SELECT 1 FROM unlocks u WHERE u.game_id=g.id AND u.profile_id=?) OR EXISTS(SELECT 1 FROM all_play p WHERE p.game_id=g.id AND p.profile_id=?) ORDER BY g.title,g.id");
    s.bind(1,p);s.bind(2,p);s.bind(3,p);s.bind(4,p);std::vector<GameProgress> result;
    while(s.row())result.push_back({s.str(0),s.str(1),s.str(2),s.str(3),s.num(4)!=0,static_cast<int>(s.num(5)),static_cast<int>(s.num(6)),s.num(7)});
    return result;
}
}
