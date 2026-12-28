#pragma once

#include <atomic>
#include <gristo/Engine.h>
#include <gristo/Macros.h>
#include <gristo/Tuning.h>
#include <gristo/sound/Looper.h>
#include <gristo/sound/Sound.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace gristo::params {

// Parameter IDs. Per-voice parameters are suffixed with the voice index (0..5).
inline const juce::String mapX = "mapX";
inline const juce::String mapY = "mapY";
inline const juce::String chaos = "chaos";
inline const juce::String fill = "fill";
inline const juce::String probability = "prob";
inline const juce::String fillRandom = "fillRnd";
inline const juce::String voiceHumanize = "human";
inline const juce::String voiceLength = "len";     // polymeter: steps before the voice loops
inline const juce::String voiceRatchet = "ratch";
inline const juce::String voiceSwing = "swing";
inline const juce::String voiceCondition = "cond"; // trig condition (every bar, 1st of 2, ...)
// Each drum's own sound
inline const juce::String drumTune = "dTune";
inline const juce::String drumDecay = "dDecay";
inline const juce::String drumTone = "dTone";
inline const juce::String drumPunch = "dPunch";
inline const juce::String drumNoise = "dNoise";
inline const juce::String drumDrive = "dDrive";
inline const juce::String drumPan = "dPan";
inline const juce::String drumBody = "dBody";
inline const juce::String drumBodyTune = "dBodyTune";
inline const juce::String drumBodyDecay = "dBodyDec";
inline const juce::String drumBodyType = "dBodyType";
inline const juce::String drumEngine = "dEngine";
inline const juce::String drumFilter = "dFilter";
inline const juce::String drumCutoff = "dCut";
inline const juce::String synthBody = "synBody";
inline const juce::String synthBodyType = "synBodyType";
inline const juce::String synthBodyTune = "synBodyTune";
inline const juce::String synthBodyDecay = "synBodyDec";
inline const juce::String synthOctave = "synOct"; // per synth: the built-in sound only, not the MIDI out
inline const juce::String synthTone = "synTone";      // per synth x knob: the sound's own eight controls
inline const juce::String synthFilter = "synFilter";  // per synth: the filter model (0 as designed)
inline const juce::String synthAlgo = "synAlgo";      // per synth: the FM algorithm (0 as designed)
inline const juce::String voiceDynamics = "dyn";
inline const juce::String partMute = "partMute"; // per part: 6 drums, 3 arps, chords
inline const juce::String partSolo = "partSolo";
inline const juce::String probabilityRandom = "probRnd";
inline const juce::String velMin = "velMin";
inline const juce::String velMax = "velMax";
// Modulation (performer lanes): bars per lane, and per lane x slot a target + amount.
inline const juce::String modBars = "modBars";
inline const juce::String modWave = "modWave"; // Drawn or an LFO shape
inline const juce::String modRate = "modRate";
inline const juce::String modTarget = "modTgt";
inline const juce::String modAmount = "modAmt";
inline const juce::String note = "note";
inline const juce::String linear = "linear";
inline const juce::String timing = "timing";
inline const juce::String shuffle = "shuffle";
inline const juce::String feeling = "feeling";
inline const juce::String feelMs = "feelMs";
inline const juce::String humanize = "humanize";
inline const juce::String humanizeLock = "humanizeLock";
inline const juce::String dynamics = "dynamics";
inline const juce::String variation = "variation";
inline const juce::String noteLength = "noteLength";
inline const juce::String voiceChannel = "chan"; // per voice MIDI channel

// Arps (prefix + arp index; triggers: arpTrig<arp>_<voice>)
inline const juce::String arpOn = "arpOn";
inline const juce::String arpMode = "arpMode";
inline const juce::String arpTrigger = "arpTrig";
inline const juce::String arpReset = "arpReset";
inline const juce::String arpDivide = "arpDiv";
inline const int kArpDivideChoices[] = { 1, 2, 3, 4, 6, 8 };
inline const juce::String arpChannel = "arpChan";
inline const juce::String arpLatch = "arpLatch";
inline const juce::String arpOrder = "arpOrder";
inline const juce::String arpOctaves = "arpOct";
inline const juce::String arpRoot = "arpRoot";
inline const juce::String arpScale = "arpScale";
inline const juce::String arpLength = "arpLen";
inline const juce::String arpDensity = "arpDens";
inline const juce::String arpAccent = "arpAcc";
inline const juce::String arpSlide = "arpSlide";
inline const juce::String arpMutate = "arpMut";
inline const juce::String arpSeed = "arpSeed";
inline const juce::String arpGate = "arpGate";
inline const juce::String arpGateVar = "arpGateVar"; // Generate: each step's own length
inline const juce::String arpVelMin = "arpVelMin";
inline const juce::String arpVelMax = "arpVelMax";
inline const juce::String arpShift = "arpShift";
inline const juce::String arpProbability = "arpProb";
inline const juce::String arpProbabilityRandom = "arpProbRnd";
inline const juce::String arpFollow = "arpFollow";

