#pragma once

#include "PluginProcessor.h"
#include "Widgets.h"

#include <map>

#include <juce_audio_utils/juce_audio_utils.h>

// The whole UI at its design size (1280 x 790). GristoEditor scales it.
class GristoView : public juce::Component, public juce::DragAndDropContainer, private juce::Timer
{
public:
    static constexpr int kWidth = 1280;
    static constexpr int kHeight = 790;

    explicit GristoView(GristoProcessor&);
    ~GristoView() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

    std::function<void(float)> onScaleChosen;
    std::function<void()> onKeysToggled;
    std::function<void()> onSettingsRequested; // mobile: the editor shows its settings overlay
    void setScaleLabel(float scale);

    // Mobile pages: the editor hosts the header controls itself and shows one region
    // of the view at a time.
    std::vector<juce::Component*> headerControls();
    void setHeaderExternal(bool external) { headerExternal_ = external; resized(); }
    void showBottomPage(int page);
    int lastArpPage() const { return lastArpPage_; } // the arp page shown last (1..kNumArps)
    std::function<void(int)> onBottomPageChanged;     // the panel's own tabs changed the page
    void showHelp(juce::Component* component) { showHelpFor(component); }
    juce::String helpTitle() const { return helpTitle_; }
    juce::String helpText() const { return helpText_; }
    std::function<void()> onHelpChanged;

    // Tap-to-route: after a lane chip is tapped, the next tap on a target routes it.
    void armLane(int lane);
    void disarmLane();
    int armedLane() const { return armedLane_; }
    std::function<void()> onArmChanged;
    static constexpr int kChordsPageIndex = 1 + gristo::kNumArps;
    static constexpr int kSoundsPageIndex = 2 + gristo::kNumArps;

private:
    struct Knob
    {
        ModSlider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    struct Toggle
    {
        juce::ToggleButton button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };
    struct Choice
    {
        juce::ComboBox box;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };
    struct SlotRow
    {
        juce::ComboBox target;
        ModSlider amount;
        std::unique_ptr<ComboIdAttachment> targetAttachment; // by id: the list holds every parameter
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amountAttachment;
    };

    void timerCallback() override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    int morphing_ = -1; // the scene being morphed to by a sideways drag on its button
    void showHelpFor(juce::Component* component);
    void showMessage(const juce::String& title, const juce::String& text); // in the help line
    static void setHelp(juce::Component& component, const juce::String& title, const juce::String& text);
    static void setHelp(Knob& knob, const juce::String& title, const juce::String& text);

    void setupKnob(Knob&, const juce::String& paramId, const juce::String& text);
    void setupRandomKnob(Knob&, const juce::String& paramId, const juce::String& text);
    void setupCellKnob(Knob&, const juce::String& paramId, bool isRandom);
    void setupToggle(Toggle&, const juce::String& paramId, const juce::String& text);
    void setupChoice(Choice&, const juce::String& paramId, const juce::String& text);
    static void placeKnob(Knob&, juce::Rectangle<int> area);

    // Modulation
    void selectLane(int lane);
    void selectAnySource(int source); // a lane's or an LFO's tab, or a macro's routing
    void assignLane(int lane, int target);
    void makeTarget(juce::Component& widget, ModDropTarget& dropTarget, int target);
    // Right-click on a knob. `macro` >= 0: the knob is that macro (it can be moved by a
    // lane, not by another macro, and its menu shows its own routing).
    void showModMenu(int target, juce::Component& knob, int macro = -1);
    int knobTarget(const juce::Component& knob) const; // the knob's parameter target, -1: none
    void updateModulationDisplay(const gristo::EngineParams& params);
    void setParameter(const juce::String& id, float value);
    void showSizeMenu();

    GristoProcessor& processor_;
    juce::SharedResourcePointer<GristoLookAndFeel> lookAndFeel_;
    gristo::Engine previewEngine_;

    MapPad mapPad_;
    PatternView patternView_;
    TimelineView timelineView_;
    juce::Label nodeLabel_;
    juce::TextButton sizeButton_, keysButton_ { "Keys" };

