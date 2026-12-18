#pragma once

#include "gristo/Arp.h"
#include "gristo/Types.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace gristo {

// Massive-style "performer" modulation: drawn step curves (one value per 16th) that
// loop over 1, 2 or 4 bars and are routed to parameters with bipolar amounts.

constexpr int kNumModLanes = 4;
// Macro knobs are modulation sources too: a "lane" that holds one value. Sources
// 0..3 are the drawn lanes, 4..11 the macros, 12..14 the LFOs.
constexpr int kNumMacros = 8;
constexpr int kNumLfos = 3;
constexpr int kLfoSourceBase = kNumModLanes + kNumMacros;
constexpr int kNumModSources = kNumModLanes + kNumMacros + kNumLfos;
// Which kinds of source a sum takes in (Engine::modulationAt).
constexpr int kLaneSources = 1, kMacroSources = 2, kLfoSources = 4, kAllSources = 7;
inline int sourceKind(int source) { return source < kNumModLanes ? kLaneSources : source < kLfoSourceBase ? kMacroSources : kLfoSources; }
constexpr int kModSlotsPerLane = 4;
constexpr int kModPointsPerBar = kStepsPerBar;
constexpr int kMaxModBars = 4;
constexpr int kMaxModPoints = kModPointsPerBar * kMaxModBars;

// Modulation targets. Per-voice targets are base + voice index.
namespace mod {
constexpr int kNone = 0;
constexpr int kFill = 1;         // + voice, 6 targets
constexpr int kProbability = 7;  // + voice
constexpr int kVelocity = 13;    // + voice
constexpr int kMapX = 19;
constexpr int kMapY = 20;
constexpr int kChaos = 21;
constexpr int kShuffle = 22;
constexpr int kFlamMs = 23;
constexpr int kHumanize = 24;

// Arp targets: arpTarget(arp, one of the offsets below).
constexpr int kArpBase = 25;
constexpr int kArpDensity = 0;
constexpr int kArpAccent = 1;
constexpr int kArpSlide = 2;
constexpr int kArpGate = 3;
constexpr int kArpOctaves = 4;
constexpr int kArpLength = 5;
constexpr int kArpTranspose = 6;
constexpr int kArpVelocity = 7;
constexpr int kArpProbability = 8;
constexpr int kArpTargetsPerArp = 9;
constexpr int arpTarget(int arp, int which) { return kArpBase + arp * kArpTargetsPerArp + which; }
constexpr int arpProbTarget(int arp) { return arpTarget(arp, kArpProbability); }

// Built-in sounds. Synths: one per arp, then the chords.
constexpr int kNumSoundSynths = kNumArps + 1;
constexpr int kChordSynthIndex = kNumArps;
constexpr int synthOfArp(int arp) { return arp; }
constexpr int arpOfSynth(int synth) { return synth < kNumArps ? synth : -1; } // -1: the chords

constexpr int kSoundBase = kArpBase + kNumArps * kArpTargetsPerArp;
constexpr int kKitTune = 0, kKitDecay = 1, kKitTone = 2, kKitDrive = 3, kKitReverb = 4, kKitDelay = 5, kKitTargets = 6;
constexpr int kitTarget(int which) { return kSoundBase + which; }
constexpr int kSynthCutoff = 0, kSynthReso = 1, kSynthEnv = 2, kSynthAttack = 3, kSynthRelease = 4, kSynthLevel = 5,
              kSynthReverb = 6, kSynthDelay = 7, kSynthTargets = 8;
constexpr int kSynthBase = kSoundBase + kKitTargets;
constexpr int synthTarget(int synth, int which) { return kSynthBase + synth * kSynthTargets + which; }
constexpr int arpCutoffTarget(int arp) { return synthTarget(synthOfArp(arp), kSynthCutoff); }
constexpr int kChordCutoffTarget = synthTarget(kChordSynthIndex, kSynthCutoff);
constexpr int kFxSizeTarget = kSynthBase + kNumSoundSynths * kSynthTargets;
constexpr int kFxFeedbackTarget = kFxSizeTarget + 1;

constexpr int kNumTargets = kFxFeedbackTarget + 1;

// Which arp target a target is: arp index and one of kArpDensity..kArpProbability.
// False for anything else.
bool decodeArpTarget(int target, int& arp, int& which);
// Which built-in synth target: sound-engine synth index and kSynthCutoff..kSynthDelay.
bool decodeSynthTarget(int target, int& synth, int& which);

std::string targetName(int target);

// Full-scale modulation range of a target in its own units (amount 100 % with a
// lane at 1 moves the parameter by this much). Equals the parameter's knob range.
float targetRange(int target);
} // namespace mod

