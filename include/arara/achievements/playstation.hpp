#pragma once
#include "arara/achievements/session.hpp"
#include <array>
#include <mutex>
#include <deque>
namespace arara::achievements {
struct TrophyDefinition {
    int id;
    std::string title, description, tier;
    bool secret=false;
    bool required_for_platinum=false;
};
struct TrophyBinding {
    std::array<std::uint32_t,4> valid{},earned{},required{};
    int platinum=-1;
};
// One verified PS4 trophy set for a single local profile. All lifecycle and
// drain calls on a serial worker. The native callback only copies award IDs.
class Ps4TrophyAdapter {
public:
    Ps4TrophyAdapter(Store&,SessionService&,std::string profile,
        std::string set_id,std::string title,std::vector<TrophyDefinition> definitions);
    TrophyBinding begin(const std::string& session_id,std::int64_t timestamp);
    static int receive(void* ctx,std::int32_t id,std::int32_t platinum) noexcept;
    std::size_t drain();
    // Serial host worker: quiesce guest callbacks before pause, then
    // resume before guest execution. Checkpoint periodically while running.
    // Accepted awards are drained before pausing; permanent history survives.
    void pause();
    void resume();
    void checkpoint();
    void finish();
    static std::string achievement_id(int id);
    std::string game_id() const{return game_;}
private:
    struct Award{int id,platinum;std::int64_t timestamp;};
    // Reconcile only from verified dependencies and durable local history.
    void reconcile_platinum(const std::vector<Unlock>& history);
    Store& store_;SessionService& service_;
    std::string profile_,game_,title_,set_;
    std::vector<TrophyDefinition> definitions_;
    TrophyBinding binding_;
    SessionToken token_=0;
    std::mutex mutex_;
    std::deque<Award> queue_;
    bool accepting_=false,paused_=false;
};
}