// Harmony (the chord part)
inline const juce::String chordOn = "chOn";
inline const juce::String chordKey = "chKey";
inline const juce::String chordMinor = "chMinor";
inline const juce::String chordHomeX = "chHomeX";
inline const juce::String chordHomeY = "chHomeY";
inline const juce::String chordMode = "chBy";       // Wander / Keys
inline const juce::String chordWander = "chWander";
inline const juce::String chordRate = "chRate";     // length of one chord
inline const juce::String chordPhrase = "chPhrase"; // bars before the walk starts again from home
inline const juce::String chordFrozen = "chFrozen"; // Catch: the phrase below loops
inline const juce::String chordLoop = "chLoop";
inline const juce::String chordSeed = "chSeed";
inline const juce::String chordOctave = "chOct";
inline const juce::String chordPlay = "chPlay";
inline const juce::String chordStab = "chStab";
inline const juce::String chordGate = "chGate";
inline const juce::String chordVelMin = "chVelMin";
inline const juce::String chordVelMax = "chVelMax";
inline const juce::String chordChannel = "chChan";
inline const juce::String chordShift = "chShift";
inline const int kChordRateSteps[] = { 8, 16, 32 };
inline const int kChordPhraseBars[] = { 2, 4, 8 };
// The big knobs
inline const juce::String busy = "busy";
inline const juce::String loose = "loose";
inline const juce::String wild = "wild";
inline const juce::String dirt = "dirt";
inline const juce::String grit = "grit";
inline const juce::String alive = "alive";
inline const juce::String space = "space";
inline const juce::String chordVoicing = "chVoicing";
inline const juce::String chordStrum = "chStrum";
inline const juce::String chordNoteChance = "chChance";
inline const juce::String chordStrumDir = "chStrumDir";
inline const int kChordLowestNotes[] = { 36, 48, 60, 72 };
inline const int kResetBarChoices[] = { 1, 2, 4, 8, 16 };
// Built-in sounds (kitOn / kitGain are the master Sound switch and level)
inline const juce::String kitType = "kitType";
inline const juce::String kitTune = "kitTune";
inline const juce::String kitDecay = "kitDecay";
inline const juce::String kitTone = "kitTone";
inline const juce::String kitDrive = "kitDrive";
inline const juce::String drumLevel = "lvl"; // per voice
inline const juce::String kitReverb = "kitRev";
inline const juce::String kitDelay = "kitDly";
inline const juce::String synthSound = "synSnd"; // per synth from here on (arps, then the chords)
inline const juce::String synthCutoff = "synCut";
inline const juce::String synthResonance = "synRes";
inline const juce::String synthEnv = "synEnv";
inline const juce::String synthAttack = "synAtk";
inline const juce::String synthRelease = "synRel";
inline const juce::String synthGlide = "synGld";
inline const juce::String synthLevel = "synLvl";
inline const juce::String synthReverb = "synRev";
inline const juce::String synthDelay = "synDly";
inline const juce::String synthDuck = "synDuck";
inline const juce::String fxSize = "fxSize";
inline const juce::String fxTime = "fxTime";
inline const juce::String fxFeedback = "fxFb";
inline const juce::String fxShimmer = "fxShim";
// Beads (granular, fed by the synths, gated by the drums)
inline const juce::String beadsLevel = "bdsLevel";
inline const juce::String beadsReverb = "bdsRev";
inline const juce::String beadsDensity = "bdsDens";
inline const juce::String beadsTime = "bdsTime";
inline const juce::String beadsSize = "bdsSize";
inline const juce::String beadsPitch = "bdsInterval"; // a musical interval (see kBeadsIntervals)
inline const float kBeadsIntervals[] = { -24.0f, -19.0f, -17.0f, -12.0f, -7.0f, -5.0f, 0.0f, 5.0f, 7.0f, 12.0f, 17.0f, 19.0f, 24.0f };
inline const juce::String beadsShape = "bdsShape";
inline const juce::String beadsTimeRandom = "bdsTimeRnd";
inline const juce::String beadsSizeRandom = "bdsSizeRnd";
inline const juce::String beadsPitchRandom = "bdsPitchRnd";
inline const juce::String beadsShapeRandom = "bdsShapeRnd";
inline const juce::String beadsFeedback = "bdsFb";
inline const juce::String beadsQuality = "bdsQual";
inline const juce::String beadsFreeze = "bdsFreeze";
inline const juce::String beadsMusical = "bdsMusic";
inline const juce::String beadsTrigger = "bdsTrig"; // per drum voice
inline const juce::String beadsSend = "bdsSend";    // per synth
inline const float kDelayBeatChoices[] = { 0.25f, 0.5f, 0.75f, 1.0f }; // 1/16, 1/8, dotted 1/8, 1/4
inline const juce::String kitOn = "kitOn";
inline const juce::String separateOuts = "sepOuts"; // parts to their own output buses
inline const juce::String kitGain = "kitGain";
inline const juce::String freeRun = "freeRun";
inline const juce::String freeTempo = "freeTempo";
// Rings (Mutable Instruments' resonator, strummed by a part's notes)
inline const juce::String ringsOn = "rngOn";
inline const juce::String ringsSource = "rngSrc";
inline const juce::String ringsModel = "rngModel";
inline const juce::String ringsPolyphony = "rngPoly";
inline const juce::String ringsOctave = "rngOct";
inline const juce::String ringsStructure = "rngStruct";
inline const juce::String ringsBrightness = "rngBright";
inline const juce::String ringsDamping = "rngDamp";
inline const juce::String ringsPosition = "rngPos";
inline const juce::String ringsExciter = "rngExc";
inline const juce::String ringsLevel = "rngLevel";
inline const juce::String ringsReverb = "rngRev";
inline const juce::String ringsDelay = "rngDly";
inline const juce::String ringsBeads = "rngBeads";

