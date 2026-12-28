#pragma once

#include "Parameters.h"
#include "ControlMap.h"
#include "Presets.h"
#include "gristo/sound/LiveInput.h"

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>

class GristoProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::Timer
{
public:
    explicit GristoProcessor(gristo::params::Edition edition = gristo::params::Edition::Full);
    ~GristoProcessor() override;
    // The full Gristo, or the Digitone edition: MIDI only, the same editor without the sounds.
    const gristo::params::Edition edition;
    bool isDigitoneEdition() const { return edition == gristo::params::Edition::Digitone; }

    // The Digitone edition's audio input (off until Setup switches it on; see EditorAudioIn.cpp).
    gristo::sound::LiveInput liveInput;

    // The loop station (the parameters loop...). It listens all the time, which takes about
    // 110 MB: so only from the first time the loops are used, and then again whenever the
    // project opens. Null before that.
    void useLoops();
    gristo::sound::Looper* looper() const { return looper_.load(std::memory_order_acquire); }
    void loopAction(int action, int arg); // ControlTarget::LoopPress ...
    // What the loops are made of: the audio input, or without one Gristo's own sound.
    bool loopsHearInput() const { return getMainBusNumInputChannels() > 0 || isDigitoneEdition(); }
    std::atomic<bool> liveGuarded { false }; // the live input howled and was turned down; the editor clears it

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState state;

    // Read by the editor for the playhead display.
    std::atomic<double> displayPpq { 0.0 };
    // Where the listener is: the block start lags into the speakers by about a buffer,
    // plus the audio device's own output latency (set by the standalone app). Playheads
    // and lit steps use this, so what you see lines up with what you hear.
    double heardPpq() const
    {
        const double latency = bufferSeconds_.load(std::memory_order_relaxed) + deviceLatencySeconds.load(std::memory_order_relaxed);
        return displayPlaying.load() ? std::max(0.0, displayPpq.load() - latency * displayBpm.load() / 60.0) : displayPpq.load();
    }
    std::atomic<double> deviceLatencySeconds { 0.0 };
    std::atomic<double> displayBpm { 120.0 };
    std::atomic<bool> displayPlaying { false };

    // Drawn modulation lane curves (see Parameters.h) and the editor's zoom.
    gristo::params::ModPointStore modPoints;
    gristo::params::StepEditStore stepEdits;
    gristo::params::CircleStore circleSteps; // Circles mode: the drums' rings (see gristo::encodeCircleStep)
    void setCircleStep(int voice, int step, int code);
    int circleStep(int voice, int step) const;
    // Hand edits of the drum steps (message thread): 0 as generated, 1 hit, 2 rest.
    // Hits played in on pads (MIDI pads or the on-screen ones) while Pad Record is on.
    gristo::params::PlayedStore playedSteps;
    int playedStep(int voice, int step) const;
    void clearPlayed(int voice); // -1: every drum
    // The on-screen pads: pressed at a velocity (0..1), and let go. Message thread.
    void pressPad(int voice, float velocity);
    void releasePad(int voice);
    int stepEdit(int voice, int step) const;
    void setStepEdit(int voice, int step, int edit);
    void clearStepEdits(int voice); // -1: every drum
    void stepEditsChanged() { paramGeneration_.fetch_add(1); } // after writing stepEdits directly
    void writeLanes(juce::ValueTree& lanes) const;
    void readLanes(const juce::ValueTree& lanes);
    void resetLanes(); // the starting curves

    PresetManager presets { *this };

    // The pattern as a MIDI file, `bars` long from bar 1, exactly as it plays now
    // (same groove, humanize, lanes, held notes). `part` is 0..kNumParts-1, kAllDrums
    // for the six drums on one track, or kAllParts for one track per sounding part.
    // Pitches are the musical ones, ready to drop on an instrument track: arps and
    // chords without their Out Shift, drums moved up from the split range to GM.
    // Message thread.
    // Every note of every part between two positions, as it plays now (for the
    // timeline). Muted parts are included. Message thread.
    struct NoteSpan
    {
        int part = 0;
        double start = 0.0, end = 0.0; // beats
        float velocity = 0.0f;
        int pitch = -1; // arps and chords
    };
    std::vector<NoteSpan> renderSpans(double startBeats, double endBeats) const;
    std::uint32_t parameterGeneration() const { return paramGeneration_.load(std::memory_order_relaxed); }