    Knob chaos_, variation_, mapRandom_;
    Knob fills_[gristo::kNumVoices];
    Knob fillRandoms_[gristo::kNumVoices];
    Knob probabilities_[gristo::kNumVoices];
    Knob probabilityRandoms_[gristo::kNumVoices];
    Knob voiceHumanize_[gristo::kNumVoices];
    Knob voiceDynamics_[gristo::kNumVoices];
    Knob voiceRatchet_[gristo::kNumVoices], voiceSwing_[gristo::kNumVoices];
    std::unique_ptr<NumberSelector> voiceLengths_[gristo::kNumVoices], voiceDivides_[gristo::kNumVoices];
    // Pattern (what plays) / Feel (how it is played and sent) / Sound and Shape (the selected
    // drum) / Pads. Shape sits beside Sound on screen; its index is the newest.
    static constexpr int kShapeTab = 4;
    juce::TextButton voiceTabs_[5];
    // Pads tab: finger drumming (see EditorPads.cpp)
    std::array<DrumPad, gristo::kNumVoices> drumPads_;
    std::array<std::unique_ptr<NoteSelector>, gristo::kNumVoices> padNotes_;
    std::array<juce::TextButton, gristo::kNumVoices> padClear_;
    Toggle padRecord_, padRepeat_;
    Choice padRate_, padChannel_;
    Knob padQuantize_;
    juce::TextButton padClearAll_;
    std::array<int, gristo::kNumVoices> padCounts_ {}; // played-in hits per drum, as last drawn
    void setupPads();
    void layoutPads();
    void updatePads();
    void paintPads(juce::Graphics& g);
    std::vector<juce::Component*> padComponents();
    // Sound and Shape tabs: one set of knobs each, bound to the drum selected in the part strip.
    Knob drumSound_[10], drumShape_[10];
    Choice drumCondition_, drumEngine_, drumFilter_, drumBodyType_, drumLayer_;
    int soundVoice_ = -1;
    void bindDrumSound(int voice);
    void showKnobMenu(juce::Slider& knob);
    void fillTargetMenu(juce::ComboBox& box); // the routing targets, grouped by part
    int voiceTab_ = 0;
    void showVoiceTab(int tab);
    std::unique_ptr<VelocityRange> velocityRanges_[gristo::kNumVoices];
    std::unique_ptr<NoteSelector> notes_[gristo::kNumVoices];
    Toggle mutes_[gristo::kNumVoices];
    juce::TextButton sampleButtons_[gristo::kNumVoices]; // your own one-shot per drum
    void showSampleMenu(int voice);

    Choice timing_, feeling_;
    Knob shuffle_, shuffleRandom_, feelMs_, feelRandom_;
    Knob humanize_, dynamics_;
    Toggle lock_, linear_;
    Toggle kitOn_, freeRun_;
    Knob kitGain_, freeTempo_, noteLength_;
    std::unique_ptr<NumberSelector> channels_[gristo::kNumVoices];

