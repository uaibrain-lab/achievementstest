#include "arara/achievements/playstation.hpp"
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
void check(bool b){if(!b)throw std::runtime_error("PS4 trophy adapter fixture failed");}
int main(){
    Store db(":memory:");db.create_profile("p","Player");db.create_profile("q","Other");
    SessionService::Clock::time_point now{};
    SessionService service(db,[&]{return now;});
    std::vector<TrophyDefinition> definitions{
        {0,"Platinum","","platinum",false,false},
        {1,"First","","bronze",false,true},
        {2,"Second","","gold",true,true},
        {3,"Optional","","silver",false,false}
    };
    Ps4TrophyAdapter a(db,service,"p","NPWR00001_00","Fixture",definitions);
    auto binding=a.begin("s1",100);
    check(binding.valid[0]==15&&binding.required[0]==6&&binding.earned[0]==0&&binding.platinum==0);
    check(Ps4TrophyAdapter::receive(&a,0,-1)==0);
    check(Ps4TrophyAdapter::receive(&a,1,-1)==1);
    check(a.drain()==1&&db.history("p").size()==1);
    check(Ps4TrophyAdapter::receive(&a,2,0)==1);
    now+=std::chrono::seconds(20);a.pause();a.pause();
    check(db.history("p").size()==3);
    check(Ps4TrophyAdapter::receive(&a,3,-1)==0);
    check(service.take_notifications("p").entries.size()==3);
    now+=std::chrono::hours(1);a.checkpoint();a.resume();
    now+=std::chrono::seconds(10);a.finish();
    check(db.recap("p").seconds==30);
    check(Ps4TrophyAdapter::receive(&a,3,-1)==0);
    check(db.history("q").empty());
    Ps4TrophyAdapter again(db,service,"p","NPWR00001_00","Fixture",definitions);
    binding=again.begin("s2",200);
    check(binding.earned[0]==7);
    check(Ps4TrophyAdapter::receive(&again,1,-1)==1);
    again.drain();
    check(service.take_notifications("p").entries.empty());
    again.finish();
    // Simulate a previous process dying after the last required award
    // persisted but before the platinum insert. No invented optional trophy.
    const auto g=again.game_id();
    check(db.record_native_unlock("q",g,"ps4-native","ps4-trophy:1",300)==UnlockResult::unlocked);
    check(db.record_native_unlock("q",g,"ps4-native","ps4-trophy:2",400)==UnlockResult::unlocked);
    db.select_profile("q");
    Ps4TrophyAdapter recovered(db,service,"q","NPWR00001_00","Fixture",definitions);
    auto flags=recovered.begin("recover",500);
    check(flags.earned[0]==7&&db.history("q").size()==3);
    for(const auto& u:db.history("q"))if(u.achievement_id=="ps4-trophy:0")check(u.unlocked_at==400);
    check(service.take_notifications("q").entries.size()==1);
    recovered.finish();
    flags=recovered.begin("recover-again",600);
    check(flags.earned[0]==7&&service.take_notifications("q").entries.empty());
    recovered.finish();
    // A premature native hint does not block the queue. The missing hint
    // on the actual final prerequisite is recovered from verified history.
    db.create_and_select_profile("r","Third");
    Ps4TrophyAdapter hints(db,service,"r","NPWR00001_00","Fixture",definitions);
    hints.begin("hints",700);
    check(Ps4TrophyAdapter::receive(&hints,1,0)==1);
    check(hints.drain()==1&&db.history("r").size()==1);
    check(Ps4TrophyAdapter::receive(&hints,3,-1)==1);
    check(Ps4TrophyAdapter::receive(&hints,2,-1)==1);
    check(hints.drain()==2&&db.history("r").size()==4);
    hints.finish();
    std::cout<<"PS4 trophy adapter fixture passed\n";
}