    // Runs the message-thread housekeeping (undo history, scenes, macro CCs) `ticks`
    // times, as its 100 Hz timer would. For tests, which have no message loop.
    void pump(int ticks) { for (int i = 0; i < ticks; ++i) timerCallback(); }

    // --- Undo: every finished edit (and preset / scene / dice) is one step back.
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    void undo();
    void redo();
    // --- A/B: two versions to compare. Switching keeps what you have as the side you
    // were on and brings back the other; the first time, B starts as a copy of A.
    int abSide() const { return abSide_; }
    void switchAB(int side);

    // --- Scenes: eight snapshots of everything musical. A recall waits for the next
    // bar while playing. Chain plays the stored scenes in order, each for chainBars.
    // MIDI: notes C1..G1 on channel 16 recall scenes 1..8.
    static constexpr int kNumScenes = 8;
    bool sceneUsed(int scene) const { return scene >= 0 && scene < kNumScenes && !scenes_[static_cast<size_t>(scene)].values.empty(); }
    void storeScene(int scene);
    void clearScene(int scene);
    void recallScene(int scene) { if (sceneUsed(scene)) pendingScene.store(scene); }
    // Morph: a blend of how things are when it starts and a stored scene. Knobs glide,
    // choices and switches change over halfway. Message thread.
    bool beginMorph(int scene);
    void setMorph(float amount); // 0 = where it started ... 1 = the scene
    void endMorph() { morphScene_ = -1; }
    std::atomic<int> currentScene { -1 }, pendingScene { -1 };
    std::atomic<bool> chainScenes { false };
    std::atomic<int> chainBars { 4 };
    void writeScenes(juce::ValueTree& parent) const;
    // Lane and macro routings to parameters, by parameter name: they still point at the
    // same parameter after an update adds or removes some.
    void writeRoutes(juce::ValueTree& parent) const;
    void readRoutes(const juce::ValueTree& parent);
    void readScenes(const juce::ValueTree& parent); // clears the scenes if there are none

    // --- Dice: new values for one section, or for every section that isn't locked.
    enum Section { DicePattern = 0, DiceGroove, DiceKit, DiceArp1, DiceArp2, DiceArp3, DiceChords,
                   DiceSound1, DiceSound2, DiceSound3, DiceSound4, NumSections };
    void dice(int section);
    void diceAll();
    // --- Variations: Dice as a choice. Four takes on a section (seeded), from near the
    // current settings to far (`distance` 0..1); the first plays at once, pickVariation
    // auditions another, keep / cancel ends it (cancel restores what was there).
    static constexpr int kNumVariations = 4;
    void startVariations(int section, float distance);
    void regenerateVariations(float distance); // new takes of the same section, same starting point
    void pickVariation(int index);
    void keepVariations();
    void cancelVariations();
    int variationSection() const { return variationSection_; }
    int variationPicked() const { return variationPicked_; }
    // A nudge instead of a reroll: 0 = nothing, small = variations of what is there,
    // 1 = the same as Dice. Locked sections stay as they are.
    void mutate(float amount);
    std::atomic<float> mutateAmount { 0.3f };
    // Catch: the harmony's current phrase (or the one that just ended) loops from now
    // on; again to let it wander. Message thread.
    void catchHarmony();
    bool harmonyCaught() const;
    std::atomic<int> diceLocks { 0 }; // bit per Section

    // --- Your own drum samples: a one-shot per voice, kept in Documents/Gristo/Samples
    // (files chosen elsewhere are copied there) and remembered by name.
    static juce::File samplesFolder();
    bool loadDrumSample(int voice, const juce::URL& source); // message thread; false if it can't be read
    void clearDrumSample(int voice);
    juce::String drumSampleName(int voice) const; // empty: the kit's own sound
    void writeSamples(juce::ValueTree& parent) const;
    void readSamples(const juce::ValueTree& parent);

