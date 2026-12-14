#include "arara/achievements/store.hpp"
#include <stdexcept>
#include <sqlite3.h>
#include <filesystem>
#include <chrono>
using namespace arara::achievements;
static void check(bool b){if(!b)throw std::runtime_error("identity test");}
template<class F>static void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("unsafe identity change");}

static void migration_fixture(){
    auto path=std::filesystem::temp_directory_path()/("arara-identity-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".sqlite");
    NativeIdentity uid{"switch","1234567890abcdef1234567890abcdef"};
    try{
        {
            Store db(path.u8string());
            db.create_and_select_profile("a","Player");
            db.bind_native_identity("a",uid);
            db.create_and_select_profile("b","Other");
        }
        // Reconstruct the exact v7 schema from a populated database: v8
        // adds only this table. Preserve existing bindings and profiles.
        sqlite3* raw=nullptr;
        int rc=sqlite3_open(path.u8string().c_str(),&raw);
        if(rc!=SQLITE_OK){sqlite3_close(raw);check(false);}
        rc=sqlite3_exec(raw,"DROP TRIGGER clear_completed_counter; DROP TABLE native_account_owners; PRAGMA user_version=7;",nullptr,nullptr,nullptr);
        sqlite3_close(raw);check(rc==SQLITE_OK);
        {
            Store db(path.u8string());
            db.select_profile("a");
            check(db.active_identity()->native.size()==1);
            check(db.unbind_native_identity("a",uid,db.active_identity()->revision));
        }
        {
            Store db(path.u8string());
            db.select_profile("b");
            reject([&]{db.bind_native_identity("b",uid,db.active_identity()->revision);});
            db.select_profile("a");
            check(db.active_identity()->native.empty());
            db.bind_native_identity("a",uid,db.active_identity()->revision);
            check(db.active_identity()->native.size()==1);
        }
    }catch(...){std::filesystem::remove(path);throw;}
    std::filesystem::remove(path);
}
static void reviewed_avatar_fixture(){
    Store db(":memory:");
    db.create_and_select_profile("a","Player");
    const auto old=db.active_identity();
    Image pixels{1,1,{1,2,3,255}};
    db.rename_profile("a","Renamed",old->revision);
    reject([&]{db.rename_profile("a","Stale",old->revision);});
    reject([&]{db.set_reviewed_avatar("a",old->revision,pixels);});
    const auto review=db.active_identity();
    db.create_and_select_profile("b","Other");
    reject([&]{db.rename_profile("a","Wrong player",review->revision);});
    reject([&]{db.set_reviewed_avatar("a",review->revision,pixels);});
    check(db.active_identity()->profile.avatar.empty());
    db.select_profile("a");
    db.upsert_game({"switch:A","switch","Game",""});
    db.begin_live_session({"active","a","switch:A",100,0});
    reject([&]{db.rename_profile("a","Playing",review->revision);});
    reject([&]{db.set_reviewed_avatar("a",review->revision,pixels);});
    db.finish_live_session({"active","a","switch:A",100,15});
    reject([&]{db.set_reviewed_avatar("a",review->revision,{1,1,{1}});});
    check(db.active_identity()->profile.avatar.empty());
    const auto key=db.set_reviewed_avatar("a",review->revision,pixels);
    auto changed=db.active_identity();
    check(changed->profile.avatar==key&&changed->revision==review->revision+1);
    check(changed->avatar_pixels->rgba==pixels.rgba);
    check(db.set_reviewed_avatar("a",changed->revision,pixels)==key);
    check(db.active_identity()->revision==changed->revision);
    reject([&]{db.set_reviewed_avatar("a",review->revision,{1,1,{3,2,1,255}});});
    check(db.active_identity()->avatar_pixels->rgba==pixels.rgba);
    check(db.recap("a").seconds==15);
    Store restored(":memory:");
    restored.import_profile(db.export_profile("a"));restored.select_profile("a");
    check(restored.active_identity()->avatar_pixels->rgba==pixels.rgba);
    check(restored.active_identity()->profile.name=="Renamed");
}
int main(){
    migration_fixture();
    reviewed_avatar_fixture();
    Store db(":memory:");check(!db.active_identity());
    db.create_and_select_profile("a","Player");
    auto first=db.active_identity();check(first&&first->revision==1&&first->native.empty());
    NativeIdentity uid{"switch","1234567890abcdef1234567890ABCDEF"};
    db.bind_native_identity("a",uid,first->revision);auto bound=db.active_identity();
    check(bound->native.size()==1&&bound->native[0].account=="1234567890abcdef1234567890abcdef");
    check(bound->revision==2);
    db.bind_native_identity("a",uid);check(db.active_identity()->revision==2);
    db.rename_profile("a","New name");auto key=db.put_image({1,1,{10,20,30,255}});
    db.set_avatar("a",key);auto changed=db.active_identity();
    check(changed->revision==4&&changed->profile.id=="a"&&changed->avatar_pixels->rgba[0]==10);
    check(changed->native[0].account==bound->native[0].account);
    reject([&]{db.unbind_native_identity("a",uid,bound->revision);});
    NativeIdentity xuid{"xbox360","1234567890ABCDEF"};
    reject([&]{db.bind_native_identity("a",xuid,bound->revision);});
    db.create_and_select_profile("b","Player");
    reject([&]{db.bind_native_identity("b",uid);});
    reject([&]{db.bind_native_identity("a",xuid,changed->revision);});
    reject([&]{db.bind_native_identity("b",{"switch",std::string(32,'0')});});
    reject([&]{db.bind_native_identity("b",{"ps2","fake"});});
    check(db.active_identity()->native.empty());
    db.select_profile("a");db.upsert_game({"switch:1","switch","Game",""});
    db.begin_live_session({"session","a","switch:1",100,0});
    reject([&]{db.unbind_native_identity("a",uid);});
    reject([&]{db.set_avatar("a","");});
    db.finish_live_session({"session","a","switch:1",100,5});
    Store restored(":memory:");restored.import_profile(db.export_profile("a"));restored.select_profile("a");
    check(restored.active_identity()->native.empty());
    check(restored.active_identity()->avatar_pixels->rgba[0]==10);
    check(!db.unbind_native_identity("a",{"switch",std::string(32,'1')}));
    check(db.unbind_native_identity("a",uid,changed->revision));check(db.active_identity()->native.empty());
    db.select_profile("b");
    reject([&]{db.bind_native_identity("b",uid,db.active_identity()->revision);});
    db.select_profile("a");
    db.bind_native_identity("a",uid,db.active_identity()->revision);
    check(db.active_identity()->native[0].account==bound->native[0].account);
    db.bind_native_identity("a",xuid,db.active_identity()->revision);
    check(db.active_identity()->native.size()==2);
    check(db.unbind_native_identity("a",xuid,db.active_identity()->revision));
    db.select_profile("b");
    reject([&]{db.bind_native_identity("b",xuid);});
    db.select_profile("a");
    check(db.recap("a").seconds==5);
    check(db.active_identity()->avatar_pixels->rgba[0]==10);
    // Reservations are device-local and must not follow portable backups.
    restored.bind_native_identity("a",uid,restored.active_identity()->revision);
    check(restored.active_identity()->native.size()==1);
}
