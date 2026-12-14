#pragma once
#include "arara/achievements/session.hpp"
#include <mutex>
#include <deque>
namespace arara::achievements {
struct SaveField {std::uint32_t offset,width;};
struct SavePredicate {
    std::uint32_t offset,width,mask,value;
};
struct EdenSaveRule {
    std::string id,title,description;
    bool secret=false;
    std::vector<SavePredicate> all;
};
struct EdenSaveBinding {
    std::uint64_t program,user0,user1;
    std::string build_id,leaf;
    std::uint32_t file_size;
    std::vector<SaveField> reads;
};
// Only trusted, verified build-specific rules. The host must validate the
// running build and account before binding, and disable observation on imports,
// mods affecting save format, Pulse restore, or any uncertain identity.
class EdenSaveAdapter {
public:
    EdenSaveAdapter(Store&,SessionService&,std::string profile,std::string title,
        EdenSaveBinding binding,std::vector<EdenSaveRule> rules);
    EdenSaveBinding begin(const std::string& session_id,std::int64_t timestamp);
    static void receive(void*,std::uint64_t epoch,std::uint32_t kind,
        const std::uint32_t* values,std::uint32_t count) noexcept;
    void invalidate();
    std::size_t drain();
    // Serial host worker: quiesce guest callbacks before pause, then
    // resume before guest execution. Checkpoint periodically while running.
    // Accepted awards are drained before pausing; permanent history survives.
    void pause();
    void resume();
    void checkpoint();
    void finish();
    std::string game_id() const{return game_;}
private:
    struct State {std::vector<std::size_t> indices;bool baseline=false,matched=false,queued=false;};
    struct Award {std::size_t rule;std::int64_t timestamp;};
    Store& store_;SessionService& service_;
    std::string profile_,title_,game_;
    EdenSaveBinding binding_;
    std::vector<EdenSaveRule> rules_;
    std::vector<State> states_;
    std::mutex mutex_;
    std::deque<Award> queue_;
    std::optional<std::uint64_t> epoch_;
    SessionToken token_=0;
    bool accepting_=false,paused_=false;
};
}
