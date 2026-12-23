#pragma once

#include "gristo/Arp.h"
#include "gristo/Chords.h"
#include "gristo/Groove.h"
#include "gristo/Humanizer.h"
#include "gristo/Modulation.h"
#include "gristo/PatternGenerator.h"

#include <vector>

namespace gristo {

struct DynamicsParams
{
    // Per-voice output velocity range (0..1 = MIDI 0..127). Every note of the voice is
    // mapped into [velMin, velMax]: accents at velMax, ghosts towards velMin.
    std::array<float, kNumVoices> velMin { 1.0f / 127, 1.0f / 127, 1.0f / 127, 1.0f / 127, 1.0f / 127, 1.0f / 127 };
    std::array<float, kNumVoices> velMax { 1.0f, 1.0f, 108.0f / 127, 115.0f / 127, 115.0f / 127, 115.0f / 127 };
    float dynamics = 0.6f; // master: 0 = flat, 1 = map level strongly shapes velocity
    // Per-voice scale of the master Dynamics (0..2); the product is clamped to 1.
    std::array<float, kNumVoices> voiceDynamics { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    // Added to the normalized velocity before range mapping (set by modulation).
    std::array<float, kNumVoices> velocityOffset {};
};

// Position inside the velocity range of a non-accented note at full strength.
constexpr float kNormalVelocity = 0.65f;

struct EngineParams
{
    PatternParams pattern;
    GrooveParams groove;
    HumanizeParams humanize;
    DynamicsParams dynamics;
    ModulationParams modulation;
    std::array<ArpParams, kNumArps> arps {};
    ChordParams chords;
    float noteLengthBeats = 0.125f;
    // Parts that make no sound (mute, or another part soloed). A silent part still
    // runs: a muted drum keeps clocking the arps and chords that listen to it.
    std::array<bool, kNumVoices + kNumArps + 1> partMute {};
};

// The ten parts, also the output "voices": 0..5 are the drums, kArpVoiceBase + a is
// arp a, then the chords.
constexpr int kArpVoiceBase = kNumVoices;
constexpr int kChordVoice = kArpVoiceBase + kNumArps;
constexpr int kNumParts = kChordVoice + 1;
const char* partName(int part); // "Kick" ... "Arp 1" ... "Chords"

// Fully resolved description of one voice at one step.
struct HitInfo
{
    bool on = false;
    bool accent = false;
    bool dropped = false;    // removed by Probability this time round
    float level = 0.0f;
    float velocity = 0.0f;   // 0..1, final (inside the voice's velocity range)
    float velocityNorm = 0.0f; // 0..1 position inside the velocity range
    double gridBeats = 0.0;  // groove position (no feel / humanize)
    double timeBeats = 0.0;  // final onset
    int rollCount = 1;
    double rollSpacingBeats = 0.0;
};

struct BlockInfo
{
    bool playing = false;
    double ppqStart = 0.0; // beats at the first sample of the block
    double bpm = 120.0;
    double sampleRate = 48000.0;
    int numSamples = 0;
};

struct OutputEvent
{
    int sampleOffset = 0;
    int voice = 0;
    float velocity = 0.0f; // 0 for note-off
    bool noteOn = false;
    int note = -1;         // arps: the MIDI note; drums: -1 (the plugin maps voice -> note)
};

// Pattern generator + groove + humanizer + a sample-accurate scheduler.
//
// Everything is a pure function of (params, absolute step), so the output does not
// depend on block size. The scheduler walks each voice's steps in order and emits a
// step once its (possibly early) onset falls before the end of the current block;
// onsets that are already in the past (rushed notes right after a jump) are emitted
// at the start of the block.
class Engine
{
public:
    explicit Engine(const DrumMapData& data = defaultMapData());

    void setParams(const EngineParams& p);
    const EngineParams& params() const { return params_; }
    const DrumMap& map() const { return map_; }

    HitInfo describe(std::int64_t step, int voice, double bpm, bool withHumanize = true) const;
    // Where a drum's step falls with its groove and feel but no humanizing or nudge (in
    // beats): what a played-in hit's timing is measured against.
    double feltBeats(int voice, std::int64_t step, double bpm) const;
    StepHits evaluateStep(std::int64_t step) const
    {
        // Only build the modulated copy when lanes are routed (it's a big struct).
        return hasModulation_ ? generator_.evaluate(effectiveParams(step).pattern, step) : generator_.evaluate(params_.pattern, step);
    }

    // Parameters in effect at a step: the base parameters plus all modulation lanes.
    // Shuffle modulation is sampled at the start of the groove cell so positions stay
    // monotonic.
    EngineParams effectiveParams(std::int64_t step) const;

    // Sum of (amount x source value) routed to a target at a (fractional) step,
    // unscaled. `sources` picks the kinds that count (kLaneSources, kMacroSources,
    // kLfoSources): stopped, only the macros act; a macro's own knob hears only the
    // lanes and LFOs, so macros never chase each other. Between steps the LFOs move
    // smoothly and the lanes hold.
    float modulationAt(int target, double step, int sources = kAllSources) const;

    // Maps a normalized velocity into a voice's velocity range.
    float mapVelocity(int voice, float normalized) const;

    // Appends this block's events to `out`, sorted by sample offset.
    void process(const BlockInfo& block, std::vector<OutputEvent>& out);

    // Forget transport state (call on prepare / reset). Pending note-offs are dropped.
    void reset();