    // --- MIDI controllers: learn any control, or load a ready-made layout.
    ControlMap controls;
    enum ControllerLayout { LaunchControlRhythm = 0, LaunchControlMelody, Apc40 };
    // Replaces what is bound on the layout's channel(s). LCXL: everything on `channel`.
    // APC40: its eight columns on `channel` .. `channel + 7`.
    void loadControllerLayout(int layout, int channel);

    static constexpr int kAllParts = -1, kAllDrums = -2;
    juce::MidiFile exportMidi(int bars, int part) const;
    juce::File exportMidiToTempFile(int bars, int part) const; // for drag and drop; empty on failure

    // On-screen keyboard (feeds the arps like MIDI in) and whether it's shown.
    juce::MidiKeyboardState keyboardState;
    std::atomic<bool> showKeys { false }; // the chord pads cover chords on touch screens
    std::atomic<float> uiScale { 0.0f }; // 0 = pick a size that fits the screen

    // Arp display: advances since the last reset, and the notes feeding each arp.
    std::array<std::atomic<std::int64_t>, gristo::kNumArps> displayArpCount {};
    std::array<std::array<std::atomic<int>, gristo::kMaxHeldNotes>, gristo::kNumArps> displayArpInput {};
    std::array<std::atomic<int>, gristo::kNumArps> displayArpInputCount {};
    // The harmony cell sounding now: (column + 5) * 8 + row, -1 = none / stopped.
    std::atomic<int> displayChordCell { -1 };
    std::atomic<int> displayProgressionSlot { -1 }; // Progression: the slot playing, -1 none
    // Plays a chord (a cell code) on the chords' sound to try it (message thread): it
    // sounds until auditionRelease(), and at least about a second.
    void auditionChord(int cellCode);
    // Loads one of the Vintage voice's ready-made patches (sound::vintagePatches()) into a
    // synth's parameters, the sound switched to Vintage. Message thread.
    void loadVintagePatch(int synth, int patch);
    void applyVintagePatch(int synth, const gristo::sound::VintagePatch& patch);
    // A part about to be edited on the Vintage panel while it plays another sound: it
    // switches to the Vintage voice, starting from that sound when the panel can express
    // it. 0 already Vintage, 1 carried over, 2 switched to the panel as it was.
    int adoptVintageVoice(int synth);
    void auditionRelease();
    // A whole progression, chord after chord at the tempo, while stopped (cell, beats).
    void auditionSequence(const std::vector<std::pair<int, int>>& chords);
    std::array<std::atomic<float>, gristo::kNumParts> displayActivity {}; // velocity of the latest note-on; the editor clears it
    // Space's cuts (dB), channel by channel (kit, synths, Rings), band by band.
    std::array<std::atomic<float>, gristo::sound::kSpaceChannels * gristo::sound::kSpaceBands> displaySpaceCut {};

private:
    std::atomic<double> bufferSeconds_ { 0.0 };
    // Audition: the cell asked for (and a counter, so the same one again plays again),
    // and the notes sounding with how many samples are left.
    std::atomic<int> auditionCell_ { -1 }, auditionRequest_ { 0 }, auditionReleasedFor_ { -1 }; // the press that was let go
    int auditionHandled_ = 0, auditionLeft_ = 0, auditionPlayed_ = 0;
    bool auditionReleased_ = false;
    std::vector<int> auditionNotes_;
    int auditionChannel_ = 1; // where the Digitone edition sent them
    std::array<std::atomic<int>, gristo::kMaxProgression> sequenceCells_ {}, sequenceBeats_ {};
    std::atomic<int> sequenceCount_ { 0 }; // 0: a single chord (auditionChord)
    int sequenceIndex_ = -1, sequenceLength_ = 0;
    gristo::BlockInfo transportFor(int numSamples);
    std::unique_ptr<gristo::sound::Looper> looperOwner_;
    std::atomic<gristo::sound::Looper*> looper_ { nullptr };
    juce::CriticalSection looperLock_; // making and preparing it; never taken by the audio thread
    int blockSize_ = 512;
    void playLoops(const gristo::BlockInfo& block, bool hasInput, float* left, float* right);

