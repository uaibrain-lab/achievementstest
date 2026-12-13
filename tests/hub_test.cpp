#include "arara/achievements/hub.hpp"
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
void check(bool ok){if(!ok)throw std::runtime_error("hub fixture failed");}
int main(){
    Store db(":memory:");db.create_profile("p","Player");db.create_profile("q","Other");
    db.upsert_game({"xbox360:1","xbox360","Game",""});db.set_installed("xbox360:1",true);
    db.upsert_definition({"xbox360:1","xenia:1","xenia","Earned","","","",10,false,true});
    db.upsert_definition({"xbox360:1","xenia:2","xenia","Spoiler","Secret description","","",20,true,true});
    db.upsert_definition({"xbox360:1","external:3","external","Catalog","","","",5,false,false});
    db.record_native_unlock("p","xbox360:1","xenia","xenia:1",100);
    db.record_native_progress("p","xbox360:1","xenia","xenia:2",1,2);
    db.record_session({"s","p","xbox360:1",100,90});
    db.set_installed("xbox360:1",false);
    auto hub=db.hub("p");check(hub.earned==1&&hub.gamerscore==10&&hub.played_seconds==90);
    check(hub.games.size()==1&&!hub.games[0].game.installed&&hub.games[0].eligible==2&&hub.games[0].metadata_only==1);
    auto rows=db.achievement_rows("p","xbox360:1");
    check(rows.size()==3&&rows[0].earned);
    for(auto& r:rows)if(r.id=="xenia:2")check(r.hidden&&r.title.empty()&&r.description.empty()&&r.target==0);
    check(db.hub("q").games.empty()&&db.hub("q").earned==0);
    HubPage page;page.replace(hub);
    check(page.input(HubInput::confirm)==HubEffect::open_game);
    page.show_game(page.selected_game(),rows);check(page.detail()&&page.visible().size()==3);
    page.input(HubInput::right);check(page.visible().size()==1&&page.rows()[page.visible()[0]].earned);
    page.input(HubInput::right);check(page.visible().size()==1&&page.rows()[page.visible()[0]].id=="xenia:2");
    page.input(HubInput::right);check(page.visible().size()==1&&page.rows()[page.visible()[0]].id=="external:3");
    check(page.input(HubInput::back)==HubEffect::close_game&&!page.detail());
    page.input(HubInput::left);check(page.visible().empty()); // not completed
    page.replace(db.hub("q"));check(page.visible().empty()&&!page.detail());
    std::cout<<"hub tests passed\n";
}
