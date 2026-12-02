#include "gristo/Modulation.h"

#include "gristo/Random.h"

#include <algorithm>
#include <cmath>

namespace gristo {

namespace mod {

bool decodeArpTarget(int target, int& arp, int& which)
{
    if (target < kArpBase || target >= kSoundBase)
        return false;
    arp = (target - kArpBase) / kArpTargetsPerArp;
    which = (target - kArpBase) % kArpTargetsPerArp;
    return true;
}

bool decodeSynthTarget(int target, int& synth, int& which)
{
    if (target < kSynthBase || target >= kFxSizeTarget)
        return false;
    synth = (target - kSynthBase) / kSynthTargets;
    which = (target - kSynthBase) % kSynthTargets;
    return true;
}

std::string targetName(int target)
{
    if (target >= kFill && target < kFill + kNumVoices) return std::string(voiceName(target - kFill)) + " Fill";
    if (target >= kProbability && target < kProbability + kNumVoices) return std::string(voiceName(target - kProbability)) + " Probability";
    if (target >= kVelocity && target < kVelocity + kNumVoices) return std::string(voiceName(target - kVelocity)) + " Velocity";
    int arp = 0, synth = 0, which = 0;
    if (decodeArpTarget(target, arp, which))
    {
        static const char* const names[kArpTargetsPerArp] = { "Density", "Accent", "Slide", "Gate", "Octaves",
                                                              "Length", "Transpose", "Velocity", "Probability" };
        return "Arp " + std::to_string(arp + 1) + " " + names[which];
    }
    if (decodeSynthTarget(target, synth, which))
    {
        static const char* const names[kSynthTargets] = { "Cutoff", "Resonance", "Env", "Attack", "Release", "Level", "Reverb", "Delay" };
        const int owner = arpOfSynth(synth);
        return (owner < 0 ? std::string("Chords") : "Arp " + std::to_string(owner + 1)) + " " + names[which];
    }
    if (target >= kSoundBase && target < kSoundBase + kKitTargets)
    {
        static const char* const kit[kKitTargets] = { "Tune", "Decay", "Tone", "Drive", "Reverb", "Delay" };
        return std::string("Kit ") + kit[target - kSoundBase];
    }
    switch (target)
    {
        case kMapX: return "Map X";
        case kMapY: return "Map Y";
        case kChaos: return "Chaos";
        case kShuffle: return "Shuffle";
        case kFlamMs: return "Flam ms";
        case kHumanize: return "Humanize";
        case kFxSizeTarget: return "Reverb Size";
        case kFxFeedbackTarget: return "Delay Feedback";
        default: return "None";
    }
}

float targetRange(int target)
{
    if (target == kitTarget(kKitTune))
        return 24.0f; // the Tune knob: -12..12 semitones
    if (target == kFxFeedbackTarget)
        return 0.9f;
    int arp = 0, which = 0;
    if (decodeArpTarget(target, arp, which))
    {
        switch (which)
        {
            case kArpGate: return 7.75f;              // the Gate knob: 0.25 .. 8 16ths
            case kArpOctaves: return 3.0f;            // 1 .. 4
            case kArpLength: return static_cast<float>(kMaxArpSteps - 1);
            case kArpTranspose: return 12.0f;         // semitones
            default: return 1.0f;
        }
    }
    switch (target)
    {
        case kShuffle: return 6.0f;
        case kFlamMs: return 30.0f;
        case kNone: return 0.0f;
        default: return 1.0f;
    }
}

} // namespace mod

const char* laneWaveName(LaneWave wave)
{
    switch (wave)
    {
        case LaneWave::Drawn: return "Drawn";
        case LaneWave::Sine: return "LFO sine";
        case LaneWave::Triangle: return "LFO triangle";
        case LaneWave::RampUp: return "LFO ramp up";
        case LaneWave::RampDown: return "LFO ramp down";
        case LaneWave::Square: return "LFO square";
        case LaneWave::Random: return "LFO random";
        case LaneWave::Count: break;
    }
    return "";
}

const char* lfoRateName(int rate)
{
    static const char* const names[kNumLfoRates] = { "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars" };
    return names[std::clamp(rate, 0, kNumLfoRates - 1)];
}

float ModLane::lfoAt(std::int64_t absoluteStep) const
{
    const int cycle = kLfoCycleSteps[std::clamp(lfoRate, 0, kNumLfoRates - 1)];
    const auto index = floorMod(absoluteStep, cycle);
    const float x = static_cast<float>(index) / static_cast<float>(cycle); // 0 .. <1
    switch (wave)
    {
        case LaneWave::Sine: return 0.5f - 0.5f * std::cos(6.28318530718f * x);
        case LaneWave::Triangle: return 1.0f - std::abs(2.0f * x - 1.0f);
        case LaneWave::RampUp: return cycle > 1 ? static_cast<float>(index) / static_cast<float>(cycle - 1) : 1.0f;
        case LaneWave::RampDown: return cycle > 1 ? 1.0f - static_cast<float>(index) / static_cast<float>(cycle - 1) : 1.0f;
        case LaneWave::Square: return x < 0.5f ? 1.0f : 0.0f;
        case LaneWave::Random: // a new value every cycle, the same on every playthrough
            return rnd::unit(rnd::hash(0x1f0u, static_cast<std::uint32_t>(lfoRate), floorDiv(absoluteStep, cycle)));
        default: return 0.0f;
    }
}

const char* lfoWaveName(LfoWave wave)
{
    switch (wave)
    {
        case LfoWave::Sine: return "Sine";
        case LfoWave::Triangle: return "Triangle";
        case LfoWave::RampUp: return "Ramp up";
        case LfoWave::RampDown: return "Ramp down";
        case LfoWave::Square: return "Square";
        case LfoWave::Random: return "Random";
        case LfoWave::SmoothRandom: return "Smooth random";
        case LfoWave::Count: break;
    }
    return "";
}

namespace {
constexpr double kLfoSyncSteps[kNumLfoSyncRates] = { 1.0, 4.0 / 3.0, 2.0, 3.0, 8.0 / 3.0, 4.0, 6.0, 8.0, 16.0, 32.0, 64.0, 128.0, 256.0 };
constexpr std::uint32_t kDejaVuValue = 0xDE7A0u, kDejaVuMutate = 0xDE7A1u, kDejaVuJump = 0xDE7A2u, kDejaVuWhere = 0xDE7A3u, kDejaVuOrigin = 0xDE7A4u;
constexpr std::int64_t kDejaVuMemory = 128; // cycles of the loop a change is remembered for
} // namespace

double lfoSyncSteps(int rate) { return kLfoSyncSteps[std::clamp(rate, 0, kNumLfoSyncRates - 1)]; }

const char* lfoSyncRateName(int rate)
{
    static const char* const names[kNumLfoSyncRates] = { "1/16", "1/8 T", "1/8", "1/8 D", "1/4 T", "1/4", "1/4 D", "1/2", "1 bar",
                                                        "2 bars", "4 bars", "8 bars", "16 bars" };
    return names[std::clamp(rate, 0, kNumLfoSyncRates - 1)];
}

float dejaVuValue(const LfoParams& p, std::int64_t n)
{
    // A pure function of n, so any step can be evaluated on its own (seeking, loops,
    // the display) and every block size gives the same: the loop's slot i, in its c-th
    // round. Below the middle, each slot is redrawn in a round with chance q (1 at 0, 0
    // at the middle) and keeps the value of its latest redraw; past the middle, the
    // loop stays as it is but a step reads a random slot with chance r.
    const int length = std::clamp(p.length, 1, kMaxDejaVuLength);
    const float dv = std::clamp(p.dejaVu, 0.0f, 1.0f);
    const std::int64_t slot = floorMod(n, length), round = floorDiv(n, length);
    auto origin = [&](std::int64_t s) { return rnd::unit(rnd::hash(p.seed, kDejaVuOrigin, s)); };
    if (dv <= 0.5f)
    {
        const float q = 1.0f - 2.0f * dv;
        if (q >= 1.0f)
            return rnd::unit(rnd::hash(p.seed, kDejaVuValue, n));
        for (std::int64_t c = round; c > round - kDejaVuMemory; --c)
            if (q > 0.0f && rnd::unit(rnd::hash(p.seed, kDejaVuMutate, c * length + slot)) < q)
                return rnd::unit(rnd::hash(p.seed, kDejaVuValue, c * length + slot));
        return origin(slot);
    }
    const float r = 2.0f * (dv - 0.5f);
    const bool jump = rnd::unit(rnd::hash(p.seed, kDejaVuJump, n)) < r;
    const std::int64_t read = jump ? std::min<std::int64_t>(length - 1, static_cast<std::int64_t>(rnd::unit(rnd::hash(p.seed, kDejaVuWhere, n)) * length)) : slot;
    return origin(read);
}

float lfoValue(const LfoParams& p, double step)
{
    double cycles = 0.0;
    if (p.sync)
        cycles = step / lfoSyncSteps(p.rate);
    else
    {
        const double seconds = step / kStepsPerBeat * 60.0 / std::clamp(p.bpm, 20.0, 400.0);
        cycles = seconds * std::clamp(static_cast<double>(p.hz), 0.001, 50.0);
    }
    const double whole = std::floor(cycles);
    const float x = static_cast<float>(cycles - whole); // 0 .. <1 inside the cycle
    const auto n = static_cast<std::int64_t>(whole);
    switch (p.wave)
    {
        case LfoWave::Sine: return std::sin(6.28318530718f * x);
        case LfoWave::Triangle: return 1.0f - 4.0f * std::abs(x - 0.5f) ;
        case LfoWave::RampUp: return 2.0f * x - 1.0f;
        case LfoWave::RampDown: return 1.0f - 2.0f * x;
        case LfoWave::Square: return x < 0.5f ? 1.0f : -1.0f;
        case LfoWave::Random: return 2.0f * dejaVuValue(p, n) - 1.0f;
        case LfoWave::SmoothRandom:
        {
            // Eased from one value to the next over the cycle.
            const float a = dejaVuValue(p, n), b = dejaVuValue(p, n + 1);
            const float ease = 0.5f - 0.5f * std::cos(3.14159265359f * x);
            return 2.0f * (a + (b - a) * ease) - 1.0f;
        }
        case LfoWave::Count: break;
    }
    return 0.0f;
}

const char* modShapeName(ModShape shape)
{
    switch (shape)
    {
        case ModShape::Off: return "Off";
        case ModShape::Full: return "Full";
        case ModShape::RampUp: return "Ramp up";
        case ModShape::RampDown: return "Ramp down";
        case ModShape::Triangle: return "Triangle";
        case ModShape::Sine: return "Sine";
        case ModShape::Square: return "Square (2nd half of each bar)";
        case ModShape::BeatSaw: return "Saw per beat";
        case ModShape::Offbeats: return "Offbeat 8ths";
        case ModShape::Random: return "Random steps";
        case ModShape::Count: break;
    }
    return "";
}

void fillModShape(float* points, int numPoints, ModShape shape, std::uint32_t seed)
{
    if (numPoints <= 0)
        return;
    const float n = static_cast<float>(numPoints);
    for (int i = 0; i < numPoints; ++i)
    {
        const float x = static_cast<float>(i) / n; // 0 .. <1 over the lane
        float v = 0.0f;
        switch (shape)
        {
            case ModShape::Off: v = 0.0f; break;
            case ModShape::Full: v = 1.0f; break;
            case ModShape::RampUp: v = numPoints > 1 ? static_cast<float>(i) / (n - 1.0f) : 1.0f; break;
            case ModShape::RampDown: v = numPoints > 1 ? 1.0f - static_cast<float>(i) / (n - 1.0f) : 1.0f; break;
            case ModShape::Triangle: v = 1.0f - std::abs(2.0f * x - 1.0f); break;
            case ModShape::Sine: v = 0.5f - 0.5f * std::cos(6.28318530718f * x); break;
            case ModShape::Square: v = (i % kStepsPerBar) >= kStepsPerBar / 2 ? 1.0f : 0.0f; break;
            case ModShape::BeatSaw: v = static_cast<float>(i % kStepsPerBeat) / static_cast<float>(kStepsPerBeat - 1); break;
            case ModShape::Offbeats: v = (i % kStepsPerBeat) == 2 ? 1.0f : 0.0f; break;
            case ModShape::Random: v = std::round(rnd::unit(rnd::hash(seed, 0xA11u, i)) * 8.0f) / 8.0f; break;
            case ModShape::Count: break;
        }
        points[i] = std::clamp(v, 0.0f, 1.0f);
    }
}

} // namespace gristo