    // Everything the audio thread needs from the parameters, re-read only after a change.
    struct Settings
    {
        gristo::EngineParams engine;
        gristo::sound::KitParams kit;
        gristo::sound::SynthParams synths[gristo::sound::kNumSynths];
        gristo::sound::FxParams fx;
        gristo::sound::BeadsParams beads;
        gristo::sound::RingsParams rings;
        gristo::sound::MixParams mix;
        // Arp and chord parts that are muted (or soloed away): they still play inside, for
        // pre-fader sends and Rings, but send no MIDI.
        std::array<bool, gristo::kNumArps + 1> midiMuted {};
        gristo::sound::CharacterParams character;
        gristo::sound::LooperParams loops;
        gristo::TuneFollow tuneFollow = gristo::TuneFollow::KeyAndChord;
        int notes[gristo::kNumVoices] {}, channels[gristo::kNumParts] {}, shifts[gristo::kNumArps + 1] {};
        int octaves[gristo::sound::kNumSynths] {};
        bool latch[gristo::kNumArps] {};
        bool kitOn = true, freeRun = false, soundModulated = false, separateOuts = false;
        bool lfoOnSound = false; // an LFO routed to a sound setting: it is followed between the steps
        // Pads
        int padChannel = 10, padNotes[gristo::kNumVoices] {};
        bool padRecord = false, padRepeat = false;
        double padRateSteps = 1.0;
        float kitGain = 0.7f, freeTempo = 95.0f;
        // To hardware: MIDI clock and transport, and each lane as a CC (0 = off).
        bool clockOut = false;
        int laneCc[gristo::kNumModLanes] {}, laneCcChannel[gristo::kNumModLanes] {};
    };
    // Clock, Start / Stop and the lanes' CCs for this block, ahead of the notes.
    void writeHardwareMidi(const gristo::BlockInfo& block, juce::MidiBuffer& midi);
    bool hardwareWasPlaying_ = false;
    std::array<int, gristo::kNumModLanes> sentCc_ {}; // the last value sent per lane, -1 = none yet
    std::int64_t nextClockTick_ = 0, nextCcStep_ = 0; // the next clock pulse and lane step to send
    void parameterChanged(const juce::String& id, float value) override;
    void refreshSettings();
    // Lanes and macros routed to parameters the engine has no target for: their
    // offsets are worked out per 16th and the settings read again with them.
    void applyParameterModulation(std::int64_t step, bool playing);
    void readSettings();
    std::array<int, gristo::kNumModSources * gristo::kModSlotsPerLane> parameterTargets_ {};
    std::array<float, gristo::kNumModSources * gristo::kModSlotsPerLane> parameterOffsets_ {};
    std::array<bool, gristo::kNumModSources * gristo::kModSlotsPerLane> parameterTargetIsMacro_ {};
    int parameterTargetCount_ = 0;
    bool parameterOffsetsStale_ = false;
    void applySoundSettings(double step, bool playing); // lanes and LFOs on the sound knobs at a (fractional) 16th
    Settings settings_;

    void timerCallback() override; // message thread: undo history, scenes, macro CCs
    void setValue(const juce::String& id, float value);
    std::vector<Snapshot> undo_, redo_;
    Snapshot ab_[2];
    int abSide_ = 0;
    using ParamValues = std::vector<std::pair<juce::String, float>>; // parameter id, plain value
    ParamValues* diceSink_ = nullptr;   // while set, dice() collects its settings here instead of applying them
    juce::Random* diceRandom_ = nullptr;
    ParamValues variationOriginal_;
    std::array<ParamValues, kNumVariations> variations_;
    int variationSection_ = -1, variationPicked_ = -1;
    juce::int64 variationSeed_ = 1;
    void applySettings(const ParamValues& settings);
    Snapshot lastSnapshot_;
    int historyTick_ = 0;
    std::array<Snapshot, kNumScenes> scenes_;
    Snapshot morphFrom_;
    int morphScene_ = -1;

