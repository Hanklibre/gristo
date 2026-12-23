#include "gristo/Modulation.h"

#include "gristo/Random.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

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
    const std::int64_t read = jump ? std::min<std::int64_t>(length - 1, static_cast<std::int64_t>(rnd::unit(rnd::hash(p.seed, kDejaVuWhere, n)) * static_cast<float>(length))) : slot;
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
        case ModShape::Gate16ths: return "16th gate";
        case ModShape::TranceGate: return "Trance gate";
        case ModShape::Tresillo: return "Tresillo (3+3+2)";
        case ModShape::Clave: return "Son clave 3-2 (2 bars)";
        case ModShape::Euclid5: return "Five in sixteen (Euclid)";
        case ModShape::Backbeat: return "Backbeat accents";
        case ModShape::SwingAccents: return "8ths strong, 16ths light";
        case ModShape::Pump: return "Pump (sidechain)";
        case ModShape::BeatDecay: return "Decay per beat";
        case ModShape::EighthDecay: return "Decay per 8th";
        case ModShape::StairsUp: return "Stairs up";
        case ModShape::StairsDown: return "Stairs down";
        case ModShape::Bounce: return "Bouncing ball";
        case ModShape::PingPong: return "Ping-pong 8ths";
        case ModShape::Riser: return "Riser (4 bars)";
        case ModShape::FillBar: return "Build in the 4th bar";
        case ModShape::Swell: return "Swell (2 bars)";
        case ModShape::Breathe: return "Breathe (4 bars)";
        case ModShape::SmoothRandom: return "Smooth random";
        case ModShape::Drift: return "Drift (4 bars)";
        case ModShape::Sparkle: return "Sparkle";
        case ModShape::Count: break;
    }
    return "";
}

const char* modShapeGroup(ModShape shape)
{
    if (shape >= ModShape::Gate16ths && shape <= ModShape::SwingAccents)
        return "Rhythm";
    if (shape >= ModShape::Pump && shape <= ModShape::PingPong)
        return "Movement";
    if (shape >= ModShape::Riser && shape <= ModShape::Breathe)
        return "Builds";
    if (shape == ModShape::Random || shape >= ModShape::SmoothRandom)
        return "Random";
    return "Basic";
}

int modShapeBars(ModShape shape)
{
    switch (shape)
    {
        case ModShape::Clave:
        case ModShape::Swell: return 2;
        case ModShape::Riser:
        case ModShape::FillBar:
        case ModShape::Breathe:
        case ModShape::Drift: return 4;
        default: return 0;
    }
}

namespace {
// A rhythm's hits, each fading until the next one: 1 on the hit, down to about a
// quarter by the step before the next.
float hitDecay(int step, std::initializer_list<int> hits)
{
    int last = -1000;
    for (int h : hits)
        if (h <= step)
            last = h;
    if (last < 0)
        return 0.0f;
    return std::exp(-0.45f * static_cast<float>(step - last));
}
} // namespace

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
            case ModShape::Gate16ths: v = i % 2 == 0 ? 1.0f : 0.0f; break;
            case ModShape::TranceGate:
            {
                static const bool gate[kStepsPerBar] = { 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0 };
                v = gate[i % kStepsPerBar] ? 1.0f : 0.0f;
                break;
            }
            case ModShape::Tresillo: // hits on 1, the and of 2, 4: each one fading to the next
                v = hitDecay(i % kStepsPerBar, { 0, 6, 12 });
                break;
            case ModShape::Clave: // 3-2 over two bars: 1, a2, 4 | 2, 3
                v = hitDecay(i % (2 * kStepsPerBar), { 0, 6, 12, 20, 24 });
                break;
            case ModShape::Euclid5: // five as evenly as sixteen allows (3 3 4 3 3), a cinquillo's cousin
                v = hitDecay(i % kStepsPerBar, { 0, 3, 6, 10, 13 });
                break;
            case ModShape::Backbeat: v = (i % kStepsPerBar == 4 || i % kStepsPerBar == 12) ? 1.0f : i % 2 == 0 ? 0.45f : 0.25f; break;
            case ModShape::SwingAccents: v = i % 4 == 0 ? 1.0f : i % 4 == 2 ? 0.7f : 0.3f; break;
            case ModShape::Pump: // ducked on the beat, back up before the next: a sidechained pad
            {
                const float t = static_cast<float>(i % kStepsPerBeat) / static_cast<float>(kStepsPerBeat);
                v = 1.0f - std::exp(-5.0f * t);
                break;
            }
            case ModShape::BeatDecay: v = std::exp(-1.2f * static_cast<float>(i % kStepsPerBeat)); break;
            case ModShape::EighthDecay: v = std::exp(-1.6f * static_cast<float>(i % 2)); break;
            case ModShape::StairsUp: v = static_cast<float>((i / kStepsPerBeat) % 4) / 3.0f; break;
            case ModShape::StairsDown: v = 1.0f - static_cast<float>((i / kStepsPerBeat) % 4) / 3.0f; break;
            case ModShape::Bounce: // a ball let go on the 1: each bounce lower and sooner
            {
                static const float height[kStepsPerBar] = { 1.0f, 0.9f, 0.7f, 0.45f, 0.2f, 0.45f, 0.62f, 0.62f, 0.45f, 0.2f,
                                                            0.33f, 0.33f, 0.2f, 0.18f, 0.1f, 0.05f };
                v = height[i % kStepsPerBar];
                break;
            }
            case ModShape::PingPong: v = (i / 2) % 2 == 0 ? 1.0f : 0.0f; break;
            case ModShape::Riser: v = x * x; break; // slow at first, rushing into the next 1
            case ModShape::FillBar:
            {
                const float bar = static_cast<float>(numPoints - kStepsPerBar);
                v = static_cast<float>(i) < bar ? 0.0f : std::pow((static_cast<float>(i) - bar + 1.0f) / static_cast<float>(kStepsPerBar), 1.5f);
                break;
            }
            case ModShape::Swell: v = 0.5f - 0.5f * std::cos(6.28318530718f * x); break;
            case ModShape::Breathe: v = 0.5f + 0.35f * std::sin(6.28318530718f * x) + 0.1f * std::sin(6.28318530718f * 4.0f * x); break;
            case ModShape::SmoothRandom: // a new value every beat, glided to
            {
                const int beat = i / kStepsPerBeat;
                const float a = rnd::unit(rnd::hash(seed, 0xB22u, beat));
                const float b = rnd::unit(rnd::hash(seed, 0xB22u, (beat + 1) % std::max(1, numPoints / kStepsPerBeat)));
                const float t = static_cast<float>(i % kStepsPerBeat) / static_cast<float>(kStepsPerBeat);
                v = a + (b - a) * (0.5f - 0.5f * std::cos(3.14159265359f * t));
                break;
            }
            case ModShape::Drift: // a slow random walk that comes back to where it started
            {
                float walk = 0.5f;
                for (int k = 0; k < i; ++k)
                    walk += (rnd::unit(rnd::hash(seed, 0xC33u, k)) - 0.5f) * 0.12f;
                const float back = static_cast<float>(i) / n;
                v = walk + (0.5f - walk) * back * back;
                break;
            }
            case ModShape::Sparkle: // mostly nothing, now and then a flash
            {
                const float r = rnd::unit(rnd::hash(seed, 0xD44u, i));
                v = r > 0.8f ? 0.5f + 0.5f * rnd::unit(rnd::hash(seed, 0xD45u, i)) : 0.0f;
                break;
            }
            case ModShape::Count: break;
        }
        points[i] = std::clamp(v, 0.0f, 1.0f);
    }
}

} // namespace gristo
