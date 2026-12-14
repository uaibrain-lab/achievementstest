#include "arara/achievements/cues.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>
using namespace arara::achievements;
void check(bool b){if(!b)throw std::runtime_error("cue fixture failed");}
int main(){
    auto a=make_cue(ToastCue::normal),b=make_cue(ToastCue::platinum);
    check(make_cue(ToastCue::none).samples.empty());
    check(a.samples.size()==46080&&b.samples.size()==113280);
    for(auto* cue:{&a,&b}){
        int peak=0;
        for(auto sample:cue->samples)peak=std::max(peak,std::abs(int(sample)));
        check(peak>1000&&peak<21300);
        check(cue->samples[0]==0&&cue->samples[1]==0);
        check(std::abs(int(cue->samples.back()))<10);
    }
    check(a.samples==make_cue(ToastCue::normal).samples);
}
