#pragma once
#include "arara/achievements/session.hpp"
#include <mutex>
#include <deque>
namespace arara::achievements {
enum class Compare { equal, not_equal, less, at_least, masked_equal };
struct MemoryCondition {
    std::uint32_t address,width,value;
    Compare compare=Compare::equal;
    std::uint32_t mask=0xffffffffu;
};
struct LocalPs2Rule {
    std::string id,title,description;
    int points=0;
    bool secret=false;
    // All predicates must match for N successive sampled guest frames.
    // A false observation must precede the first match after identity change.
    std::uint32_t consecutive_frames=1;
    std::vector<MemoryCondition> all;
};
struct Ps2MemoryBinding {
    std::string hash;
    std::uint32_t crc;
    std::vector<std::uint32_t> addresses,widths;
};
// Trusted rule input only (independently authored or expressly licensed).
// Separate namespace from imported RA metadata; no RA rules parser/network.
class Ps2RuleAdapter {
public:
    Ps2RuleAdapter(Store&,SessionService&,std::string profile,std::string title,
        std::string hash,std::uint32_t crc,std::vector<LocalPs2Rule> rules);
    const Ps2MemoryBinding& binding() const noexcept {return binding_;}
    Ps2MemoryBinding begin(const std::string& session_id,std::int64_t timestamp,bool initially_paused=false);
    // Serial worker only: drain accepted samples before pausing; checkpoint
    // every 15s while running. Native callbacks never write to SQLite.
    void pause();
    void resume();
    void checkpoint();
    static void receive(void*,std::uint64_t epoch,const std::uint32_t* values,std::uint32_t count) noexcept;
    std::size_t drain();
    void finish();
    std::string game_id() const{return game_;}
private:
    struct State {std::vector<std::size_t> indices;std::uint32_t consecutive=0;bool armed=false,queued=false;};
    struct Award {std::size_t rule;std::int64_t timestamp;};
    Store& store_;SessionService& service_;
    std::string profile_,title_,game_;
    Ps2MemoryBinding binding_;
    std::vector<LocalPs2Rule> rules_;
    std::vector<State> states_;
    std::mutex mutex_;
    std::deque<Award> queue_;
    std::optional<std::uint64_t> epoch_;
    SessionToken token_=0;
    bool accepting_=false;
    bool paused_=false;
};
}
