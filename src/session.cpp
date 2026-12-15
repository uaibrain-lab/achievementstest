#include "arara/achievements/session.hpp"
#include <stdexcept>
#include <limits>
#include <utility>
namespace arara::achievements {
namespace {
constexpr std::size_t queue_limit=64;
constexpr auto max_duration=std::chrono::hours(24*365);
constexpr auto max_gap=std::chrono::seconds(30);
constexpr std::int64_t checkpoint_interval=15;
void validate(const std::string& id){
    if(id.empty()||id.size()>512||id.find('\0')!=std::string::npos)throw std::invalid_argument("invalid session identity");
}
}
SessionService::SessionService(Store& store,Now now):store_(store),now_(std::move(now)){
    if(!now_)throw std::invalid_argument("missing clock");
    // Sole long-lived service, created once at process startup.
    store_.recover_live_session();
}
bool SessionService::matches(SessionToken token) const{return active_&&active_->token==token;}
void SessionService::accumulate(Active& a){
    if(a.observed_clock)return; // Only host-confirmed active intervals count.
    auto at=now_();
    if(at<a.since)throw std::runtime_error("monotonic clock moved backwards");
    auto remaining=std::chrono::duration_cast<Clock::duration>(max_duration)-a.elapsed;
    auto delta=at-a.since;
    if(delta<=max_gap)a.elapsed+=delta>remaining?remaining:delta;
    a.since=at;
}
void SessionService::persist(Active& a){
    a.session.active_seconds=std::chrono::duration_cast<std::chrono::seconds>(a.elapsed).count();
    if(a.session.active_seconds!=a.persisted_seconds){
        store_.checkpoint_live_session(a.session);
        a.persisted_seconds=a.session.active_seconds;
    }
}
SessionToken SessionService::start(std::string id,std::string p,std::string g,std::string source,std::int64_t started,std::optional<NativeIdentity> native,bool observed_clock){
    validate(id);
    if(started<=0)throw std::invalid_argument("invalid session timestamp");
    std::lock_guard<std::mutex> lock(mutex_);
    if(active_)throw std::logic_error("finish active session first");
    if(!source.empty()&&!store_.can_start_native_session(p,g,source))throw std::invalid_argument("invalid native session context");
    if(generation_==std::numeric_limits<SessionToken>::max())throw std::overflow_error("session token exhausted");
    // Prepare the profile before admission, but do not discard notifications
    // or change their owner if the durable admission fails.
    const bool changed_profile=notification_profile_!=p;
    std::string notification_owner=changed_profile?p:std::string{};
    // Empty source is a play-time-only session, with no unlock authority.
    Active candidate{generation_+1,{std::move(id),std::move(p),std::move(g),started,0},std::move(source),now_()};
    candidate.observed_clock=observed_clock;
    store_.begin_live_session(candidate.session,native);
    if(changed_profile){
        notifications_.clear();omitted_=0;notification_profile_.swap(notification_owner);
    }
    active_=std::move(candidate);++generation_;
    return generation_;
}
bool SessionService::observe_elapsed(SessionToken token,std::chrono::milliseconds elapsed){
    std::lock_guard<std::mutex> lock(mutex_);
    if(!matches(token)||active_->closing||!active_->observed_clock||
       elapsed.count()<0||elapsed>max_duration)return false;
    auto& a=*active_;
    const auto value=std::chrono::duration_cast<Clock::duration>(elapsed);
    if(value<a.elapsed||(a.paused&&value!=a.elapsed))return false;
    a.elapsed=value;
    const auto seconds=std::chrono::duration_cast<std::chrono::seconds>(a.elapsed).count();
    if(seconds-a.persisted_seconds>=checkpoint_interval)persist(a);
    return true;
}
bool SessionService::checkpoint(SessionToken token){
    std::lock_guard<std::mutex> lock(mutex_);
    if(!matches(token)||active_->closing)return false;
    auto& a=*active_;
    if(!a.paused)accumulate(a);
    const auto seconds=std::chrono::duration_cast<std::chrono::seconds>(a.elapsed).count();
    if(seconds-a.persisted_seconds>=checkpoint_interval||a.paused)persist(a);
    return true;
}
bool SessionService::pause(SessionToken token){
    std::lock_guard<std::mutex> lock(mutex_);
    if(!matches(token)||active_->closing)return false;
    if(!active_->paused){accumulate(*active_);active_->paused=true;}
    persist(*active_);return true;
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
    store_.finish_live_session(a.session);
    active_.reset();
    return true;
}
EventResult SessionService::unlock(SessionToken token,const std::string& id,std::int64_t timestamp){
    std::lock_guard<std::mutex> lock(mutex_);
    if(!matches(token)||active_->closing||active_->paused)return EventResult::inactive;
    const auto& a=*active_;
    if(a.source.empty())return EventResult::unsupported;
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
    if(a.source.empty())return false;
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
