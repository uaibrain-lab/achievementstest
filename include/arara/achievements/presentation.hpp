#pragma once
#include "arara/achievements/session.hpp"
#include <chrono>
#include <deque>
namespace arara::achievements {
enum class RecapSlide { overview,favorite,ranking,platforms,milestones };
class RecapPage {
public:
    void replace(Recap recap);
    bool next();
    bool previous();
    RecapSlide slide()const{return slides_[index_];}
    std::size_t index()const{return index_;}
    std::size_t count()const{return slides_.size();}
    const Recap& data()const{return data_;}
private:
    Recap data_;
    std::vector<RecapSlide> slides_{RecapSlide::overview};
    std::size_t index_=0;
};
enum class ToastCue { none, normal, platinum };
struct ToastSettings {bool enabled=true,sound=true,reduced_motion=false;};
struct ToastFrame {
    std::optional<Notification> award;
    std::uint64_t additional=0;
    float opacity=0,offset=0;
    ToastCue cue=ToastCue::none;
};
// UI-thread-only presentation queue; no database access or controller capture.
class ToastPresenter {
public:
    using Clock=std::chrono::steady_clock;
    void configure(ToastSettings settings);
    void select_profile(std::string profile);
    void append(NotificationBatch batch);
    ToastFrame frame(Clock::time_point now);
private:
    ToastSettings settings_;
    std::string profile_;
    std::deque<Notification> queue_;
    std::optional<Notification> active_;
    std::uint64_t omitted_=0,summary_=0;
    Clock::time_point started_{};
    bool showing_=false;
    void clear();
};
}
