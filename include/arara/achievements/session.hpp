#pragma once
#include "arara/achievements/store.hpp"
#include <chrono>
#include <functional>
#include <mutex>
#include <deque>
namespace arara::achievements {
using SessionToken = std::uint64_t;
enum class EventResult { unlocked, duplicate, unsupported, inactive };
struct Notification {
    std::string profile_id;
    Unlock achievement;
};
struct NotificationBatch {
    std::vector<Notification> entries;
    std::uint64_t omitted = 0;
};
// Host owns one long-lived service. Calls must execute on an I/O worker,
// not a render/audio/emulation callback thread. Tokens are process-local.
class SessionService {
public:
    using Clock = std::chrono::steady_clock;
    using Now = std::function<Clock::time_point()>;
    explicit SessionService(Store& store,Now now = []{return Clock::now();});
    SessionToken start(std::string session_id,std::string profile,std::string game,
                       std::string source,std::int64_t started_at,
                       std::optional<NativeIdentity> native=std::nullopt,bool observed_clock=false);
    // Trusted host supplies monotonic cumulative active time from guest ticks.
    // This never changes unlock admission or the guest pause state.
    bool observe_elapsed(SessionToken token,std::chrono::milliseconds elapsed);
    // Call from the serial worker at least every 15s while the guest runs.
    // Time gaps beyond 30s are discarded rather than counting suspension.
    bool checkpoint(SessionToken token);
    bool pause(SessionToken token);
    bool resume(SessionToken token);
    // Freezes time on first attempt. If persistence throws, retry the same token.
    bool finish(SessionToken token);
    EventResult unlock(SessionToken token,const std::string& id,std::int64_t unix_seconds);
    bool counter(SessionToken token,const std::string& id,std::int64_t current,std::int64_t target);
    NotificationBatch take_notifications(const std::string& visible_profile);
private:
    struct Active {
        SessionToken token;
        PlayedSession session;
        std::string source;
        Clock::time_point since;
        Clock::duration elapsed{};
        bool paused=false,closing=false,observed_clock=false;
        std::int64_t persisted_seconds=0;
    };
    bool matches(SessionToken token) const;
    void accumulate(Active& a);
    void persist(Active& a);
    Store& store_;
    Now now_;
    std::mutex mutex_;
    std::optional<Active> active_;
    SessionToken generation_=0;
    std::deque<Notification> notifications_;
    std::string notification_profile_;
    std::uint64_t omitted_=0;
};
}
