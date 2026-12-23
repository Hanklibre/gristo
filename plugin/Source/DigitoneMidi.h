#pragma once

// What a Digitone II listens to over MIDI, from its manual (OS 1.12, appendix C), for
// the Digitone edition's lane targets. A track's parameters answer on that track's
// channel (tracks 1-16 are channels 1-16 by default). The send effects and the
// compressor answer on the FX CONTROL channel instead and reuse the same CC numbers,
// so they go out on kFxChannel, which the Setup page asks you to set on the Digitone.

#include <array>

namespace digitone {

constexpr int kFxChannel = 16;

struct CcTarget
{
    const char* group;
    const char* name;
    int cc;
    bool fx; // on the FX CONTROL channel rather than the track's
};

inline constexpr std::array<CcTarget, 37> kCcTargets { {
    { "Filter", "Filter Frequency", 16, false },
    { "Filter", "Filter Env Depth", 24, false },
    { "Filter", "Filter Attack", 20, false },
    { "Filter", "Filter Decay", 21, false },
    { "Filter", "Filter Sustain", 22, false },
    { "Filter", "Filter Release", 23, false },
    { "Filter", "Filter Base", 27, false },
    { "Filter", "Filter Width", 28, false },
    { "Amp and level", "Track Level", 95, false },
    { "Amp and level", "Amp Volume", 90, false },
    { "Amp and level", "Pan", 89, false },
    { "Amp and level", "Amp Attack", 84, false },
    { "Amp and level", "Amp Hold", 85, false },
    { "Amp and level", "Amp Decay", 86, false },
    { "Amp and level", "Amp Release", 88, false },
    { "Sends and grit", "Delay Send", 30, false },
    { "Sends and grit", "Reverb Send", 31, false },
    { "Sends and grit", "Chorus Send", 29, false },
    { "Sends and grit", "Overdrive", 81, false },
    { "Sends and grit", "Bit Reduction", 78, false },
    { "Sends and grit", "Sample Rate Reduction", 79, false },
    { "LFOs", "LFO 1 Speed", 102, false },
    { "LFOs", "LFO 1 Depth", 109, false },
    { "LFOs", "LFO 2 Speed", 111, false },
    { "LFOs", "LFO 2 Depth", 118, false },
    { "Synth page 1 (by machine)", "Synth A", 40, false },
    { "Synth page 1 (by machine)", "Synth B", 41, false },
    { "Synth page 1 (by machine)", "Synth C", 42, false },
    { "Synth page 1 (by machine)", "Synth D", 43, false },
    { "Effects (FX channel)", "Delay Time", 21, true },
    { "Effects (FX channel)", "Delay Feedback", 24, true },
    { "Effects (FX channel)", "Delay Mix", 28, true },
    { "Effects (FX channel)", "Reverb Decay", 30, true },
    { "Effects (FX channel)", "Reverb Mix", 92, true },
    { "Effects (FX channel)", "Chorus Depth", 16, true },
    { "Effects (FX channel)", "Compressor Mix", 118, true },
    { "Effects (FX channel)", "Master Overdrive", 17, true },
} };

// The name of what a CC on a channel moves: an effect on the FX channel, else a track
// parameter. nullptr when it is none of the listed ones.
inline const CcTarget* findTarget(int cc, int channel)
{
    const bool fx = channel == kFxChannel;
    for (const auto& t : kCcTargets)
        if (t.cc == cc && t.fx == fx)
            return &t;
    return nullptr;
}

} // namespace digitone
