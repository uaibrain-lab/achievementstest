// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "arara/achievements/ps2.hpp"
#include <atomic>
#include <array>
#include <condition_variable>
#include <future>
#include <thread>
namespace arara::achievements {
// One PS2 session, using the universal service's existing Store/SessionService.
// The owner keeps this alive until native release; preparation and destruction
// may block and belong on the host I/O worker, not the render or guest thread.
enum class Ps2Phase { running, paused, stopping, released, faulted };
class Ps2SessionWorker {
public:
    Ps2SessionWorker(Store& store,SessionService& service,std::string profile,
        std::string title,std::string hash,std::uint32_t crc,std::vector<LocalPs2Rule> rules,
        std::string session_id,std::int64_t timestamp);
    ~Ps2SessionWorker();
    Ps2SessionWorker(const Ps2SessionWorker&)=delete;
    Ps2SessionWorker& operator=(const Ps2SessionWorker&)=delete;
    const Ps2MemoryBinding& binding() const {return binding_;}
    static void receive(void*,std::uint64_t,const std::uint32_t*,std::uint32_t) noexcept;
    // Nonblocking with respect to persistence; queue is fixed-size, no allocation.
    void post(Ps2Phase phase) noexcept;
    bool sampling() const noexcept {return sampling_.load();}
    bool awaiting_match() const noexcept {return awaiting_match_.load();}
    void join(){if(worker_.joinable())worker_.join();}
    bool finished() const noexcept {return finished_.load();}
    bool failed() const noexcept {return failed_.load();}
private:
    void run(std::promise<Ps2MemoryBinding>,std::string,std::int64_t) noexcept;
    Ps2RuleAdapter adapter_;
    Ps2MemoryBinding binding_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::array<Ps2Phase,64> pending_{};
    std::size_t head_=0,size_=0;
    bool terminal_=false;
    std::atomic<bool> finished_{false},failed_{false},sampling_{false},awaiting_match_{false},matched_frame_{false};
    std::thread worker_;
};
}