    // Notes currently feeding arp `arp` (held or latched on MIDI in), in press order.
    void setArpInput(int arp, const int* notes, int count);
    // Keys mode: the chord key held (0..kNumChordKeys-1, see Chords::keyCell; -1 = none).
    // Every call with a new value starts the chord again.
    void setChordKey(int key);
    // Advances since the arp's last reset (for the UI).
    std::int64_t arpCount(int arp) const { return arps_[static_cast<size_t>(arp)].count; }

    // Resolve the arp step counter / pattern without playing (used by tests and UI).
    static int resetSteps(const ArpParams& p);

    // Where the harmony is at a step (not valid: chords off, or Keys mode with no key held).
    ChordPosition chordPositionAt(std::int64_t step) const;
    // The chord sounding at a step (Mutate applied), empty if none.
    Chord chordAt(std::int64_t step) const;

    // Largest distance a note can be moved earlier than its straight position.
    static constexpr double kMaxEarlyBeats = 0.5;
    // A block start further than this from the previous block's end is a jump.
    static constexpr double kJumpToleranceBeats = 0.02;

private:
    struct Pending
    {
        double beats;
        int voice;
        float velocity;
        bool noteOn;
        int note = -1;
    };

    struct ArpState
    {
        std::int64_t nextStep = 0;
        std::int64_t count = 0;
        std::int64_t triggers = 0; // trigger hits since the reset (Divide plays every Nth)
        bool needsResync = true;
        int lastNote = -1;
        double lastOnset = 0.0; // beat of lastNote's note-on
        bool lastSlide = false;
        std::array<bool, 128> sounding {};
        std::array<int, kMaxHeldNotes> held {};
        int heldCount = 0;
        std::int64_t patternCycle = -1;
        std::uint32_t patternSeed = 0;
        float patternMutate = -1.0f;
        ArpPattern pattern;
    };

    struct ChordState
    {
        std::int64_t nextStep = 0;
        bool needsResync = true;
        std::int64_t lastSerial = 0;
        std::int64_t lastStrike = 0; // Re-strike: which strike the held chord is
        bool haveChord = false;
        Chord held;                 // notes of the held chord (MIDI out notes)
        std::int64_t strums = 0;    // chords started (Alternate strum direction)
        std::array<bool, 128> sounding {};
        std::array<double, kMaxChordNotes> heldOn {}; // when each held note (last) started
        std::int64_t lastComp = -1000;              // the step of the last Comp answer
    };

    static float normalizedVelocity(const EngineParams& ep, const VoiceHit& hit, int voice);
    bool chordsActive() const;
    void releaseHeldChord(double beats);
    void dropChordOnsAfter(double beats);
    // `graceIndex` >= 0: that note is slid into from just below (Comp), `graceBeats` late.
    void startChordNotes(const Chord& chord, double beats, float velocity, double bpm, double offBeats, int graceIndex = -1,
                         double graceBeats = 0.0);
    // Comp: at a step of a held chord, maybe an answer (the upper notes struck again).
    void compStep(std::int64_t step, double beats, double ppqStart, double bpm, float lo, float hi);
    double graceBeats(double bpm) const;
    void processChords(double ppqStart, double ppqEnd, double bpm);
    void emitPending(double ppqStart, double ppqEnd, double beatsPerSample, int numSamples, std::vector<OutputEvent>& out);
    // Stabs: the loudest hit of the stab drums at a step (and the earliest time any of
    // them could sound); the index of that stab hit in its bar, for Every.
    bool stabHit(std::int64_t step, double bpm, HitInfo& best, double& earliest) const;
    int stabIndexInBar(std::int64_t step, double bpm) const;
    double gridAt(std::int64_t step) const;
    void schedule(const HitInfo& hit, int voice);
    void flushNoteOffs(std::vector<OutputEvent>& out);
    void resync(double ppqStart);

    bool arpActive(int arp) const;
    bool arpTrigger(int arp, std::int64_t step, double bpm, HitInfo& best, double& earliest) const;
    bool arpClockTick(int arp, std::int64_t step, HitInfo& tick, double& earliest) const;
    void resyncArp(int arp, std::int64_t firstStep, double bpm);
    void processArp(int arp, double ppqStart, double ppqEnd, double bpm);
    void playArp(int arp, std::int64_t step, std::int64_t k, std::int64_t cycle, double beats, float velocityNorm);
    const ArpPattern& arpPattern(int arp, std::int64_t cycle);

    DrumMap map_;
    PatternGenerator generator_;
    EngineParams params_;
    bool hasModulation_ = false;
    bool shuffleModulated_ = false;

    std::vector<Pending> pending_;
    std::array<std::int64_t, kNumVoices> nextStep_ {};
    std::array<bool, kNumVoices> sounding_ {};
    // Note-ons held back by partMute, so their note-offs are held back too.
    std::array<int, kNumVoices> drumSuppressed_ {};
    std::array<std::array<std::uint8_t, 128>, kNumArps + 1> noteSuppressed_ {};
    std::array<ArpState, kNumArps> arps_ {};
    ChordState chord_;
    int chordKey_ = -1;
    std::int64_t chordKeySerial_ = 0;
    double expectedPpq_ = 0.0;
    bool needsResync_ = true;
    bool idleKeys_ = false; // stopped, with the chords played from keys on their own clock
    double idlePpq_ = 0.0;
};

} // namespace gristo
