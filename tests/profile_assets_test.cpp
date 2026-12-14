#include "arara/achievements/profile.hpp"
#include <sstream>
#include <stdexcept>
using namespace arara::achievements;
void check(bool b){if(!b)throw std::runtime_error("profile assets fixture");}
template<class F>void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid backup accepted");}
int main(){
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
