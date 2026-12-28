#pragma once

#include "gristo/sound/Tuner.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

// The loop station: four loops that keep the song's bars, and the live input (a voice, the
// Digitone) that they are made of.
//
// It always listens. Recording is only a decision about what was already heard, so a press
// a little late still catches the bar from its start, and "keep the last 4 bars" needs no
// planning at all. A loop's place comes from the song position, never from counting, so it
// is in time after a stop, a jump or a tempo change (it then runs faster or slower, as tape
// would). After Chase Bliss's Blooper: layers to step back and forth through, repeats that
// fade while you play over them, wear, and two changers per loop whose doings can be
// printed into the loop as it turns.
namespace gristo::sound {

constexpr int kNumLoops = 4;
constexpr int kLoopWaveBins = 96;
// Who makes room for whom (see Space.h): the loops, the live input, then Gristo's own
// sound, which the others hear but which stays as it is.
// The reverb and echo returns come last: they only listen.
constexpr int kLoopSpaceLive = kNumLoops, kLoopSpaceBand = kLoopSpaceLive + 1, kLoopSpaceReverb = kLoopSpaceBand + 1,
              kLoopSpaceEcho = kLoopSpaceReverb + 1, kLoopSpaceChannels = kLoopSpaceEcho + 1;

// What a changer does. Its knob rests at 12 o'clock, where it does nothing, and does one
// thing to the left and another to the right. The list only grows at the end.
enum class LoopFx
{
    Off = 0,
    Filter,  // darker | thinner
    Speed,   // backwards | forwards, in octaves and fifths
    Trim,    // only the loop's first part | its last part
    Stutter, // what just happened, again | the start of every bar, again
    Drops,   // random holes | a pattern of holes
    Shuffle, // random jumps | a new order that repeats
    Grit,    // an old sampler | an amplifier pushed too hard
    Memory,  // a slow clock | few bits
    Echo,    // dotted eighths | quarters
    Count
};
const char* loopFxName(LoopFx fx);
std::string loopFxText(LoopFx fx, float knob); // what the knob does where it stands

// What an overdub does to the loop. Changers and wear are printed only by IntoLoop.
enum class Overdub { OnTop = 0, IntoLoop, Replace, Count };
const char* overdubName(Overdub mode);

enum class LoopSource { Input = 0, Gristo, Both, Count };
const char* loopSourceName(LoopSource source);

enum class LoopState { Empty = 0, Armed, Recording, Playing, Overdubbing };

// The reverbs of the loops' mixer: Beads' four, then Wayward's Haze in its four moods.
constexpr int kBeadsKinds = 4, kLoopReverbKinds = 8;
const char* loopReverbName(int kind);
const char* loopReverbMediumName(int medium);    // what a Haze is stored on, 0..3
const char* loopReverbCharacterName(int kind);   // what the Character knob is in this mood
constexpr int kLoopTapes = 7; // 0: none
const char* loopTapeName(int tape);
constexpr int kLoopFilters = 4; // 0: none
const char* loopFilterName(int filter);

struct LoopTrackParams
{
    float level = 0.8f, yield = 0.0f;
    // How much of the loop is left after a round of overdubbing: 1 = all of it, 0 = 24 dB
    // less. A loop that only plays never fades.
    float repeats = 1.0f;
    float wear = 0.0f;
    float speed = 1.0f;   // 0.5, 1 or 2: the loop and what is played onto it, together
    bool reverse = false, mute = false;
    std::array<LoopFx, 2> fx { LoopFx::Off, LoopFx::Off };
    std::array<bool, 2> on { false, false };
    std::array<float, 2> knob { 0.5f, 0.5f };
    float reverb = 0.0f, echo = 0.0f;
};

struct LooperParams
{
    std::array<LoopTrackParams, kNumLoops> loops {};
    LoopSource source = LoopSource::Input;
    Overdub overdub = Overdub::OnTop;
    int bars = 4;            // a new loop's length; 0 = until the next press
    bool straightOn = false; // a new loop goes on into its first overdub
    int inputChannel = 0;    // 0 = both, 1 = left, 2 = right (one side becomes the middle)
    int latencySamples = 0;  // how late the input arrives against what was heard
    float liveLevel = 0.0f, liveYield = 0.0f, liveReverb = 0.0f, liveEcho = 0.0f;
    float reverbSize = 0.6f, reverbLevel = 0.8f, reverbYield = 0.0f;
    int reverbKind = 0;
    // Haze only: its medium, the room itself (Size is how long it rings), smear (none: a
    // cluster of echoes), character, tone, and freeze, which holds what is in it.
    int reverbMedium = 0;
    float reverbRoom = 0.5f, reverbSmear = 0.9f, reverbCharacter = 0.4f, reverbTone = 0.6f;
    bool freeze = false;
    float echoBeats = 0.75f, echoFeedback = 0.4f, echoLevel = 0.8f, echoYield = 0.0f;
    // 1: Wayward's echo, two bucket-brigade chips. Its clock can step: every second and
    // third echo time what is in the chips moves by these semitones (0: no such step).
    int echoKind = 0;
    float echoTone = 0.6f, echoWobble = 0.15f;
    int echoStep2 = 0, echoStep3 = 0;
    // Over all loops with their reverb and echo, never over the live input.
    int tape = 0;
    float tapeAge = 0.35f, tapeDrive = 0.35f;
    int filter = 0; // a low-pass gate, a low-pass, a band-pass
    float filterCutoff = 0.4f, filterRing = 0.3f, filterTouch = 0.4f;
    float yieldDepthDb = 12.0f, yieldTime = 0.36f;
    TunerParams tune;
};

class Looper
{
public:
    struct Clock
    {
        bool playing = false;
        double beats = 0.0, bpm = 120.0; // the song position at the block's first sample
    };

    Looper();
    ~Looper();

    // While the audio is stopped. The loops survive unless the sample rate changed.
    void prepare(double sampleRate, int maxBlock);
    double maxSeconds() const;

    // --- Audio thread. `in` may be null. `left`/`right` come in with Gristo's own sound and
    // go out with the loops and the live input added.
    void setParams(const LooperParams& p);
    void process(const Clock& clock, const float* inL, const float* inR, float* left, float* right, int n);

    // --- Message thread: what the buttons and foot switches do.
    void press(int loop);          // record; then play; then overdub on and off
    void once(int loop);           // an overdub of exactly one round: prints a changer all the way round
    void keep(int loop, int bars); // the last bars that were played; loop -1: the first empty one
    void undo(int loop);
    void redo(int loop);
    void toLayer(int loop, int layers); // back and forth through the layers, 1..layersKept
    void clear(int loop);          // undo brings it back

    // --- For the display, any thread.
    LoopState state(int loop) const;
    float position(int loop) const; // 0..1 where the loop plays; while recording, how much is done
    int bars(int loop) const;
    int layers(int loop) const;
    int layersKept(int loop) const; // with those undone
    bool lastRound(int loop) const; // an overdub that ends by itself
    bool canUndo(int loop) const;
    bool canRedo(int loop) const;
    float wave(int loop, int bin) const;
    bool takeMemoryFull(); // a recording didn't fit
    bool takeGuarded();    // the live input howled and was switched off
    float cutDb(int channel, int band) const;
    float liveLevel(); // peak since the last call
    const Tuner& tuner() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

} // namespace gristo::sound
