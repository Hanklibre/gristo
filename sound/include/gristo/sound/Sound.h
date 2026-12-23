#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

// Gristo's built-in sounds: synthesized drum kits, a small poly synth per arp, and a
// shared reverb + delay. Host-independent (no JUCE) so the plugin, the standalone /
// Android app and the tests all use the same code.
namespace gristo::sound {

constexpr int kNumDrumVoices = 6; // kick, snare, hihat 1, hihat 2, perc 1, perc 2
constexpr int kNumSynths = 4;     // one per arp, then the chords (polyphonic)
constexpr int kChordSynth = 3;
// Space (see MixParams): its channels (each drum, the synths, Rings, then the
// returns: delay, Beads, reverb) and bands. The returns yield to the dry channels but
// are not heard by them: a reverb ducks under the parts, never the other way round.
constexpr int kSpaceDrum0 = 0, kSpaceSynth0 = kSpaceDrum0 + kNumDrumVoices, kSpaceRings = kSpaceSynth0 + kNumSynths;
constexpr int kSpaceReturn0 = kSpaceRings + 1, kSpaceDelay = kSpaceReturn0, kSpaceBeads = kSpaceDelay + 1, kSpaceReverb = kSpaceBeads + 1;
constexpr int kSpaceChannels = kSpaceReverb + 1, kSpaceBands = 16;
// Space's Time where the cuts let go in 100 ms, as they always did before it had one.
constexpr float kSpaceDefaultTime = 0.3633f;
// How long Space's cuts take to let go at a Time setting, in seconds (infinite at 1:
// a steady EQ).
float spaceReleaseSeconds(float time);

// New kits and sounds are appended so saved choices keep their meaning.
enum class Kit : int { Classic = 0, Eight08, Trap, LoFi, Minimal, Reggaeton, House, Techno, Breakbeat, Jungle, Amapiano, Dancehall, Temple, DustySoul, Acoustic, Count };
const char* kitName(Kit kit);

enum class SynthSound : int
{
    SubBass = 0, AcidBass, ReeseBass, FmBass,     // basses
    EPiano, Bell, Pluck, Organ,                   // keys
    WarmPad, GlassPad, DarkPad,                   // pads
    SquareLead, SyncLead, SoftLead,               // leads
    FeltPiano, Celesta, BreathPad, SlowStrings,   // ambient
    PolyStrings, SynthBrass, PolySynth, TapeKeys, // vintage analog
    SuitcaseKeys, Vibraphone, UprightBass, JazzOrgan, // jazz
    Bass808, MonkChoir, VoxPad, SingingBowl, NylonGuitar, Koto, // trap, chant, ambient, soul
    PhaseBass, ResoLead, PhasePad, PhaseKeys, FoldDrone,        // phase distortion (after Felucca's PHASE engine)
    TrioBass, TrioSync, RingBell, ChipChoir, TrioArp,           // three oscillators, ring and sync (Felucca TRIO)
    ChipLead, ChipBass, ChipArp, WaveVox,                       // chip voice (Felucca LOFI)
    FmRhodes, DxBass, FmBells, FmMarimba, FmBrass, FmGlass,     // FM (the four-operator engine)
    PwmPad, MonoBass, SemPad, FmPluck, FmPad, FmChoir,          // added with the new synth engine
    Vintage,                                                    // the analog voice built from VintageParams
    GrandPiano, UprightPiano, TinePiano, Harp, SteelGuitar, Clavinet, // modal: struck and plucked strings, a tine
    Count
};
const char* synthSoundName(SynthSound sound);
const char* synthCategoryName(SynthSound sound); // "Bass", "Keys", "Acoustic", "Pads", "Leads", "Brass", "Vintage"

// One drum's own sound, on top of the kit. Everything at its default leaves the kit's
// sound as designed.
// The drum engines a drum can be built from (Gristo's own, after Mutable Instruments'
// Plaits drum models and Punk Labs' OneTrick URCHIN). New ones are appended.
enum class DrumEngine : int
{
    AnalogKick = 0, SynthKick, AcousticKick,
    AnalogSnare, SynthSnare, AcousticSnare, CrackSnare, Clap,
    Hat808, Hat909, Cymbal,
    Tom, Cowbell, Shaker, Bell,
    FmDrum, Marimba, Conga, Rimshot, Zap, Chip, Tabla, Snap,
    Count
};
const char* drumEngineName(DrumEngine engine);

struct DrumTweak
{
    int engine = -1;     // -1 = the kit's own, else a DrumEngine
    int filter = 0;      // 0 off, 1 low-pass, 2 band-pass, 3 high-pass
    float cutoff = 0.5f; // 0..1 (40 Hz .. 18 kHz)
    float tune = 0.0f;   // semitones, -24..24
    float decay = 0.5f;  // 0..1, 0.5 = as designed
    float tone = 0.5f;   // 0..1, darker .. brighter
    float punch = 0.5f;  // 0..1, the attack: click, pitch drop, FM
    float noise = 0.5f;  // 0..1, the engine's second control: snap, wires, dirt, noisiness
    float drive = 0.0f;  // 0..1
    float pan = 0.0f;    // -1..1, added to the kit's position
    // Body: a resonant body the drum excites (see DrumBody in Fx.h): its modes ring
    // with the drum, and a little with the rest of the kit, as the drums of a real kit do.
    float body = 0.0f;      // 0..1 amount
    float bodyTune = 0.0f;  // semitones from the drum's own pitch, -24..24
    float bodyDecay = 0.5f; // 0..1, short and woody .. long and ringing
    int bodyType = 0;       // 0 shell, 1 box, 2 metal, 3 tube, 4 wood, 5 glass
    // Shape: what happens after the engine.
    float resonance = 0.2f; // 0..1, the filter's peak; 0.2 = gentle
    float filterEnv = 0.0f; // -1..1, the cutoff swept with each hit (from above, or from below)
    float attack = 0.0f;    // 0..1, a fade-in, up to 50 ms
    float velocity = 0.5f;  // 0..1, how much the hit's velocity counts: 0 every hit full, 1 steeper
    float crush = 0.0f;     // 0..1, sample rate and bits down
    // Layer: a second engine struck with the first (a clap on the snare, a sub under
    // the kick), through the same Shape.
    int layer = -1;           // -1 none, else a DrumEngine
    float layerLevel = 0.5f;  // 0..1, 0.5 = as loud as that engine would be on its own
    float layerTune = 0.0f;   // semitones, -24..24, on top of the drum's tune
    float layerDecay = 0.5f;  // 0..1, 0.5 = as designed
};

struct KitParams
{
    Kit kit = Kit::Eight08;
    float tune = 0.0f;  // semitones, -12..12
    float decay = 0.5f; // 0..1, 0.5 = as designed
    float tone = 0.5f;  // 0..1, dark .. bright, 0.5 = neutral
    float drive = 0.0f; // 0..1
    std::array<float, kNumDrumVoices> level { 0.8f, 0.8f, 0.8f, 0.8f, 0.8f, 0.8f };
    float reverbSend = 0.08f;
    float delaySend = 0.0f;
    std::array<DrumTweak, kNumDrumVoices> voice {};
};

// Macro knobs are 0..1 with 0.5 = the sound as designed (glide and level excepted).
constexpr int kSynthToneKnobs = 8;

// The Vintage sound: a classic subtractive voice set from the panel, every value as it
// is (not around a design). Cutoff, Resonance, Env, Attack, Release, Glide and the
// filter model are the synth's own knobs (SynthParams); here is the rest of the panel.
struct VintageParams
{
    // Oscillators: wave -1 sine .. 0 triangle .. 0.5 saw .. 1 square; pw the pulse width.
    float wave1 = 0.5f, pw = 0.5f, level1 = 1.0f;
    float wave2 = 0.5f, level2 = 0.0f, interval = 0.0f, detune = 7.0f; // semitones, cents
    bool sync = false;
    float sub = 0.0f;       // 0..1, an octave down
    bool subSquare = false; // sine or square
    float noise = 0.0f;     // 0..1
    int unison = 1;         // 1..3 oscillators per note
    float spread = 10.0f;   // cents between them
    // Filter (its model: SynthParams::filterChoice), and the envelopes (seconds).
    float keyTrack = 0.5f;  // 0..1
    float drive = 0.2f;     // 0..1: into the filter, clean .. saturated
    float hpf = 0.0f;       // 0..1: the high-pass before it, 15 Hz .. 1 kHz
    float filterAttack = 0.003f, filterDecay = 0.4f, filterSustain = 0.3f, filterRelease = 0.3f;
    float ampDecay = 0.6f, ampSustain = 0.9f;
    // Modulation, and the character.
    float vibratoHz = 5.5f, vibrato = 0.0f; // depth 0..1 (up to half a semitone)
    float pwmHz = 0.6f, pwm = 0.0f;         // depth 0..1
    float velocity = 0.5f;                  // how much harder notes open the filter
    float vintage = 0.4f;                   // 0..1: drift, and how much the voices differ
    int chorus = 0;                         // 0 off, 1 I, 2 II, 3 I+II
    bool mono = false;
    float volume = 0.35f;                   // the voice's own output, before the mixer (0.35: as loud as the other sounds)
    bool operator==(const VintageParams& o) const;
    bool operator!=(const VintageParams& o) const { return !(*this == o); }
};

struct SynthParams
{
    SynthSound sound = SynthSound::AcidBass;
    float cutoff = 0.5f;
    float resonance = 0.5f;
    float envAmount = 0.5f;
    float attack = 0.5f;
    float release = 0.5f;
    float glide = 0.3f; // 0..1 -> 0..500 ms, used when notes overlap (slides)
    float level = 0.7f;
    float reverbSend = 0.15f;
    float delaySend = 0.0f;
    float cutoffMod = 0.0f; // modulation lane offset, added to `cutoff`
    float duck = 0.0f;      // 0..1: how far the kick pushes this synth down (sidechain pumping)
    float body = 0.0f;      // 0..1: a resonant body around the sound (see DrumBody in Fx.h)
    int bodyType = 4;       // 0 shell, 1 box, 2 metal, 3 tube, 4 wood, 5 glass
    float bodyTune = 0.0f;  // semitones, -24..24, on the body's own pitch
    float bodyDecay = 0.4f; // 0..1, short and dry .. long and singing
    // The sound's own controls (what each does depends on its engine; 0.5 = as designed),
    // the filter model (0 as designed, 1 ladder, 2 OTA 4-pole, 3 SEM low-pass, 4 SEM
    // band-pass, 5 SEM high-pass, 6 diode ladder, 7 Korg35 low-pass, 8 Korg35 high-pass) and the FM algorithm (0 as designed, 1..8).
    std::array<float, kSynthToneKnobs> tone { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
    int filterChoice = 0;
    int fmAlgorithm = 0;
    VintageParams vintage; // the Vintage sound's panel
};
// What a sound's Tone knob does, for the panel ("Wave", "Ratio A", ...).
const char* synthToneName(SynthSound sound, int knob);

// Ready-made Vintage patches: the panel and the synth's own knobs (Cutoff 0..1 = 40 Hz
// .. 900 Hz .. 16 kHz, Resonance, Env 0..1 = 0..8 octaves, Attack, Release, Glide)
// and the filter model, as the plugin loads them into its parameters.
struct VintagePatch
{
    const char* name;
    const char* kind; // "Bass", "Lead", "Pad", "Brass", "Keys", "FX"
    VintageParams panel;
    float cutoff, resonance, env, attack, release, glide;
    int filter; // SynthParams::filterChoice
};
const std::vector<VintagePatch>& vintagePatches();
// A patch as the synth plays it (for tests and auditions).
SynthParams vintageSynthParams(const VintagePatch& patch);
// The Vintage panel closest to what a part plays now, when its sound is one of the
// analog ones (oscillators, filter, envelopes and the part's own knobs carried over), so
// opening the panel on, say, Poly Strings starts from Poly Strings. False for sounds the
// panel can't express (FM, phase distortion, organs...).
bool vintageFromSound(const SynthParams& params, VintagePatch& out);

struct FxParams
{
    float reverbSize = 0.5f;     // 0..1
    float delayBeats = 0.75f;    // delay time in beats (0.75 = dotted 8th)
    float delayFeedback = 0.35f; // 0..0.9
    float shimmer = 0.0f;        // 0..1: the reverb feeds itself an octave up
    int delayType = 0;           // 0 tape, 1 BBD, 2 clean (see Delay in Fx.h)
    float delayAge = 0.3f;       // 0..1: how worn the tape / chip is
    bool delayPingPong = true;
    // The reverb is Beads' reverb; its character follows BeadsParams::quality.
    double bpm = 120.0;
};

// The character of the whole sound. Dirt is one amount; Grit picks what kind:
// Tape (saturation, wow and flutter, hiss, soft highs), Crunch (an old sampler's low
// sample rate and coarse converters) or Drive (overdriven channels into a compressor
// that pumps). Alive is how much nothing repeats exactly: oscillator and filter drift,
// drums that differ from hit to hit, parts that move a little in the stereo field.
enum class Grit : int { Tape = 0, Crunch, Drive, Count };
const char* gritName(Grit grit);

struct CharacterParams
{
    float dirt = 0.3f;  // 0..1
    Grit grit = Grit::Tape;
    float alive = 0.5f; // 0..1
};

// Beads: a granular processor fed by the synths and gated by the drums (see Beads.h).
struct BeadsParams
{
    float density = 0.1f, time = 0.5f, size = 0.5f, pitch = 0.0f, shape = 0.5f;
    float timeRandom = 0.0f, sizeRandom = 0.0f, pitchRandom = 0.0f, shapeRandom = 0.0f;
    float feedback = 0.0f;
    float level = 0.0f;  // the grains in the mix (0 = Beads off)
    float reverb = 0.3f; // Beads' own reverb on the grains (as on the module)
    std::array<float, kNumSynths> send {}; // how much of each synth goes in
    std::array<bool, kNumDrumVoices> triggers {}; // drums that gate the grains (none: Beads' own clock)
    int quality = 0;     // 0 digital, 1 vintage digital, 2 clean tape, 3 dirty tape
    bool freeze = false;
    bool musicalPitch = true;
};

// Rings: Mutable Instruments' resonator (the module's code), strummed by the notes of
// one synth part, so it plays in the song's key. The drums can excite it too.
struct RingsParams
{
    bool on = false;
    int source = 0;          // the synth whose notes strum it (0..2 arps, 3 chords)
    int model = 0;           // 0 modal, 1 sympathetic strings, 2 string, 3 FM, 4 sympathetic (quantized), 5 string + reverb
    int polyphony = 2;       // 1, 2 or 4
    int octave = 0;          // -2 .. +2, on the notes it is played
    float structure = 0.4f, brightness = 0.5f, damping = 0.6f, position = 0.3f; // 0..1, the module's knobs
    float tonic = 0.0f;      // pitch class of the song's key (for the quantized chords)
    int exciter = 0;         // 0 its own pluck, 1 the drums, 2 both
    float level = 0.0f;      // in the mix (0 = silent)
    float reverb = 0.2f, delay = 0.0f, beads = 0.0f; // sends: main reverb, delay, into Beads
};

// The mixer: channel mutes (solo is the caller's: it mutes the others), where each
// Beads send is taken from, and the returns. A muted channel's notes still play, so a
// pre-fader send keeps feeding Beads; its own sound and post-fader sends are silent.
// The order is Rings -> Delay -> Beads -> Reverb, so the returns can feed the later
// ones without a loop.
struct MixParams
{
    std::array<bool, kNumSynths> synthMute {};
    std::array<bool, kNumSynths> beadsPre {}; // Beads send before the fader and mute
    bool ringsMute = false, ringsBeadsPre = false;
    bool beadsMute = false;
    float beadsToReverb = 0.0f; // the grains into the main reverb
    float delayLevel = 1.0f, delayToReverb = 0.15f, delayToBeads = 0.0f;
    bool delayMute = false;
    float reverbLevel = 1.0f;
    bool reverbMute = false;
    // Space: how much each channel (each drum, the synths in order, Rings; see
    // kSpaceDrum0..) gives way, band by band, to the sum of the others; the deepest cut
    // and its Time (how long the cuts hold; 1 = a steady EQ, no envelope).
    std::array<float, kSpaceChannels> space {};
    float spaceDepthDb = 12.0f, spaceTime = kSpaceDefaultTime;
};

// A one-shot sample that replaces a drum voice's synthesized sound.
struct SampleData
{
    std::vector<float> left, right; // same length
    double sampleRate = 44100.0;
};

// Optional separate outputs. A part with buffers here is written to them (stereo,
// centred, soft-clipped) and left out of the main mix; null pointers stay in the mix.
struct Stems
{
    float* kit[2] {}; // the whole kit
    // Each drum alone and clean: without the kit's tone filter, drive and dirt, to be processed
    // in the DAW. With a kit output too, that one still carries the whole kit; without
    // one, these drums leave the main mix.
    float* drum[kNumDrumVoices][2] {};
    float* synth[kNumSynths][2] {};
    float* fx[2] {}; // the reverb return (and the delay's, unless it has its own)
    float* delay[2] {}; // the delay return
    float* beads[2] {}; // Beads' grains (else they go with the FX, or the mix)
    float* rings[2] {}; // Rings (dry; its sends still go to the effects)
};

class SoundEngine
{
public:
    SoundEngine();
    ~SoundEngine();
    SoundEngine(const SoundEngine&) = delete;
    SoundEngine& operator=(const SoundEngine&) = delete;

