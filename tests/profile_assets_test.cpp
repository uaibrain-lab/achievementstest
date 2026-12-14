#include "arara/achievements/profile.hpp"
#include <sstream>
#include <stdexcept>
#include <sqlite3.h>
#include <filesystem>
#include <chrono>
using namespace arara::achievements;
void check(bool b){if(!b)throw std::runtime_error("profile assets fixture");}
template<class F>void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid backup accepted");}

static void migration_fixture(){
    auto path=std::filesystem::temp_directory_path()/("arara-counter-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".sqlite");
    try{
        {
            Store db(path.u8string());db.create_profile("p","Player");db.create_profile("q","Other");
            db.upsert_game({"xbox360:A","xbox360","Game",""});
            db.upsert_definition({"xbox360:A","xenia:1","xenia","One","","","",10,false,true});
            check(db.record_native_unlock("p","xbox360:A","xenia","xenia:1",100)==UnlockResult::unlocked);
            check(db.record_native_progress("q","xbox360:A","xenia","xenia:1",2,5));
            db.record_session({"s","p","xbox360:A",100,90});
        }
        // Reconstruct schema v8 with the obsolete, still-exportable counter.
        sqlite3* raw=nullptr;
        int rc=sqlite3_open(path.u8string().c_str(),&raw);
        if(rc!=SQLITE_OK){sqlite3_close(raw);check(false);}
        rc=sqlite3_exec(raw,"DROP TRIGGER clear_completed_counter; INSERT INTO counters(profile_id,game_id,achievement_id,current,target) VALUES('p','xbox360:A','xenia:1',3,5); PRAGMA user_version=8;",nullptr,nullptr,nullptr);
        sqlite3_close(raw);check(rc==SQLITE_OK);
        {
            Store db(path.u8string());
            check(db.export_profile("p").counters.empty());
            check(db.history("p").size()==1&&db.recap("p").seconds==90);
            check(db.export_profile("q").counters.size()==1);
            check(db.record_native_unlock("q","xbox360:A","xenia","xenia:1",200)==UnlockResult::unlocked);
            check(db.export_profile("q").counters.empty()&&db.history("q").size()==1);
        }
    }catch(...){std::filesystem::remove(path);throw;}
    std::filesystem::remove(path);
}
int main(){
    migration_fixture();
    Store from(":memory:");from.create_profile("p","Player");
    Image image{1,1,{20,40,60,255}};
    auto key=from.put_image(image);from.set_avatar("p",key);
    from.upsert_game({"xbox360:A","xbox360","Game",""});
    from.set_game_artwork("xbox360:A",key);
    from.upsert_definition({"xbox360:A","xenia:1","xenia","One","","","",10,false,true});
    from.upsert_definition({"xbox360:A","xenia:2","xenia","Two","","","",10,false,true});
    from.set_achievement_icon("xbox360:A","xenia:1",key);
    from.record_native_unlock("p","xbox360:A","xenia","xenia:1",100);
    from.record_native_progress("p","xbox360:A","xenia","xenia:2",3,5);
    from.record_session({"s","p","xbox360:A",100,90});
    auto snapshot=from.export_profile("p");
    check(snapshot.assets.size()==1&&snapshot.counters.size()==1);
    std::ostringstream out;write_profile(out,snapshot);
    std::istringstream in(out.str());auto data=read_profile(in);
    Store to(":memory:");auto preexisting=to.put_image(image);
    to.import_profile(data);to.import_profile(data);
    check(to.profiles()[0].avatar==preexisting&&to.history("p")[0].icon==preexisting);
    check(to.games("p")[0].artwork==preexisting&&to.image(preexisting)->rgba==image.rgba);
    check(to.record_native_unlock("p","xbox360:A","xenia","xenia:2",200)==UnlockResult::unsupported);
    to.upsert_definition({"xbox360:A","xenia:2","xenia","Two","","","",10,false,true});
    check(to.progress("p","xbox360:A")[0].current==3);
    to.record_native_progress("p","xbox360:A","xenia","xenia:2",4,5);to.import_profile(data);
    check(to.progress("p","xbox360:A")[0].current==4);
    auto broken=out.str();broken[broken.size()-12]^=1;
    reject([&]{std::istringstream bad(broken);read_profile(bad);});
    auto bad=data;bad.assets.clear();reject([&]{to.import_profile(bad);});
    bad=data;bad.counters[0].current=6;reject([&]{to.import_profile(bad);});
    check(to.history("p").size()==1);
    // Native unlock clears the saved counter; an older backup cannot
    // resurrect it or replace the historical achievement.
    check(to.record_native_unlock("p","xbox360:A","xenia","xenia:2",200)==UnlockResult::unlocked);
    check(to.export_profile("p").counters.empty());
    to.import_profile(data);
    check(to.export_profile("p").counters.empty()&&to.history("p").size()==2);
    // Reverse order: restore permanent awards onto a profile with progress.
    Store older(":memory:");
    older.import_profile(data);
    check(older.export_profile("p").counters.size()==1);
    auto earned=to.export_profile("p");
    // Old v3 writers could emit a counter alongside an earned trophy.
    earned.counters=data.counters;
    older.import_profile(earned);
    older.import_profile(earned);
    check(older.export_profile("p").counters.empty()&&older.history("p").size()==2);
    check(older.recap("p").seconds==90&&older.history("p")[0].unlocked_at==200);
}