// The mixer (see sound::MixParams) and the delay as its own effect
inline const juce::String beadsPre = "bdsPre";     // per synth: Beads send before the fader / mute
inline const juce::String ringsMute = "rngMute";
inline const juce::String ringsSolo = "rngSolo";
inline const juce::String ringsBeadsPre = "rngPre";
inline const juce::String beadsMute = "bdsMute";
inline const juce::String beadsSolo = "bdsSolo";
inline const juce::String beadsToReverb = "bdsToRev";
inline const juce::String delayType = "dlyType";
inline const juce::String delayAge = "dlyAge";
inline const juce::String delayPing = "dlyPing";
inline const juce::String delayLevel = "dlyLevel";
inline const juce::String delayMute = "dlyMute";
inline const juce::String delayToReverb = "dlyToRev";
inline const juce::String delayToBeads = "dlyToBeads";
inline const juce::String reverbLevel = "revLevel";
inline const juce::String reverbMute = "revMute";
// Yield: each channel gives way, band by band, to the others (see sound::MixParams space)
inline const juce::String yieldKit = "yldKit";
inline const juce::String yieldSynth = "yldSyn"; // + synth index
inline const juce::String yieldRings = "yldRings";
inline const juce::String yieldDepth = "yldDepth";
inline const juce::String yieldSpeed = "yldSpeed"; // unused since yieldTime; old states are carried over
inline const juce::String yieldTime = "yldTime";   // how long the cuts hold; the top is a steady EQ
inline const juce::String arpClock = "arpClock";   // per arp: what steps it, the drums' hits or a note value
inline const juce::String yieldDelay = "yldDly";   // the returns' Yield: they duck under the dry parts
inline const juce::String yieldBeads = "yldBeads";
inline const juce::String yieldReverb = "yldRev";
inline const juce::String drumYield = "dYield";    // + drum: against the kit's Yield, 0.5 = the same
// Each drum's Shape (after its engine) and its Layer, a second engine struck with it
inline const juce::String drumResonance = "dReso";
inline const juce::String drumFilterEnv = "dFEnv";
inline const juce::String drumAttack = "dAttack";
inline const juce::String drumVelocity = "dVelo";
inline const juce::String drumCrush = "dCrush";
inline const juce::String drumLayer = "dLayer";
inline const juce::String drumLayerLevel = "dLayLvl";
inline const juce::String drumLayerTune = "dLayTune";
inline const juce::String drumLayerDecay = "dLayDec";
// Pads: finger drumming from MIDI pads (or the on-screen ones) into the drums
inline const juce::String padRecord = "padRec";     // overdubs what is played while the song runs
inline const juce::String padRepeat = "padRpt";     // note repeat: a held pad rolls at padRate
inline const juce::String padRate = "padRate";
inline const juce::String padQuantize = "padQuant"; // played hits: 0 as played .. 1 on the grid
inline const juce::String padChannel = "padChan";   // 0 off, else the MIDI channel the pads send on
inline const juce::String padNote = "padNote";      // + drum: the note that plays it

