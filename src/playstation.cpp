#include "arara/achievements/playstation.hpp"
#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <utility>
namespace arara::achievements {
namespace {
bool bit(const std::array<std::uint32_t,4>& a,int id){
    return id>=0&&id<128&&(a[id/32]&(std::uint32_t{1}<<(id%32)));
}
void set(std::array<std::uint32_t,4>& a,int id){a[id/32]|=std::uint32_t{1}<<(id%32);}
std::int64_t now_seconds(){
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
bool valid_set(const std::string& s){
    if(s.size()!=12||s.compare(0,4,"NPWR")!=0||s[9]!='_')return false;
    for(std::size_t i=4;i<s.size();++i)if(i!=9&&(s[i]<'0'||s[i]>'9'))return false;
    return true;
}
}
Ps4TrophyAdapter::Ps4TrophyAdapter(Store& store,SessionService& service,std::string profile,
    std::string set_id,std::string title,std::vector<TrophyDefinition> definitions)
    :store_(store),service_(service),profile_(std::move(profile)),game_("ps4:"+set_id),
     title_(std::move(title)),set_(std::move(set_id)),definitions_(std::move(definitions)){
    if(profile_.empty()||title_.empty()||!valid_set(set_)||definitions_.empty()||definitions_.size()>128)
        throw std::invalid_argument("invalid trophy set");
    int platinum=-1;bool any_required=false;
    for(const auto& d:definitions_){
        if(d.id<0||d.id>=128||bit(binding_.valid,d.id)||d.title.empty())
            throw std::invalid_argument("invalid or duplicate trophy ID");
        if(d.tier!="bronze"&&d.tier!="silver"&&d.tier!="gold"&&d.tier!="platinum")
            throw std::invalid_argument("unknown trophy tier");
        set(binding_.valid,d.id);
        if(d.tier=="platinum"){
            if(platinum>=0||d.required_for_platinum)throw std::invalid_argument("invalid platinum definition");
            platinum=d.id;
        }
        if(d.required_for_platinum){set(binding_.required,d.id);any_required=true;}
    }
    if(any_required&&platinum<0)throw std::invalid_argument("missing platinum");
    // Never infer dependencies just from a trophy's presence or tier.
    if(platinum>=0&&!any_required)throw std::invalid_argument("platinum dependencies must be verified");
    binding_.platinum=platinum;
}
std::string Ps4TrophyAdapter::achievement_id(int id){return "ps4-trophy:"+std::to_string(id);}
TrophyBinding Ps4TrophyAdapter::begin(const std::string& sid,std::int64_t timestamp){
    if(token_)throw std::logic_error("already active");
    store_.upsert_game({game_,"ps4",title_,""});
    store_.add_alias({"ps4","native-set",set_,game_});
    for(const auto& d:definitions_)
        store_.upsert_definition({game_,achievement_id(d.id),"ps4-native",d.title,d.description,"",d.tier,0,d.secret,true});
    token_=service_.start(sid,profile_,game_,"ps4-native",timestamp);
    try{
        // Read after admission: a concurrent restore cannot change history
        // between building the native flags and acquiring the live session.
        auto history=store_.history(profile_);
        binding_.earned={};
        for(const auto& d:definitions_){
            auto id=achievement_id(d.id);
            if(std::any_of(history.begin(),history.end(),[&](const Unlock& u){return u.game_id==game_&&u.achievement_id==id;}))
                set(binding_.earned,d.id);
        }
        reconcile_platinum(history);
    }catch(...){
        // A failed initialization never opens callback admission. Keep the
        // token for explicit finish/recovery if persistence is unavailable.
        try{if(service_.finish(token_))token_=0;}catch(...){}
        throw;
    }
    std::lock_guard<std::mutex> lock(mutex_);accepting_=true;
    return binding_;
}
void Ps4TrophyAdapter::reconcile_platinum(const std::vector<Unlock>& history){
    if(binding_.platinum<0||bit(binding_.earned,binding_.platinum))return;
    std::int64_t completed_at=0;
    for(const auto& d:definitions_)if(d.required_for_platinum){
        const auto id=achievement_id(d.id);
        auto it=std::find_if(history.begin(),history.end(),[&](const Unlock& u){
            return u.game_id==game_&&u.achievement_id==id;
        });
        if(it==history.end())return;
        completed_at=std::max(completed_at,it->unlocked_at);
    }
    if(completed_at<=0)return;
    const auto result=service_.unlock(token_,achievement_id(binding_.platinum),completed_at);
    if(result!=EventResult::unlocked&&result!=EventResult::duplicate)
        throw std::runtime_error("platinum reconciliation rejected");
    set(binding_.earned,binding_.platinum);
}
int Ps4TrophyAdapter::receive(void* ctx,std::int32_t id,std::int32_t platinum) noexcept{
    if(!ctx)return 0;
    auto& a=*static_cast<Ps4TrophyAdapter*>(ctx);
    try{
        std::lock_guard<std::mutex> lock(a.mutex_);
        if(!a.accepting_||!bit(a.binding_.valid,id)||id==a.binding_.platinum||
           (platinum!=-1&&(platinum!=a.binding_.platinum||platinum<0))||a.queue_.size()>=128)return 0;
        auto t=now_seconds();if(t<=0)return 0;
        a.queue_.push_back({id,platinum,t});return 1;
    }catch(...){return 0;}
}
std::size_t Ps4TrophyAdapter::drain(){
    if(!token_)throw std::logic_error("no trophy session");
    std::size_t n=0;
    for(;;){
        Award a;
        {std::lock_guard<std::mutex> lock(mutex_);if(queue_.empty())return n;a=queue_.front();}
        // The ordinary award is independent of the engine's platinum hint.
        // A missing/premature hint must not poison the queue or lose a trophy.
        const auto result=service_.unlock(token_,achievement_id(a.id),a.timestamp);
        if(result!=EventResult::unlocked&&result!=EventResult::duplicate)
            throw std::runtime_error("trophy commit rejected");
        set(binding_.earned,a.id);
        if(binding_.platinum>=0&&!bit(binding_.earned,binding_.platinum)&&
           (bit(binding_.required,a.id)||a.platinum>=0))
            reconcile_platinum(store_.history(profile_));
        {std::lock_guard<std::mutex> lock(mutex_);queue_.pop_front();}
        ++n;
    }
}
void Ps4TrophyAdapter::pause(){
    if(!token_||paused_)return;
    {std::lock_guard<std::mutex> lock(mutex_);accepting_=false;}
    drain();
    if(!service_.pause(token_))throw std::runtime_error("PS4 session pause rejected");
    paused_=true;
}
void Ps4TrophyAdapter::resume(){
    if(!token_||!paused_)return;
    if(!service_.resume(token_))throw std::runtime_error("PS4 session resume rejected");
    paused_=false;
    std::lock_guard<std::mutex> lock(mutex_);
    accepting_=true;
}
void Ps4TrophyAdapter::checkpoint(){
    if(!token_)return;
    if(!paused_)drain();
    if(!service_.checkpoint(token_))throw std::runtime_error("PS4 checkpoint rejected");
}
void Ps4TrophyAdapter::finish(){
    if(!token_)return;
    {std::lock_guard<std::mutex> lock(mutex_);accepting_=false;}
    drain();
    if(!service_.finish(token_))throw std::runtime_error("trophy session finish rejected");
    token_=0;paused_=false;
}
}
