#include "arara/achievements/ps2.hpp"
#include <algorithm>
#include <chrono>
#include <set>
#include <stdexcept>
#include <utility>
namespace arara::achievements {
namespace {
bool valid_hash(const std::string& h){
    if(h.size()!=32)return false;
    for(char c:h)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    return true;
}
bool match(const MemoryCondition& c,std::uint32_t v){
    switch(c.compare){
        case Compare::equal:return v==c.value;
        case Compare::not_equal:return v!=c.value;
        case Compare::less:return v<c.value;
        case Compare::at_least:return v>=c.value;
        case Compare::masked_equal:return (v&c.mask)==c.value;
    }
    return false;
}
std::int64_t timestamp(){
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
}
Ps2RuleAdapter::Ps2RuleAdapter(Store& s,SessionService& v,std::string profile,std::string title,
    std::string hash,std::uint32_t crc,std::vector<LocalPs2Rule> rules)
    :store_(s),service_(v),profile_(std::move(profile)),title_(std::move(title)),
     binding_{std::move(hash),crc,{},{}},rules_(std::move(rules)){
    if(profile_.empty()||title_.empty()||!valid_hash(binding_.hash)||!crc||
       rules_.empty()||rules_.size()>128)throw std::invalid_argument("invalid PS2 rule set");
    std::set<std::string> ids;
    for(const auto& r:rules_){
        if(r.id.empty()||r.id.size()>128||r.id.find('\0')!=std::string::npos||
           !ids.insert(r.id).second||r.title.empty()||r.title.size()>512||
           r.points<0||!r.consecutive_frames||r.consecutive_frames>600||
           r.all.empty()||r.all.size()>8)throw std::invalid_argument("invalid PS2 rule");
        State state;
        for(const auto& c:r.all){
            if((c.width!=1&&c.width!=2&&c.width!=4)||std::uint64_t(c.address)+c.width>32u*1024u*1024u)
                throw std::invalid_argument("invalid EE RAM read");
            auto max=c.width==4?0xffffffffu:((1u<<(8*c.width))-1);
            if(c.value>max||static_cast<unsigned>(c.compare)>static_cast<unsigned>(Compare::masked_equal)||
               (c.compare==Compare::masked_equal&&(!c.mask||(c.mask&~max)||(c.value&~c.mask))))
                throw std::invalid_argument("invalid comparison");
            std::size_t i=0;
            for(;i<binding_.addresses.size();++i)
                if(binding_.addresses[i]==c.address&&binding_.widths[i]==c.width)break;
            if(i==binding_.addresses.size()){
                if(i>=512)throw std::invalid_argument("too many PS2 reads");
                binding_.addresses.push_back(c.address);binding_.widths.push_back(c.width);
            }
            state.indices.push_back(i);
        }
        states_.push_back(std::move(state));
    }
}
Ps2MemoryBinding Ps2RuleAdapter::begin(const std::string& sid,std::int64_t at,bool initially_paused){
    if(token_)throw std::logic_error("PS2 rule session already active");
    auto existing=store_.resolve_game("ps2","ra-hash",binding_.hash);
    game_=existing?*existing:"ps2:elf:"+binding_.hash;
    store_.upsert_game({game_,"ps2",title_,""});
    store_.add_alias({"ps2","ra-hash",binding_.hash,game_});
    // Scope rule IDs to exact executable revision; catalog metadata cannot
    // silently grant executable capability to a different RA definition.
    for(const auto& r:rules_)
        store_.upsert_definition({game_,"arara-ps2:"+binding_.hash+":"+r.id,"arara-ps2",
            r.title,r.description,"","",r.points,r.secret,true});
    token_=service_.start(sid,profile_,game_,"arara-ps2",at);
    if(initially_paused&&!service_.pause(token_))throw std::runtime_error("PS2 initial pause rejected");
    paused_=initially_paused;
    auto history=store_.history(profile_);
    std::lock_guard<std::mutex> lock(mutex_);
    for(std::size_t i=0;i<states_.size();++i){
        auto& st=states_[i];st.armed=false;st.consecutive=0;
        auto id="arara-ps2:"+binding_.hash+":"+rules_[i].id;
        st.queued=std::any_of(history.begin(),history.end(),[&](const Unlock& u){return u.game_id==game_&&u.achievement_id==id;});
    }
    epoch_.reset();accepting_=!paused_;return binding_;
}
void Ps2RuleAdapter::receive(void* ctx,std::uint64_t epoch,const std::uint32_t* values,std::uint32_t count) noexcept{
    if(!ctx||!values)return;
    try{
        auto& a=*static_cast<Ps2RuleAdapter*>(ctx);
        std::lock_guard<std::mutex> lock(a.mutex_);
        if(!a.accepting_||count!=a.binding_.addresses.size())return;
        if(!a.epoch_||*a.epoch_!=epoch){
            a.epoch_=epoch;
            for(auto& st:a.states_){st.armed=false;st.consecutive=0;}
        }
        for(std::size_t i=0;i<a.rules_.size();++i){
            const auto& r=a.rules_[i];auto& st=a.states_[i];
            if(st.queued)continue;
            bool all=true;
            for(std::size_t j=0;j<r.all.size();++j)
                if(!match(r.all[j],values[st.indices[j]])){all=false;break;}
            if(!all){st.armed=true;st.consecutive=0;continue;}
            if(!st.armed)continue;
            if(st.consecutive<r.consecutive_frames)++st.consecutive;
            if(st.consecutive>=r.consecutive_frames){
                auto at=timestamp();if(at<=0)continue;
                a.queue_.push_back({i,at});st.queued=true;
            }
        }
    }catch(...){/* no exception escapes the emulator callback */}
}
std::size_t Ps2RuleAdapter::drain(){
    if(!token_)throw std::logic_error("no PS2 rule session");
    std::size_t n=0;
    for(;;){
        Award a;
        {std::lock_guard<std::mutex> lock(mutex_);if(queue_.empty())return n;a=queue_.front();}
        const auto id="arara-ps2:"+binding_.hash+":"+rules_[a.rule].id;
        auto result=service_.unlock(token_,id,a.timestamp);
        if(result!=EventResult::unlocked&&result!=EventResult::duplicate)throw std::runtime_error("PS2 rule award rejected");
        {std::lock_guard<std::mutex> lock(mutex_);queue_.pop_front();}
        ++n;
    }
}
void Ps2RuleAdapter::pause(){
    if(!token_)return;
    {std::lock_guard<std::mutex> lock(mutex_);accepting_=false;}
    if(paused_)return;
    drain();
    if(!service_.pause(token_))throw std::runtime_error("PS2 session pause rejected");
    paused_=true;
}
void Ps2RuleAdapter::resume(){
    if(!token_||!paused_)return;
    if(!service_.resume(token_))throw std::runtime_error("PS2 session resume rejected");
    paused_=false;
    std::lock_guard<std::mutex> lock(mutex_);
    epoch_.reset();accepting_=true;
}
void Ps2RuleAdapter::checkpoint(){
    if(!token_)return;
    if(!paused_)drain();
    if(!service_.checkpoint(token_))throw std::runtime_error("PS2 session checkpoint rejected");
}
void Ps2RuleAdapter::finish(){
    if(!token_)return;
    {std::lock_guard<std::mutex> lock(mutex_);accepting_=false;}
    drain();
    if(!service_.finish(token_))throw std::runtime_error("PS2 session finish rejected");
    token_=0;
}
}