    // Bottom panel pages: 0 = modulation, 1..kNumArps = arps, then chords and sounds
    static constexpr int kChordsPage = 1 + gristo::kNumArps;
    static constexpr int kSoundsPage = 2 + gristo::kNumArps;
    static constexpr int kMasterPage = kSoundsPage; // pages: 0 = drums, 1..3 = arps, chords, master
    // Part strip: the ten parts and Master / FX; the selected one fills the page.
    juce::TextButton partSelect_[gristo::kNumParts + 3]; // the parts, FX / Beads, Rings, Mixer
    static constexpr int kRingsPart = gristo::kNumParts + 1;
    static constexpr int kMixerPart = gristo::kNumParts + 2;
    Toggle partMute_[gristo::kNumParts], partSolo_[gristo::kNumParts], separateOuts_;
    Knob partLevel_[gristo::kNumParts];
    std::array<float, gristo::kNumParts> activity_ {};
    int selectedPart_ = 0;
    juce::Slider tempoBar_, levelBar_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tempoAttachment_, levelAttachment_;
    juce::ComboBox dragBars_;
    DragOutHandle dragPart_, dragAll_;
    void setupPartStrip();
    // Undo, dice, scenes, macros
    juce::TextButton undoButton_ { "Undo" }, redoButton_ { "Redo" }, diceAllButton_ { "Dice" };
    juce::TextButton abButtons_[2] { juce::TextButton { "A" }, juce::TextButton { "B" } };
    juce::TextButton diceButtons_[GristoProcessor::NumSections], keepButtons_[GristoProcessor::NumSections];
    VariationBar variationBar_; // Dice's four takes, by the Dice that opened it
    void openVariations(int section);
    void closeVariations(bool keep);
    juce::TextButton sceneButtons_[GristoProcessor::kNumScenes], chainButton_ { "Chain" };
    juce::ComboBox chainBars_, sourceBox_;
    Knob macros_[gristo::kNumMacros];
    int selectedSource_ = 0; // routing rows: lane 0..3 or macro 4..11
    void setupPerformance();
    void showMacroMenu(int macro);
    void showSceneMenu(int scene);
    void selectSource(int source);
    void assignSource(int source, int target);
    static juce::Colour sourceColour(int source);
    void dragMidi(int part);
    static juce::Colour partColour(int part);
    static int pageOfPart(int part);
    std::vector<juce::Component*> drumsPageComponents();
    std::vector<juce::Component*> masterPageComponents();
    std::vector<juce::Component*> synthComponents(int synth);
    juce::TextButton pageTabs_[3 + gristo::kNumArps];
    bool isArpPage() const { return page_ >= 1 && page_ <= gristo::kNumArps; }
    int page_ = 0, lastArpPage_ = 1;
    void showPage(int page);
    void setupArpPage();
    void bindArp(int arp);
    void updateArpOutput(const gristo::EngineParams& params, int arp);
    std::vector<juce::Component*> modulationPageComponents();
    std::vector<juce::Component*> arpPageComponents();
    std::vector<juce::Component*> soundPageComponents();
    void setupSoundPage();
    void setupSmallKnob(Knob&, const juce::String& paramId, const juce::String& text);
    static void placeSmallKnob(Knob&, int x, int y);

    // Sounds page
    struct SynthRow
    {
        juce::ComboBox sound;
        std::unique_ptr<ComboIdAttachment> soundAttachment; // the menu is grouped by category
        // Level and the sends live on the Mixer (one home per control).
        Knob cutoff, resonance, env, attack, release, glide, duck, body, bodyTune, bodyDecay;
        Choice bodyType;
        std::unique_ptr<NumberSelector> octave;
        // The sound's own controls: their names follow the sound's engine.
        Knob tone[gristo::sound::kSynthToneKnobs];
        Choice filter, algo;
        int toneSound = -1; // the sound the Tone labels were last written for
        juce::TextButton voice { "Voice" }; // opens the Vintage voice's page for this synth
    };
    void updateToneLabels(int synth);
    Choice soundKit_, fxTime_;
    Knob kitTune_, kitDecay_, kitTone_, kitDrive_, fxSize_, fxFeedback_; // the kit's sends: on the Mixer
    Knob drumLevels_[gristo::kNumVoices];
    SynthRow synthRows_[gristo::sound::kNumSynths];

