#pragma once
#include "arara/achievements/session.hpp"
#include <functional>
#include <memory>
namespace arara::achievements {
// Callback matches optional Xenia embedded ABI v1. Host owns this object until
// successful engine release; begin/drain/finish are serialized on one worker.
class XeniaAdapter {
public:
    using DecodeImage=std::function<std::optional<Image>(const std::vector<std::uint8_t>&)>;
    XeniaAdapter(Store&,SessionService&,std::string profile,std::uint32_t title_id,
                 std::uint64_t xuid,DecodeImage decoder={});
    ~XeniaAdapter();
    XeniaAdapter(const XeniaAdapter&)=delete;
    XeniaAdapter& operator=(const XeniaAdapter&)=delete;
    void begin(const std::string& session_id,const std::string& title,std::int64_t timestamp,bool observed_clock=false);
    void observe_elapsed(std::chrono::milliseconds elapsed);
    static int receive(void* ctx,std::uint32_t kind,std::uint64_t xuid,std::uint32_t title_id,
                       std::uint32_t id,std::uint32_t points,std::uint32_t secret,
                       const char* game_title,const char* label,const char* description,
                       const std::uint8_t* icon,std::uint32_t icon_size) noexcept;
    // Processes accepted events in order; on DB failure the current event remains
    // queued. Overflow/rejection counts are diagnostic, not silently successful.
    std::size_t drain();
    std::uint64_t dropped() const;
    // Host calls only after Xenia has stopped producing callbacks.
    // Serial host worker: quiesce guest callbacks before pause, then
    // resume before guest execution. Checkpoint periodically while running.
    // Accepted awards are drained before pausing; permanent history survives.
    void pause();
    void resume();
    void checkpoint();
    void finish();
    static std::string game_id(std::uint32_t title_id);
    static std::string achievement_id(std::uint32_t id);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