// Rhythm: a clock divider per drum; Every and Chance for chord stabs; Push and
// Re-strike for held chords.
inline const juce::String voiceDivide = "dDiv";
inline const juce::String chordStabEvery = "chStabEvery";
inline const juce::String chordStabChance = "chStabChance";
inline const juce::String chordPush = "chPush";
inline const juce::String chordRestrike = "chRestrike";
inline const juce::String chordProgression = "chProg"; // per slot (0..15): a cell code, -1 = empty
inline const juce::String patternMode = "patMode"; // Map or Circles
inline const juce::String chordReset = "chReset";    // the progression's way back to the 1
inline const juce::String arpTrigMute = "arpTrigMute"; // per arp: triggers pre (0) or post (1) mute/solo
inline const juce::String chordStabMute = "chStabMute";
inline const juce::String chordComp = "chComp"; // how much the chords improvise their rhythm (grace notes, answers)
// The LFOs (per LFO k: lfoWave<k>...; their slots lfoTgt<k>_<slot> / lfoAmt<k>_<slot>).
inline const juce::String lfoWave = "lfoWave";
inline const juce::String lfoSync = "lfoSync";     // 0 synced to the tempo, 1 free (Hz)
inline const juce::String lfoRate = "lfoRate";     // synced: a note value
inline const juce::String lfoHz = "lfoHz";         // free: Hz
inline const juce::String lfoDejaVu = "lfoDejaVu";
inline const juce::String lfoLength = "lfoLen";
inline const juce::String lfoTarget = "lfoTgt";
inline const juce::String lfoAmount = "lfoAmt";

// The Vintage voice's panel, per synth (laneId(id, synth)): every value as it is.
// Its Cutoff, Resonance, Env, Attack, Release, Glide and filter model are the synth's
// own parameters (synthCutoff...), shared with the Sound panel and the lanes.
struct VintageKnob
{
    const char* id;
    const char* name;
    float sound::VintageParams::*field;
    float min, max, def;
    float centre; // > 0: the value at the knob's middle (times, rates)
    enum Unit { Plain, Percent, Wave, Seconds, Hz, Cents, Semitones } unit;
};
const std::vector<VintageKnob>& vintageKnobs();
inline const juce::String vintageUnison = "vtUnison";
inline const juce::String vintageSync = "vtSync";
inline const juce::String vintageSubSquare = "vtSubSq";
inline const juce::String vintageMono = "vtMono";
inline const juce::String vintageChorus = "vtChorus";
inline const juce::String voiceLock = "lock";        // per drum: keeps its groove (plays its ring)
inline const juce::String chordProgBeats = "chProgBeats"; // per slot: its length in quarters, 0 = the chord length
constexpr int kLegacyProgressionSlots = 8; // the first eight slots sit where they always did in the layout
inline const int kChordPushSteps[] = { 0, 1, 2, 4, -1, -2, -4 }; // On the 1, early 1/16, 1/8, 1/4, late 1/16, 1/8, 1/4
inline const int kRestrikeSteps[] = { 0, 2, 3, 4, 6, 8, 16 }; // off, 1/8, dotted 1/8, 1/4, dotted 1/4, 1/2, 1 bar

// MIDI out to hardware: clock and transport, and the lanes as CCs (per lane: the CC
// number, 0 = off, and its channel).
inline const juce::String clockOut = "clkOut";
inline const juce::String laneCc = "laneCc";
inline const juce::String laneCcChannel = "laneCcCh";