    // Chords page (the harmony pad is shared with the Play screen)
    void setupChordPage();
    // Circles: the drums as rings of steps (Pattern mode Circles), a page to edit them.
    void setupCirclesPage();
    void applyPatternMode();        // the map or the rings, on the pages that show the pattern
    void updateCircles(const gristo::EngineParams& params);
    std::vector<juce::Component*> circlesPageComponents();
    void editRing(int voice, const std::function<void(std::array<gristo::CircleStep, gristo::kPatternSteps>&, int length)>& change);
    void ringFromMap(int voice);
    CircleView circleView_;
    std::unique_ptr<LockToggle> locks_[gristo::kNumVoices];
    void setLock(int voice, bool lock);
    Choice patternMode_;
    juce::TextButton circlesButton_ { "Edit circles" }, backFromCircles_ { "Back" };
    juce::TextButton circleEdit_[4];
    juce::TextButton ringTools_[7];
    RingList ringList_;
    StepLane stepLane_;
    ChipRow stepsChips_ { { 5, 6, 8, 12, 16, 24, 32 }, [](int v) { return juce::String(v); } };
    ChipRow rateChips_ { { 1, 2, 3, 4, 6, 8 }, [](int v) { return "/" + juce::String(v); } };
    Stepper euclidHits_ { "Euclid hits" };
    std::unique_ptr<NumberSelector> ringLength_[gristo::kNumVoices], ringDivide_[gristo::kNumVoices];
    int selectedRing_ = 0, circlesReturnPage_ = 0;
    bool circlesShown_ = false;
    int lastRingPart_ = -1, latencyTicks_ = 0;
    std::vector<juce::Component*> chordPageComponents();
    void updateChordPage(const gristo::EngineParams& params);
    Toggle chordOn_;
    Toggle chordStabs_[gristo::kNumVoices];
    Choice chordKey_, chordMinor_, chordMode_, chordRate_, chordPhrase_, chordPlay_, chordOctave_, chordVoicing_, chordStrumDir_;
    std::unique_ptr<NumberSelector> chordChannel_, chordShift_;
    std::unique_ptr<VelocityRange> chordVelocity_;
    Knob chordWander_, chordGate_, chordStrum_, chordChance_, chordComp_, chordStabChance_;
    Choice chordPush_, chordRestrike_, chordStabEvery_, chordReset_;
    // The chart's style browser: progressions to start from, and where a style goes next.
    juce::ComboBox styleBox_;
    StyleList styleList_;
    int styleListKey_ = -1, stylePicked_ = -1, stylePickedFrom_ = -1;
    void refreshStyleList(const gristo::ChordParams& c);
    void loadStyleProgression(int index);
    juce::TextButton catchButton_ { "Catch" };
    juce::Label chordOutLabel_, chordNowLabel_;
    juce::Label reverbNote_;
    HarmonyPad harmonyPad_;
    ProgressionStrip progression_;
    juce::TextButton useWalk_ { "Use walk" }, clearProgression_ { "Clear" };
    // The chord chart: the map and the progression, big. The candidate is the chord last
    // heard; Add (or a double-click, or a drag onto a slot) puts it in.
    juce::TextButton chartButton_ { "Chart" }, addChord_ { "Add" }, backFromChart_ { "Back" };
    juce::Slider wanderBar_; // the chords page's compact Wander (the Play page has the knob)
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> wanderBarAttachment_;
    void updateChordPageLayout(const gristo::ChordParams& c); // what shows depends on the mode
    int candidate_ = -1, chartReturnPage_ = 0;
    void placeInProgression(int cellCode);
    using Slots = std::array<int, gristo::kMaxProgression>;
    void readProgression(Slots& slots, Slots& beats) const;
    void setProgression(const Slots& slots, const Slots& beats);
    int newSlotBeats() const; // a new chord's length: the chord length, in quarters

