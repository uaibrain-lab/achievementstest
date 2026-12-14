#pragma once
#include "arara/achievements/presentation.hpp"
#include <cstdint>
#include <vector>
namespace arara::achievements {
// Original, synthesized UI chimes; no licensed game or console audio.
// Stereo PCM16 48 kHz, created once by the host audio worker.
struct CueAudio {
    static constexpr unsigned sample_rate=48000,channels=2;
    std::vector<std::int16_t> samples;
};
CueAudio make_cue(ToastCue cue);
}
