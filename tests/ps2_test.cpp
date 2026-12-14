#include "arara/achievements/ps2.hpp"
#include "arara/achievements/ps2_worker.hpp"
#include <chrono>
#include <thread>
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
void check(bool b){if(!b)throw std::runtime_error("PS2 rule fixture failed");}
int main(){
    Store db(":memory:");db.create_profile("p","Player");db.create_profile("q","Other");
    SessionService service(db);
    const std::string hash(32,'a');
    db.upsert_game({"ps2:ra:42","ps2","Fixture",""});
    db.add_alias({"ps2","ra-hash",hash,"ps2:ra:42"});
    db.upsert_definition({"ps2:ra:42","ra:1","retroachievements","Metadata","","","",5,false,false});
    LocalPs2Rule rule{"own-1","Local trophy","Fixture only",5,false,2,{
        {16,1,3,Compare::equal},{20,2,100,Compare::at_least}}};
    Ps2RuleAdapter a(db,service,"p","Fixture",hash,0x12345678,{rule});
    auto binding=a.begin("s1",100);
    check(a.game_id()=="ps2:ra:42"&&binding.addresses.size()==2);
    auto sample=[&](std::uint64_t epoch,std::uint32_t x,std::uint32_t y){
        std::uint32_t values[]={x,y};Ps2RuleAdapter::receive(&a,epoch,values,2);
    };
    sample(1,3,100);sample(1,3,100);check(a.drain()==0); // no initial false
    sample(1,0,100);sample(1,3,100);check(a.drain()==0);
    sample(2,3,100);sample(2,3,100);check(a.drain()==0); // identity reset
    sample(2,3,99);sample(2,3,100);sample(2,3,100);
    check(a.drain()==1&&db.history("p").size()==1&&db.history("q").empty());
    check(db.record_native_unlock("p",a.game_id(),"retroachievements","ra:1",101)==UnlockResult::unsupported);
    sample(2,0,0);sample(2,3,100);sample(2,3,100);
    check(a.drain()==0&&service.take_notifications("p").entries.size()==1);
    a.finish();
    // Preparation happens in the worker; paused boot must not award.
    Ps2SessionWorker worker(db,service,"q","Fixture",hash,0x12345678,{rule},"s2",200);
    auto sample_worker=[&](std::uint32_t x,std::uint32_t y){
        std::uint32_t values[]={x,y};Ps2SessionWorker::receive(&worker,10,values,2);
    };
    auto await=[&](auto predicate){
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(!predicate()&&std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        check(predicate());
    };
    sample_worker(0,0);sample_worker(3,100);sample_worker(3,100);
    check(!worker.sampling()&&db.history("q").empty());
    worker.post(Ps2Phase::running);await([&]{return worker.awaiting_match();});
    sample_worker(3,100);await([&]{return worker.sampling();});
    sample_worker(3,100);sample_worker(3,100);
    check(db.history("q").empty());
    sample_worker(0,0);sample_worker(3,100);sample_worker(3,100);
    worker.post(Ps2Phase::paused);check(!worker.sampling());
    await([&]{return db.history("q").size()==1;});
    sample_worker(0,0);sample_worker(3,100);sample_worker(3,100);
    worker.post(Ps2Phase::running);await([&]{return worker.sampling();});
    worker.post(Ps2Phase::stopping);worker.post(Ps2Phase::released);
    await([&]{return worker.finished();});check(!worker.failed());
    check(db.history("p").size()==1&&db.history("q").size()==1);
    // A failed native release must stop accepting samples, even if the callback
    // context remains alive until process exit.
    Ps2SessionWorker failed(db,service,"q","Fixture",hash,0x12345678,{rule},"s3",300);
    failed.post(Ps2Phase::running);await([&]{return failed.awaiting_match();});
    std::uint32_t matched[]={0,0};Ps2SessionWorker::receive(&failed,11,matched,2);
    await([&]{return failed.sampling();});
    failed.post(Ps2Phase::faulted);check(!failed.sampling());
    await([&]{return failed.finished();});check(failed.failed());
    auto bad=rule;bad.all[0].address=32*1024*1024;
    bool rejected=false;try{Ps2RuleAdapter b(db,service,"p","Fixture",hash,1,{bad});}catch(const std::invalid_argument&){rejected=true;}
    check(rejected);
    std::cout<<"PS2 offline rule fixture passed\n";
}