    // Play screen: the two pads and the big knobs. Edit shows the selected part's page instead.
    static constexpr int kPlayPage = kMasterPage + 1;
    static constexpr int kRingsPage = kPlayPage + 1;
    static constexpr int kMixerPage = kRingsPage + 1;
    static constexpr int kChartPage = kMixerPage + 1;
    static constexpr int kCirclesPage = kChartPage + 1;
    // The Vintage voice: a whole classic panel for one synth part at a time.
    static constexpr int kVoicePage = kCirclesPage + 1;
    static constexpr int kVintageKnobCount = 26; // p::vintageKnobs()
    std::array<Knob, kVintageKnobCount> vtKnobs_;
    Knob vtCutoff_, vtReso_, vtEnv_, vtAttack_, vtRelease_, vtGlide_, vtUnison_;
    Toggle vtSync_, vtSubSquare_, vtMono_;
    Choice vtChorus_, vtFilter_;
    juce::TextButton vtParts_[gristo::sound::kNumSynths], vtUse_, vtBack_ { "Back" };
    juce::ComboBox vtPatch_;
    int voiceSynth_ = 0, voiceReturnPage_ = 1;
    void setupVoicePage();
    void bindVoice(int synth);
    // The panel's controls, pressed while their part plays another sound: the part takes
    // the Vintage voice first (see GristoProcessor::adoptVintageVoice).
    struct AdoptOnPress : juce::MouseListener
    {
        std::function<void()> onPress;
        void mouseDown(const juce::MouseEvent&) override { if (onPress) onPress(); }
    };
    AdoptOnPress adoptOnPress_;
    void adoptVoiceForEdit();
    void openVoice(int synth);
    std::vector<juce::Component*> voicePageComponents();
    void layoutVoicePage();
    void paintVoicePage(juce::Graphics& g);
    void updateVoicePage();
    Knob& vtKnob(const char* id); // the panel's knob for a vintage parameter id
    // Mixer page: one strip per channel (Kit, Arp 1-3, Chords, Rings, Beads, Delay, Reverb).
    static constexpr int kMixStrips = 9;
    struct MixStrip
    {
        Knob reverb, delay, beads, space, level;
        Toggle pre, mute, solo;
        bool hasReverb = false, hasDelay = false, hasBeads = false, hasSpace = false, hasPre = false, hasLevel = false, hasMute = false,
             hasSolo = false;
        int spaceChannel = -1, spaceCount = 1;
    };
    std::array<MixStrip, kMixStrips> mixStrips_;
    Knob spaceDepth_, spaceTime_;
    std::array<float, gristo::sound::kSpaceChannels * gristo::sound::kSpaceBands> spaceShown_ {}; // the cuts last drawn
    juce::Rectangle<int> spaceMeterBounds(int strip) const;
    void paintSpaceMeters(juce::Graphics& g);
    void updateMixer();
    juce::Label mixerNote_;
    void setupMixer();
    std::vector<juce::Component*> mixerPageComponents();
    // FX page: the delay as its own effect
    Choice delayType_;
    Knob delayAge_;
    Toggle delayPing_;
    // Rings page
    Toggle ringsOn_;
    Choice ringsSource_, ringsModel_, ringsPoly_, ringsExciter_;
    std::unique_ptr<NumberSelector> ringsOctave_;
    Knob ringsKnobs_[4]; // its level and sends: on the Mixer
    juce::Label ringsNote_;
    void setupRings();
    std::vector<juce::Component*> ringsPageComponents();
    bool editMode_ = false;
    juce::TextButton editButton_ { "Edit" };
    Knob busy_, loose_, wild_, dirt_, space_, alive_;
    Choice grit_;
    juce::Slider mutateAmount_;
    void setupPlayPage();
    // MIDI controllers: what each learnable control on screen stands for.
    std::map<juce::Component*, ControlTarget> learnables_;
    juce::TextButton midiButton_ { "MIDI" };
    Knob fxShimmer_;
    // Beads (on the FX page)
    Knob beadsKnobs_[8], beadsRandom_[4], beadsSends_[gristo::sound::kNumSynths];
    Toggle beadsGates_[gristo::kNumVoices], beadsFreeze_, beadsMusical_;
    Choice beadsQuality_;
    void setupBeads();
    void showMidiMenu();
    void addMidiItems(juce::PopupMenu& menu, juce::Component& component); // ids 9001 / 9002
    bool handleMidiItem(int result, juce::Component& component);
    void showLearnMenu(juce::Component& component);
    std::vector<juce::Component*> playPageComponents();
    void setEditMode(bool edit);
    LaneHandle soundLaneHandles_[gristo::kNumModLanes];
    std::vector<std::pair<Knob*, int>> soundTargets_; // Sounds-page knob -> modulation target

    // Arp page: one set of controls, bound to the arp being shown
    Toggle arpOn_, arpLatch_;
    Toggle arpTriggers_[gristo::kNumVoices];
    Choice arpMode_, arpReset_, arpOrder_, arpScale_, arpDivide_, arpTrigMute_, arpClock_, chordStabMute_;
    Knob arpOctaves_, arpGate_, arpLength_, arpDensity_, arpAccent_, arpSlide_, arpMutate_, arpProb_, arpProbRandom_;
    Toggle arpFollow_;
    juce::TextButton arpNew_;
    juce::Label arpRootLabel_, arpShiftLabel_, arpOutLabel_;
    std::unique_ptr<NumberSelector> arpChannel_, arpShift_;
    std::unique_ptr<NoteSelector> arpRoot_;
    std::unique_ptr<VelocityRange> arpVelocity_;
    ArpView arpView_;
    LaneHandle arpLaneHandles_[gristo::kNumModLanes]; // drag sources on the arp page
    void bindArpTargets(int arp);

