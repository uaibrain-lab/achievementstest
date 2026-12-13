#include "arara/achievements/presentation.hpp"
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
using namespace std::chrono;
void check(bool b){if(!b)throw std::runtime_error("presentation fixture failed");}
int main(){
    Store db(":memory:");db.create_profile("p","Player");db.create_profile("q","Other");
    db.upsert_game({"xbox360:a","xbox360","A",""});
    db.upsert_game({"ps4:b","ps4","B",""});
    db.upsert_definition({"ps4:b","t","ps4-native","Platinum","","","platinum",0,false,true});
    db.record_session({"s1","p","xbox360:a",100,3600});
    db.record_session({"s2","p","ps4:b",200,7200});
    db.record_session({"s3","p","xbox360:a",300,1800});
    db.record_session({"s4","q","xbox360:a",300,10000});
    db.record_native_unlock("p","ps4:b","ps4-native","t",400);
    auto r=db.recap("p");check(r.seconds==12600&&r.sessions==3&&r.games_played==2&&r.platinum==1&&r.earned==1);
    check(r.top_games[0].id=="ps4:b"&&r.platforms[0].platform=="ps4"&&r.longest_session==7200);
    check(r.first_unlock&&r.last_unlock&&r.first_played==100);
    RecapPage page;page.replace(r);check(page.count()==5&&page.next()&&page.slide()==RecapSlide::favorite);
    ToastPresenter toast;toast.select_profile("p");
    Notification n{"p",*r.first_unlock};toast.append({{n},2});
    auto t=ToastPresenter::Clock::time_point{};
    auto frame=toast.frame(t);check(frame.award&&frame.cue==ToastCue::platinum);
    frame=toast.frame(t+seconds(1));check(frame.opacity==1&&frame.cue==ToastCue::none);
    frame=toast.frame(t+seconds(6));check(frame.additional==2&&!frame.award);
    toast.select_profile("q");check(!toast.frame(t+seconds(7)).award);
    toast.configure({false,true,false});toast.append({{n},0});check(!toast.frame(t+seconds(8)).award);
    std::cout<<"recap and toast fixtures passed\n";
}
