#include "arara/achievements/transfer.hpp"
#include <stdexcept>
using namespace arara::achievements;
void check(bool b){if(!b)throw std::runtime_error("transfer fixture failed");}
int main(){
    Store source(":memory:");source.create_profile("p","Player");
    ProfileTransfer writer(source);auto bytes=writer.export_bytes("p");
    Store dest(":memory:");ProfileTransfer transfer(dest);
    check(transfer.begin("paired-session",bytes.size()));
    auto serial=transfer.status().serial;
    check(!transfer.begin("other",bytes.size()));
    check(!transfer.append("other",0,bytes));
    check(!transfer.append("paired-session",1,bytes));
    check(transfer.append("paired-session",0,bytes));
    check(transfer.status().phase==TransferPhase::review&&dest.profiles().empty());
    check(!transfer.approve(serial+1));
    check(transfer.approve(serial)->created_profile);
    check(transfer.status().phase==TransferPhase::complete&&dest.profiles().size()==1);
    check(transfer.begin("paired-session",bytes.size()));
    check(transfer.append("paired-session",0,bytes));
    check(!transfer.approve(serial));
    check(transfer.try_status()->phase==TransferPhase::review);
    check(!transfer.reject(serial));
    check(transfer.reject(transfer.status().serial));
    check(transfer.status().phase==TransferPhase::idle);
    check(transfer.begin("paired-session",bytes.size()));
    bytes.back()^=1;check(!transfer.append("paired-session",0,bytes));
    check(transfer.status().phase==TransferPhase::failed);
    check(!transfer.begin("paired-session",ProfileTransfer::max_size+1));
}