    // Modulation panel
    juce::TextButton laneTabs_[gristo::kNumModLanes];
    LaneHandle laneHandle_;
    LaneEditor laneEditor_;
    juce::ComboBox laneLength_, laneWave_, laneRate_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> laneLengthAttachment_, laneWaveAttachment_, laneRateAttachment_;
    juce::TextButton shapesButton_;
    SlotRow slots_[gristo::kModSlotsPerLane];
    int selectedLane_ = 0;
    // The LFOs: a tab each beside the lanes; picked, their controls and wave take the
    // lane editor's place.
    juce::TextButton lfoTabs_[gristo::kNumLfos];
    LfoView lfoView_;
    juce::ComboBox lfoWaveBox_, lfoClockBox_, lfoRateBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> lfoWaveAttachment_, lfoClockAttachment_, lfoRateAttachment_;
    juce::Slider lfoHz_, lfoDejaVu_, lfoLength_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> lfoHzAttachment_, lfoDejaVuAttachment_, lfoLengthAttachment_;
    int selectedLfo_ = -1; // -1: a lane is shown
    void setupLfos();
    void selectLfo(int lfo);
    void updateModulationPanel(); // lane or LFO controls, per what is picked (Edit only)

    // Target -> widget that shows its modulation
    std::array<ModSlider*, gristo::mod::kNumTargets> targetSliders_ {};
    std::vector<ModSlider*> paramRingSliders_; // knobs showing parameter-target rings
    std::vector<int> paramRingTargets_;        // ... and their targets
    static bool isMacroTarget(int target) { return gristo::params::parameterTargetId(target).startsWith(gristo::params::macroValue); }
    mutable std::map<juce::String, int> paramTargetCache_;

    juce::String helpTitle_, helpText_;
    bool headerExternal_ = false;
    int armedLane_ = -1;
    struct ArmCatcher : public juce::Component
    {
        std::function<void(juce::Point<int>)> onTap;
        juce::Colour colour;
        void paint(juce::Graphics& g) override
        {
            g.fillAll(colour.withAlpha(0.06f));
            g.setColour(colour);
            g.drawRect(getLocalBounds(), 3);
        }
        void mouseDown(const juce::MouseEvent& e) override
        {
            if (onTap)
                onTap(e.getPosition());
        }
    } armCatcher_;
    std::vector<LaneHandle*> laneHandles();

    // Preset bar
    juce::TextButton presetPrev_ { "<" }, presetName_, presetNext_ { ">" }, presetSave_ { "Save" }, presetShare_ { "Share" };
    std::unique_ptr<juce::FileChooser> chooser_;
    int presetRefresh_ = 0;
    void setupPresetBar();
    void showPresetMenu();
    void savePreset(bool askForName);
    void askPresetName(const juce::String& suggestion, std::function<void(juce::String)> done);
    void confirm(const juce::String& title, const juce::String& message, const juce::String& yes, std::function<void()> onYes);
    void importPreset();
    void exportPreset();
    void sharePreset(); // Android / iOS share sheet
    juce::ScopedMessageBox shareBox_;
    void presetLoaded();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GristoView)
};

// Hosts the view. Desktop: a fixed zoom chosen in the Size menu. Mobile: the view
// fills the screen width and scrolls vertically. The on-screen keyboard is a strip
// along the bottom that stays put while the view scrolls.
class GristoEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::ScrollBar::Listener
{
public:
    explicit GristoEditor(GristoProcessor&);
    ~GristoEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseEnter(const juce::MouseEvent&) override;

private:
    void showSettings();
    std::unique_ptr<juce::Component> settings_;

    void applyScale(float scale);
    void scrollBarMoved(juce::ScrollBar*, double newRangeStart) override;
    void updateViewTransform();
    int keysHeight() const;

    GristoProcessor& processor_;
    GristoView view_;
    juce::MidiKeyboardComponent keyboard_;
    juce::ScrollBar scrollBar_ { true };
    float scale_ = 1.0f;
    double scrollY_ = 0.0; // view units
    juce::Rectangle<int> viewArea_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GristoEditor)
};
