#include "arara/achievements/cues.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>
namespace arara::achievements {
namespace {
constexpr double pi=3.14159265358979323846;
struct Note{double start,duration,frequency,gain,pan;};
CueAudio synth(double duration,std::initializer_list<Note> notes){
    CueAudio out;
    const auto frames=static_cast<std::size_t>(duration*CueAudio::sample_rate);
    out.samples.resize(frames*2);
    for(std::size_t i=0;i<frames;++i){
        const auto t=double(i)/CueAudio::sample_rate;
        double l=0,r=0;
        for(const auto& n:notes){
            const auto x=t-n.start;
            if(x<0||x>=n.duration)continue;
            const auto env=std::min(1.,x/.012)*std::min(1.,(n.duration-x)/.09)*std::exp(-3.2*x/n.duration);
            const auto phase=2*pi*n.frequency*x;
            const auto s=n.gain*env*(std::sin(phase)+.18*std::sin(2*phase)+.06*std::sin(3*phase));
            l+=s*std::sqrt((1-n.pan)/2);r+=s*std::sqrt((1+n.pan)/2);
        }
        out.samples[i*2]=static_cast<std::int16_t>(std::lround(32767*std::clamp(l,-.65,.65)));
        out.samples[i*2+1]=static_cast<std::int16_t>(std::lround(32767*std::clamp(r,-.65,.65)));
    }
    return out;
}
}
CueAudio make_cue(ToastCue cue){
    switch(cue){
    case ToastCue::normal:return synth(.48,{{0,.30,523.25,.15,-.16},{.075,.36,659.25,.13,.16},{.15,.33,783.99,.12,0}});
    case ToastCue::platinum:return synth(1.18,{{0,.42,392,.12,-.22},{.11,.42,523.25,.13,.18},{.22,.49,659.25,.14,-.12},{.34,.65,783.99,.14,.12},{.48,.70,1046.50,.13,0},{.48,.70,523.25,.08,-.16}});
    default:return {};
    }
}
}
