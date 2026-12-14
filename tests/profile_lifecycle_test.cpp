#include "arara/achievements/store.hpp"
#include <stdexcept>
using namespace arara::achievements;
void check(bool b){if(!b)throw std::runtime_error("profile lifecycle fixture");}
template<class F>void refused(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("unexpected mutation");}
int main(){
    Store db(":memory:");
    db.create_and_select_profile("original","Player");
    db.upsert_game({"xbox360:1","xbox360","Game",""});
    db.upsert_definition({"xbox360:1","one","xenia","One","","","",10,false,true});
    check(db.record_native_unlock("original","xbox360:1","xenia","one",100)==UnlockResult::unlocked);
    db.record_session({"old","original","xbox360:1",100,120});
    db.begin_live_session({"live","original","xbox360:1",300,0});
    refused([&]{db.create_and_select_profile("new","Player");});
    refused([&]{db.select_profile("original");});
    refused([&]{db.rename_profile("original","Changed");});
    check(db.profiles().size()==1&&db.active_profile()==std::optional<std::string>{"original"});
    db.finish_live_session({"live","original","xbox360:1",300,30});
    db.create_and_select_profile("new","Player");
    check(db.active_profile()==std::optional<std::string>{"new"});
    check(db.history("new").empty()&&db.recap("new").seconds==0);
    refused([&]{db.create_and_select_profile("original","Overwrite");});
    check(db.active_profile()==std::optional<std::string>{"new"});
    db.select_profile("original");db.rename_profile("original","Renamed");
    check(db.history("original").size()==1&&db.recap("original").seconds==150);
    check(db.export_profile("original").name=="Renamed");
}