    bool setDrumSampleFile(int voice, const juce::File& file);
    mutable juce::SpinLock sampleLock_;
    std::array<std::shared_ptr<gristo::sound::SampleData>, gristo::kNumVoices> samples_;
    std::array<juce::String, gristo::kNumVoices> sampleNames_;
    std::vector<std::shared_ptr<gristo::sound::SampleData>> retiredSamples_; // still in use by the audio thread for a moment
    std::atomic<bool> samplesChanged_ { false };
    std::int64_t sceneRequestBar_ = -1, chainQueuedBar_ = -1;
    int lastPending_ = -1;
    void applyControl(const ControlTarget& target, float value, bool fromNote);
    std::atomic<std::uint32_t> paramGeneration_ { 1 };
    std::uint32_t seenGeneration_ = 0;

    gristo::Engine engine_;
    static BusesProperties inputsFor(gristo::params::Edition edition);
    gristo::sound::SoundEngine sound_;
    bool soundWasOn_ = true;
    double lastBpm_ = 120.0;
    std::vector<gristo::OutputEvent> events_;
    // What each note-on was actually sent as, so its note-off matches even if the
    // note or channel setting changed in between (no hanging notes in the host).
    std::array<std::pair<int, int>, gristo::kNumVoices> drumSent_ {}; // note, channel
    std::array<std::array<juce::int8, 128>, gristo::kChordVoice + 1> sentChannel_ {};
    double sampleRate_ = 48000.0;
    double freePpq_ = 0.0;

    // Pads: the hits that came in this block (velocity 0: let go), each pad's state, and
    // what is played into the song.
    struct PadEvent
    {
        int offset = 0, voice = 0;
        float velocity = 0.0f;
    };
    std::array<PadEvent, 128> padEvents_ {};
    int padEventCount_ = 0;
    struct Pad
    {
        bool held = false;
        float velocity = 0.0f;
        double releasedAt = -1.0;      // beats: let go during this block (repeats until then still play)
        double nextRepeat = 0.0;       // beats: when a held pad with note repeat sounds next
        std::int64_t rolledStep = -1;  // the step a fast repeat last recorded as a roll
        double suppressUntil = -1.0;   // beats: the engine's own hit of a just-recorded step is skipped till then
        double suppressFrom = 0.0;
        int offIn = -1;                // samples until the live hit's MIDI note-off
    };
    std::array<Pad, gristo::kNumVoices> pads_ {};
    std::array<std::atomic<float>, gristo::kNumVoices> uiPadPress_ {}; // > 0: pressed at this velocity
    std::array<std::atomic<bool>, gristo::kNumVoices> uiPadRelease_ {};
    double padClock_ = 0.0;            // beats, running while stopped (note repeat without the song)
    double lastPpqEnd_ = -1.0;
    std::atomic<bool> recordingTake_ { false }; // a take in progress: one undo step when it ends
    int padVoice(int note) const;
    void playPads(const gristo::BlockInfo& block, double beatsPerSample);
    void recordPadHit(int voice, double beats, float velocity, int repeat, double bpm);
    void addLiveEvent(const gristo::OutputEvent& event);

    // MIDI in: notes held now (press order) and the last chord, for Latch.
    void handleMidiInput(const juce::MidiBuffer& midi);
    static int chordKeyIndex(int note); // -1: not a chord key, -2: a black key between them
    std::array<int, gristo::kMaxHeldNotes> held_ {};
    int heldCount_ = 0;
    std::array<int, gristo::kMaxHeldNotes> latched_ {};
    int latchedCount_ = 0;
    // Chords' Keys clock: the white keys from C1 held now (index of the chord, press order).
    std::array<int, gristo::kMaxHeldNotes> chordKeys_ {};
    int chordKeyCount_ = 0;
    bool wasFreeRunning_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GristoProcessor)
};
