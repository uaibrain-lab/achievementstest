#include "arara/achievements/session.hpp"
#include <stdexcept>
#include <limits>
#include <utility>
namespace arara::achievements {
namespace {
constexpr std::size_t queue_limit=64;
constexpr auto max_duration=std::chrono::hours(24*365);
void validate(const std::string& id){
    if(id.empty()||id.size()>512||id.find('\0')!=std::string::npos)throw std::invalid_argument("invalid session identity");
}
}
SessionService::SessionService(Store& store,Now now):store_(store),now_(std::move(now)){
    if(!now_)throw std::invalid_argument("missing clock");
}
bool SessionService::matches(SessionToken token) const{return active_&&active_->token==token;}
void SessionService::accumulate(Active& a){
    auto at=now_();
    if(at<a.since)throw std::runtime_error("monotonic clock moved backwards");
    auto remaining=std::chrono::duration_cast<Clock::duration>(max_duration)-a.elapsed;
    auto delta=at-a.since;
    a.elapsed+=delta>remaining?remaining:delta;
    a.since=at;
}
SessionToken SessionService::start(std::string id,std::string p,std::string g,std::string source,std::int64_t started){
    validate(id);
    if(started<=0)throw std::invalid_argument("invalid session timestamp");
    std::lock_guard<std::mutex> lock(mutex_);
    if(active_)throw std::logic_error("finish active session first");
    if(!store_.can_start_native_session(p,g,source))throw std::invalid_argument("invalid native session context");
    if(generation_==std::numeric_limits<SessionToken>::max())throw std::overflow_error("session token exhausted");
    // Never show an old profile's toast after a profile switch.
    if(notification_profile_!=p){notifications_.clear();omitted_=0;notification_profile_=p;}
    active_=Active{++generation_,{std::move(id),std::move(p),std::move(g),started,0},std::move(source),now_()};
    return generation_;
}
bool SessionService::pause(SessionToken token){
    std::lock_guard<std::mutex> lock(mutex_);
    if(!matches(token)||active_->closing)return false;
    if(!active_->paused){accumulate(*active_);active_->paused=true;}
    return true;
}
bool SessionService::resume(SessionToken token){
    std::lock_guard<std::mutex> lock(mutex_);
    if(!matches(token)||active_->closing)return false;
    if(active_->paused){active_->since=now_();active_->paused=false;}
    return true;
}
bool SessionService::finish(SessionToken token){
    std::lock_guard<std::mutex> lock(mutex_);
    if(!matches(token))return false;
    auto& a=*active_;
    if(!a.closing){
        if(!a.paused)accumulate(a);
        a.session.active_seconds=std::chrono::duration_cast<std::chrono::seconds>(a.elapsed).count();
        a.closing=true;
    }
    store_.record_session(a.session);
    active_.reset();
    return true;
}
EventResult SessionService::unlock(SessionToken token,const std::string& id,std::int64_t timestamp){
    std::lock_guard<std::mutex> lock(mutex_);
    if(!matches(token)||active_->closing||active_->paused)return EventResult::inactive;
    const auto& a=*active_;
    // Allocate the profile string before the durable commit. Notification
    // allocation failure cannot undo or repeat a stored achievement.
    Notification n{a.session.profile_id,{}};
    auto result=store_.record_native_unlock(a.session.profile_id,a.session.game_id,a.source,id,timestamp,&n.achievement);
    if(result==UnlockResult::already_unlocked)return EventResult::duplicate;
    if(result==UnlockResult::unsupported)return EventResult::unsupported;
    try{
        if(notifications_.size()>=queue_limit){notifications_.pop_front();++omitted_;}
        notifications_.push_back(std::move(n));
    }catch(const std::bad_alloc&){++omitted_;}
    return EventResult::unlocked;
}
bool SessionService::counter(SessionToken token,const std::string& id,std::int64_t current,std::int64_t target){
    std::lock_guard<std::mutex> lock(mutex_);
    if(!matches(token)||active_->closing||active_->paused)return false;
    const auto& a=*active_;
    return store_.record_native_progress(a.session.profile_id,a.session.game_id,a.source,id,current,target);
}
NotificationBatch SessionService::take_notifications(const std::string& profile){
    std::lock_guard<std::mutex> lock(mutex_);
    if(profile!=notification_profile_)return {};
    NotificationBatch batch;
    batch.entries.reserve(notifications_.size());
    for(auto& n:notifications_)batch.entries.push_back(std::move(n));
    notifications_.clear();batch.omitted=omitted_;omitted_=0;
    return batch;
}
}