// The loop station (see gristo/sound/Looper.h): per loop, laneId(id, loop).
inline const juce::String loopLevel = "loopLevel";
inline const juce::String loopMute = "loopMute";
inline const juce::String loopYield = "loopYield";
inline const juce::String loopReverb = "loopReverb";
inline const juce::String loopEcho = "loopEcho";
inline const juce::String loopRepeats = "loopRepeats";
inline const juce::String loopWear = "loopWear";
inline const juce::String loopSpeed = "loopSpeed";
inline const juce::String loopReverse = "loopReverse";
inline const juce::String loopFx = "loopFx"; // the two changers, slotId(id, loop, slot)
inline const juce::String loopFxOn = "loopFxOn";
inline const juce::String loopFxKnob = "loopFxKnob";
// ... and once for all of them
inline const juce::String loopLength = "loopLength";
inline const juce::String loopDub = "loopDub";
inline const juce::String loopStraightOn = "loopThen";
inline const juce::String loopInput = "loopInput"; // which side of the input
inline const juce::String loopLate = "loopLate";   // how late the input arrives, in ms
inline const juce::String loopLiveLevel = "loopLive";
inline const juce::String loopLiveYield = "loopLiveYield";
inline const juce::String loopLiveReverb = "loopLiveRev";
inline const juce::String loopLiveEcho = "loopLiveEcho";
inline const juce::String loopTune = "loopTune";
inline const juce::String loopTuneSlow = "loopTuneSlow";
inline const juce::String loopTuneFollow = "loopTuneTo";
inline const juce::String loopReverbKind = "loopRevKind";
inline const juce::String loopReverbSize = "loopRevSize";
inline const juce::String loopReverbLevel = "loopRevLevel";
inline const juce::String loopReverbYield = "loopRevYield";
inline const juce::String loopEchoTime = "loopEchoTime";
inline const juce::String loopEchoFeedback = "loopEchoFb";
inline const juce::String loopEchoLevel = "loopEchoLevel";
inline const juce::String loopEchoYield = "loopEchoYield";
inline const juce::String loopYieldDepth = "loopYldDepth";
inline const juce::String loopYieldTime = "loopYldTime";
// Wayward's effects in the loops' mixer (LoopReturns.h)
inline const juce::String loopReverbMedium = "loopRevMedium";
inline const juce::String loopReverbRoom = "loopRevRoom";
inline const juce::String loopReverbSmear = "loopRevSmear";
inline const juce::String loopReverbCharacter = "loopRevChar";
inline const juce::String loopReverbTone = "loopRevTone";
inline const juce::String loopFreeze = "loopFreeze";
inline const juce::String loopEchoKind = "loopEchoKind";
inline const juce::String loopEchoTone = "loopEchoTone";
inline const juce::String loopEchoWobble = "loopEchoWob";
inline const juce::String loopEchoStep = "loopEchoStep"; // laneId(id, 0 or 1): the second and third echo
inline const juce::String loopTape = "loopTape";
inline const juce::String loopTapeAge = "loopTapeAge";
inline const juce::String loopTapeDrive = "loopTapeDrive";
inline const juce::String loopFilter = "loopFilter";
inline const juce::String loopFilterCutoff = "loopFiltCut";
inline const juce::String loopFilterRing = "loopFiltRing";
inline const juce::String loopFilterTouch = "loopFiltTouch";
inline const int kLoopBars[] = { 0, 1, 2, 4, 8, 16 };                 // 0: until the next press
inline const float kLoopSpeeds[] = { 0.5f, 1.0f, 2.0f };
inline const int kLoopEchoSteps[] = { -24, -12, -7, -5, 0, 5, 7, 12, 24 }; // semitones
inline const float kLoopEchoBeats[] = { 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };

// Beads-style random modulation amounts
inline const juce::String mapRandom = "mapRnd";
inline const juce::String shuffleRandom = "shuffleRnd";
inline const juce::String feelRandom = "feelRnd";

// Indexed ids ("fill2", "modTgt1_3"). Built once per thread and cached, so the audio
// thread doesn't allocate a string for every parameter it reads each block.
juce::String voiceId(const juce::String& base, int voice);
// Macros: value macro<k>, slots macTgt<k>_<slot> / macAmt<k>_<slot>.
inline const juce::String macroValue = "macro";
inline const juce::String macroTarget = "macTgt";
inline const juce::String macroAmount = "macAmt";
juce::String sourceTargetId(int source, int slot); // source: lane 0..3, then macro 0..7
juce::String sourceAmountId(int source, int slot);
juce::String laneId(const juce::String& base, int lane);
// After the first processor has read every parameter once: the id cache stops growing,
// so reading it from the audio thread never allocates.
void freezeIdCache();
int idCacheMissCount(); // ids built since the freeze (none should come from the audio thread)
juce::String slotId(const juce::String& base, int lane, int slot);