    void prepare(double sampleRate); // allocates; call before rendering
    void reset();                    // silences everything

    void setKit(const KitParams& params);
    void setSynth(int synth, const SynthParams& params);
    void setFx(const FxParams& params);
    void setCharacter(const CharacterParams& params);
    void setBeads(const BeadsParams& params);
    int beadsGrains() const; // grains sounding (for tests and meters)
    void setRings(const RingsParams& params);
    void setMix(const MixParams& params);

    // A drum voice plays this sample instead of its synthesized sound (nullptr: back to
    // the kit). The caller keeps the data alive while it is set. Tune, Decay (shorter
    // below 50 %), the voice's level and the kit bus still apply.
    void setDrumSample(int voice, const SampleData* sample);
    void triggerDrum(int voice, float velocity); // velocity 0..1
    // `id` identifies the note for its note-off (the MIDI out note); `pitch` is
    // what it sounds like (MIDI note number, fractional allowed).
    void noteOn(int synth, int id, float pitch, float velocity);
    void noteOff(int synth, int id);
    void allNotesOff();

    // Adds `numSamples` of stereo output to left/right (soft-clipped, times gain).
    void render(float* left, float* right, int numSamples, float gain, const Stems* stems = nullptr);

    // For tests and meters.
    int activeSynthVoices(int synth) const;
    bool drumActive(int voice) const;
    // Space's cut on a channel's band (dB, 0 or below) and the band's centre.
    float spaceCutDb(int channel, int band) const;
    static float spaceBandHz(int band);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gristo::sound
