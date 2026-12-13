#include "arara/achievements/profile.hpp"
#include <sstream>
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
void check(bool ok){if(!ok)throw std::runtime_error("profile test failed");}
template<class F>void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid profile accepted");}
int main(){
    Store from(":memory:");from.create_profile("profile-id","Player");from.create_profile("other","Other");
    from.upsert_game({"xbox360:1","xbox360","Game","art"});from.set_installed("xbox360:1",true);
    from.upsert_definition({"xbox360:1","xenia:1","xenia","Unlocked","Description","icon","",10,false,true});
    from.upsert_definition({"xbox360:1","xenia:2","xenia","Locked","","","",15,false,true});
    from.add_alias({"xbox360","native-title","1","xbox360:1"});
    check(from.record_native_unlock("profile-id","xbox360:1","xenia","xenia:1",100)==UnlockResult::unlocked);
    from.record_session({"session","profile-id","xbox360:1",100,60});
    from.set_installed("xbox360:1",false);
    auto p=from.export_profile("profile-id");
    check(p.unlocks.size()==1&&p.catalog.definitions.size()==2&&!p.catalog.definitions[0].native_event&&p.catalog.games[0].artwork.empty());
    std::ostringstream output(std::ios::binary);write_profile(output,p);
    auto bytes=output.str();
    std::istringstream input(bytes,std::ios::binary);auto data=read_profile(input);
    Store to(":memory:");auto first=to.import_profile(data);check(first.created_profile&&first.new_unlocks==1&&first.new_sessions==1);
    auto again=to.import_profile(data);check(!again.created_profile&&!again.new_unlocks&&!again.new_sessions);
    auto games=to.games("profile-id");check(games.size()==1&&!games[0].installed&&games[0].total==2&&games[0].earned==1&&games[0].played_seconds==60);
    check(!to.resolve_game("xbox360","native-title","1"));
    check(to.record_native_unlock("profile-id","xbox360:1","xenia","xenia:2",200)==UnlockResult::unsupported);
    to.upsert_definition({"xbox360:1","xenia:2","xenia","Trusted","","","",15,false,true});
    to.import_profile(data);
    check(to.record_native_unlock("profile-id","xbox360:1","xenia","xenia:2",200)==UnlockResult::unlocked);
    check(to.history("profile-id").size()==2);
    auto bad=data;bad.sessions[0].active_seconds=99;
    bad.catalog.definitions.push_back({"xbox360:1","xenia:3","xenia","Third","","","",1,false,false});
    bad.unlocks.push_back({"xbox360:1","xenia:3","Third","","",300,1});
    reject([&]{to.import_profile(bad);});
    check(to.history("profile-id").size()==2&&to.games("profile-id")[0].total==2);
    bad=data;bad.catalog.definitions[0].native_event=true;reject([&]{to.import_profile(bad);});
    bad=data;bad.sessions[0].profile_id="other";reject([&]{to.import_profile(bad);});
    reject([&]{std::istringstream broken(bytes.substr(0,bytes.size()-1));read_profile(broken);});
    reject([&]{std::istringstream broken(bytes+"junk");read_profile(broken);});
    check(from.export_profile("other").unlocks.empty());
    std::cout<<"profile tests passed\n";
}
