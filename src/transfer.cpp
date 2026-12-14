#include "arara/achievements/transfer.hpp"
#include <sstream>
#include <limits>
#include <stdexcept>
namespace arara::achievements {
std::string ProfileTransfer::export_bytes(const std::string& p){
    std::ostringstream out(std::ios::binary);
    write_profile(out,store_.export_profile(p));
    return out.str();
}
void ProfileTransfer::reset_locked(){
    auto serial=state_.serial;
    state_={};state_.serial=serial;
    owner_.clear();std::string{}.swap(bytes_);staged_.reset();
}
bool ProfileTransfer::begin(std::string owner,std::uint64_t size){
    if(owner.empty()||owner.size()>256||!size||size>max_size)return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if(state_.phase==TransferPhase::receiving||state_.phase==TransferPhase::review||
       state_.phase==TransferPhase::applying||state_.serial==std::numeric_limits<std::uint64_t>::max())return false;
    reset_locked();++state_.serial;
    owner_=std::move(owner);state_.total=size;state_.phase=TransferPhase::receiving;
    return true;
}
bool ProfileTransfer::append(std::string_view owner,std::uint64_t offset,std::string_view bytes){
    std::lock_guard<std::mutex> lock(mutex_);
    if(state_.phase!=TransferPhase::receiving||owner!=owner_||offset!=state_.received||
       bytes.empty()||bytes.size()>max_chunk||bytes.size()>state_.total-state_.received)return false;
    try{
        bytes_.append(bytes.data(),bytes.size());state_.received+=bytes.size();
        if(state_.received==state_.total){
            // Move the bounded byte buffer into the stream when supported;
            // C++17 may copy it. Release immediately after parsing.
            std::istringstream in(bytes_,std::ios::binary);
            auto snapshot=read_profile(in);
            if(snapshot.profile_id.empty()||snapshot.name.empty())throw std::invalid_argument("empty profile identity");
            state_.profile_id=snapshot.profile_id;state_.name=snapshot.name;
            state_.games=snapshot.catalog.games.size();state_.awards=snapshot.unlocks.size();
            state_.sessions=snapshot.sessions.size();state_.images=snapshot.assets.size();state_.counters=snapshot.counters.size();
            staged_=std::move(snapshot);std::string{}.swap(bytes_);
            state_.phase=TransferPhase::review;
        }
        return true;
    }catch(...){
        state_.phase=TransferPhase::failed;state_.error="invalid_or_oversized";
        std::string{}.swap(bytes_);staged_.reset();return false;
    }
}
TransferStatus ProfileTransfer::status()const{
    std::lock_guard<std::mutex> lock(mutex_);return state_;
}
std::optional<TransferStatus> ProfileTransfer::try_status()const{
    std::unique_lock<std::mutex> lock(mutex_,std::try_to_lock);
    if(!lock.owns_lock())return {};
    return state_;
}
bool ProfileTransfer::reject(std::uint64_t serial){
    std::lock_guard<std::mutex> lock(mutex_);
    if(state_.phase!=TransferPhase::review||state_.serial!=serial)return false;
    reset_locked();return true;
}
bool ProfileTransfer::cancel(std::string_view owner){
    std::lock_guard<std::mutex> lock(mutex_);
    if(owner.empty()||owner!=owner_||state_.phase==TransferPhase::applying)return false;
    reset_locked();return true;
}
void ProfileTransfer::disconnect(){
    std::lock_guard<std::mutex> lock(mutex_);
    if(state_.phase!=TransferPhase::applying)reset_locked();
}
std::optional<ImportSummary> ProfileTransfer::approve(std::uint64_t serial){
    ProfileSnapshot snapshot;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(state_.phase!=TransferPhase::review||serial!=state_.serial||!staged_)return {};
        snapshot=std::move(*staged_);staged_.reset();state_.phase=TransferPhase::applying;
    }
    try{
        auto result=store_.import_profile(snapshot);
        std::lock_guard<std::mutex> lock(mutex_);state_.phase=TransferPhase::complete;return result;
    }catch(...){
        std::lock_guard<std::mutex> lock(mutex_);state_.phase=TransferPhase::failed;state_.error="restore_refused";return {};
    }
}
}
