#include "arara/achievements/xenia.hpp"
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
void check(bool ok){if(!ok)throw std::runtime_error("Xenia adapter test failed");}
int main(){
    Store db(":memory:");db.create_profile("p","Player");db.create_profile("other","Other");
    SessionService::Clock::time_point now{};
    SessionService service(db,[&]{return now;});
    XeniaAdapter adapter(db,service,"p",0x1234ABCD,42);
    auto emit=[&](uint32_t kind,uint64_t user,uint32_t title,uint32_t id){
        return XeniaAdapter::receive(&adapter,kind,user,title,id,10,1,"Game","Achievement","Description",nullptr,0);
    };
    adapter.begin("session-id","Game",100);
    check(emit(1,0,0x1234ABCD,1)==1);
    check(emit(2,99,0x1234ABCD,1)==0);
    check(emit(2,42,0x1234ABCE,1)==0);
    check(emit(2,42,0x1234ABCD,1)==1);
    check(emit(2,42,0x1234ABCD,1)==1);
    check(emit(1,0,0x1234ABCD,2)==1);
    check(db.history("p").empty());
    check(adapter.drain()==4&&db.history("p").size()==1&&db.history("other").empty());
    check(db.resolve_game("xbox360","native-title","1234ABCD")=="xbox360:1234ABCD");
    check(service.take_notifications("p").entries.size()==1);
    now+=std::chrono::seconds(20);adapter.checkpoint();
    check(emit(2,42,0x1234ABCD,2)==1);
    adapter.pause();adapter.pause(); // drain prior to suspend
    check(db.history("p").size()==2);
    check(emit(2,42,0x1234ABCD,2)==0);
    now+=std::chrono::hours(2);adapter.checkpoint();
    adapter.resume();adapter.resume();
    check(emit(2,42,0x1234ABCD,2)==1); // permanent duplicate
    now+=std::chrono::seconds(10);adapter.finish();
    check(emit(2,42,0x1234ABCD,2)==0);
    check(db.games("p")[0].total==2&&db.games("p")[0].earned==2);
    check(db.recap("p").seconds==30&&service.take_notifications("p").entries.size()==1);
    check(db.history("p")[0].points==10);
    std::cout<<"Xenia adapter fixture passed\n";
}
