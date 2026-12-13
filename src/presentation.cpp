#include "arara/achievements/presentation.hpp"
#include <algorithm>
#include <utility>
#include <limits>
namespace arara::achievements {
void RecapPage::replace(Recap data){
    data_=std::move(data);index_=0;slides_={RecapSlide::overview};
    if(!data_.top_games.empty()){slides_.push_back(RecapSlide::favorite);slides_.push_back(RecapSlide::ranking);}
    if(!data_.platforms.empty())slides_.push_back(RecapSlide::platforms);
    if(data_.earned||data_.sessions)slides_.push_back(RecapSlide::milestones);
}
bool RecapPage::next(){if(index_+1>=slides_.size())return false;++index_;return true;}
bool RecapPage::previous(){if(!index_)return false;--index_;return true;}
namespace {
void add(std::uint64_t& v,std::uint64_t n){v+=std::min(n,std::numeric_limits<std::uint64_t>::max()-v);}
}
void ToastPresenter::clear(){queue_.clear();active_.reset();showing_=false;omitted_=summary_=0;}
void ToastPresenter::configure(ToastSettings s){settings_=s;if(!s.enabled)clear();}
void ToastPresenter::select_profile(std::string p){if(p!=profile_){clear();profile_=std::move(p);}}
void ToastPresenter::append(NotificationBatch b){
    if(!settings_.enabled||profile_.empty())return;
    // Caller must discard entire delayed batches from an old profile, including omitted count.
    for(auto& n:b.entries){
        if(n.profile_id!=profile_)continue;
        if(queue_.size()>=64){add(omitted_,1);continue;}
        queue_.push_back(std::move(n));
    }
    add(omitted_,b.omitted);
}
ToastFrame ToastPresenter::frame(Clock::time_point now){
    if(!settings_.enabled||profile_.empty())return {};
    auto duration=[&](){return active_&&active_->achievement.tier=="platinum"?6.f:4.5f;};
    if(showing_&&std::chrono::duration<float>(now-started_).count()>=duration()){
        active_.reset();summary_=0;showing_=false;
    }
    ToastCue cue=ToastCue::none;
    if(!showing_){
        if(!queue_.empty()){active_=std::move(queue_.front());queue_.pop_front();
            if(settings_.sound)cue=active_->achievement.tier=="platinum"?ToastCue::platinum:ToastCue::normal;
        }else if(omitted_){summary_=omitted_;omitted_=0;}
        else return {};
        started_=now;showing_=true;
    }
    const float t=std::max(0.f,std::chrono::duration<float>(now-started_).count());
    const float opacity=settings_.reduced_motion?1.f:std::clamp(std::min(t/.25f,(duration()-t)/.35f),0.f,1.f);
    const float off=settings_.reduced_motion?0.f:24.f*(1-opacity)*(1-opacity);
    return {active_,summary_,opacity,off,cue};
}
}
