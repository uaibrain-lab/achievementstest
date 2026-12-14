#pragma once
#include "arara/achievements/profile.hpp"
#include <mutex>
#include <string_view>
namespace arara::achievements {
enum class TransferPhase { idle, receiving, review, applying, complete, failed };
struct TransferStatus {
    TransferPhase phase=TransferPhase::idle;
    std::uint64_t serial=0,received=0,total=0;
    std::string profile_id,name,error;
    std::size_t games=0,awards=0,sessions=0,images=0,counters=0;
};
// One bounded local profile transfer. Browser can stage/cancel only; the
// trusted console coordinator alone calls approve() after displaying review.
// Store outlives this object. Host prohibits approval during gameplay.
class ProfileTransfer {
public:
    static constexpr std::uint64_t max_size=64u*1024u*1024u;
    static constexpr std::size_t max_chunk=256u*1024u;
    explicit ProfileTransfer(Store& store):store_(store){}
    std::string export_bytes(const std::string& profile);
    bool begin(std::string owner,std::uint64_t size);
    bool append(std::string_view owner,std::uint64_t offset,std::string_view bytes);
    TransferStatus status() const;
    // Never stall the UI while the last upload chunk is being parsed.
    std::optional<TransferStatus> try_status() const;
    bool reject(std::uint64_t serial);
    bool cancel(std::string_view owner);
    void disconnect();
    // serial pins the exact reviewed transfer. A retry requires new review.
    std::optional<ImportSummary> approve(std::uint64_t serial);
private:
    Store& store_;
    mutable std::mutex mutex_;
    TransferStatus state_;
    std::string owner_,bytes_;
    std::optional<ProfileSnapshot> staged_;
    void reset_locked();
};
}
