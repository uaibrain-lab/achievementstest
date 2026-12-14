#include "arara/achievements/store.hpp"
#include <stdexcept>
using namespace arara::achievements;
static void check(bool b){if(!b)throw std::runtime_error("identity test");}
template<class F>static void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("unsafe identity change");}
int main(){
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