// The LFOs: the usual waves, and random ones with Marbles' DEJA VU. A random wave draws
// a new value every cycle; Deja vu makes it remember: at 0 every value is new, towards
// the middle values come back more and more often, at the middle a loop of Length
// values repeats exactly, and past it the loop is kept but read out of order.
// Synced: a cycle is a note value. Free: a rate in Hz, its phase counted from the
// song's start (so it plays the same every time the song plays).
enum class LfoWave : int { Sine = 0, Triangle, RampUp, RampDown, Square, Random, SmoothRandom, Count };
const char* lfoWaveName(LfoWave wave);
constexpr int kNumLfoSyncRates = 13;
double lfoSyncSteps(int rate);       // a cycle in 16ths
const char* lfoSyncRateName(int rate); // "1/16" .. "16 bars"
constexpr int kMaxDejaVuLength = 16;

struct LfoParams
{
    LfoWave wave = LfoWave::Sine;
    bool sync = true;
    int rate = 8;           // index into the synced rates (8 = 1 bar)
    float hz = 0.5f;        // free rate
    float dejaVu = 0.0f;    // 0..1, 0.5 = a locked loop
    int length = 8;         // the loop, in values (1..16)
    std::uint32_t seed = 1;
    double bpm = 120.0;     // to count a free LFO's seconds from 16ths
};
// The LFO at a (fractional) 16th step: -1..1.
float lfoValue(const LfoParams& p, double step);
// The random wave's n-th value (0..1), with Deja vu.
float dejaVuValue(const LfoParams& p, std::int64_t n);

struct ModSlot
{
    int target = mod::kNone;
    float amount = 0.0f; // -1..1
};

// A lane plays its drawn curve, or runs as a tempo-synced LFO.
enum class LaneWave : int { Drawn = 0, Sine, Triangle, RampUp, RampDown, Square, Random, Count };
const char* laneWaveName(LaneWave wave);
constexpr int kLfoCycleSteps[] = { 2, 4, 8, 16, 32, 64, 128 }; // 1/8, 1/4, 1/2 note, 1, 2, 4, 8 bars
constexpr int kNumLfoRates = 7;
const char* lfoRateName(int rate);

struct ModLane
{
    std::array<float, kMaxModPoints> points {}; // 0..1, one per 16th
    int bars = 1;                               // 1, 2 or 4
    std::array<ModSlot, kModSlotsPerLane> slots {};
    LaneWave wave = LaneWave::Drawn;
    int lfoRate = 3; // index into kLfoCycleSteps
    // One of the LFO sources: its output is bipolar (-1..1), around the knob.
    bool isLfo = false;
    LfoParams lfo;

    int numPoints() const { return std::clamp(bars, 1, kMaxModBars) * kModPointsPerBar; }
    float valueAt(std::int64_t absoluteStep) const
    {
        if (isLfo)
            return lfoValue(lfo, static_cast<double>(absoluteStep));
        if (wave == LaneWave::Drawn)
            return points[static_cast<size_t>(floorMod(absoluteStep, numPoints()))];
        return lfoAt(absoluteStep);
    }
    // Between steps: an LFO moves smoothly; a lane holds its step.
    float valueAtTime(double step) const
    {
        return isLfo ? lfoValue(lfo, step) : valueAt(static_cast<std::int64_t>(std::floor(step)));
    }
    float lfoAt(std::int64_t absoluteStep) const; // 0..1, sampled at the 16th
};

struct ModulationParams
{
    std::array<ModLane, kNumModSources> lanes {}; // drawn lanes, then the macros
    void setMacro(int macro, float value) { lanes[static_cast<size_t>(kNumModLanes + macro)].points.fill(std::clamp(value, 0.0f, 1.0f)); }
};

// Quick shapes for the lane editor (and the render tool).
enum class ModShape : int
{
    Off = 0,
    Full,
    RampUp,
    RampDown,
    Triangle,
    Sine,
    Square,
    BeatSaw,
    Offbeats,
    Random,
    // Rhythmic gates and accents
    Gate16ths,
    TranceGate,
    Tresillo,
    Clave,
    Euclid5,
    Backbeat,
    SwingAccents,
    // Movement
    Pump,
    BeatDecay,
    EighthDecay,
    StairsUp,
    StairsDown,
    Bounce,
    PingPong,
    // Builds over several bars
    Riser,
    FillBar,
    Swell,
    Breathe,
    // Random, but musical
    SmoothRandom,
    Drift,
    Sparkle,
    Count
};

const char* modShapeName(ModShape shape);
// The menu a shape is listed under ("Basic", "Rhythm", "Movement", "Builds", "Random").
const char* modShapeGroup(ModShape shape);
// The lane length (bars) a shape is written for, or 0 when it fits any length.
int modShapeBars(ModShape shape);
void fillModShape(float* points, int numPoints, ModShape shape, std::uint32_t seed = 0x5eedu);

} // namespace gristo