// Drawn lane curves live outside the parameter tree (they are not automatable):
// written by the editor, read lock-free by the audio thread.
using ModPointStore = std::array<std::atomic<float>, kNumModLanes * kMaxModPoints>;
// Hand-edited drum steps (see PatternParams::edits), voice * kPatternSteps + step.
using StepEditStore = std::array<std::atomic<int>, kNumVoices * kPatternSteps>;
// Circles mode: each drum's ring of steps (encodeCircleStep), voice * kPatternSteps + step.
using CircleStore = std::array<std::atomic<int>, kNumVoices * kPatternSteps>;
// Hits played in on pads, as CircleStep codes (see PatternParams::played), the same shape.
using PlayedStore = CircleStore;
// Note repeat rates, in steps (16ths) between hits.
inline constexpr double kPadRateSteps[] = { 2.0, 4.0 / 3.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0 };
inline std::atomic<float>& lanePoint(ModPointStore& store, int lane, int index) { return store[static_cast<size_t>(lane * kMaxModPoints + index)]; }
inline const std::atomic<float>& lanePoint(const ModPointStore& store, int lane, int index) { return store[static_cast<size_t>(lane * kMaxModPoints + index)]; }
inline int barsForChoice(int choice) { return choice <= 0 ? 1 : choice == 1 ? 2 : 4; }

// "C1 · 36" (middle C = C3, the Ableton / Cubase convention; the number is unambiguous).
inline juce::String noteDisplayName(int noteNumber)
{
    return juce::MidiMessage::getMidiNoteName(noteNumber, true, true, 3) + juce::String::fromUTF8(" \xc2\xb7 ") + juce::String(noteNumber);
}

// Which app the parameters are for: the full Gristo, or the Digitone edition (MIDI only,
// for an Elektron Digitone). The ids are the same, so presets move between them; only
// the defaults differ (the routing and the built-in sound).
enum class Edition { Full, Digitone };
juce::AudioProcessorValueTreeState::ParameterLayout createLayout(Edition edition = Edition::Full);

// Lane and macro targets: the engine's own targets (0 .. mod::kNumTargets - 1, with
// rings on the knobs), then every other parameter of the plugin.
constexpr int kMaxTargets = mod::kNumTargets + 1024;
void registerParameterTargets(const juce::AudioProcessor& processor); // once the parameters exist
int numParameterTargets();
int parameterTarget(const juce::String& paramId); // -1: not a target (routing, the slots themselves)
const juce::String& parameterTargetId(int target);
juce::String targetDisplayName(int target);

// Offsets (in normalised units) added to parameters while they are read, on the
// calling thread: how lanes reach parameters the engine has no target for.
struct ParamOffsets
{
    struct Entry
    {
        const juce::String* id = nullptr;
        float offset = 0.0f;
    };
    std::array<Entry, kNumModSources * kModSlotsPerLane> entries {};
    int count = 0;
};
void setActiveOffsets(const ParamOffsets* offsets);

// Reads the current parameter values into engine parameters. Lock-free (atomic
// loads only), so it is safe on both the audio and the message thread.
EngineParams readEngineParams(const juce::AudioProcessorValueTreeState& state, const ModPointStore& lanes, const StepEditStore* edits = nullptr,
                              const CircleStore* circles = nullptr, const CircleStore* played = nullptr);

// Built-in sound settings (also lock-free).
sound::KitParams readKitParams(const juce::AudioProcessorValueTreeState& state);
sound::SynthParams readSynthParams(const juce::AudioProcessorValueTreeState& state, int arp);
sound::FxParams readFxParams(const juce::AudioProcessorValueTreeState& state);
sound::BeadsParams readBeadsParams(const juce::AudioProcessorValueTreeState& state);
sound::RingsParams readRingsParams(const juce::AudioProcessorValueTreeState& state);
// Mutes (solo included: parts, Rings and Beads solo together) and the returns.
sound::MixParams readMixParams(const juce::AudioProcessorValueTreeState& state);
// The loops, all but where their sound comes from and what the tuning may land on (the
// processor knows). `lateMs`: how late the input arrives.
sound::LooperParams readLooperParams(const juce::AudioProcessorValueTreeState& state, float& lateMs, TuneFollow& follow);
sound::CharacterParams readCharacterParams(const juce::AudioProcessorValueTreeState& state);

} // namespace gristo::params
