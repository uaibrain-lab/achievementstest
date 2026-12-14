#include "arara/achievements/eden.hpp"
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
void check(bool b){if(!b)throw std::runtime_error("Eden rule fixture failed");}
int main(){
    Store db(":memory:");db.create_profile("p","Player");db.create_profile("q","Other");
    SessionService::Clock::time_point now{};
    SessionService service(db,[&]{return now;});
    EdenSaveBinding b{0x0100000000001000ull,1,2,std::string(64,'a'),"fixture.dat",64,{}};
    EdenSaveRule rule{"milestone","Fixture milestone","Synthetic",false,{{4,1,1,1},{8,2,0xff,5}}};
    EdenSaveAdapter a(db,service,"p","Fixture",b,{rule});
    auto spec=a.begin("session",100);check(spec.reads.size()==2);
    auto sample=[&](std::uint64_t ep,std::uint32_t kind,std::uint32_t x,std::uint32_t y){
        std::uint32_t v[]{x,y};EdenSaveAdapter::receive(&a,ep,kind,v,2);
    };
    sample(1,1,1,5);sample(1,2,1,5);check(a.drain()==0);
    sample(1,2,0,5);a.invalidate();sample(1,2,1,5);check(a.drain()==0);
    sample(1,2,0,5);EdenSaveAdapter::receive(&a,1,0,nullptr,0);
    sample(1,2,1,5);check(a.drain()==0);
    sample(2,1,0,5);
    now+=std::chrono::seconds(20);a.pause();
    sample(2,2,1,5); // no guest observations admitted while quiesced
    now+=std::chrono::hours(1);a.checkpoint();a.resume();
    sample(2,2,1,5);check(a.drain()==0); // baseline only
    sample(2,2,0,5);sample(2,2,1,5);
    now+=std::chrono::seconds(10);a.pause(); // drain genuine transition
    check(db.history("p").size()==1&&db.history("q").empty());
    a.resume();
    sample(2,2,0,5);sample(2,2,1,5);check(a.drain()==0);
    a.finish();check(service.take_notifications("p").entries.size()==1);
    check(db.recap("p").seconds==30);
    bool rejected=false;b.leaf="../fixture";
    try{EdenSaveAdapter invalid(db,service,"p","Fixture",b,{rule});}catch(const std::invalid_argument&){rejected=true;}
    check(rejected);
    std::cout<<"Eden save observer fixture passed\n";
}
