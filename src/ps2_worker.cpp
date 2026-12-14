// SPDX-License-Identifier: GPL-3.0-or-later
#include "arara/achievements/ps2_worker.hpp"
#include <chrono>
#include <stdexcept>
namespace arara::achievements {
Ps2SessionWorker::Ps2SessionWorker(Store& store,SessionService& service,std::string profile,
    std::string title,std::string hash,std::uint32_t crc,std::vector<LocalPs2Rule> rules,
    std::string sid,std::int64_t at):
    adapter_(store,service,std::move(profile),std::move(title),std::move(hash),crc,std::move(rules)){
    std::promise<Ps2MemoryBinding> ready;auto result=ready.get_future();
    worker_=std::thread(&Ps2SessionWorker::run,this,std::move(ready),std::move(sid),at);
    try{binding_=result.get();}catch(...){worker_.join();throw;}
}
Ps2SessionWorker::~Ps2SessionWorker(){
    post(Ps2Phase::released);
    join();
}
void Ps2SessionWorker::receive(void* ctx,std::uint64_t epoch,const std::uint32_t* values,std::uint32_t count) noexcept{
    if(!ctx)return;
    auto& self=*static_cast<Ps2SessionWorker*>(ctx);
    if(self.finished_.load()||self.failed_.load()||!values||count!=self.binding_.addresses.size())return;
    if(self.sampling_.load())Ps2RuleAdapter::receive(&self.adapter_,epoch,values,count);
    else if(self.awaiting_match_.load()){
        // Only the exact ELF-matched native callback can open a play session.
        self.matched_frame_.store(true);self.wake_.notify_one();
    }
}
void Ps2SessionWorker::post(Ps2Phase phase) noexcept{
    try{
        std::lock_guard<std::mutex> lock(mutex_);
        if(terminal_||finished_.load())return;
        if(phase!=Ps2Phase::running){sampling_.store(false);awaiting_match_.store(false);matched_frame_.store(false);}
        if(phase==Ps2Phase::faulted)failed_.store(true);
        const bool end=phase==Ps2Phase::released||phase==Ps2Phase::faulted;
        if(size_&&pending_[(head_+size_-1)%pending_.size()]==phase)return;
        if(size_==pending_.size()){
            // Never silently lose lifecycle edges and keep awarding. Fail closed.
            sampling_.store(false);failed_.store(true);terminal_=true;head_=0;size_=1;pending_[0]=Ps2Phase::faulted;
        }else{
            pending_[(head_+size_)%pending_.size()]=phase;++size_;
            if(end)terminal_=true;
        }
        wake_.notify_one();
    }catch(...){failed_.store(true);}
}
void Ps2SessionWorker::run(std::promise<Ps2MemoryBinding> ready,std::string sid,std::int64_t at) noexcept{
    bool published=false;
    try{
        ready.set_value(adapter_.binding());published=true;
        bool done=false,running=false,started=false;
        using namespace std::chrono;
        auto next=steady_clock::now()+seconds(1);
        while(!done){
            Ps2Phase phase=Ps2Phase::paused;bool have=false;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                wake_.wait_until(lock,next,[&]{return size_!=0||matched_frame_.load();});
                if(size_){phase=pending_[head_];head_=(head_+1)%pending_.size();--size_;have=true;}
            }
            if(have){
                switch(phase){
                case Ps2Phase::running:{
                    if(started)adapter_.resume();running=true;
                    std::lock_guard<std::mutex> lock(mutex_);
                    if(!size_&&!terminal_&&!failed_.load()){
                        if(started)sampling_.store(true);else awaiting_match_.store(true);
                    }
                    break;
                }
                case Ps2Phase::paused:
                case Ps2Phase::stopping:adapter_.pause();running=false;break;
                case Ps2Phase::faulted:failed_.store(true);[[fallthrough]];
                case Ps2Phase::released:adapter_.finish();done=true;break;
                }
            }
            if(matched_frame_.exchange(false)&&running&&!started&&!done&&awaiting_match_.exchange(false)){
                // The engine supplied a matched frame, not merely a boot-accepted status.
                adapter_.begin(sid,at,false);started=true;
                std::lock_guard<std::mutex> lock(mutex_);
                if(!size_&&!terminal_&&!failed_.load())sampling_.store(true);
            }
            const auto now=steady_clock::now();
            if(!done&&now>=next){
                // Drain awards frequently; SessionService persists its own time checkpoint cadence.
                if(running&&started)adapter_.checkpoint();
                next=now+seconds(1);
            }
        }
    }catch(...){
        failed_.store(true);
        const auto error=std::current_exception();
        if(!published){try{ready.set_exception(error);}catch(...){}}
        // Do not leave a live session on normal error paths. A persistent DB
        // error remains recoverable by the existing startup recovery policy.
        try{adapter_.finish();}catch(...){}
    }
    sampling_.store(false);awaiting_match_.store(false);
    finished_.store(true);
}
}
