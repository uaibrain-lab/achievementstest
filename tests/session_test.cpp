#include "arara/achievements/session.hpp"
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
using namespace std::chrono;
void check(bool b){if(!b)throw std::runtime_error("session test failed");}
int main(){
    Store db(":memory:");db.create_profile("a","Alice");db.create_profile("b","Bob");
    db.upsert_game({"xbox360:1","xbox360","Game",""});
    db.upsert_definition({"xbox360:1","xenia:1","xenia","One","","","",10,false,true});
    db.upsert_definition({"xbox360:1","xenia:2","xenia","Two","","","",20,false,true});
    db.upsert_definition({"xbox360:1","external:3","external","Metadata","","","",5,false,false});
    SessionService::Clock::time_point now{};
    SessionService service(db,[&]{return now;});
    auto a=service.start("uuid1","a","xbox360:1","xenia",100);
    check(service.counter(a,"xenia:1",3,10));
    check(service.counter(a,"xenia:1",1,10));
    check(db.progress("a","xbox360:1")[0].current==3);
    check(!service.counter(a,"xenia:1",4,20));
    check(!service.counter(a,"external:3",1,1));
    check(service.counter(a,"xenia:1",10,10));
    check(db.history("a").empty());
    check(service.unlock(a,"xenia:1",101)==EventResult::unlocked);
    check(service.unlock(a,"xenia:1",102)==EventResult::duplicate);
    check(db.progress("a","xbox360:1").empty());
    check(service.unlock(a,"external:3",103)==EventResult::unsupported);
    check(service.take_notifications("b").entries.empty());
    auto toast=service.take_notifications("a");
    check(toast.entries.size()==1&&toast.entries[0].achievement.title=="One"&&toast.entries[0].profile_id=="a");
    now+=seconds(20);check(service.pause(a));
    now+=seconds(50);check(service.unlock(a,"xenia:2",150)==EventResult::inactive);
    check(service.resume(a));now+=seconds(10);
    check(service.unlock(a,"xenia:2",180)==EventResult::unlocked);
    check(service.finish(a));
    check(db.games("a")[0].played_seconds==30);
    auto b=service.start("uuid2","b","xbox360:1","xenia",200);
    check(b!=a&&service.unlock(a,"xenia:1",201)==EventResult::inactive);
    check(service.take_notifications("a").entries.empty());
    check(service.unlock(b,"xenia:1",202)==EventResult::unlocked);
    check(service.take_notifications("b").entries.size()==1);
    check(service.finish(b)&&!service.finish(b));
    check(db.history("a").size()==2&&db.history("b").size()==1);
    // Burst queue is bounded without losing any persistent unlocks.
    auto c=service.start("uuid3","b","xbox360:1","xenia",300);
    for(int i=0;i<70;++i){
        auto id="burst:"+std::to_string(i);
        db.upsert_definition({"xbox360:1",id,"xenia","Burst","","","",1,false,true});
        check(service.unlock(c,id,301+i)==EventResult::unlocked);
    }
    auto burst=service.take_notifications("b");
    check(burst.entries.size()==64&&burst.omitted==6&&db.history("b").size()==71);
    check(service.finish(c));
    std::cout<<"session and event tests passed\n";
}
