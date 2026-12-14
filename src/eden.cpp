#include "arara/achievements/eden.hpp"
#include <algorithm>
#include <chrono>
#include <set>
#include <stdexcept>
#include <utility>
namespace arara::achievements {
namespace {
std::string hex_title(std::uint64_t n){
    std::string s(16,'0');const char* digits="0123456789ABCDEF";
    for(int i=15;i>=0;--i){s[i]=digits[n&15];n>>=4;}return s;
}
// The observer ABI carries the two little-endian u64 words of the
// 16 native UUID bytes (SaveDataAttribute::user_id). Store uses the
// same byte-order hex as Common::UUID::RawString(), not numeric u128 hex.
std::string uid_hex(std::uint64_t user0,std::uint64_t user1){
    const char* digits="0123456789abcdef";std::string out;
    out.reserve(32);
    for(auto word:{user0,user1})for(unsigned i=0;i<8;++i){
        const auto byte=(word>>(8*i))&255u;
        out.push_back(digits[byte>>4]);out.push_back(digits[byte&15]);
    }
    return out;
}
bool valid_build(const std::string& s){
    if(s.size()!=64)return false;
    for(char c:s)if(!((c>='a'&&c<='f')||(c>='0'&&c<='9')))return false;
    return true;
}
bool leaf(const std::string& s){
    return !s.empty()&&s.size()<=128&&s!="."&&s!=".."&&
        s.find_first_of("/\\:")==std::string::npos&&s.find('\0')==std::string::npos;
}
std::int64_t now(){
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
std::string rule_id(const EdenSaveBinding& b,const EdenSaveRule& r){
    return "arara-eden:"+b.build_id+":"+r.id;
}
}
EdenSaveAdapter::EdenSaveAdapter(Store& s,SessionService& v,std::string p,std::string title,
    EdenSaveBinding binding,std::vector<EdenSaveRule> rules)
    :store_(s),service_(v),profile_(std::move(p)),title_(std::move(title)),
     game_("switch:"+hex_title(binding.program)),binding_(std::move(binding)),rules_(std::move(rules)){
    if(profile_.empty()||title_.empty()||!binding_.program||(!binding_.user0&&!binding_.user1)||
       !valid_build(binding_.build_id)||!leaf(binding_.leaf)||!binding_.file_size||
       binding_.file_size>16u*1024u*1024u||!binding_.reads.empty()||rules_.empty()||rules_.size()>128)
        throw std::invalid_argument("invalid Eden binding");
    std::set<std::string> ids;
    for(const auto& r:rules_){
        if(r.id.empty()||r.id.size()>128||r.id.find('\0')!=std::string::npos||
           !ids.insert(r.id).second||r.title.empty()||r.all.empty()||r.all.size()>8)
            throw std::invalid_argument("invalid Eden rule");
        State st;
        for(auto c:r.all){
            if((c.width!=1&&c.width!=2&&c.width!=4)||std::uint64_t(c.offset)+c.width>binding_.file_size)
                throw std::invalid_argument("invalid save field");
            auto max=c.width==4?0xffffffffu:((1u<<(c.width*8))-1);
            if(!c.mask||(c.mask&~max)||(c.value&~c.mask))throw std::invalid_argument("invalid mask");
            std::size_t i=0;
            for(;i<binding_.reads.size();++i)if(binding_.reads[i].offset==c.offset&&binding_.reads[i].width==c.width)break;
            if(i==binding_.reads.size()){
                if(i>=128)throw std::invalid_argument("too many fields");
                binding_.reads.push_back({c.offset,c.width});
            }
            st.indices.push_back(i);
        }
        states_.push_back(std::move(st));
    }
}
EdenSaveBinding EdenSaveAdapter::begin(const std::string& sid,std::int64_t at){
    if(token_)throw std::logic_error("Eden session already active");
    store_.upsert_game({game_,"switch",title_,""});
    store_.add_alias({"switch","native-title",hex_title(binding_.program),game_});
    for(const auto& r:rules_)
        store_.upsert_definition({game_,rule_id(binding_,r),"switch-native",r.title,r.description,"","",0,r.secret,true});
    auto history=store_.history(profile_);
    token_=service_.start(sid,profile_,game_,"switch-native",at,
        NativeIdentity{"switch",uid_hex(binding_.user0,binding_.user1)});
    std::lock_guard<std::mutex> guard(mutex_);
    for(std::size_t i=0;i<states_.size();++i){
        auto& st=states_[i];st.baseline=false;st.matched=false;
        auto id=rule_id(binding_,rules_[i]);
        st.queued=std::any_of(history.begin(),history.end(),[&](const Unlock& u){return u.game_id==game_&&u.achievement_id==id;});
    }
    epoch_.reset();accepting_=true;return binding_;
}
void EdenSaveAdapter::invalidate(){
    std::lock_guard<std::mutex> guard(mutex_);
    // Do not award a preexisting state after restore/import. The next valid
    // observation only establishes baseline, not a transition.
    for(auto& st:states_)st.baseline=false;
    epoch_.reset();
}
void EdenSaveAdapter::receive(void* ctx,std::uint64_t epoch,std::uint32_t kind,
    const std::uint32_t* values,std::uint32_t count) noexcept{
    if(!ctx)return;
    try{
        auto& a=*static_cast<EdenSaveAdapter*>(ctx);
        std::lock_guard<std::mutex> guard(a.mutex_);
        if(!a.accepting_)return;
        if(!a.epoch_||*a.epoch_!=epoch){
            a.epoch_=epoch;for(auto& st:a.states_)st.baseline=false;
        }
        if((kind!=1&&kind!=2)||!values||count!=a.binding_.reads.size()){
            for(auto& st:a.states_)st.baseline=false;
            return;
        }
        for(std::size_t i=0;i<a.rules_.size();++i){
            auto& st=a.states_[i];const auto& r=a.rules_[i];
            if(st.queued)continue;
            bool matches=true;
            for(std::size_t j=0;j<r.all.size();++j){
                auto p=r.all[j];if((values[st.indices[j]]&p.mask)!=p.value){matches=false;break;}
            }
            if(kind==1||!st.baseline){st.baseline=true;st.matched=matches;continue;}
            if(!st.matched&&matches){
                auto at=now();if(at<=0)continue;
                a.queue_.push_back({i,at});st.queued=true;
            }
            st.matched=matches;
        }
    }catch(...){/* do not unwind into guest FS */}
}
std::size_t EdenSaveAdapter::drain(){
    if(!token_)throw std::logic_error("no Eden session");
    std::size_t n=0;
    for(;;){
        Award a;
        {std::lock_guard<std::mutex> guard(mutex_);if(queue_.empty())return n;a=queue_.front();}
        auto r=service_.unlock(token_,rule_id(binding_,rules_[a.rule]),a.timestamp);
        if(r!=EventResult::unlocked&&r!=EventResult::duplicate)throw std::runtime_error("Eden save award rejected");
        {std::lock_guard<std::mutex> guard(mutex_);queue_.pop_front();}
        ++n;
    }
}
void EdenSaveAdapter::pause(){
    if(!token_||paused_)return;
    {std::lock_guard<std::mutex> lock(mutex_);accepting_=false;}
    drain();
    if(!service_.pause(token_))throw std::runtime_error("Eden session pause rejected");
    paused_=true;
}
void EdenSaveAdapter::resume(){
    if(!token_||!paused_)return;
    if(!service_.resume(token_))throw std::runtime_error("Eden session resume rejected");
    paused_=false;
    std::lock_guard<std::mutex> lock(mutex_);
    // The first observation after resume/restore establishes baseline.
    epoch_.reset();for(auto& st:states_)st.baseline=false;
    accepting_=true;
}
void EdenSaveAdapter::checkpoint(){
    if(!token_)return;
    if(!paused_)drain();
    if(!service_.checkpoint(token_))throw std::runtime_error("Eden checkpoint rejected");
}
void EdenSaveAdapter::finish(){
    if(!token_)return;
    {std::lock_guard<std::mutex> guard(mutex_);accepting_=false;}
    drain();
    if(!service_.finish(token_))throw std::runtime_error("Eden session finish rejected");
    token_=0;paused_=false;
}
}
