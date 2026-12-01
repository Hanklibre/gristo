#include "PluginEditor.h"
#include "gristo/ChordStyles.h"

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace p = gristo::params;
namespace mod = gristo::mod;
using namespace theme;

namespace {

// Layout (design size 1280 x 760): top bar, part strip on the left, the selected
// part's page, and the timeline (pattern, lanes, routing) along the bottom.
#if JUCE_ANDROID || JUCE_IOS || GRISTO_SIMULATE_MOBILE
constexpr bool kIsMobile = true;
#else
constexpr bool kIsMobile = false;
#endif
constexpr int kTopBar = 78; // two rows: transport, then scenes and the help line
constexpr int kPageX = 200, kPageY = 82, kPageW = 1072, kPageH = 500;
constexpr int kTimelineY = 588;
constexpr int kMixX0 = 72, kMixColW = 108; // mixer strips
constexpr int partRowY(int part) { return 88 + part * 36 + (part >= 6 ? 6 : 0) + (part >= 9 ? 6 : 0) + (part >= 10 ? 6 : 0); }
constexpr int kMacroY = 506; // two rows of four macro knobs under the parts

// Voices matrix geometry
constexpr int kVoiceX0 = kPageX + 384;
constexpr int kVoiceColW = 70;
constexpr int kVoiceRowY[] = { 124, 180, 236, 292, 348, 404 }; // Pattern tab
constexpr int kPlayRowY[] = { 124, 172, 220, 268, 316, 364, 412 }; // Play tab
constexpr int kVoiceRowH = 44;
// Play screen
constexpr int kPadPanelH = 404, kKnobPanelH = 140, kKnobSlotW = 178;
constexpr int kPlayTimelineY = kPageY + kPadPanelH + 8 + kKnobPanelH + 8;

// The arp and chord blocks keep their own 952-wide layout (from x = 24), moved into the page.
constexpr int kBlockDx = kPageX - 24 + (kPageW - 952) / 2;
constexpr int kModY = 60;
constexpr int kSlotX = 972;
constexpr int kModRowY = kModY + 34;      // the block's first row
constexpr int kSlotRowY[] = { kTimelineY + 34, kTimelineY + 72, kTimelineY + 110, kTimelineY + 148 };
constexpr int kModBottomY = kModY + 234;  // the bottom row of the arp / chord blocks
const char* const kTriggerNames[] = { "BD", "SD", "H1", "H2", "P1", "P2" };

const float kScales[] = { 0.7f, 0.8f, 0.9f, 1.0f, 1.1f, 1.25f };

} // namespace

// ---------------------------------------------------------------------------------
// View

GristoView::GristoView(GristoProcessor& proc)
    : processor_(proc), mapPad_(proc.state, previewEngine_.map()), patternView_(previewEngine_), timelineView_(proc), harmonyPad_(proc.state), arpView_(proc), laneEditor_(proc)
{
    setLookAndFeel(&lookAndFeel_.get());

    addAndMakeVisible(mapPad_);
    addChildComponent(patternView_); // replaced by the timeline
    addAndMakeVisible(timelineView_);
    timelineView_.onSelect = [this](int part) { partSelect_[part].triggerClick(); };
    setHelp(timelineView_, "Timeline", "Every part over the bars of the selected lane, each note where it will sound. Click a row to open that part.");
    nodeLabel_.setJustificationType(juce::Justification::centredLeft);
    nodeLabel_.setFont(juce::FontOptions(13.0f));
    addAndMakeVisible(nodeLabel_);
    sizeButton_.onClick = [this] { showSizeMenu(); };
    addAndMakeVisible(sizeButton_);
    if (kIsMobile)
    {
        // No title bar on mobile, so the audio / MIDI settings live here instead of a zoom menu.
        sizeButton_.setButtonText("Settings");
        sizeButton_.onClick = [this] {
            if (onSettingsRequested)
                onSettingsRequested();
        };
    }
    keysButton_.setClickingTogglesState(true);
    keysButton_.setToggleState(proc.showKeys.load(), juce::dontSendNotification);
    keysButton_.setColour(juce::TextButton::buttonOnColourId, colours::accent);
    keysButton_.setColour(juce::TextButton::textColourOnId, colours::background);
    keysButton_.onClick = [this] {
        processor_.showKeys.store(keysButton_.getToggleState());
        if (onKeysToggled)
            onKeysToggled();
    };
    addAndMakeVisible(keysButton_);
    setHelp(keysButton_, "Keys", "Shows a keyboard to play chords into the arps (Arp mode) without a MIDI keyboard.");
    setupPresetBar();

    setupKnob(chaos_, p::chaos, "Chaos");
    setupKnob(variation_, p::variation, "Variation");
    setupRandomKnob(mapRandom_, p::mapRandom, "Map Random");
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        setupCellKnob(fills_[v], p::voiceId(p::fill, v), false);
        setupCellKnob(fillRandoms_[v], p::voiceId(p::fillRandom, v), true);
        setupCellKnob(probabilities_[v], p::voiceId(p::probability, v), false);
        setupCellKnob(probabilityRandoms_[v], p::voiceId(p::probabilityRandom, v), true);
        setupCellKnob(voiceHumanize_[v], p::voiceId(p::voiceHumanize, v), false);
        setupCellKnob(voiceDynamics_[v], p::voiceId(p::voiceDynamics, v), false);
        setupCellKnob(voiceRatchet_[v], p::voiceId(p::voiceRatchet, v), false);
        setupCellKnob(voiceSwing_[v], p::voiceId(p::voiceSwing, v), false);
        voiceLengths_[v] = std::make_unique<NumberSelector>(*proc.state.getParameter(p::voiceId(p::voiceLength, v)), "", 1, gristo::kPatternSteps, "");
        voiceLengths_[v]->setPreferred({ 3, 4, 5, 6, 7, 8, 12, 16, 24, 32 });
        addAndMakeVisible(*voiceLengths_[v]);
        voiceDivides_[v] = std::make_unique<NumberSelector>(*proc.state.getParameter(p::voiceId(p::voiceDivide, v)), "/", 1, gristo::kMaxClockDivide, "");
        addAndMakeVisible(*voiceDivides_[v]);
        velocityRanges_[v] = std::make_unique<VelocityRange>(*proc.state.getParameter(p::voiceId(p::velMin, v)),
                                                             *proc.state.getParameter(p::voiceId(p::velMax, v)), voiceColours[v]);
        addAndMakeVisible(*velocityRanges_[v]);
        notes_[v] = std::make_unique<NoteSelector>(*proc.state.getParameter(p::voiceId(p::note, v)));
        addAndMakeVisible(*notes_[v]);
        setupToggle(mutes_[v], p::voiceId(p::partMute, v), "Mute");
        sampleButtons_[v].onClick = [this, v] { showSampleMenu(v); };
        addAndMakeVisible(sampleButtons_[v]);
        setHelp(sampleButtons_[v], juce::String(gristo::voiceName(v)) + " sample",
                "Load your own one-shot for this drum instead of the kit's sound. Kit Tune, Decay (below 50% = shorter) and level still apply.");
    }
    for (int t = 0; t < 3; ++t)
    {
        voiceTabs_[t].setButtonText(t == 0 ? "Pattern" : t == 1 ? "Play" : "Sound");
        voiceTabs_[t].setClickingTogglesState(false);
        voiceTabs_[t].onClick = [this, t] { showVoiceTab(t); };
        addAndMakeVisible(voiceTabs_[t]);
    }
    setHelp(voiceTabs_[0], "Pattern", "What each drum plays: how many notes, how likely, ratchets and its loop length.");
    setHelp(voiceTabs_[1], "Play", "How each drum is played and sent: feel, swing, velocity, MIDI note and channel, your own sample.");
    setHelp(voiceTabs_[2], "Sound", "The sound of the drum selected on the left: tune, decay, tone, punch, noise, drive, pan and its resonant Body.");
    {
        const char* const names[10] = { "Tune", "Decay", "Tone", "Punch", "Noise", "Drive", "Pan", "Body", "Body Tune", "Body Decay" };
        const char* const help[10] = {
            "Pitch of this drum, in semitones, on top of the kit's Tune.",
            "Length of this drum. The middle is the kit's own.",
            "Darker to the left, brighter to the right.",
            "The attack. Kicks and toms: the pitch drop and click; Synth snare: FM; Clap: how many bursts; Crack: the length of the strike.",
            "The engine's second control. Analog kick: self-FM growl; Synth kick: dirt; snares: snappy noise and wires; hats: noisiness; bell: detuning.",
            "Saturation of this drum alone.",
            "Where this drum sits between left and right.",
            "A resonant body the drum excites (Body type above: shell, box, metal or tube): the ring and air of a real drum. Bodies also ring a little with the rest of the kit.",
            "Pitch of the Body against the drum's own pitch, in semitones. Try 7, 12 or -5.",
            "How long the Body rings: short and woody, or long and singing. Its higher modes always fade first, as in wood and metal." };
        const juce::String ids[10] = { p::drumTune, p::drumDecay, p::drumTone, p::drumPunch, p::drumNoise, p::drumDrive, p::drumPan,
                                       p::drumBody, p::drumBodyTune, p::drumBodyDecay };
        for (int i = 0; i < 10; ++i)
        {
            setupKnob(drumSound_[i], p::voiceId(ids[i], 0), names[i]);
            setHelp(drumSound_[i], names[i], help[i]);
        }
        setupChoice(drumCondition_, p::voiceId(p::voiceCondition, 0), "Plays");
        setupChoice(drumEngine_, p::voiceId(p::drumEngine, 0), "Engine");
        setHelp(drumEngine_.box, "Engine", "What this drum is built from: analog, synth or acoustic kicks and snares, a string-like Crack snare, clap, "
                                           "808 / 909 hats, a cymbal, tom, cowbell, shaker or bell. Kit's own: whatever the kit uses here.");
        setupChoice(drumFilter_, p::voiceId(p::drumFilter, 0), "Filter");
        setupChoice(drumBodyType_, p::voiceId(p::drumBodyType, 0), "Body");
        setHelp(drumBodyType_.box, "Body type", "What the Body is made of. Shell: a drum's membrane and wooden shell. Box: a cajon-like box, a low air thump under dull panels. "
                                                "Metal: a struck plate, inharmonic and long. Tube: a tuned pipe (harmonic). The bodies of the kit also ring a little with each other.");
        setHelp(drumFilter_.box, "Filter", "This drum's own filter, after its engine: low-, band- or high-pass.");
        setupSmallKnob(drumCutoff_, p::voiceId(p::drumCutoff, 0), "Cutoff");
        drumCutoff_.label.setJustificationType(juce::Justification::centredLeft);
        setHelp(drumCutoff_, "Cutoff", "Where this drum's filter sits, from 40 Hz to 18 kHz.");
        setHelp(drumCondition_.box, "Plays", "When this drum plays at all: every bar, or only in some bars of two or four (a fill every fourth bar, a hit that answers every other bar).");
    }
    setupChoice(timing_, p::timing, "Timing");
    setupKnob(shuffle_, p::shuffle, "Shuffle");
    setupChoice(feeling_, p::feeling, "Feeling");
    setupKnob(feelMs_, p::feelMs, "Flam ms");
    setupRandomKnob(shuffleRandom_, p::shuffleRandom, "Random");
    setupRandomKnob(feelRandom_, p::feelRandom, "Random");
    setupKnob(humanize_, p::humanize, "Humanize");
    setupKnob(dynamics_, p::dynamics, "Dynamics");
    setupToggle(lock_, p::humanizeLock, "Lock humanize");
    setupToggle(linear_, p::linear, "Linear");
    setupToggle(kitOn_, p::kitOn, "Sound");
    setupKnob(kitGain_, p::kitGain, "Level");
    setupToggle(freeRun_, p::freeRun, "Play");
    setupKnob(freeTempo_, p::freeTempo, "Tempo");
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        channels_[v] = std::make_unique<NumberSelector>(*proc.state.getParameter(p::voiceId(p::voiceChannel, v)), "Ch ", 1, 16);
        addAndMakeVisible(*channels_[v]);
        setHelp(*channels_[v], juce::String(gristo::voiceName(v)) + " MIDI channel",
                "MIDI channel this voice is sent on, for DAWs that keep channels. Ableton merges them: split by note there.");
    }
    setupArpPage();
    setupSoundPage();
    setupChordPage();
    setupCirclesPage();
    for (int pg = 0; pg <= kSoundsPage; ++pg)
    {
        auto& tab = pageTabs_[pg];
        tab.setButtonText(pg == 0 ? "Modulation" : pg == kSoundsPage ? "Sounds" : pg == kChordsPage ? "Chords" : "Arp " + juce::String(pg));
        tab.setClickingTogglesState(true);
        tab.setRadioGroupId(4712);
        tab.setColour(juce::TextButton::buttonOnColourId,
                      pg == 0 || pg >= kChordsPage ? colours::accent : arpColours[pg - 1]);
        tab.setColour(juce::TextButton::textColourOnId, colours::background);
        tab.onClick = [this, pg] {
            showPage(pg);
            if (onBottomPageChanged)
                onBottomPageChanged(pg);
        };
        addAndMakeVisible(tab);
        if (pg == kSoundsPage)
            setHelp(tab, "Sounds", "The built-in sounds: drum kit, a synth for each arp and the chords, reverb and delay.");
        else if (pg == kChordsPage)
            setHelp(tab, "Chords", "A Scaler-style chord progression that plays its own part and can feed the arps.");
        else
            setHelp(tab, pg == 0 ? "Modulation" : "Arp " + juce::String(pg),
                    pg == 0 ? "Drawn modulation lanes and their routing."
                            : "A drum-clocked arpeggiator / Sting-style sequencer on its own MIDI channel.");
    }
    setupKnob(noteLength_, p::noteLength, "Note Len");

    // ---- Modulation panel
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        auto& tab = laneTabs_[lane];
        tab.setButtonText("Lane " + juce::String(lane + 1));
        tab.setClickingTogglesState(true);
        tab.setRadioGroupId(4711);
        tab.setColour(juce::TextButton::buttonOnColourId, laneColours[lane].withAlpha(0.85f));
        tab.setColour(juce::TextButton::textColourOnId, colours::background);
        tab.onClick = [this, lane] { selectLane(lane); };
        addAndMakeVisible(tab);
        setHelp(tab, "Lane " + juce::String(lane + 1), "Show this modulation lane. Each lane is a drawn curve that loops over 1, 2 or 4 bars.");
    }
    addAndMakeVisible(laneHandle_);
    addAndMakeVisible(laneEditor_);
    for (const auto& name : { "1 bar", "2 bars", "4 bars" })
        laneLength_.addItem(name, laneLength_.getNumItems() + 1);
    addAndMakeVisible(laneLength_);
    shapesButton_.setButtonText("Shapes");
    shapesButton_.onClick = [this] {
        juce::PopupMenu menu;
        for (int s = 0; s < static_cast<int>(gristo::ModShape::Count); ++s)
            menu.addItem(s + 1, gristo::modShapeName(static_cast<gristo::ModShape>(s)));
        juce::Component::SafePointer<GristoView> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&shapesButton_),
                           [safe](int result) {
                               if (safe != nullptr && result > 0)
                                   safe->laneEditor_.applyShape(static_cast<gristo::ModShape>(result - 1));
                           });
    };
    addAndMakeVisible(shapesButton_);
    for (int w = 0; w < static_cast<int>(gristo::LaneWave::Count); ++w)
        laneWave_.addItem(gristo::laneWaveName(static_cast<gristo::LaneWave>(w)), w + 1);
    for (int r = 0; r < gristo::kNumLfoRates; ++r)
        laneRate_.addItem(gristo::lfoRateName(r), r + 1);
    addAndMakeVisible(laneWave_);
    addChildComponent(laneRate_);
    setHelp(laneWave_, "Lane mode", "Drawn: the curve you draw. LFO: a wave that runs in time with the tempo instead.");
    setHelp(laneRate_, "LFO rate", "How long one cycle of the LFO lasts.");

    for (auto& slot : slots_)
    {
        for (int t = 0; t < mod::kNumTargets + p::numParameterTargets(); ++t)
        {
            if (t == mod::kNumTargets)
                slot.target.addSeparator();
            slot.target.addItem(p::targetDisplayName(t), t + 1);
        }
        addAndMakeVisible(slot.target);
        slot.amount.setSliderStyle(juce::Slider::LinearBar);
        slot.amount.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 20);
        slot.amount.setColour(juce::Slider::textBoxTextColourId, colours::text);
        slot.amount.setDoubleClickReturnValue(true, 0.0);
        addAndMakeVisible(slot.amount);
        setHelp(slot.target, "Routing target", "Parameter this lane modulates. Choose None to remove the routing.");
        setHelp(slot.amount, "Routing amount", "How far the lane moves the target at full curve height. Negative = the curve pushes the value down. Double-click = 0.");
    }

    // ---- Drop targets (Massive-style: drag a lane handle onto a knob)
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        makeTarget(fills_[v].slider, fills_[v].slider, mod::kFill + v);
        makeTarget(probabilities_[v].slider, probabilities_[v].slider, mod::kProbability + v);
        makeTarget(*velocityRanges_[v], *velocityRanges_[v], mod::kVelocity + v);
        targetSliders_[static_cast<size_t>(mod::kFill + v)] = &fills_[v].slider;
        targetSliders_[static_cast<size_t>(mod::kProbability + v)] = &probabilities_[v].slider;
    }
    makeTarget(chaos_.slider, chaos_.slider, mod::kChaos);
    makeTarget(shuffle_.slider, shuffle_.slider, mod::kShuffle);
    makeTarget(feelMs_.slider, feelMs_.slider, mod::kFlamMs);
    makeTarget(humanize_.slider, humanize_.slider, mod::kHumanize);
    targetSliders_[mod::kChaos] = &chaos_.slider;
    targetSliders_[mod::kShuffle] = &shuffle_.slider;
    targetSliders_[mod::kFlamMs] = &feelMs_.slider;
    targetSliders_[mod::kHumanize] = &humanize_.slider;
    mapPad_.onLaneAxisChosen = [this](int lane, int target) { assignLane(lane, target); };

    // ---- Help texts, shown in the header box while hovering
    setHelp(mapPad_, "Map", "Drag to morph between 36 grooves. Left-right: straight to syncopated. Top-bottom: four-on-the-floor to broken. Drop a lane here to modulate X or Y.");
    setHelp(patternView_, "Pattern", "The 2 bars playing now, drawn where each note lands. Grey ticks = straight grid, outlines = notes skipped by Probability.");
    setHelp(chaos_, "Chaos", "Randomly raises and lowers step levels every 2 bars, adding and removing notes.");
    setHelp(mapRandom_, "Map Random", "Moves the map position randomly around the crosshair, to a new spot every bar.");
    setHelp(variation_, "Variation", "Picks a different set of random choices for Chaos, Probability, Humanize and all Random knobs.");
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        const juce::String name = gristo::voiceName(v);
        setHelp(fills_[v], name + " Fill", "How many notes this voice plays. Low = backbone only, high = ghost notes and fills.");
        setHelp(fillRandoms_[v], name + " Fill Random", "Varies this voice's Fill every bar, up to +-35 %. Busy bars and sparse bars.");
        setHelp(probabilities_[v], name + " Probability", "Chance that each note plays. Skipped notes differ every bar but repeat on re-render.");
        setHelp(probabilityRandoms_[v], name + " Probability Random", "Varies this voice's Probability every bar, up to +-50 %.");
        setHelp(voiceHumanize_[v], name + " Humanize", "Scales the master Humanize for this voice. 0 % = on the grid, 200 % = twice as loose.");
        setHelp(voiceRatchet_[v], name + " Ratchet", "Chance that a hit plays as two or three quick hits. Arps listening to this drum ratchet with it.");
        setHelp(voiceSwing_[v], name + " Swing", "How much of the Shuffle this drum follows. 0 % = straight on the grid while the others swing.");
        setHelp(*voiceLengths_[v], name + " Length", "Polymeter: the drum loops after this many of its steps. 32 = the whole 2-bar pattern. Try 5 or 7 on a hat.");
        setHelp(*voiceDivides_[v], name + " Clock divide", "This drum's own clock: /1 every 16th, /2 every 8th, /3 every third 16th (against the 4s), up to /8. "
                                                           "Its pattern, Length and hand edits run that many times slower.");
        setHelp(voiceDynamics_[v], name + " Dynamics", "Scales the master Dynamics for this voice: how much softer its weaker notes are.");
        setHelp(*velocityRanges_[v], name + " Velocity", "MIDI velocity range. Accents play at the top, ghost notes near the bottom. Drag the ends; double-click = 1-127.");
        setHelp(*notes_[v], name + " Note", "MIDI note this voice sends. Defaults are GM three octaves down (Pitch +36 in Live restores GM). Click for a list, scroll to step.");
        setHelp(mutes_[v].button, name + " Mute", "Silence this voice. It still clocks the arps and chords that listen to it.");
    }
    setHelp(timing_.box, "Timing", "How the 16ths move. Trip: tuplet snaps. Shake: MPC swing. Push: leans early. Clave: swings around 3-3-2.");
    setHelp(feeling_.box, "Feeling", "Tight: all together. Rolls: Hihat 2 plays rolls. Flam: kick and snare late. Slop: Flam, hats follow.");
    setHelp(shuffle_, "Shuffle", "Depth of the Timing model. 0 = straight, 6 = extreme.");
    setHelp(shuffleRandom_, "Shuffle Random", "Varies the Shuffle depth from beat to beat, up to +-3.");
    setHelp(feelMs_, "Flam ms", "How late kick and snare land in the Flam and Slop feelings.");
    setHelp(feelRandom_, "Feel Random", "Flam / Slop: each hit's delay varies 0 to 2x. Rolls: each roll has 2 to 5 hits.");
    setHelp(humanize_, "Humanize", "Player-like timing and velocity variation. Downbeats stay tight, ghost notes loosen up.");
    setHelp(dynamics_, "Dynamics", "How much softer the weaker notes of the pattern are played. 0 = all the same.");
    setHelp(lock_.button, "Lock", "Humanize repeats every 2 bars instead of varying bar to bar.");
    setHelp(linear_.button, "Linear", "One limb at a time: snare beats kick beats hats and percussion on the same step.");
    setHelp(kitOn_.button, "Sound", "Built-in drums and arp synths (Sounds tab). Turn off when only your own instruments should play.");
    setHelp(kitGain_, "Level", "Volume of the built-in sounds.");
    setHelp(freeRun_.button, "Free Run", "Play at the Tempo knob while the host transport is stopped (or in the standalone app).");
    setHelp(freeTempo_, "Tempo", "Tempo for Free Run.");
    setHelp(noteLength_, "Note Length", "Length of the MIDI notes, in beats.");
    setHelp(laneHandle_, "Assign lane", "Drag onto a knob (Fill, Probability, Chaos, Shuffle, Flam ms, Humanize), a Velocity range or the map to route this lane there. On the Arp pages, use the L1-L4 chips.");
    setHelp(laneEditor_, "Lane curve", "Draw the modulation curve, one value per 16th. Right-click for shapes. The bright column is the current step.");
    setHelp(laneLength_, "Lane length", "How many bars the lane's curve spans before it loops.");
    setHelp(shapesButton_, "Shapes", "Fill the lane with a ready-made curve: ramps, triangle, sine, square, per-beat saw, offbeats or random steps.");
    setHelp(sizeButton_, "UI size", "Scale the whole window.");

    helpTitle_ = "Gristo";
    helpText_ = "Hover over any control to see what it does.";
    addMouseListener(this, true);

    addChildComponent(armCatcher_);
    armCatcher_.setAlwaysOnTop(true);
    armCatcher_.onTap = [this](juce::Point<int> pos) {
        // Route the armed lane to whatever target is under the tap.
        const int lane = armedLane_;
        disarmLane();
        for (auto* c = getComponentAt(pos); c != nullptr && c != this; c = c->getParentComponent())
            if (auto* target = dynamic_cast<ModDropTarget*>(c); target != nullptr && target->onLaneDropped)
            {
                target->onLaneDropped(lane);
                return;
            }
    };
    for (auto* handle : laneHandles())
        handle->onTap = [this](int lane) {
            if (armedLane_ == lane)
                disarmLane();
            else
                armLane(lane);
        };

    laneTabs_[0].setToggleState(true, juce::dontSendNotification);
    selectLane(0);
    setupPartStrip();
    setupPerformance();
    setupPlayPage();
    setupBeads();
    setupRings();
    setupMixer();
    partSelect_[0].setToggleState(true, juce::dontSendNotification);
    showPage(kPlayPage);

    setSize(kWidth, kHeight);
    timerCallback();
    startTimerHz(30);
}

GristoView::~GristoView()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void GristoView::setHelp(juce::Component& component, const juce::String& title, const juce::String& text)
{
    component.getProperties().set("helpTitle", title);
    component.getProperties().set("helpText", text.replace("+-", juce::String::fromUTF8("\xc2\xb1")));
}

void GristoView::setHelp(Knob& knob, const juce::String& title, const juce::String& text)
{
    // Every knob: the shortcuts, where they're seen.
    const juce::String full = text + (text.contains("Double-click") ? juce::String() : juce::String("  (Double-click: default. Shift-drag: fine.)"));
    setHelp(knob.slider, title, full);
    setHelp(knob.label, title, full);
}

void GristoView::showMessage(const juce::String& title, const juce::String& text)
{
    helpTitle_ = title;
    helpText_ = text;
    repaint(524, 44, 748, 28);
}

void GristoView::showHelpFor(juce::Component* component)
{
    for (auto* c = component; c != nullptr && c != this; c = c->getParentComponent())
    {
        if (c->getProperties().contains("helpTitle"))
        {
            const juce::String title = c->getProperties()["helpTitle"];
            const juce::String text = c->getProperties()["helpText"];
            if (title != helpTitle_ || text != helpText_)
            {
                helpTitle_ = title;
                helpText_ = text;
                repaint(586, 40, 694, 34);
                if (onHelpChanged)
                    onHelpChanged();
            }
            return;
        }
    }
}

void GristoView::mouseMove(const juce::MouseEvent& e) { showHelpFor(e.originalComponent); }
void GristoView::mouseEnter(const juce::MouseEvent& e) { showHelpFor(e.originalComponent); }
void GristoView::mouseDown(const juce::MouseEvent& e)
{
    showHelpFor(e.originalComponent); // touch has no hover
    if (e.mods.isPopupMenu())
    {
        for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
            if (e.originalComponent == &sceneButtons_[i])
            {
                showSceneMenu(i);
                return;
            }
        // Switches and action buttons: MIDI learn. (Knobs open their own menu.)
        if (e.originalComponent != nullptr && dynamic_cast<juce::Slider*>(e.originalComponent) == nullptr
            && learnables_.count(e.originalComponent) > 0)
            showLearnMenu(*e.originalComponent);
    }
}

void GristoView::mouseDrag(const juce::MouseEvent& e)
{
    // A sideways drag on a stored scene blends the current state towards it.
    for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
        if (e.originalComponent == &sceneButtons_[i] && !e.mods.isPopupMenu())
        {
            const int distance = std::abs(e.getDistanceFromDragStartX());
            if (morphing_ < 0 && distance > 10 && processor_.beginMorph(i))
                morphing_ = i;
            if (morphing_ == i)
            {
                const float amount = juce::jlimit(0.0f, 1.0f, static_cast<float>(distance - 10) / 150.0f);
                processor_.setMorph(amount);
                helpTitle_ = "Morph";
                helpText_ = "Towards scene " + juce::String(i + 1) + ": " + juce::String(juce::roundToInt(amount * 100.0f)) + " %. Let go to keep it here.";
                repaint(586, 40, 694, 36);
            }
        }
}

void GristoView::mouseUp(const juce::MouseEvent&)
{
    if (morphing_ >= 0)
    {
        processor_.endMorph();
        // After the button's own click handling, which runs first and must see the morph.
        juce::Component::SafePointer<GristoView> safe(this);
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr)
                safe->morphing_ = -1;
        });
    }
}

void GristoView::setupKnob(Knob& k, const juce::String& paramId, const juce::String& text)
{
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
    k.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    k.slider.setColour(juce::Slider::textBoxTextColourId, colours::text);
    addAndMakeVisible(k.slider);
    k.label.setText(text, juce::dontSendNotification);
    k.label.setJustificationType(juce::Justification::centred);
    k.label.setFont(juce::FontOptions(12.0f));
    k.label.setColour(juce::Label::textColourId, colours::dim);
    addAndMakeVisible(k.label);
    // The name is part of the knob: dragging it turns the knob (a bigger target for touch).
    k.label.addMouseListener(&k.slider, false);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor_.state, paramId, k.slider);
    if (auto* param = processor_.state.getParameter(paramId)) // double-click: back to the default
        k.slider.setDoubleClickReturnValue(true, param->convertFrom0to1(param->getDefaultValue()));
    learnables_[&k.slider] = ControlTarget::param(paramId);
    if (!k.slider.onContextMenu)
        k.slider.onContextMenu = [this, &k] { showKnobMenu(k.slider); };
}

void GristoView::setupRandomKnob(Knob& k, const juce::String& paramId, const juce::String& text)
{
    setupKnob(k, paramId, text);
    k.slider.getProperties().set("random", true);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 48, 14);
    k.label.setFont(juce::FontOptions(11.0f));
    k.label.setColour(juce::Label::textColourId, colours::random);
}

void GristoView::setupCellKnob(Knob& k, const juce::String& paramId, bool isRandom)
{
    setupKnob(k, paramId, {});
    k.label.setVisible(false);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 14);
    if (isRandom)
        k.slider.getProperties().set("random", true);
}

void GristoView::setupToggle(Toggle& t, const juce::String& paramId, const juce::String& text)
{
    t.button.setButtonText(text);
    addAndMakeVisible(t.button);
    t.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor_.state, paramId, t.button);
    learnables_[&t.button] = ControlTarget::toggle(paramId);
}

void GristoView::setupChoice(Choice& c, const juce::String& paramId, const juce::String& text)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(processor_.state.getParameter(paramId)))
        c.box.addItemList(choice->choices, 1);
    addAndMakeVisible(c.box);
    c.label.setText(text, juce::dontSendNotification);
    c.label.setFont(juce::FontOptions(12.0f));
    c.label.setColour(juce::Label::textColourId, colours::dim);
    addAndMakeVisible(c.label);
    c.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor_.state, paramId, c.box);
}

void GristoView::placeKnob(Knob& k, juce::Rectangle<int> area)
{
    k.label.setBounds(area.removeFromTop(16));
    k.slider.setBounds(area);
}

// ---------------------------------------------------------------------------------
// Modulation

void GristoView::makeTarget(juce::Component&, ModDropTarget& dropTarget, int target)
{
    dropTarget.onLaneDropped = [this, target](int lane) { assignLane(lane, target); };
    if (auto* knob = dynamic_cast<ModSlider*>(&dropTarget))
        knob->onContextMenu = [this, target, knob] { showModMenu(target, *knob); };
}

void GristoView::showModMenu(int target, juce::Component& knob)
{
    // Which slot of each source (if any) is routed to this knob.
    auto slotOf = [this, target](int source) {
        for (int s = 0; s < gristo::kModSlotsPerLane; ++s)
            if (static_cast<int>(processor_.state.getRawParameterValue(p::sourceTargetId(source, s))->load()) == target)
                return s;
        return -1;
    };
    juce::PopupMenu menu, macros;
    menu.addSectionHeader(p::targetDisplayName(target));
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        menu.addItem(lane + 1, "Modulate with lane " + juce::String(lane + 1), true, slotOf(lane) >= 0);
    bool anyMacro = false;
    for (int m = 0; m < gristo::kNumMacros; ++m)
    {
        const bool routed = slotOf(gristo::kNumModLanes + m) >= 0;
        anyMacro = anyMacro || routed;
        macros.addItem(gristo::kNumModLanes + m + 1, "Macro " + juce::String(m + 1), true, routed);
    }
    menu.addSubMenu("Control with macro", macros, true, nullptr, anyMacro);
    addMidiItems(menu, knob);
    juce::Component::SafePointer<GristoView> safe(this);
    juce::Component::SafePointer<juce::Component> safeKnob(&knob);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&knob), [safe, safeKnob, slotOf, target](int result) {
        if (safe == nullptr || result <= 0)
            return;
        if (safeKnob != nullptr && safe->handleMidiItem(result, *safeKnob))
            return;
        const int source = result - 1, slot = slotOf(source);
        if (slot < 0)
            safe->assignSource(source, target);
        else
        {
            safe->setParameter(p::sourceTargetId(source, slot), static_cast<float>(mod::kNone));
            safe->setParameter(p::sourceAmountId(source, slot), 0.0f);
        }
    });
}

void GristoView::setParameter(const juce::String& id, float value)
{
    if (auto* param = processor_.state.getParameter(id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(value));
        param->endChangeGesture();
    }
}

void GristoView::assignSource(int source, int target)
{
    auto targetOf = [&](int slot) {
        return static_cast<int>(processor_.state.getRawParameterValue(p::sourceTargetId(source, slot))->load());
    };
    int slot = -1;
    for (int s = 0; s < gristo::kModSlotsPerLane && slot < 0; ++s)
        if (targetOf(s) == target)
            slot = s;
    for (int s = 0; s < gristo::kModSlotsPerLane && slot < 0; ++s)
        if (targetOf(s) == mod::kNone)
            slot = s;
    if (slot < 0)
        slot = gristo::kModSlotsPerLane - 1; // all slots taken: reuse the last one

    const bool alreadyRouted = targetOf(slot) == target;
    const float amount = processor_.state.getRawParameterValue(p::sourceAmountId(source, slot))->load();
    setParameter(p::sourceTargetId(source, slot), static_cast<float>(target));
    if (!alreadyRouted || std::abs(amount) < 1.0e-6f)
    {
        // Start with an audible amount that points into the knob's free travel: a knob
        // above halfway gets -50 %, below halfway +50 %. Velocity starts with dips.
        float start = 0.5f;
        if (target >= mod::kNumTargets)
            start = 0.5f;
        else if (auto* s = targetSliders_[static_cast<size_t>(target)])
            start = s->valueToProportionOfLength(s->getValue()) > 0.5 ? -0.5f : 0.5f;
        else if (target == mod::kMapX || target == mod::kMapY)
            start = processor_.state.getRawParameterValue(target == mod::kMapX ? p::mapX : p::mapY)->load() > 0.5f ? -0.5f : 0.5f;
        else if (target >= mod::kVelocity && target < mod::kVelocity + gristo::kNumVoices)
            start = -0.5f;
        else if (int arp = 0, which = 0; mod::decodeArpTarget(target, arp, which) && which == mod::kArpVelocity)
            start = -0.5f;
        else if (mod::decodeArpTarget(target, arp, which) && which == mod::kArpTranspose)
            start = 7.0f / 12.0f; // up a fifth
        setParameter(p::sourceAmountId(source, slot), start);
    }
    if (source < gristo::kNumModLanes)
    {
        laneTabs_[source].setToggleState(true, juce::dontSendNotification);
        selectLane(source);
    }
    else
        selectSource(source);
}

void GristoView::assignLane(int lane, int target) { assignSource(lane, target); }


void GristoView::selectLane(int lane)
{
    selectedLane_ = lane;
    laneEditor_.setLane(lane);
    laneHandle_.setLane(lane);
    laneLengthAttachment_.reset();
    laneLengthAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor_.state, p::laneId(p::modBars, lane), laneLength_);
    laneWaveAttachment_.reset();
    laneWaveAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor_.state, p::laneId(p::modWave, lane), laneWave_);
    laneRateAttachment_.reset();
    laneRateAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor_.state, p::laneId(p::modRate, lane), laneRate_);
    selectSource(lane);
}

juce::Colour GristoView::sourceColour(int source) { return source < gristo::kNumModLanes ? laneColours[source] : colours::accent; }

void GristoView::selectSource(int source)
{
    // The routing rows show one source: a drawn lane or a macro.
    selectedSource_ = source;
    sourceBox_.setSelectedId(source + 1, juce::dontSendNotification);
    for (int s = 0; s < gristo::kModSlotsPerLane; ++s)
    {
        auto& slot = slots_[s];
        slot.targetAttachment.reset();
        slot.amountAttachment.reset();
        slot.targetAttachment = std::make_unique<ComboIdAttachment>(*processor_.state.getParameter(p::sourceTargetId(source, s)), slot.target);
        slot.amountAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            processor_.state, p::sourceAmountId(source, s), slot.amount);
        slot.amount.setColour(juce::Slider::trackColourId, sourceColour(source));
    }
    repaint();
}

void GristoView::updateModulationDisplay(const gristo::EngineParams& params)
{
    for (auto* s : targetSliders_)
        if (s != nullptr)
        {
            s->rings.clear();
            s->live = -1.0f;
        }
    for (auto& vr : velocityRanges_)
        vr->rings.clear();
    const int shownArp = isArpPage() ? page_ - 1 : -1;
    if (arpVelocity_ != nullptr)
        arpVelocity_->rings.clear();
    arpView_.transposeLanes.clear();

    bool mapModulated = false;
    for (int lane = 0; lane < gristo::kNumModSources; ++lane)
        for (const auto& slot : params.modulation.lanes[static_cast<size_t>(lane)].slots)
        {
            if (slot.target <= mod::kNone || slot.target >= mod::kNumTargets || std::abs(slot.amount) < 1.0e-6f)
                continue;
            const auto colour = sourceColour(lane);
            if (auto* s = targetSliders_[static_cast<size_t>(slot.target)])
            {
                // Every target's full modulation range equals its knob range, so the
                // amount maps directly onto the knob's travel.
                const float base = static_cast<float>(s->valueToProportionOfLength(s->getValue()));
                s->rings.push_back({ colour, base, juce::jlimit(0.0f, 1.0f, base + slot.amount) });
            }
            else if (slot.target >= mod::kVelocity && slot.target < mod::kVelocity + gristo::kNumVoices)
                velocityRanges_[static_cast<size_t>(slot.target - mod::kVelocity)]->rings.push_back({ colour, 0.0f, slot.amount });
            else if (slot.target == mod::kMapX || slot.target == mod::kMapY)
                mapModulated = true;
            else if (shownArp >= 0 && slot.target == mod::arpTarget(shownArp, mod::kArpVelocity) && arpVelocity_ != nullptr)
                arpVelocity_->rings.push_back({ colour, 0.0f, slot.amount });
            else if (shownArp >= 0 && slot.target == mod::arpTarget(shownArp, mod::kArpTranspose))
                arpView_.transposeLanes.push_back(colour);
        }

    // The big knobs (Busy, Loose, Wild) move families of settings: a ring on each knob
    // they move, from where it is set to where the big knobs take it (no hidden changes).
    {
        const auto macroColour = colours::cool.brighter(0.4f);
        auto macroRing = [&](int target, double effective) {
            if (auto* s = targetSliders_[static_cast<size_t>(target)])
            {
                const float base = static_cast<float>(s->valueToProportionOfLength(s->getValue()));
                const float to = static_cast<float>(s->valueToProportionOfLength(juce::jlimit(s->getMinimum(), s->getMaximum(), effective)));
                if (std::abs(to - base) > 0.01f)
                    s->rings.push_back({ macroColour, base, to });
            }
        };
        for (int v = 0; v < gristo::kNumVoices; ++v)
            macroRing(mod::kFill + v, params.pattern.fill[static_cast<size_t>(v)]);
        macroRing(mod::kChaos, params.pattern.chaos);
        macroRing(mod::kShuffle, params.groove.shuffle);
        macroRing(mod::kFlamMs, params.groove.feelMs);
        macroRing(mod::kHumanize, params.humanize.amount);
    }

    // Live values while playing.
    const bool playing = processor_.displayPlaying.load();
    const auto step = static_cast<std::int64_t>(std::floor(processor_.heardPpq() * gristo::kStepsPerBeat));
    const gristo::EngineParams ep = previewEngine_.effectiveParams(step);
    if (playing)
    {
        auto show = [&](int target, double value) {
            if (auto* s = targetSliders_[static_cast<size_t>(target)]; s != nullptr && !s->rings.empty())
                s->live = static_cast<float>(s->valueToProportionOfLength(value));
        };
        for (int v = 0; v < gristo::kNumVoices; ++v)
        {
            show(mod::kFill + v, ep.pattern.fill[static_cast<size_t>(v)]);
            show(mod::kProbability + v, ep.pattern.probability[static_cast<size_t>(v)]);
        }
        show(mod::kChaos, ep.pattern.chaos);
        show(mod::kShuffle, ep.groove.shuffle);
        show(mod::kFlamMs, ep.groove.feelMs);
        show(mod::kHumanize, ep.humanize.amount);
        for (int a = 0; a < gristo::kNumArps; ++a)
            show(mod::arpCutoffTarget(a), juce::jlimit(0.0, 1.0, synthRows_[mod::synthOfArp(a)].cutoff.slider.getValue()
                                                                     + ep.arps[static_cast<size_t>(a)].cutoffOffset));
        for (const auto& [knob, target] : soundTargets_)
        {
            const auto& s = knob->slider;
            show(target, juce::jlimit(s.getMinimum(), s.getMaximum(),
                                      s.getValue() + previewEngine_.modulationAt(target, step) * mod::targetRange(target)));
        }
        if (shownArp >= 0)
        {
            const auto& ap = ep.arps[static_cast<size_t>(shownArp)];
            show(mod::arpTarget(shownArp, mod::kArpDensity), ap.density);
            show(mod::arpProbTarget(shownArp), ap.probability);
            show(mod::arpTarget(shownArp, mod::kArpAccent), ap.accent);
            show(mod::arpTarget(shownArp, mod::kArpSlide), ap.slide);
            show(mod::arpTarget(shownArp, mod::kArpGate), ap.gateSteps);
            show(mod::arpTarget(shownArp, mod::kArpOctaves), ap.octaves);
            show(mod::arpTarget(shownArp, mod::kArpLength), ap.length);
        }
    }
    if (shownArp >= 0)
    {
        const auto& ap = ep.arps[static_cast<size_t>(shownArp)];
        if (arpVelocity_ != nullptr)
        {
            arpVelocity_->showLive = playing;
            arpVelocity_->liveOffset = ap.velocityOffset;
            arpVelocity_->repaint();
        }
        arpView_.showLive = playing;
        arpView_.liveTranspose = ap.transpose;
    }
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        auto& vr = *velocityRanges_[v];
        vr.showLive = playing;
        vr.liveOffset = ep.dynamics.velocityOffset[static_cast<size_t>(v)];
        vr.repaint();
    }
    for (auto* s : targetSliders_)
        if (s != nullptr)
            s->repaint();

    // Map: live position = modulated + random position of the current bar.
    std::optional<juce::Point<float>> live;
    if (playing && (params.pattern.mapRandom > 0.0f || mapModulated))
    {
        const auto [lx, ly] = gristo::PatternGenerator::mapPositionAt(ep.pattern, step);
        live = juce::Point<float>(lx, ly);
    }
    mapPad_.setRandomDisplay(params.pattern.mapRandom * 0.5f, live);
}

void GristoView::setScaleLabel(float scale)
{
    sizeButton_.setButtonText("Size " + juce::String(juce::roundToInt(scale * 100.0f)) + "%");
}

// ---------------------------------------------------------------------------------
// Presets

void GristoView::setupPresetBar()
{
    for (auto* b : { &presetPrev_, &presetName_, &presetNext_, &presetSave_ })
        addAndMakeVisible(*b);
    presetPrev_.onClick = [this] { processor_.presets.step(-1); presetLoaded(); };
    presetNext_.onClick = [this] { processor_.presets.step(1); presetLoaded(); };
    presetName_.onClick = [this] { showPresetMenu(); };
    presetSave_.onClick = [this] { savePreset(false); };
    if (kIsMobile)
    {
        addAndMakeVisible(presetShare_);
        presetShare_.onClick = [this] { sharePreset(); };
        setHelp(presetShare_, "Share preset", "Send the current sound as a .gristo file: Quick Share, email, Drive... Import it on the PC.");
    }
    presetName_.setButtonText(processor_.presets.currentName());
    setHelp(presetName_, "Preset", "Click for factory and your presets, Save As, Import / Export and Init. * = changed since loading.");
    setHelp(presetPrev_, "Previous preset", "Load the previous preset (factory first, then yours).");
    setHelp(presetNext_, "Next preset", "Load the next preset (factory first, then yours).");
    setHelp(presetSave_, "Save preset", "Save over your current preset, or name a new one. MIDI notes, channels and Shift aren't stored.");
}

void GristoView::presetLoaded()
{
    auto& presets = processor_.presets;
    presetName_.setButtonText(presets.currentName() + (presets.isDirty() ? " *" : ""));
    laneEditor_.repaint();
    repaint();
}

void GristoView::showPresetMenu()
{
    auto& presets = processor_.presets;
    juce::PopupMenu menu;
    menu.addSectionHeader("Factory");
    const auto& factory = PresetManager::factoryPresets();
    for (int i = 0; i < static_cast<int>(factory.size()); ++i)
        menu.addItem(1000 + i, factory[static_cast<size_t>(i)].name, true,
                     presets.currentFile() == juce::File() && presets.currentName() == factory[static_cast<size_t>(i)].name);
    const auto files = presets.userPresets();
    menu.addSectionHeader("My presets");
    if (files.isEmpty())
        menu.addItem(-1, "(none yet: Save As to make one)", false);
    for (int i = 0; i < files.size(); ++i)
        menu.addItem(2000 + i, files[i].getFileNameWithoutExtension(), true, files[i] == presets.currentFile());
    menu.addSeparator();
    menu.addItem(1, "Save");
    menu.addItem(2, "Save As...");
    menu.addItem(3, "Import...");
    menu.addItem(4, "Export...");
    menu.addItem(5, "Init (start from scratch)");
    if (kIsMobile)
        menu.addItem(7, "Share...");
    else
        menu.addItem(6, "Show preset folder");

    juce::Component::SafePointer<GristoView> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetName_), [safe, files](int result) {
        if (safe == nullptr || result == 0)
            return;
        auto& pm = safe->processor_.presets;
        if (result >= 2000)
        {
            if (!pm.loadFile(files[result - 2000]))
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Preset",
                                                       "That preset file couldn't be read (damaged, or not a Gristo preset).", "OK",
                                                       safe.getComponent());
        }
        else if (result >= 1000)
            pm.loadFactory(result - 1000);
        else if (result == 1)
            safe->savePreset(false);
        else if (result == 2)
            safe->savePreset(true);
        else if (result == 3)
            safe->importPreset();
        else if (result == 4)
            safe->exportPreset();
        else if (result == 5)
            pm.loadInit();
        else if (result == 6)
            PresetManager::userFolder().revealToUser();
        else if (result == 7)
            safe->sharePreset();
        safe->presetLoaded();
    });
}

void GristoView::askPresetName(const juce::String& suggestion, std::function<void(juce::String)> done)
{
    auto* window = new juce::AlertWindow("Save preset", "Name for the preset:", juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor("name", suggestion);
    window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    window->enterModalState(true, juce::ModalCallbackFunction::create([window, done](int result) {
                                if (result == 1)
                                    done(window->getTextEditorContents("name").trim());
                            }),
                            true);
}

void GristoView::confirm(const juce::String& title, const juce::String& message, const juce::String& yes, std::function<void()> onYes)
{
    auto* window = new juce::AlertWindow(title, message, juce::MessageBoxIconType::QuestionIcon, this);
    window->addButton(yes, 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    window->enterModalState(true, juce::ModalCallbackFunction::create([onYes](int result) {
                                if (result == 1)
                                    onYes();
                            }),
                            true);
}

void GristoView::savePreset(bool askForName)
{
    auto& presets = processor_.presets;
    const auto current = presets.currentFile();
    if (!askForName && current.existsAsFile())
    {
        presets.saveFile(current, presets.currentName());
        presetLoaded();
        return;
    }
    juce::Component::SafePointer<GristoView> safe(this);
    const auto suggestion = presets.currentName() == "Init" ? juce::String("My groove") : presets.currentName();
    askPresetName(suggestion, [safe](juce::String name) {
        if (safe == nullptr || name.isEmpty())
            return;
        const auto file = PresetManager::userFolder().getChildFile(juce::File::createLegalFileName(name) + PresetManager::kExtension);
        auto write = [safe, file, name] {
            if (safe == nullptr)
                return;
            safe->processor_.presets.saveFile(file, name);
            safe->presetLoaded();
        };
        if (file.existsAsFile() && file != safe->processor_.presets.currentFile())
            safe->confirm("Replace preset?", "\"" + name + "\" already exists.", "Replace", write);
        else
            write();
    });
}

void GristoView::importPreset()
{
    chooser_ = std::make_unique<juce::FileChooser>("Import a Gristo preset", juce::File::getSpecialLocation(juce::File::userHomeDirectory),
                                                   kIsMobile ? juce::String() : juce::String("*") + PresetManager::kExtension);
    juce::Component::SafePointer<GristoView> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe](const juce::FileChooser& chooser) {
                              if (safe == nullptr || chooser.getURLResults().isEmpty())
                                  return;
                              auto& presets = safe->processor_.presets;
                              const auto copy = presets.importUrl(chooser.getURLResult());
                              if (!copy.existsAsFile() || !presets.loadFile(copy))
                                  juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Import",
                                                                         "That file isn't a Gristo preset.", "OK", safe.getComponent());
                              safe->presetLoaded();
                          });
}

void GristoView::exportPreset()
{
    const auto name = processor_.presets.currentName();
    const auto start = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                           .getChildFile(juce::File::createLegalFileName(name) + PresetManager::kExtension);
    chooser_ = std::make_unique<juce::FileChooser>("Export preset", start, juce::String("*") + PresetManager::kExtension);
    juce::Component::SafePointer<GristoView> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe](const juce::FileChooser& chooser) {
                              if (safe == nullptr || chooser.getURLResults().isEmpty())
                                  return;
                              auto url = chooser.getURLResult();
                              if (url.isLocalFile() && !url.getLocalFile().hasFileExtension(PresetManager::kExtension))
                                  url = juce::URL(url.getLocalFile().withFileExtension(PresetManager::kExtension));
                              // Export writes a copy; the preset you're working on stays current.
                              if (!safe->processor_.presets.exportUrl(url))
                                  juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Export",
                                                                         "Couldn't write the preset there.", "OK", safe.getComponent());
                          });
}

void GristoView::sharePreset()
{
    const auto file = processor_.presets.writeTemporary();
    if (!file.existsAsFile())
        return;
    juce::Component::SafePointer<GristoView> safe(this);
    shareBox_ = juce::ContentSharer::shareFilesScoped({ juce::URL(file) }, [safe](bool success, const juce::String& error) {
        if (!success && error.isNotEmpty() && safe != nullptr)
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Share",
                                                   error + "\nTry Export... in the preset menu instead.", "OK", safe.getComponent());
    }, this);
}

void GristoView::showSizeMenu()
{
    juce::PopupMenu menu;
    for (int i = 0; i < static_cast<int>(std::size(kScales)); ++i)
        menu.addItem(i + 1, juce::String(juce::roundToInt(kScales[i] * 100.0f)) + "%");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&sizeButton_),
                       [safe = juce::Component::SafePointer<GristoView>(this)](int result) {
                           if (safe != nullptr && result > 0 && safe->onScaleChosen)
                               safe->onScaleChosen(kScales[result - 1]);
                       });
}

// ---------------------------------------------------------------------------------
// Timer, paint, layout

void GristoView::timerCallback()
{
    // The standalone app knows its audio device's output latency: the playheads allow for it.
    if (juce::JUCEApplicationBase::isStandaloneApp() && ++latencyTicks_ % 30 == 0)
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            if (auto* device = holder->deviceManager.getCurrentAudioDevice())
                processor_.deviceLatencySeconds.store(device->getOutputLatencyInSamples() / std::max(1.0, device->getCurrentSampleRate()));
    for (int s = 0; s < gristo::sound::kNumSynths; ++s)
        updateToneLabels(s);
    const gristo::EngineParams params = p::readEngineParams(processor_.state, processor_.modPoints, &processor_.stepEdits, &processor_.circleSteps);
    previewEngine_.setParams(params);
    mapPad_.refreshHeat(params);
    updateModulationDisplay(params);
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        float& a = activity_[static_cast<size_t>(part)];
        const float hit = processor_.displayActivity[static_cast<size_t>(part)].exchange(0.0f, std::memory_order_relaxed);
        const float next = std::max(a * 0.8f, hit > 0.0f ? 0.4f + 0.6f * hit : 0.0f);
        if (std::abs(next - a) > 0.01f)
            repaint(84, partRowY(part) + 4, 10, 10);
        a = next < 0.02f ? 0.0f : next;
    }
    {
        const bool lfo = params.modulation.lanes[static_cast<size_t>(selectedLane_)].wave != gristo::LaneWave::Drawn;
        laneRate_.setVisible(lfo && page_ != kPlayPage);
        shapesButton_.setVisible(!lfo && page_ != kPlayPage);
    }
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        const auto name = processor_.drumSampleName(v);
        const auto text = name.isEmpty() ? juce::String("Kit") : juce::File::createLegalFileName(name).upToLastOccurrenceOf(".", false, false);
        if (sampleButtons_[v].getButtonText() != text)
            sampleButtons_[v].setButtonText(text);
    }
    undoButton_.setEnabled(processor_.canUndo());
    for (int side = 0; side < 2; ++side)
        abButtons_[side].setToggleState(processor_.abSide() == side, juce::dontSendNotification);
    redoButton_.setEnabled(processor_.canRedo());
    {
        const int current = processor_.currentScene.load(), pending = processor_.pendingScene.load();
        const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
        for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
        {
            const auto colour = i == pending ? (blink ? colours::accent : colours::cool)
                              : i == current ? colours::accent
                              : processor_.sceneUsed(i) ? colours::cool : colours::background;
            if (sceneButtons_[i].findColour(juce::TextButton::buttonColourId) != colour)
            {
                sceneButtons_[i].setColour(juce::TextButton::buttonColourId, colour);
                sceneButtons_[i].setColour(juce::TextButton::textColourOffId, i == current || (i == pending && blink) ? colours::background : colours::text);
            }
        }
    }
    mapPad_.repaint();
    nodeLabel_.setText("Near: " + mapPad_.nearestNodeName(), juce::dontSendNotification);
    timelineView_.update(processor_.heardPpq(), processor_.displayPlaying.load(),
                         params.modulation.lanes[static_cast<size_t>(selectedLane_)].bars, selectedPart_);
    laneEditor_.repaint();
    if (++presetRefresh_ >= 8) // a few times a second is plenty
    {
        presetRefresh_ = 0;
        auto& presets = processor_.presets;
        presetName_.setButtonText(presets.currentName() + (presets.isDirty() ? " *" : ""));
    }
    updateChordPage(params);
    updateCircles(params);
    if (isArpPage())
    {
        const auto& ap = params.arps[static_cast<size_t>(page_ - 1)];
        arpView_.update(ap);
        updateArpOutput(params, page_ - 1);
        const bool gen = ap.mode == gristo::ArpMode::Generate;
        for (juce::Component* c : std::initializer_list<juce::Component*> { &arpScale_.box, &arpScale_.label, arpRoot_.get(), &arpRootLabel_,
                                                                          &arpLength_.slider, &arpLength_.label, &arpDensity_.slider,
                                                                          &arpDensity_.label, &arpAccent_.slider, &arpAccent_.label,
                                                                          &arpSlide_.slider, &arpSlide_.label, &arpMutate_.slider,
                                                                          &arpMutate_.label, &arpNew_ })
            c->setAlpha(gen ? 1.0f : 0.35f);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &arpOrder_.box, &arpOrder_.label })
            c->setAlpha(gen ? 0.35f : 1.0f);
    }
}

// ---------------------------------------------------------------------------------
// Bottom panel pages and the arp page

std::vector<juce::Component*> GristoView::modulationPageComponents()
{
    std::vector<juce::Component*> list { &laneHandle_, &laneEditor_, &laneLength_, &shapesButton_ };
    for (auto& tab : laneTabs_)
        list.push_back(&tab);
    for (auto& slot : slots_)
    {
        list.push_back(&slot.target);
        list.push_back(&slot.amount);
    }
    return list;
}

void GristoView::updateArpOutput(const gristo::EngineParams& params, int arp)
{
    // The notes each arp can send right now (its pool, shifted), to show where they
    // land and to warn when they collide with the drums or the other arps.
    auto outRange = [this, &params](int a, int& lo, int& hi) {
        const auto& ap = params.arps[static_cast<size_t>(a)];
        int held[gristo::kMaxHeldNotes];
        const int count = std::clamp(processor_.displayArpInputCount[static_cast<size_t>(a)].load(), 0, gristo::kMaxHeldNotes);
        for (int i = 0; i < count; ++i)
            held[i] = processor_.displayArpInput[static_cast<size_t>(a)][static_cast<size_t>(i)].load();
        const gristo::ArpPool pool = gristo::Arp::pool(ap, held, count);
        lo = 128;
        hi = -1;
        for (int i = 0; i < pool.size; ++i)
        {
            const int n = gristo::Arp::outputNote(pool.notes[static_cast<size_t>(i)], ap.shift);
            lo = std::min(lo, n);
            hi = std::max(hi, n);
        }
        return pool.size > 0;
    };
    auto name = [](int note) { return juce::MidiMessage::getMidiNoteName(note, true, true, 3); };

    int lo = 0, hi = 0;
    if (!outRange(arp, lo, hi))
    {
        arpOutLabel_.setColour(juce::Label::textColourId, colours::dim);
        arpOutLabel_.setText("MIDI out: no notes yet (hold notes, or use Generate)", juce::dontSendNotification);
        return;
    }
    const int shift = params.arps[static_cast<size_t>(arp)].shift;
    juce::String text = "MIDI out " + name(lo) + " - " + name(hi) + ".  In Live: chain key zone " + name(lo) + " - " + name(hi);
    if (shift != 0)
        text << ", Pitch " << (shift > 0 ? "-" : "+") << std::abs(shift) << " before the synth";

    juce::StringArray clashes;
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        const int n = static_cast<int>(processor_.state.getRawParameterValue(p::voiceId(p::note, v))->load());
        if (n >= lo && n <= hi)
            clashes.addIfNotAlreadyThere("drums");
    }
    for (int other = 0; other < gristo::kNumArps; ++other)
    {
        int otherLo = 0, otherHi = 0;
        if (other != arp && params.arps[static_cast<size_t>(other)].enabled && outRange(other, otherLo, otherHi) && otherLo <= hi
            && otherHi >= lo)
            clashes.add("Arp " + juce::String(other + 1));
    }
    if (params.chords.enabled && params.chords.play != gristo::ChordPlay::Off)
    {
        bool chordClash = false;
        for (int column = -5; column <= 5; ++column)
            for (int row = 0; row < gristo::kHarmonyRows; ++row)
            {
                const auto chord = gristo::Chords::build(params.chords, { column, row });
                for (int i = 0; i < chord.count; ++i)
                {
                    const int n = gristo::Arp::outputNote(chord.notes[static_cast<size_t>(i)], params.chords.shift);
                    chordClash = chordClash || (n >= lo && n <= hi);
                }
            }
        if (chordClash)
            clashes.add("the chords");
    }
    if (!clashes.isEmpty())
        text << ".  Overlaps " << clashes.joinIntoString(" and ") << ": change Shift";
    arpOutLabel_.setColour(juce::Label::textColourId, clashes.isEmpty() ? colours::dim : colours::hot);
    arpOutLabel_.setText(text, juce::dontSendNotification);
}

void GristoView::bindArpTargets(int arp)
{
    // The arp page has one set of knobs; route drops and rings to the arp shown.
    for (int a = 0; a < gristo::kNumArps; ++a)
    {
        for (int w = 0; w < mod::kArpTargetsPerArp; ++w)
            targetSliders_[static_cast<size_t>(mod::arpTarget(a, w))] = nullptr;
        targetSliders_[static_cast<size_t>(mod::arpProbTarget(a))] = nullptr;
    }
    makeTarget(arpProb_.slider, arpProb_.slider, mod::arpProbTarget(arp));
    targetSliders_[static_cast<size_t>(mod::arpProbTarget(arp))] = &arpProb_.slider;
    const std::pair<Knob*, int> knobs[] = { { &arpDensity_, mod::kArpDensity }, { &arpAccent_, mod::kArpAccent },
                                            { &arpSlide_, mod::kArpSlide },     { &arpGate_, mod::kArpGate },
                                            { &arpOctaves_, mod::kArpOctaves }, { &arpLength_, mod::kArpLength } };
    for (const auto& [knob, which] : knobs)
    {
        makeTarget(knob->slider, knob->slider, mod::arpTarget(arp, which));
        targetSliders_[static_cast<size_t>(mod::arpTarget(arp, which))] = &knob->slider;
    }
    makeTarget(*arpVelocity_, *arpVelocity_, mod::arpTarget(arp, mod::kArpVelocity));
    makeTarget(arpView_, arpView_, mod::arpTarget(arp, mod::kArpTranspose));
}

void GristoView::setupSmallKnob(Knob& k, const juce::String& paramId, const juce::String& text)
{
    setupKnob(k, paramId, text);
    k.slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    k.slider.setPopupDisplayEnabled(true, true, this);
    k.label.setFont(juce::FontOptions(10.5f));
}

void GristoView::placeSmallKnob(Knob& k, int x, int y)
{
    k.slider.setBounds(x, y, 44, 32);
    k.label.setBounds(x - 6, y + 31, 56, 13);
}

void GristoView::setupSoundPage()
{
    setupChoice(soundKit_, p::kitType, "Kit");
    soundKit_.label.setVisible(false);
    setupSmallKnob(kitTune_, p::kitTune, "Tune");
    setupSmallKnob(kitDecay_, p::kitDecay, "Decay");
    setupSmallKnob(kitTone_, p::kitTone, "Tone");
    setupSmallKnob(kitDrive_, p::kitDrive, "Drive");
    setupSmallKnob(kitReverb_, p::kitReverb, "Reverb");
    setupSmallKnob(kitDelay_, p::kitDelay, "Delay");
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        setupSmallKnob(drumLevels_[v], p::voiceId(p::drumLevel, v), kTriggerNames[v]);
        drumLevels_[v].label.setColour(juce::Label::textColourId, voiceColours[v]);
        setHelp(drumLevels_[v], juce::String(gristo::voiceName(v)) + " level", "Volume of this drum in the built-in kit.");
    }
    setHelp(soundKit_.box, "Drum kit", "Twelve synthesized kits, from 808 and Trap to House 909, Jungle, Amapiano and Dancehall. The knobs shape the whole kit.");
    setHelp(kitTune_, "Kit Tune", "Tunes every drum up or down (semitones). Low tune = deeper 808s.");
    setHelp(kitDecay_, "Kit Decay", "Shorter or longer drums. 50% = as designed; turn up for long trap 808 booms.");
    setHelp(kitTone_, "Kit Tone", "Below 50% darker, above 50% brighter and airier.");
    setHelp(kitDrive_, "Kit Drive", "Saturates the whole kit for weight and grit.");
    setHelp(kitReverb_, "Kit Reverb", "How much of the kit goes to the reverb.");
    setHelp(kitDelay_, "Kit Delay", "How much of the kit goes to the delay.");

    for (int a = 0; a < gristo::sound::kNumSynths; ++a)
    {
        auto& row = synthRows_[a];
        // Sounds grouped by category; item ids stay index + 1 for the attachment.
        for (const char* category : { "Bass", "Keys", "Pads", "Leads", "Brass" })
        {
            row.sound.addSectionHeading(category);
            for (int i = 0; i < static_cast<int>(gristo::sound::SynthSound::Count); ++i)
            {
                const auto sound = static_cast<gristo::sound::SynthSound>(i);
                if (juce::String(gristo::sound::synthCategoryName(sound)) == category)
                    row.sound.addItem(gristo::sound::synthSoundName(sound), i + 1);
            }
        }
        addAndMakeVisible(row.sound);
        row.soundAttachment = std::make_unique<ComboIdAttachment>(*processor_.state.getParameter(p::laneId(p::synthSound, a)), row.sound);
        const int arp = mod::arpOfSynth(a);
        const juce::String name = arp < 0 ? juce::String("Chords ") : "Arp " + juce::String(arp + 1) + " ";
        setupSmallKnob(row.cutoff, p::laneId(p::synthCutoff, a), "Cutoff");
        setupSmallKnob(row.resonance, p::laneId(p::synthResonance, a), "Reso");
        setupSmallKnob(row.env, p::laneId(p::synthEnv, a), "Env");
        setupSmallKnob(row.attack, p::laneId(p::synthAttack, a), "Attack");
        setupSmallKnob(row.release, p::laneId(p::synthRelease, a), "Release");
        setupSmallKnob(row.glide, p::laneId(p::synthGlide, a), "Glide");
        setupSmallKnob(row.level, p::laneId(p::synthLevel, a), "Level");
        setupSmallKnob(row.reverb, p::laneId(p::synthReverb, a), "Reverb");
        setupSmallKnob(row.delay, p::laneId(p::synthDelay, a), "Delay");
        setHelp(row.sound, name + "sound", "The built-in synth this arp plays: basses, keys, pads or leads. Pads and keys ring out between notes.");
        setHelp(row.cutoff, name + "Cutoff", "Filter brightness. 50% = as designed. Drag a lane here for filter sweeps.");
        setHelp(row.resonance, name + "Resonance", "Filter emphasis. Turn up on Acid Bass for squelch.");
        setHelp(row.env, name + "Env Amount", "How far the filter opens on each note. Accents (loud hits) open it more.");
        setHelp(row.attack, name + "Attack", "Fade-in time. 50% = as designed; up for swelling pads.");
        setHelp(row.release, name + "Release", "How long notes ring after they end. 50% = as designed.");
        setHelp(row.glide, name + "Glide", "Pitch glide time on slides (overlapping notes from the generator's Slide).");
        setHelp(row.level, name + "Level", "Volume of this arp's synth.");
        setHelp(row.reverb, name + "Reverb", "How much of this synth goes to the reverb.");
        setHelp(row.delay, name + "Delay", "How much of this synth goes to the delay.");
        row.octave = std::make_unique<NumberSelector>(*processor_.state.getParameter(p::laneId(p::synthOctave, a)), "Sound ", -3, 3, " oct", 1, true);
        addAndMakeVisible(*row.octave);
        setHelp(*row.octave, name + "Sound octave (audio)", "Moves the built-in sound up or down in octaves. Audio only: the MIDI it sends doesn't move (that is the MIDI out Shift, next to the channel).");
        setupSmallKnob(row.body, p::laneId(p::synthBody, a), "Body");
        setHelp(row.body, name + "Body", "A resonant body around the sound (its material in the menu by the octave): makes plucks, keys and voices feel acoustic.");
        setupSmallKnob(row.bodyTune, p::laneId(p::synthBodyTune, a), "B.Tune");
        setHelp(row.bodyTune, name + "Body tune", "The body's pitch, in semitones. It stays put whatever note plays, like an instrument's body.");
        setupSmallKnob(row.bodyDecay, p::laneId(p::synthBodyDecay, a), "B.Decay");
        setHelp(row.bodyDecay, name + "Body decay", "How long the body rings: dry and boxy, or long and singing.");
        setupChoice(row.bodyType, p::laneId(p::synthBodyType, a), "Body");
        row.bodyType.label.setVisible(false);
        setHelp(row.bodyType.box, name + "Body type", "What the Body is made of. Wood: an acoustic instrument's body. Box: a cajon-like box. Shell: a drum. "
                                                   "Metal: a struck plate. Glass: a bar or a glass, bright and long. Tube: a pipe (harmonic).");
        setupSmallKnob(row.duck, p::laneId(p::synthDuck, a), "Duck");
        setHelp(row.duck, name + "Duck", "Sidechain pumping: every kick pushes this sound down and it swells back.");
        for (int k = 0; k < gristo::sound::kSynthToneKnobs; ++k)
        {
            setupSmallKnob(row.tone[k], p::slotId(p::synthTone, a, k), "Tone");
            row.tone[k].slider.setDoubleClickReturnValue(true, 0.5);
            row.tone[k].slider.getProperties().set("centred", true);
        }
        setupChoice(row.filter, p::laneId(p::synthFilter, a), "Filter");
        row.filter.label.setFont(juce::FontOptions(10.5f));
        setHelp(row.filter.box, name + "Filter", "The filter the sound plays through. As designed: the sound's own. Ladder: the transistor ladder, "
                                                 "fat, squelchy, self-oscillates. OTA: the integrated 24 dB filter of the classic polysynths, rounder. "
                                                 "SEM: a 12 dB state-variable filter, open and vocal, as low-, band- or high-pass.");
        setupChoice(row.algo, p::laneId(p::synthAlgo, a), "FM algorithm");
        row.algo.label.setFont(juce::FontOptions(10.5f));
        setHelp(row.algo.box, name + "FM algorithm", "For the FM sounds: how the four operators C, A, B1 and B2 modulate each other "
                                                     "(one of them feeds back on itself: the Feedback knob). Mix blends the algorithm's X and Y outputs. "
                                                     "As designed: the sound's own.");
        if (arp >= 0)
        {
            makeTarget(row.cutoff.slider, row.cutoff.slider, mod::arpCutoffTarget(arp));
            targetSliders_[static_cast<size_t>(mod::arpCutoffTarget(arp))] = &row.cutoff.slider;
        }
    }

    setupKnob(fxSize_, p::fxSize, "Size");
    setupKnob(fxFeedback_, p::fxFeedback, "Feedback");
    setupChoice(fxTime_, p::fxTime, "Delay");
    fxTime_.label.setFont(juce::FontOptions(10.5f));
    setHelp(fxSize_, "Reverb Size", "Small room to big hall.");
    setHelp(fxFeedback_, "Delay Feedback", "How many echoes. Tape and BBD saturate as they build up; a BBD can be pushed close to runaway.");
    setupChoice(delayType_, p::delayType, "Type");
    delayType_.label.setFont(juce::FontOptions(10.5f));
    setHelp(delayType_.box, "Delay type", "Tape: a worn tape echo, wow and flutter, each repeat darker and softly saturated, a little hiss. "
                                          "BBD: an analog bucket-brigade chip; longer times run its clock slower, so long echoes get darker and grainier. "
                                          "Clean: digital.");
    setupKnob(delayAge_, p::delayAge, "Age");
    setHelp(delayAge_, "Delay age", "How worn the tape or the chip is: more wobble, darker repeats, more hiss and grit.");
    setupToggle(delayPing_, p::delayPing, "Ping-pong");
    setHelp(delayPing_.button, "Ping-pong", "On: the echoes cross between left and right. Off: both sides repeat together.");
    setHelp(fxTime_.box, "Delay Time", "Echo spacing in note values, synced to the tempo.");

    // Every sound knob can take a lane.
    soundTargets_ = { { &kitTune_, mod::kitTarget(mod::kKitTune) },     { &kitDecay_, mod::kitTarget(mod::kKitDecay) },
                      { &kitTone_, mod::kitTarget(mod::kKitTone) },     { &kitDrive_, mod::kitTarget(mod::kKitDrive) },
                      { &kitReverb_, mod::kitTarget(mod::kKitReverb) }, { &kitDelay_, mod::kitTarget(mod::kKitDelay) },
                      { &fxSize_, mod::kFxSizeTarget },                 { &fxFeedback_, mod::kFxFeedbackTarget },
                      { &synthRows_[gristo::sound::kChordSynth].cutoff, mod::kChordCutoffTarget } };
    for (int a = 0; a < gristo::sound::kNumSynths; ++a)
    {
        auto& row = synthRows_[a];
        const std::pair<Knob*, int> knobs[] = { { &row.resonance, mod::kSynthReso }, { &row.env, mod::kSynthEnv },
                                                { &row.attack, mod::kSynthAttack },  { &row.release, mod::kSynthRelease },
                                                { &row.level, mod::kSynthLevel },    { &row.reverb, mod::kSynthReverb },
                                                { &row.delay, mod::kSynthDelay } };
        for (const auto& [knob, which] : knobs)
            soundTargets_.push_back({ knob, mod::synthTarget(a, which) });
    }
    for (const auto& [knob, target] : soundTargets_)
    {
        makeTarget(knob->slider, knob->slider, target);
        targetSliders_[static_cast<size_t>(target)] = &knob->slider;
    }

    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        soundLaneHandles_[lane].setLane(lane);
        soundLaneHandles_[lane].setCompact(true);
        addAndMakeVisible(soundLaneHandles_[lane]);
        setHelp(soundLaneHandles_[lane], "Lane " + juce::String(lane + 1),
                "Drag onto any knob here (or tap it, then tap the knob): filter sweeps, drive, sends, reverb size... Draw the curve on the Modulation tab.");
    }
}

// ---------------------------------------------------------------------------------
// Chords page

void GristoView::setupCirclesPage()
{
    addAndMakeVisible(circleView_);
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        locks_[v] = std::make_unique<LockToggle>(*processor_.state.getParameter(p::voiceId(p::voiceLock, v)), voiceColours[v]);
        locks_[v]->onToggle = [this, v](bool lock) { setLock(v, lock); };
        addAndMakeVisible(*locks_[v]);
        setHelp(*locks_[v], juce::String(gristo::voiceName(v)) + " lock",
                "Keeps the groove this drum plays now, whatever the map, Fill and Chaos do: the drum is yours. "
                "Change its steps by clicking its row in the timeline. Unlock: it follows the map again.");
    }
    circleView_.setDragEdits(false); // the rings set and clear; the step lane draws the values
    circleView_.onStep = [this](int voice, int step, int code) {
        processor_.setCircleStep(voice, step, code);
        selectedRing_ = voice;
    };
    circleView_.onSelect = [this](int voice) {
        selectedRing_ = voice;
        applyPatternMode();
        repaint();
    };
    setHelp(circleView_, "Circles", "A ring of steps per drum, the kick outermost, each as long as the drum's Length. Click a step to set or clear it. "
                                    "Brighter is louder; a hollow step may not play (its chance). Edit circles: velocity, chance, nudge and repeats, in a line.");
    setupChoice(patternMode_, p::patternMode, "Pattern");
    patternMode_.label.setVisible(false);
    setHelp(patternMode_.box, "Pattern mode", "Map: the drums come from the map, Fill and Chaos. Circles: from a ring of steps per drum that you set by hand, "
                                              "each step with its own velocity, chance, nudge and repeats (after the Patterning app). Switching to Circles the first time "
                                              "starts the rings from what the map plays.");
    patternMode_.box.onChange = [this] {
        // The first time: the rings start from what the map plays.
        if (patternMode_.box.getSelectedItemIndex() == 1)
        {
            bool empty = true;
            for (const auto& c : processor_.circleSteps)
                empty = empty && gristo::decodeCircleStep(c.load()).on == false;
            if (empty)
                for (int v = 0; v < gristo::kNumVoices; ++v)
                    ringFromMap(v);
        }
        applyPatternMode();
    };
    circlesButton_.onClick = [this] {
        circlesReturnPage_ = page_;
        showPage(kCirclesPage);
    };
    backFromCircles_.onClick = [this] { showPage(circlesReturnPage_ == kCirclesPage ? 0 : circlesReturnPage_); };
    setHelp(circlesButton_, "Edit circles", "The rings big, with each drum's steps, rate, Euclid and tools.");
    setHelp(backFromCircles_, "Back", "Back to where you were.");
    const char* edits[] = { "Velocity", "Chance", "Nudge", "Repeat" };
    const char* editHelp[] = { "Drag a step up or down: how hard it plays.", "Drag a step: the chance it plays each time round.",
                               "Drag a step: early (down) or late (up), up to half a step.", "Drag a step: 1 to 4 hits across the step (a ratchet)." };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = circleEdit_[i];
        b.setButtonText(edits[i]);
        b.setClickingTogglesState(true);
        b.setRadioGroupId(5101);
        b.setColour(juce::TextButton::buttonOnColourId, colours::accent);
        b.setColour(juce::TextButton::textColourOnId, colours::background);
        b.onClick = [this, i] {
            if (circleEdit_[i].getToggleState())
                circleView_.setEdit(static_cast<CircleView::Edit>(i));
        };
        setHelp(b, juce::String("Edit ") + edits[i], editHelp[i]);
        addAndMakeVisible(b);
    }
    circleEdit_[0].setToggleState(true, juce::dontSendNotification);
    auto& st = processor_.state;
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        ringLength_[v] = std::make_unique<NumberSelector>(*st.getParameter(p::voiceId(p::voiceLength, v)), "Steps ", 1, gristo::kPatternSteps);
        ringDivide_[v] = std::make_unique<NumberSelector>(*st.getParameter(p::voiceId(p::voiceDivide, v)), "Rate /", 1, gristo::kMaxClockDivide);
        addChildComponent(*ringLength_[v]);
        addChildComponent(*ringDivide_[v]);
        setHelp(*ringLength_[v], "Steps", "How many steps this drum's ring has (its Length): rings of different lengths drift against each other.");
        setHelp(*ringDivide_[v], "Rate", "The ring's clock: /1 moves a step every 16th, /2 every 8th, /3 in threes...");
    }
    for (int v = 0; v < gristo::kNumVoices; ++v)
        ringLength_[v]->setPreferred({ 3, 4, 5, 6, 7, 8, 12, 16, 24, 32 });
    addAndMakeVisible(ringList_);
    ringList_.onSelect = [this](int voice) {
        selectedRing_ = voice;
        applyPatternMode();
        repaint();
    };
    addAndMakeVisible(stepLane_);
    stepLane_.onStep = [this](int step, int code) { processor_.setCircleStep(selectedRing_, step, code); };
    setHelp(stepLane_, "Steps", "The selected ring in a line. The top row sets and clears steps (drag to paint several); the bars below draw "
                                "what the buttons above choose: velocity, chance, nudge (early below the line, late above) or repeats.");
    setHelp(ringList_, "Rings", "Every drum's ring, unrolled. Click one to edit it.");
    addAndMakeVisible(stepsChips_);
    stepsChips_.onPick = [this](int steps) { setParameter(p::voiceId(p::voiceLength, selectedRing_), static_cast<float>(steps)); };
    setHelp(stepsChips_, "Steps", "How many steps the ring has (its Length): 16 = a bar of 16ths, 12 = in threes, 5 or 7 drift against the bar. "
                                  "Other lengths: the box beside it.");
    addAndMakeVisible(rateChips_);
    rateChips_.onPick = [this](int rate) { setParameter(p::voiceId(p::voiceDivide, selectedRing_), static_cast<float>(rate)); };
    setHelp(rateChips_, "Rate", "The ring's clock: /1 a step every 16th, /2 every 8th, /3 in triplet-ish threes, /4 every beat.");
    addAndMakeVisible(euclidHits_);
    euclidHits_.onStep = [this](int delta) {
        int hits = 0;
        const int length = juce::jlimit(1, gristo::kPatternSteps, juce::roundToInt(processor_.state.getRawParameterValue(p::voiceId(p::voiceLength, selectedRing_))->load()));
        for (int k = 0; k < length; ++k)
            hits += gristo::decodeCircleStep(processor_.circleStep(selectedRing_, k)).on ? 1 : 0;
        hits = juce::jlimit(0, length, hits + delta);
        editRing(selectedRing_, [hits](auto& steps, int n) {
            for (int k = 0; k < n; ++k)
            {
                auto& s = steps[static_cast<size_t>(k)];
                s.on = gristo::euclidHit(k, hits, n, 0);
                if (s.on && k == 0)
                    s.velocity = std::max(s.velocity, 112); // the one a little stronger
            }
        });
    };
    setHelp(euclidHits_, "Euclid", "Spreads this many hits as evenly as they go around the ring (3 in 8: the tresillo; 5 in 16: a bossa). "
                                   "Then Shift turns it around.");
    const char* tools[] = { "\xe2\x97\x80 Shift", "Shift \xe2\x96\xb6", "Reverse", "Random", "Clear", "From map", "All from map" };
    const char* toolHelp[] = { "Moves the ring's steps one step earlier.", "Moves the ring's steps one step later.", "Plays the ring backwards.",
                               "A new random ring: about as busy as it is now, with varied velocities.", "Clears the ring.",
                               "Copies what the map plays for this drum onto its ring (velocities from the map's levels).",
                               "Every ring from the map: start from a groove, then make it your own." };
    for (int i = 0; i < 7; ++i)
    {
        ringTools_[i].setButtonText(juce::String::fromUTF8(tools[i]));
        setHelp(ringTools_[i], juce::String::fromUTF8(tools[i]), toolHelp[i]);
        addAndMakeVisible(ringTools_[i]);
    }
    ringTools_[0].onClick = [this] {
        editRing(selectedRing_, [](auto& steps, int length) { std::rotate(steps.begin(), steps.begin() + 1, steps.begin() + length); });
    };
    ringTools_[1].onClick = [this] {
        editRing(selectedRing_, [](auto& steps, int length) { std::rotate(steps.begin(), steps.begin() + length - 1, steps.begin() + length); });
    };
    ringTools_[2].onClick = [this] { editRing(selectedRing_, [](auto& steps, int length) { std::reverse(steps.begin(), steps.begin() + length); }); };
    ringTools_[3].onClick = [this] {
        editRing(selectedRing_, [](auto& steps, int length) {
            int on = 0;
            for (int k = 0; k < length; ++k)
                on += steps[static_cast<size_t>(k)].on ? 1 : 0;
            const float density = on > 0 ? static_cast<float>(on) / static_cast<float>(length) : 0.3f;
            auto& r = juce::Random::getSystemRandom();
            for (int k = 0; k < length; ++k)
            {
                auto& s = steps[static_cast<size_t>(k)];
                s.on = r.nextFloat() < density;
                s.velocity = juce::jlimit(1, 127, (k % 4 == 0 ? 105 : 80) + r.nextInt({ -25, 20 }));
            }
        });
    };
    ringTools_[4].onClick = [this] {
        editRing(selectedRing_, [](auto& steps, int) {
            for (auto& s : steps)
                s = {};
        });
    };
    ringTools_[5].onClick = [this] { ringFromMap(selectedRing_); };
    ringTools_[6].onClick = [this] {
        for (int v = 0; v < gristo::kNumVoices; ++v)
            ringFromMap(v);
    };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &circlesButton_, &backFromCircles_ })
        addAndMakeVisible(c);
}

void GristoView::setLock(int voice, bool lock)
{
    // Locking keeps the groove the drum plays now: the map's pattern becomes its ring
    // (with its dynamics). Unlocked, it follows the map again; the ring stays for later.
    const bool circles = processor_.state.getRawParameterValue(p::patternMode)->load() > 0.5f;
    if (lock && !circles)
        ringFromMap(voice);
    setParameter(p::voiceId(p::voiceLock, voice), lock ? 1.0f : 0.0f);
    showMessage(juce::String(gristo::voiceName(voice)) + (lock ? " locked" : " unlocked"),
                lock ? "It keeps this groove whatever the map, Fill and Chaos do. Click its row in the timeline to change a step; Edit circles for velocities."
                     : "It follows the map again.");
}

void GristoView::editRing(int voice, const std::function<void(std::array<gristo::CircleStep, gristo::kPatternSteps>&, int length)>& change)
{
    if (voice < 0 || voice >= gristo::kNumVoices)
        return;
    std::array<gristo::CircleStep, gristo::kPatternSteps> steps;
    for (int k = 0; k < gristo::kPatternSteps; ++k)
        steps[static_cast<size_t>(k)] = gristo::decodeCircleStep(processor_.circleStep(voice, k));
    const int length = juce::jlimit(1, gristo::kPatternSteps, juce::roundToInt(processor_.state.getRawParameterValue(p::voiceId(p::voiceLength, voice))->load()));
    change(steps, length);
    for (int k = 0; k < gristo::kPatternSteps; ++k)
        processor_.setCircleStep(voice, k, gristo::encodeCircleStep(steps[static_cast<size_t>(k)]));
}

void GristoView::ringFromMap(int voice)
{
    // What the map plays for the drum over its own loop, with the map's levels as velocities.
    gristo::EngineParams params = p::readEngineParams(processor_.state, processor_.modPoints, &processor_.stepEdits, &processor_.circleSteps);
    params.pattern.mode = gristo::PatternMode::Map;
    params.pattern.locked.fill(false); // what the map itself plays
    params.pattern.probability.fill(1.0f);
    const gristo::PatternGenerator generator(previewEngine_.map());
    const int length = std::clamp(params.pattern.length[static_cast<size_t>(voice)], 1, gristo::kPatternSteps);
    const int divide = std::clamp(params.pattern.divide[static_cast<size_t>(voice)], 1, gristo::kMaxClockDivide);
    editRing(voice, [&](auto& steps, int) {
        for (int k = 0; k < length; ++k)
        {
            const auto hit = generator.evaluate(params.pattern, static_cast<std::int64_t>(k) * divide)[static_cast<size_t>(voice)];
            auto& s = steps[static_cast<size_t>(k)];
            s = {};
            s.on = hit.on;
            s.velocity = juce::jlimit(1, 127, juce::roundToInt(40.0f + 87.0f * std::clamp((hit.level - hit.threshold) / std::max(0.05f, 1.0f - hit.threshold), 0.0f, 1.0f)));
        }
    });
}

std::vector<juce::Component*> GristoView::circlesPageComponents()
{
    std::vector<juce::Component*> list { &backFromCircles_, &euclidHits_, &ringList_, &stepLane_, &stepsChips_, &rateChips_ };
    for (auto& b : circleEdit_)
        list.push_back(&b);
    for (auto& b : ringTools_)
        list.push_back(&b);
    return list;
}

void GristoView::applyPatternMode()
{
    const bool circles = processor_.state.getRawParameterValue(p::patternMode)->load() > 0.5f;
    if (circlesShown_ != circles)
        repaint();
    circlesShown_ = circles;
    const bool drums = page_ == 0, play = page_ == kPlayPage, big = page_ == kCirclesPage;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &mapPad_, &nodeLabel_, &linear_.button })
        c->setVisible((drums || play) && !circles);
    for (Knob* k : { &chaos_, &mapRandom_, &variation_ })
    {
        k->slider.setVisible(drums && !circles);
        k->label.setVisible(drums && !circles);
    }
    circleView_.setVisible(((drums || play) && circles) || big);
    for (auto& lock : locks_)
        lock->setVisible(drums && !circles);
    circlesButton_.setVisible((drums || play) && circles);
    patternMode_.box.setVisible(drums || play || big);
    for (auto* c : circlesPageComponents())
        c->setVisible(big);
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        ringLength_[v]->setVisible(big && v == selectedRing_);
        ringDivide_[v]->setVisible(false);
    }
}

void GristoView::updateCircles(const gristo::EngineParams& params)
{
    const bool circles = params.pattern.mode == gristo::PatternMode::Circles;
    if (circles != circlesShown_ || (page_ == kCirclesPage && !ringLength_[selectedRing_]->isVisible()))
        applyPatternMode();
    if (!circleView_.isVisible())
        return;
    if (page_ == kCirclesPage && selectedPart_ < gristo::kNumVoices && selectedPart_ != lastRingPart_)
    {
        lastRingPart_ = selectedPart_; // a drum picked on the left selects its ring
        selectedRing_ = selectedPart_;
        applyPatternMode();
    }
    CircleView::Rings rings;
    std::array<int, gristo::kNumVoices> playing {};
    const bool running = processor_.displayPlaying.load();
    const auto step = static_cast<std::int64_t>(std::floor(processor_.heardPpq() * gristo::kStepsPerBeat));
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        auto& ring = rings[static_cast<size_t>(v)];
        ring.length = params.pattern.length[static_cast<size_t>(v)];
        ring.muted = params.partMute[static_cast<size_t>(v)];
        for (int k = 0; k < gristo::kPatternSteps; ++k)
            ring.steps[static_cast<size_t>(k)] = params.pattern.circles[static_cast<size_t>(v)][static_cast<size_t>(k)];
        int loopStep = -1;
        if (running) // the step the ring is on (held between its clock's ticks)
        {
            const int divide = std::clamp(params.pattern.divide[static_cast<size_t>(v)], 1, gristo::kMaxClockDivide);
            loopStep = gristo::voiceLoopStep(step - gristo::floorMod(step, divide), ring.length, divide);
        }
        playing[static_cast<size_t>(v)] = loopStep;
    }
    circleView_.update(rings, playing, selectedRing_);
    if (page_ != kCirclesPage)
        return;
    ringList_.update(rings, playing, selectedRing_);
    const auto& ring = rings[static_cast<size_t>(selectedRing_)];
    stepLane_.update(ring, playing[static_cast<size_t>(selectedRing_)], circleView_.edit(), voiceColours[selectedRing_]);
    stepsChips_.setCurrent(ring.length);
    rateChips_.setCurrent(params.pattern.divide[static_cast<size_t>(selectedRing_)]);
    int hits = 0;
    for (int k = 0; k < std::clamp(ring.length, 1, gristo::kPatternSteps); ++k)
        hits += gristo::decodeCircleStep(ring.steps[static_cast<size_t>(k)]).on ? 1 : 0;
    euclidHits_.setValue(hits);
}

void GristoView::setupChordPage()
{
    setupToggle(chordOn_, p::chordOn, "On");
    setupChoice(chordKey_, p::chordKey, "Key");
    setupChoice(chordMinor_, p::chordMinor, "Mode");
    setupChoice(chordMode_, p::chordMode, "Played by");
    setupChoice(chordRate_, p::chordRate, "Chord length");
    setupChoice(chordPhrase_, p::chordPhrase, "Phrase");
    setupChoice(chordPlay_, p::chordPlay, "Play");
    setupChoice(chordOctave_, p::chordOctave, "Octave");
    for (Choice* c : { &chordKey_, &chordMinor_, &chordMode_, &chordRate_, &chordPhrase_, &chordPlay_, &chordOctave_ })
        c->label.setVisible(false);
    setupChoice(chordVoicing_, p::chordVoicing, "Voicing");
    setupChoice(chordStrumDir_, p::chordStrumDir, "Strum");
    chordVoicing_.label.setVisible(false);
    chordStrumDir_.label.setVisible(false);
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        setupToggle(chordStabs_[v], p::voiceId(p::chordStab, v), kTriggerNames[v]);
        setHelp(chordStabs_[v].button, juce::String("Stab on ") + gristo::voiceName(v), "Play mode Stabs: the chord plays on hits of this voice.");
    }
    auto& st = processor_.state;
    chordChannel_ = std::make_unique<NumberSelector>(*st.getParameter(p::chordChannel), "MIDI ch ", 1, 16);
    chordShift_ = std::make_unique<NumberSelector>(*st.getParameter(p::chordShift), "Shift ", -60, 60, " st", 12, true);
    chordVelocity_ = std::make_unique<VelocityRange>(*st.getParameter(p::chordVelMin), *st.getParameter(p::chordVelMax), colours::random);
    for (juce::Component* c : std::initializer_list<juce::Component*> { chordChannel_.get(), chordShift_.get(), chordVelocity_.get(), &chordOutLabel_,
                                                                        &chordNowLabel_, &harmonyPad_, &catchButton_ })
        addAndMakeVisible(c);
    setupKnob(chordWander_, p::chordWander, "Wander");
    wanderBar_.setSliderStyle(juce::Slider::LinearBar);
    wanderBar_.textFromValueFunction = [](double v) { return "Wander " + juce::String(juce::roundToInt(v * 100.0)) + " %"; };
    wanderBarAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor_.state, p::chordWander, wanderBar_);
    wanderBar_.textFromValueFunction = [](double v) { return "Wander " + juce::String(juce::roundToInt(v * 100.0)) + " %"; };
    wanderBar_.updateText();
    addAndMakeVisible(wanderBar_);
    setupSmallKnob(chordGate_, p::chordGate, "Gate");
    setupSmallKnob(chordStrum_, p::chordStrum, "Strum");
    setupSmallKnob(chordChance_, p::chordNoteChance, "Chance");
    setupSmallKnob(chordStabChance_, p::chordStabChance, "Stab %");
    setHelp(chordStabChance_, "Stab chance", "Stabs: the chance of each stab to play at all (the notes of the ones that play still roll Chance).");
    setupChoice(chordPush_, p::chordPush, "Push");
    setHelp(chordPush_.box, "Push", "Held: when the chords change. On the 1, or early (pushed, anticipating the bar: a 16th, an 8th, a beat ahead) or late (laid back: a 16th, an 8th or a beat behind).");
    setupChoice(chordRestrike_, p::chordRestrike, "Strike");
    setupChoice(chordReset_, p::chordReset, "Reset");
    setupChoice(chordStabMute_, p::chordStabMute, "Stab triggers");
    chordStabMute_.label.setVisible(false);
    setHelp(chordStabMute_.box, "Stab triggers: pre or post mute/solo",
            "Pre: stabs play on their drums as written, even while those drums are muted or another part is soloed. Post: a muted or un-soloed drum stops triggering stabs.");
    chordReset_.label.setVisible(false);
    setHelp(chordReset_.box, "Back to the 1", "How the progression finds its way back to the first beat of a bar, like a reset into a sequencer. "
                                              "Hold to the bar: the last chord rings on to the next bar line, so the loop is whole bars. "
                                              "Restart every N bars: it starts again from its first chord every N bars (looping inside). "
                                              "Loop as it is: an odd length drifts against the bar.");
    for (int i = 0; i < static_cast<int>(gristo::chordStyles().size()); ++i)
        styleBox_.addItem(gristo::chordStyles()[static_cast<size_t>(i)].name, i + 1);
    styleBox_.setSelectedId(1, juce::dontSendNotification);
    styleBox_.onChange = [this] {
        styleListKey_ = -1; // rebuilt on the next update
        const auto& style = gristo::chordStyles()[static_cast<size_t>(juce::jmax(0, styleBox_.getSelectedId() - 1))];
        showMessage(style.name, juce::String(style.about) + ". Click a progression to hear it and use it; the rings on the map show where the style goes next.");
    };
    styleList_.onPick = [this](int index) { loadStyleProgression(index); };
    setHelp(styleBox_, "Style", "Progressions to start from, by style. The map then rings the chords this style tends to go to next, from the chord you last heard or placed.");
    setHelp(harmonyPad_, "Harmony map", "Drag to move home. Neighbours share two notes, so any move sounds related: darker to the left, brighter to the right, richer towards the top. "
                                        "In Progression: hold a chord to hear it; double-click it or drag it onto a slot to keep it. Rings: where the chosen style usually goes next; "
                                        "dashed with a spark: bolder moves that still share notes.");
    setHelp(styleList_, "Progressions", "Click one: it goes into the progression (in its own major or minor, in your key) and plays once while stopped. Then change it chord by chord.");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &styleBox_, &styleList_ })
        addAndMakeVisible(c);
    setHelp(chordRestrike_.box, "Re-strike", "Held: the chord plays again on this pulse (counted from the chord's own, pushed start), instead of being held until the next chord. Each strike rolls Chance anew.");
    setupChoice(chordStabEvery_, p::chordStabEvery, "Every");
    for (Choice* c : { &chordPush_, &chordRestrike_, &chordStabEvery_ })
        c->label.setVisible(false);
    setHelp(chordStabEvery_.box, "Stab every", "Stabs: only every 2nd, 3rd... hit of the stab drums, counted from each bar's start.");
    reverbNote_.setText("Reverb: Beads'.\nIts colour follows\nQuality (below).", juce::dontSendNotification);
    reverbNote_.setFont(juce::FontOptions(11.0f));
    reverbNote_.setColour(juce::Label::textColourId, colours::dim);
    reverbNote_.setJustificationType(juce::Justification::topLeft);
    addAndMakeVisible(reverbNote_);
    setHelp(reverbNote_, "Reverb", "The reverb is the one from Mutable Instruments Beads. As on the module, Quality sets its colour: Digital is the cleanest; the other media are darker and longer; Clean tape runs it as the module's 32 kHz does, longer still.");
    chordOutLabel_.setFont(juce::FontOptions(11.0f));
    chordOutLabel_.setColour(juce::Label::textColourId, colours::dim);
    chordNowLabel_.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    chordNowLabel_.setColour(juce::Label::textColourId, colours::text);
    harmonyPad_.onTouched = [this] { setParameter(p::chordOn, 1.0f); }; // touching the map switches the chords on
    // Progression: a chord clicked on the map sounds and goes into the progression.
    // In Wander, a click moves home as before (and, while stopped, lets you hear it).
    harmonyPad_.onCellPressed = [this](gristo::HarmonyCell cell) {
        const int code = gristo::cellCode(cell.column, cell.row);
        const auto mode = static_cast<gristo::HarmonyMode>(juce::roundToInt(processor_.state.getRawParameterValue(p::chordMode)->load()));
        if (mode == gristo::HarmonyMode::Progression)
        {
            // Listen first: the chord sounds while held and becomes the candidate.
            processor_.auditionChord(code);
            candidate_ = code;
            harmonyPad_.setCandidate(code);
            const auto c = p::readEngineParams(processor_.state, processor_.modPoints).chords;
            addChord_.setButtonText("Add  " + juce::String(gristo::Chords::name(c, cell)));
            showMessage(gristo::Chords::name(c, cell), "Double-click it, drag it onto a slot, or press Add (Chart) to put it in the progression.");
            return true;
        }
        if (!processor_.displayPlaying.load())
            processor_.auditionChord(code);
        return false;
    };
    harmonyPad_.onCellReleased = [this] { processor_.auditionRelease(); };
    harmonyPad_.onCellDoubleClicked = [this](gristo::HarmonyCell cell) { placeInProgression(gristo::cellCode(cell.column, cell.row)); };
    progression_.onDrop = [this](int slot, int code) {
        Slots slots, beats;
        readProgression(slots, beats);
        const int length = [&] { int n = 0; while (n < gristo::kMaxProgression && slots[static_cast<size_t>(n)] >= 0) ++n; return n; }();
        const int at = std::min(slot, length < gristo::kMaxProgression ? length : slot); // past the end: appended
        if (slots[static_cast<size_t>(at)] < 0)
            beats[static_cast<size_t>(at)] = newSlotBeats();
        slots[static_cast<size_t>(at)] = code;
        setProgression(slots, beats);
        progression_.clearSelection();
    };
    addChord_.onClick = [this] {
        if (candidate_ >= 0)
            placeInProgression(candidate_);
    };
    chartButton_.onClick = [this] {
        // The chart is where progressions are built: the chords play the progression.
        setParameter(p::chordOn, 1.0f);
        setParameter(p::chordMode, static_cast<float>(gristo::HarmonyMode::Progression));
        chartReturnPage_ = page_;
        showPage(kChartPage);
    };
    backFromChart_.onClick = [this] { showPage(chartReturnPage_ == kChartPage ? kPlayPage : chartReturnPage_); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &chartButton_, &addChord_, &backFromChart_ })
        addAndMakeVisible(c);
    setHelp(chartButton_, "Chord chart", "The harmony map and the progression, big: try chords, then keep the ones you like. Opening it sets Played by to Progression.");
    setHelp(addChord_, "Add", "Puts the chord you last heard into the progression: the next free slot, or the slot you selected.");
    setHelp(backFromChart_, "Back", "Back to where you were.");
    progression_.onRemove = [this](int slot) {
        Slots slots, beats;
        readProgression(slots, beats);
        for (int k = slot; k < gristo::kMaxProgression - 1; ++k) // the later chords move up
        {
            slots[static_cast<size_t>(k)] = slots[static_cast<size_t>(k + 1)];
            beats[static_cast<size_t>(k)] = beats[static_cast<size_t>(k + 1)];
        }
        slots.back() = -1;
        beats.back() = 0;
        setProgression(slots, beats);
    };
    progression_.onDuplicate = [this](int slot) {
        Slots slots, beats;
        readProgression(slots, beats);
        for (int k = gristo::kMaxProgression - 1; k > slot; --k) // the later chords move down
        {
            slots[static_cast<size_t>(k)] = slots[static_cast<size_t>(k - 1)];
            beats[static_cast<size_t>(k)] = beats[static_cast<size_t>(k - 1)];
        }
        setProgression(slots, beats);
    };
    progression_.onMove = [this](int from, int to) {
        Slots slots, beats;
        readProgression(slots, beats);
        const int code = slots[static_cast<size_t>(from)], length = beats[static_cast<size_t>(from)];
        for (int k = from; k < gristo::kMaxProgression - 1; ++k) // take it out
        {
            slots[static_cast<size_t>(k)] = slots[static_cast<size_t>(k + 1)];
            beats[static_cast<size_t>(k)] = beats[static_cast<size_t>(k + 1)];
        }
        for (int k = gristo::kMaxProgression - 1; k > to; --k) // and put it back at its new place
        {
            slots[static_cast<size_t>(k)] = slots[static_cast<size_t>(k - 1)];
            beats[static_cast<size_t>(k)] = beats[static_cast<size_t>(k - 1)];
        }
        slots[static_cast<size_t>(to)] = code;
        beats[static_cast<size_t>(to)] = length;
        setProgression(slots, beats);
    };
    progression_.onFit = [this](int slot) {
        // ChordRipple's "ripple": the chords either side move to the nearby chord that
        // keeps the most notes in common, so the change still flows.
        Slots slots, beats;
        readProgression(slots, beats);
        const auto c = p::readEngineParams(processor_.state, processor_.modPoints).chords;
        const int n = gristo::Chords::progressionLength(c);
        auto at = [&](int k) { return slots[static_cast<size_t>((k + n) % n)]; };
        for (int k : { slot - 1, slot + 1 })
        {
            const int j = (k + n) % n;
            if (j == slot)
                continue;
            slots[static_cast<size_t>(j)] = gristo::fitBetween(c, at(j), at(j - 1), at(j + 1));
        }
        setProgression(slots, beats);
        showMessage("Fitted", "The chords either side now share notes with it. Undo brings them back.");
    };
    progression_.onLength = [this](int slot, int length) {
        setParameter(p::laneId(p::chordProgBeats, slot), static_cast<float>(juce::jlimit(1, gristo::kMaxSlotBeats, length)));
        showMessage("Progression", "Slot " + juce::String(slot + 1) + ": " + ProgressionStrip::lengthName(length) + ". Drag a slot's right edge to change its length.");
    };
    progression_.onSelect = [this](int slot) {
        if (slot >= 0)
        {
            processor_.auditionChord(juce::roundToInt(processor_.state.getRawParameterValue(p::laneId(p::chordProgression, slot))->load()));
            showMessage("Progression", "Slot " + juce::String(slot + 1) + " selected: click a chord on the map to put it here.");
        }
    };
    useWalk_.onClick = [this] {
        const auto c = p::readEngineParams(processor_.state, processor_.modPoints).chords;
        const auto step = static_cast<std::int64_t>(std::floor(processor_.heardPpq() * gristo::kStepsPerBeat));
        Slots none {};
        setProgression(gristo::Chords::walkOf(c, c.frozen ? static_cast<std::int64_t>(c.frozenPhrase) * gristo::Chords::phraseSteps(c) : step), none);
        setParameter(p::chordMode, static_cast<float>(gristo::HarmonyMode::Progression));
    };
    clearProgression_.onClick = [this] {
        Slots empty, none {};
        empty.fill(-1);
        setProgression(empty, none);
        progression_.clearSelection();
    };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &progression_, &useWalk_, &clearProgression_ })
        addAndMakeVisible(c);
    setHelp(progression_, "Progression", "Played by Progression: up to 16 chords, in order, each as long as its slot. Drag a slot's right edge to make it longer "
                                         "or shorter in quarter notes; right-click it for its length, Duplicate or Remove. Hold chords on the map to hear them; "
                                         "double-click one, drag it here, or press Add to keep it (new chords last the chord length). Click a slot to select it: "
                                         "Add replaces it. In Wander, it shows the walk you hear.");
    setHelp(useWalk_, "Use walk", "Turns the walk Wander is playing (the caught one, if you caught it) into a progression you can edit chord by chord.");
    setHelp(clearProgression_, "Clear", "Empties the progression.");
    catchButton_.setClickingTogglesState(false);
    catchButton_.setColour(juce::TextButton::buttonOnColourId, colours::accent);
    catchButton_.setColour(juce::TextButton::textColourOnId, colours::background);
    catchButton_.onClick = [this] { processor_.catchHarmony(); };

    setHelp(chordOn_.button, "Chords on", "Switches the chord part on. Arps set to Chords follow it.");
    setHelp(chordKey_.box, "Key", "The key: its tonic chord sits in the middle column of the map.");
    setHelp(chordMinor_.box, "Major / minor", "Whether the middle of the map is the major or the minor tonic.");
    setHelp(chordMode_.box, "Played by", "Wander: the harmony moves by itself around home. Keys: you play it, the white keys from C1 are the seven chords around home (the next octave is one row richer). Progression: the chords you click on the map, in order (the strip under it).");
    setHelp(chordWander_, "Wander", "How far the harmony walks from home by itself. 0 = it stays where you put it. It returns home at the start of every phrase.");
    setHelp(wanderBar_, "Wander", "How far the harmony walks from home by itself. 0 = it stays where you put it. It returns home at the start of every phrase.");
    setHelp(catchButton_, "Catch", "Heard a phrase you like? Catch makes it loop. Press again to let the harmony wander on. Moving home moves the whole loop.");
    setHelp(chordRate_.box, "Chord length", "Wander: how long each chord lasts. Progression: how long a chord you add lasts (then drag its edge in the strip).");
    setHelp(chordPhrase_.box, "Phrase", "The walk starts again from home every 2, 4 or 8 bars.");
    setHelp(chordPlay_.box, "Play", "Off: only feeds the arps. Held: chords sustain. Stabs: chords hit with the chosen drum voices.");
    setHelp(chordOctave_.box, "Octave", "Where the chords sit: moves the MIDI notes and the sound together. (MIDI shift moves only the MIDI; Sound octave only the sound.)");
    setHelp(chordVoicing_.box, "Voicing", "Close: root position. Smooth: one octave, notes move as little as possible (+ bass: root below). Drop 2 / Open: wider, piano-like. Rootless: no root (neo-soul keys). Shell: root, 3rd, 7th and the top colour. Upper + bass: root-fifth below, colours above.");
    setHelp(chordChance_, "Note chance", "Chance of each note of a chord to sound, rolled per note every time a chord starts. Lower: chords that thin out and change shape. If every note misses, the lowest plays.");
    setHelp(chordStrumDir_.box, "Strum direction", "Which way the Strum knob rolls the chord: low to high, high to low, or back and forth.");
    setHelp(chordStrum_, "Strum", "Time between the notes of a chord, in ms. 0 = all together.");
    setHelp(chordGate_, "Stab gate", "Stab length in 16ths.");
    setHelp(*chordChannel_, "Chords MIDI channel", "MIDI channel of the chord part, for DAWs that keep channels.");
    setHelp(*chordShift_, "Chords MIDI out shift", "MIDI only: moves the notes the chords send into their own range (for Live's key zones). The built-in sound doesn't move: Chord Octave (top) moves both, Sound octave (Sound panel) only the sound.");
    setHelp(*chordVelocity_, "Chords velocity", "Velocity range. Stabs follow the drum hit inside it; held chords sit near the top.");
    setHelp(chordOutLabel_, "MIDI out range", "Where the chord notes land, and the matching Live setup.");
}

std::vector<juce::Component*> GristoView::chordPageComponents()
{
    std::vector<juce::Component*> list { &chordOn_.button, &chordKey_.box, &chordMinor_.box, &chordMode_.box, &chordRate_.box, &chordPhrase_.box,
                                         &chordPlay_.box, &chordOctave_.box, chordChannel_.get(), chordShift_.get(), chordVelocity_.get(),
                                         &chordOutLabel_, &chordNowLabel_, &harmonyPad_, &catchButton_, &progression_, &useWalk_, &clearProgression_,
                                         &wanderBar_, &chordGate_.slider, &chordGate_.label,
                                         &chordStrum_.slider, &chordStrum_.label, &chordChance_.slider, &chordChance_.label, &chordStabChance_.slider, &chordStabChance_.label,
                                         &chordPush_.box, &chordRestrike_.box, &chordStabEvery_.box, &chordVoicing_.box,
                                         &chordStrumDir_.box, &addChord_, &chordReset_.box, &chordStabMute_.box };
    for (auto& t : chordStabs_)
        list.push_back(&t.button);
    return list;
}

void GristoView::refreshStyleList(const gristo::ChordParams& c)
{
    const int style = juce::jmax(0, styleBox_.getSelectedId() - 1);
    const int key = style * 1000 + c.key * 10 + (c.minor ? 1 : 0);
    if (key == styleListKey_)
        return;
    styleListKey_ = key;
    std::vector<StyleList::Item> items;
    for (const auto& progression : gristo::chordStyles()[static_cast<size_t>(style)].progressions)
    {
        gristo::ChordParams in = c;
        in.minor = progression.minorKey; // named in the mode it is played in
        juce::String chords;
        for (const auto& [cell, beats] : gristo::styleProgressionCells(in, progression))
            chords << (chords.isEmpty() ? "" : "  ") << gristo::Chords::name(in, gristo::Chords::cellFromCode(cell));
        items.push_back({ juce::String(progression.name) + (progression.minorKey != c.minor ? (progression.minorKey ? "  (minor)" : "  (major)") : ""), chords });
    }
    styleList_.setItems(std::move(items));
    if (stylePickedFrom_ == style)
        styleList_.setPicked(stylePicked_);
}

void GristoView::loadStyleProgression(int index)
{
    const int style = juce::jmax(0, styleBox_.getSelectedId() - 1);
    const auto& progressions = gristo::chordStyles()[static_cast<size_t>(style)].progressions;
    if (index < 0 || index >= static_cast<int>(progressions.size()))
        return;
    const auto& progression = progressions[static_cast<size_t>(index)];
    stylePicked_ = index;
    stylePickedFrom_ = style;
    auto c = p::readEngineParams(processor_.state, processor_.modPoints).chords;
    if (c.minor != progression.minorKey)
    {
        setParameter(p::chordMinor, progression.minorKey ? 1.0f : 0.0f);
        c.minor = progression.minorKey;
    }
    const auto cells = gristo::styleProgressionCells(c, progression);
    Slots slots, beats {};
    slots.fill(-1);
    for (size_t k = 0; k < cells.size(); ++k)
    {
        slots[k] = cells[k].first;
        beats[k] = cells[k].second;
    }
    setProgression(slots, beats);
    setParameter(p::chordOn, 1.0f);
    setParameter(p::chordMode, static_cast<float>(gristo::HarmonyMode::Progression));
    progression_.clearSelection();
    candidate_ = -1;
    if (!processor_.displayPlaying.load())
        processor_.auditionSequence(cells);
    styleListKey_ = -1;
    showMessage(progression.name, "In the progression now. Press Play, or change it: drag chords to move them, drag an edge to change a length.");
}

void GristoView::readProgression(Slots& slots, Slots& beats) const
{
    for (int k = 0; k < gristo::kMaxProgression; ++k)
    {
        slots[static_cast<size_t>(k)] = juce::roundToInt(processor_.state.getRawParameterValue(p::laneId(p::chordProgression, k))->load());
        beats[static_cast<size_t>(k)] = juce::roundToInt(processor_.state.getRawParameterValue(p::laneId(p::chordProgBeats, k))->load());
    }
}

void GristoView::setProgression(const Slots& slots, const Slots& beats)
{
    for (int k = 0; k < gristo::kMaxProgression; ++k)
    {
        setParameter(p::laneId(p::chordProgression, k), static_cast<float>(slots[static_cast<size_t>(k)]));
        setParameter(p::laneId(p::chordProgBeats, k), static_cast<float>(slots[static_cast<size_t>(k)] >= 0 ? beats[static_cast<size_t>(k)] : 0));
    }
}

int GristoView::newSlotBeats() const
{
    const int rate = juce::jlimit(0, 2, juce::roundToInt(processor_.state.getRawParameterValue(p::chordRate)->load()));
    return p::kChordRateSteps[rate] / 4;
}

void GristoView::placeInProgression(int cellCode)
{
    Slots slots, beats;
    readProgression(slots, beats);
    int target = progression_.selected();
    if (target < 0) // the next free slot
    {
        for (int k = 0; k < gristo::kMaxProgression && target < 0; ++k)
            if (slots[static_cast<size_t>(k)] < 0)
                target = k;
    }
    if (target < 0)
    {
        showMessage("Progression", "All sixteen slots are full: click a slot to select it, then a chord to replace it (right-click a slot to remove it).");
        return;
    }
    if (slots[static_cast<size_t>(target)] < 0)
        beats[static_cast<size_t>(target)] = newSlotBeats();
    slots[static_cast<size_t>(target)] = cellCode;
    setProgression(slots, beats);
    progression_.clearSelection();
}

void GristoView::updateChordPageLayout(const gristo::ChordParams& c)
{
    // Only what applies shows: the mode's own controls, and Held's or Stabs' rhythm.
    const bool wander = c.mode == gristo::HarmonyMode::Wander;
    const bool progression = c.mode == gristo::HarmonyMode::Progression;
    const bool keys = c.mode == gristo::HarmonyMode::Keys;
    const bool held = c.play == gristo::ChordPlay::Held;
    const bool stabs = c.play == gristo::ChordPlay::Stabs;
    auto show = [](juce::Component& comp, bool visible) {
        if (comp.isVisible() != visible)
            comp.setVisible(visible);
        comp.setAlpha(1.0f);
    };
    for (juce::Component* comp : std::initializer_list<juce::Component*> { &wanderBar_, &chordPhrase_.box, &catchButton_, &useWalk_ })
        show(*comp, wander);
    show(chordWander_.slider, false); // the Play page's knob
    show(chordWander_.label, false);
    show(chordRate_.box, !keys);
    chordRate_.box.setTopLeftPosition(kBlockDx + (wander ? 482 : 358), chordRate_.box.getY()); // beside Played by when alone
    show(progression_, !keys);
    show(addChord_, progression);
    show(chordReset_.box, progression);
    show(clearProgression_, progression);
    show(chordPush_.box, held);
    show(chordRestrike_.box, held);
    show(chordStabEvery_.box, stabs);
    show(chordStabMute_.box, stabs);
    for (Knob* k : { &chordStabChance_, &chordGate_ })
    {
        show(k->slider, stabs);
        show(k->label, stabs);
    }
    for (auto& t : chordStabs_)
        show(t.button, stabs);
}

void GristoView::updateChordPage(const gristo::EngineParams& params)
{
    const auto& c = params.chords;
    harmonyPad_.update(c, processor_.displayChordCell.load());
    {
        const bool editable = c.mode == gristo::HarmonyMode::Progression;
        const bool playing = processor_.displayPlaying.load();
        const auto step = static_cast<std::int64_t>(std::floor(processor_.heardPpq() * gristo::kStepsPerBeat));
        const auto walkStep = c.frozen ? static_cast<std::int64_t>(c.frozenPhrase) * gristo::Chords::phraseSteps(c) : step;
        const int length = std::clamp(c.chordSteps, 1, 64);
        const double stepExact = processor_.heardPpq() * gristo::kStepsPerBeat;
        Slots beats;
        for (int k = 0; k < gristo::kMaxProgression; ++k)
            beats[static_cast<size_t>(k)] = editable ? gristo::Chords::slotSteps(c, k) / 4 : std::max(1, length / 4);
        int slot = -1;
        float fraction = 0.0f;
        if (playing && editable && gristo::Chords::progressionLength(c) > 0)
        {
            const auto place = gristo::Chords::progressionPlace(c, stepExact);
            slot = place.slot;
            fraction = place.fraction;
        }
        else if (playing && !editable)
        {
            const double phrase = gristo::Chords::phraseSteps(c);
            const double at = stepExact - std::floor(stepExact / phrase) * phrase;
            slot = static_cast<int>(at) / length;
            fraction = static_cast<float>((at - slot * length) / length);
            if (slot >= gristo::kMaxProgression)
                slot = -1;
        }
        int hold = 0; // Hold to the bar: the beats the last chord rings on
        if (editable && c.progressionReset < 0 && gristo::Chords::progressionLength(c) > 0)
        {
            const int total = gristo::Chords::progressionSteps(c);
            hold = (((total + gristo::kStepsPerBar - 1) / gristo::kStepsPerBar) * gristo::kStepsPerBar - total) / 4;
        }
        progression_.update(c, editable ? c.progression : gristo::Chords::walkOf(c, walkStep), beats, editable, slot, fraction, hold);
        // The style browser, and where its style goes next from the chord last heard or placed.
        if (page_ == kChartPage)
            refreshStyleList(c);
        if (editable && (page_ == kChartPage || page_ == kChordsPage))
        {
            int from = candidate_;
            if (from < 0 && gristo::Chords::progressionLength(c) > 0)
                from = c.progression[static_cast<size_t>(gristo::Chords::progressionLength(c) - 1)];
            harmonyPad_.setSuggestions(gristo::styleSuggestions(c, juce::jmax(0, styleBox_.getSelectedId() - 1), from));
            harmonyPad_.setBold(gristo::boldSuggestions(c, juce::jmax(0, styleBox_.getSelectedId() - 1), from, 3));
        }
        else
        {
            harmonyPad_.setSuggestions({});
            harmonyPad_.setBold({});
        }
        useWalk_.setEnabled(c.mode == gristo::HarmonyMode::Wander);
        addChord_.setEnabled(editable && candidate_ >= 0);
        harmonyPad_.setCandidate(editable ? candidate_ : -1);
        clearProgression_.setEnabled(editable && gristo::Chords::progressionLength(c) > 0);
    }
    chordNowLabel_.setText((c.enabled ? juce::String() : juce::String("Off  -  ")) + harmonyPad_.playingName(), juce::dontSendNotification);
    const bool caught = c.frozen;
    if (catchButton_.getToggleState() != caught)
    {
        catchButton_.setToggleState(caught, juce::dontSendNotification);
        catchButton_.setButtonText(caught ? "Caught" : "Catch");
    }
    const bool wander = c.mode == gristo::HarmonyMode::Wander;
    for (juce::Component* comp : std::initializer_list<juce::Component*> { &chordWander_.slider, &catchButton_, &chordPhrase_.box })
        comp->setAlpha(wander ? 1.0f : 0.35f); // (the Play page shows them all)
    if (page_ == kChordsPage)
        updateChordPageLayout(c);
    if (page_ != kChordsPage)
        return;
    // MIDI out range over the whole map.
    int lo = 128, hi = -1;
    for (int column = -5; column <= 5; ++column)
        for (int row = 0; row < gristo::kHarmonyRows; ++row)
        {
            const auto chord = gristo::Chords::build(c, { column, row });
            for (int i = 0; i < chord.count; ++i)
            {
                const int n = gristo::Arp::outputNote(chord.notes[static_cast<size_t>(i)], c.shift);
                lo = std::min(lo, n);
                hi = std::max(hi, n);
            }
        }
    auto name = [](int note) { return juce::MidiMessage::getMidiNoteName(note, true, true, 3); };
    juce::String text = "MIDI out " + name(lo) + " - " + name(hi) + ".  Live: key zone " + name(lo) + " - " + name(hi);
    if (c.shift != 0)
        text << ", Pitch " << (c.shift > 0 ? "-" : "+") << std::abs(c.shift);
    chordOutLabel_.setText(text, juce::dontSendNotification);
}

// ---------------------------------------------------------------------------------
// Play screen

void GristoView::setupPlayPage()
{
    setupKnob(busy_, p::busy, "Busy");
    setupKnob(loose_, p::loose, "Loose");
    setupKnob(wild_, p::wild, "Wild");
    setupKnob(dirt_, p::dirt, "Dirt");
    setupKnob(space_, p::space, "Space");
    setupKnob(alive_, p::alive, "Alive");
    setupChoice(grit_, p::grit, "Grit");
    grit_.label.setVisible(false);
    for (Knob* k : { &busy_, &loose_, &wild_, &dirt_, &space_ })
        k->label.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    setHelp(busy_, "Busy", "How much the drums play. Left: almost nothing. Middle: as set in Edit. Right: every drum fills up, the hats start to ratchet. Blue rings on the knobs in Edit show what it moves.");
    setHelp(loose_, "Loose", "Shuffle, humanize and flam together: machine-tight on the left, drunk on the right. Blue rings on the knobs in Edit show what it moves.");
    setHelp(wild_, "Wild", "How much the pattern changes by itself: chaos, the map position, fills and the arps' lines move from bar to bar. Blue rings on the knobs in Edit show what it moves.");
    setHelp(dirt_, "Dirt", "How much grit, of the kind picked next to it. Works on the whole sound.");
    setHelp(grit_.box, "Grit", "Tape: saturation, wow and flutter, hiss, soft highs. Crunch: an old sampler's low rate and coarse converters. Drive: overdriven channels into a compressor that pumps.");
    setHelp(space_, "Space", "Reverb and delay for everything. Left: dry. Middle: as set. Right: far away, with a bigger room and longer echoes.");
    setHelp(alive_, "Alive", "How much nothing repeats exactly: oscillators and filters drift, drum hits differ, parts move a little in the stereo field.");

    mutateAmount_.setSliderStyle(juce::Slider::LinearBar);
    mutateAmount_.setRange(0.0, 1.0, 0.01);
    mutateAmount_.setValue(processor_.mutateAmount.load(), juce::dontSendNotification);
    mutateAmount_.textFromValueFunction = [](double v) { return v >= 0.97 ? juce::String("reroll everything") : "by " + juce::String(juce::roundToInt(v * 100.0)) + " %"; };
    mutateAmount_.updateText();
    mutateAmount_.onValueChange = [this] { processor_.mutateAmount.store(static_cast<float>(mutateAmount_.getValue())); };
    addAndMakeVisible(mutateAmount_);
    setHelp(mutateAmount_, "Mutate amount", "How far Mutate moves things. Small: a variation of what you have. All the way up: everything new.");

    for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
        learnables_[&sceneButtons_[i]] = ControlTarget::act(ControlTarget::Scene, i);
    learnables_[&diceAllButton_] = ControlTarget::act(ControlTarget::Mutate);
    learnables_[&catchButton_] = ControlTarget::act(ControlTarget::Catch);
    learnables_[&undoButton_] = ControlTarget::act(ControlTarget::Undo);
    learnables_[&redoButton_] = ControlTarget::act(ControlTarget::Redo);
    for (auto* b : { &diceAllButton_, &catchButton_, &undoButton_, &redoButton_ })
        b->addMouseListener(this, false);
    midiButton_.onClick = [this] { showMidiMenu(); };
    addAndMakeVisible(midiButton_);
    setHelp(midiButton_, "MIDI", "Controllers. Right-click any knob, switch or scene for MIDI learn, or load a ready-made layout for the Launch Control XL or APC40 here.");
    setupKnob(fxShimmer_, p::fxShimmer, "Shimmer");
    setHelp(fxShimmer_, "Shimmer", "The reverb feeds itself an octave up: tails climb and glow. Best with a large Size.");

    editButton_.setClickingTogglesState(true);
    editButton_.setColour(juce::TextButton::buttonOnColourId, colours::accent);
    editButton_.setColour(juce::TextButton::textColourOnId, colours::background);
    editButton_.onClick = [this] { setEditMode(editButton_.getToggleState()); };
    addAndMakeVisible(editButton_);
    setHelp(editButton_, "Edit", "Shows the detailed controls of the part selected on the left (and the lanes and routing below). Off: back to the pads and the big knobs.");
}

void GristoView::setupBeads()
{
    const juce::String ids[8] = { p::beadsDensity, p::beadsTime, p::beadsSize, p::beadsPitch, p::beadsShape, p::beadsFeedback, p::beadsLevel, p::beadsReverb };
    const char* const names[8] = { "Density", "Time", "Size", "Pitch", "Shape", "Feedback", "Level", "Reverb" };
    const char* const help[8] = {
        "With drums as gates: left of noon divides the hits (every hit fully left, every 16th near noon); right of noon lets each hit "
        "through by chance (always fully right); noon: none. With no drum picked: left of noon a steady clock, right a random one.",
        "Where in the last four seconds a grain starts: right behind the recording head (left) or as far back as it goes (right).",
        "Grain length. Below a third the grains play backwards; further left, shorter again.",
        "Grain pitch, in musical steps: fourths, fifths and octaves, up to two octaves either way.",
        "Grain envelope: square, then a decay, a bell, and a reverse ramp fully right.",
        "The grains back into the recording: layers build up and smear.",
        "How loud the grains are in the mix. 0 = Beads off.",
        "Beads' own reverb on the grains, as on the module: more is both wetter and longer, up to vast." };
    for (int i = 0; i < 8; ++i)
    {
        setupKnob(beadsKnobs_[i], ids[i], names[i]);
        setHelp(beadsKnobs_[i], juce::String("Beads ") + names[i], help[i]);
    }
    const juce::String randomIds[4] = { p::beadsTimeRandom, p::beadsSizeRandom, p::beadsPitchRandom, p::beadsShapeRandom };
    for (int i = 0; i < 4; ++i)
    {
        setupRandomKnob(beadsRandom_[i], randomIds[i], "Random");
        setHelp(beadsRandom_[i], juce::String("Beads ") + names[1 + i] + " random",
                i == 2 ? "Each grain at another pitch. With Musical on: octaves, fifths and fourths only."
                       : "Each grain gets its own value, up to this far from the knob. Randomness also spreads the grains in stereo.");
    }
    for (int s = 0; s < gristo::sound::kNumSynths; ++s)
    {
        setupSmallKnob(beadsSends_[s], p::laneId(p::beadsSend, s), s < gristo::kNumArps ? "Arp " + juce::String(s + 1) : juce::String("Chords"));
        setHelp(beadsSends_[s], "Beads input", "How much of this synth Beads records and grains.");
    }
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        setupToggle(beadsGates_[v], p::voiceId(p::beadsTrigger, v), kTriggerNames[v]);
        setHelp(beadsGates_[v].button, juce::String("Beads gate: ") + gristo::voiceName(v),
                "This drum's hits start grains (Beads' SEED input). Density divides them or thins them out. None picked: Beads' own clock.");
    }
    setupToggle(beadsFreeze_, p::beadsFreeze, "Freeze");
    setHelp(beadsFreeze_.button, "Freeze", "Stops recording: the grains keep picking from what is in the buffer.");
    setupToggle(beadsMusical_, p::beadsMusical, "Musical");
    setHelp(beadsMusical_.button, "Musical pitch", "Random pitch snaps to octaves, fifths and fourths instead of anywhere.");
    setupChoice(beadsQuality_, p::beadsQuality, "Quality");
    setHelp(beadsQuality_.box, "Quality", "The medium the grains are recorded on: clean digital, 12-bit vintage digital, clean tape, or dirty 8-bit tape with wow and flutter. It also colours both reverbs (the grains' and the main one), as on the module.");
}

void GristoView::setupRings()
{
    setupToggle(ringsOn_, p::ringsOn, "On");
    setHelp(ringsOn_.button, "Rings on", "Switches Rings on. Every note of the part it is played by strums it.");
    setupChoice(ringsSource_, p::ringsSource, "Played by");
    setHelp(ringsSource_.box, "Played by", "The part whose notes strum Rings and set its pitch: an arp (one note at a time) or the chords (each chord rolls over a few milliseconds). Either way it plays in the song's key.");
    setupChoice(ringsModel_, p::ringsModel, "Model");
    setHelp(ringsModel_.box, "Model", "Modal: struck bars, bells, plates, membranes. Sympathetic strings: a string with others ringing along. String: a plucked, bowed-sounding string. FM voice: metallic, bell-like tones. Sympathetic (chords): the ringing strings tuned to chords on the song's key. String + reverb: a string in its own space.");
    setupChoice(ringsPoly_, p::ringsPolyphony, "Polyphony");
    setHelp(ringsPoly_.box, "Polyphony", "How many notes ring at once. More voices: notes overlap and decay into each other; fewer: richer modes per note.");
    setupChoice(ringsExciter_, p::ringsExciter, "Exciter");
    setHelp(ringsExciter_.box, "Exciter", "What makes it ring. Pluck: its own burst on every note. Drums: the kit's audio hits the resonator, tuned by the notes. Both: plucks and drums.");
    ringsOctave_ = std::make_unique<NumberSelector>(*processor_.state.getParameter(p::ringsOctave), "Octave ", -2, 2, "", 1, true);
    addAndMakeVisible(*ringsOctave_);
    setHelp(*ringsOctave_, "Octave", "Plays Rings this many octaves above or below the notes of its part.");
    const juce::String ids[4] = { p::ringsStructure, p::ringsBrightness, p::ringsDamping, p::ringsPosition };
    const char* const names[4] = { "Structure", "Brightness", "Damping", "Position" };
    const char* const help[4] = {
        "The resonator's geometry: how the partials spread (bar, plate, bell, inharmonic...). With strings: how much they stretch. Sympathetic (chords): which chord.",
        "Brightness of the material and of the excitation: wood and felt to glass and steel.",
        "How long it rings: short and muted to long and sustained.",
        "Where it is struck or plucked: changes the colour, like picking near the bridge or the middle. Also the stereo spread." };
    for (int i = 0; i < 4; ++i)
    {
        setupKnob(ringsKnobs_[i], ids[i], names[i]);
        setHelp(ringsKnobs_[i], juce::String("Rings ") + names[i], help[i]);
    }
    const juce::String mixIds[4] = { p::ringsLevel, p::ringsReverb, p::ringsDelay, p::ringsBeads };
    const char* const mixNames[4] = { "Level", "Reverb", "Delay", "Into Beads" };
    const char* const mixHelp[4] = { "How loud Rings is in the mix (or on its own output).", "How much goes to the reverb.",
                                     "How much goes to the delay.", "How much Beads records of it: grains of the resonance." };
    for (int i = 0; i < 4; ++i)
    {
        setupKnob(ringsMix_[i], mixIds[i], mixNames[i]);
        setHelp(ringsMix_[i], juce::String("Rings ") + mixNames[i], mixHelp[i]);
    }
    ringsNote_.setText("Rings rings on every note of the part it is played by, at that note's pitch: it follows the song's key "
                       "through the arp or the chords. Try Drums as the exciter with a modal model for tuned percussion, "
                       "or a high Damping with the chords for long, singing strings.\n\n"
                       "Its own output: switch on Separate outputs (FX / Beads page) and enable the Rings output in your DAW. "
                       "The odd voices (or one pickup) go left, the even ones right, as on the module's two outputs.",
                       juce::dontSendNotification);
    ringsNote_.setFont(juce::FontOptions(12.0f));
    ringsNote_.setColour(juce::Label::textColourId, colours::dim);
    ringsNote_.setJustificationType(juce::Justification::topLeft);
    addAndMakeVisible(ringsNote_);
}

std::vector<juce::Component*> GristoView::ringsPageComponents()
{
    std::vector<juce::Component*> list { &ringsOn_.button, ringsOctave_.get(), &ringsNote_ };
    for (Choice* c : { &ringsSource_, &ringsModel_, &ringsPoly_, &ringsExciter_ })
    {
        list.push_back(&c->box);
        list.push_back(&c->label);
    }
    for (auto* knobs : { ringsKnobs_, ringsMix_ })
        for (int i = 0; i < 4; ++i)
        {
            list.push_back(&knobs[i].slider);
            list.push_back(&knobs[i].label);
        }
    return list;
}

namespace {
// The mixer's channels, in order, and the parameters each strip has (empty: none).
struct StripSpec
{
    const char* name;
    juce::String reverb, delay, beads, pre, level, mute, solo;
};
std::vector<StripSpec> mixerSpecs()
{
    std::vector<StripSpec> specs;
    specs.push_back({ "Kit", p::kitReverb, p::kitDelay, {}, {}, {}, {}, {} });
    for (int arp = 0; arp <= gristo::kNumArps; ++arp)
    {
        const int synth = arp == gristo::kNumArps ? gristo::sound::kChordSynth : gristo::mod::synthOfArp(arp);
        const int part = gristo::kNumVoices + arp;
        specs.push_back({ arp == gristo::kNumArps ? "Chords" : arp == 0 ? "Arp 1" : arp == 1 ? "Arp 2" : "Arp 3",
                          p::laneId(p::synthReverb, synth), p::laneId(p::synthDelay, synth), p::laneId(p::beadsSend, synth),
                          p::laneId(p::beadsPre, synth), p::laneId(p::synthLevel, synth), p::voiceId(p::partMute, part),
                          p::voiceId(p::partSolo, part) });
    }
    specs.push_back({ "Rings", p::ringsReverb, p::ringsDelay, p::ringsBeads, p::ringsBeadsPre, p::ringsLevel, p::ringsMute, p::ringsSolo });
    specs.push_back({ "Beads", p::beadsToReverb, {}, {}, {}, p::beadsLevel, p::beadsMute, p::beadsSolo });
    specs.push_back({ "Delay", p::delayToReverb, {}, p::delayToBeads, {}, p::delayLevel, p::delayMute, {} });
    specs.push_back({ "Reverb", {}, {}, {}, {}, p::reverbLevel, p::reverbMute, {} });
    return specs;
}
} // namespace

void GristoView::setupMixer()
{
    const auto specs = mixerSpecs();
    for (int i = 0; i < kMixStrips; ++i)
    {
        const auto& spec = specs[static_cast<size_t>(i)];
        auto& strip = mixStrips_[static_cast<size_t>(i)];
        const juce::String name(spec.name);
        auto knob = [&](Knob& k, const juce::String& id, const juce::String& text, bool& has, const juce::String& help) {
            has = id.isNotEmpty();
            if (!has)
                return;
            setupSmallKnob(k, id, text);
            setHelp(k, name + " " + text, help);
        };
        knob(strip.reverb, spec.reverb, "Reverb", strip.hasReverb, "How much goes to the reverb.");
        knob(strip.delay, spec.delay, "Delay", strip.hasDelay, "How much goes to the delay.");
        knob(strip.beads, spec.beads, "Beads", strip.hasBeads, "How much Beads records of it.");
        strip.hasLevel = spec.level.isNotEmpty();
        if (strip.hasLevel)
        {
            setupKnob(strip.level, spec.level, "Level");
            setHelp(strip.level, name + " level", i >= 7 ? "The level of this return." : "This channel's fader.");
        }
        strip.hasPre = spec.pre.isNotEmpty();
        if (strip.hasPre)
        {
            setupToggle(strip.pre, spec.pre, "Pre");
            setHelp(strip.pre.button, name + " Beads pre-fader",
                    "On: Beads hears this channel before its fader and mute, so it can be muted (or turned down) and still feed the grains. Off: after them.");
        }
        strip.hasMute = spec.mute.isNotEmpty();
        if (strip.hasMute)
        {
            setupToggle(strip.mute, spec.mute, "M");
            setHelp(strip.mute.button, name + " mute", i <= 5 ? "Silences this channel. Its notes still play inside: Rings and a pre-fader Beads send still hear them; no MIDI is sent."
                                                               : "Silences this channel.");
        }
        strip.hasSolo = spec.solo.isNotEmpty();
        if (strip.hasSolo)
        {
            setupToggle(strip.solo, spec.solo, "S");
            strip.solo.button.setColour(juce::TextButton::buttonOnColourId, colours::random);
            setHelp(strip.solo.button, name + " solo", "Only soloed channels sound (the delay and reverb returns stay).");
        }
    }
    mixerNote_.setText("Order: the parts and Rings feed the Delay, the Delay feeds Beads, all of them feed the Reverb. "
                       "Kit levels are per drum, on the left. The Delay's sound is on the FX / Beads page.",
                       juce::dontSendNotification);
    mixerNote_.setFont(juce::FontOptions(11.5f));
    mixerNote_.setColour(juce::Label::textColourId, colours::dim);
    addAndMakeVisible(mixerNote_);
}

std::vector<juce::Component*> GristoView::mixerPageComponents()
{
    std::vector<juce::Component*> list { &mixerNote_ };
    for (auto& strip : mixStrips_)
    {
        // The sends' captions are the row labels on the left; only Level keeps its own.
        for (auto [knob, has] : { std::pair<Knob*, bool> { &strip.reverb, strip.hasReverb }, { &strip.delay, strip.hasDelay },
                                  { &strip.beads, strip.hasBeads }, { &strip.level, strip.hasLevel } })
            if (has)
            {
                list.push_back(&knob->slider);
                if (knob == &strip.level)
                    list.push_back(&knob->label);
                else
                    knob->label.setVisible(false);
            }
        for (auto [toggle, has] : { std::pair<Toggle*, bool> { &strip.pre, strip.hasPre }, { &strip.mute, strip.hasMute }, { &strip.solo, strip.hasSolo } })
            if (has)
                list.push_back(&toggle->button);
    }
    return list;
}

std::vector<juce::Component*> GristoView::playPageComponents()
{
    std::vector<juce::Component*> list { &grit_.box, &mutateAmount_ };
    for (Knob* k : { &busy_, &loose_, &wild_, &dirt_, &space_ })
    {
        list.push_back(&k->slider);
        list.push_back(&k->label);
    }
    return list;
}

void GristoView::setEditMode(bool edit)
{
    editMode_ = edit;
    editButton_.setToggleState(edit, juce::dontSendNotification);
    showPage(edit ? pageOfPart(selectedPart_) : kPlayPage);
}

std::vector<juce::Component*> GristoView::soundPageComponents()
{
    std::vector<juce::Component*> list { &soundKit_.box, &fxTime_.box, &fxTime_.label };
    auto addKnob = [&list](Knob& k) {
        list.push_back(&k.slider);
        list.push_back(&k.label);
    };
    for (Knob* k : { &kitTune_, &kitDecay_, &kitTone_, &kitDrive_, &kitReverb_, &kitDelay_, &fxSize_, &fxFeedback_ })
        addKnob(*k);
    for (auto& k : drumLevels_)
        addKnob(k);
    for (auto& row : synthRows_)
    {
        list.push_back(&row.sound);
        for (Knob* k : { &row.cutoff, &row.resonance, &row.env, &row.attack, &row.release, &row.glide, &row.level, &row.reverb, &row.delay, &row.duck, &row.body })
            addKnob(*k);
    }
    for (auto& h : soundLaneHandles_)
        list.push_back(&h);
    return list;
}

std::vector<juce::Component*> GristoView::arpPageComponents()
{
    std::vector<juce::Component*> list { &arpOn_.button, &arpLatch_.button, &arpMode_.box, &arpReset_.box, &arpOrder_.box,
                                         &arpDivide_.box, &arpDivide_.label, &arpTrigMute_.box,
                                         &arpOrder_.label, &arpScale_.box, &arpScale_.label, &arpNew_, &arpRootLabel_,
                                         arpChannel_.get(), arpRoot_.get(), arpVelocity_.get(), &arpView_,
                                         &arpShiftLabel_, arpShift_.get(), &arpOutLabel_ };
    for (auto& handle : arpLaneHandles_)
        list.push_back(&handle);
    for (auto& t : arpTriggers_)
        list.push_back(&t.button);
    list.push_back(&arpFollow_.button);
    for (Knob* k : { &arpOctaves_, &arpGate_, &arpLength_, &arpDensity_, &arpAccent_, &arpSlide_, &arpMutate_, &arpProb_, &arpProbRandom_ })
    {
        list.push_back(&k->slider);
        list.push_back(&k->label);
    }
    return list;
}

// ---------------------------------------------------------------------------------
// Part strip, pages

void GristoView::setupPartStrip()
{
    for (int part = 0; part <= kMixerPart; ++part)
    {
        auto& b = partSelect_[part];
        const bool master = part >= gristo::kNumParts;
        b.setButtonText(part == kMixerPart ? "Mixer" : part == kRingsPart ? "Rings" : master ? "FX / Beads" : gristo::partName(part));
        b.setClickingTogglesState(true);
        b.setRadioGroupId(4713);
        b.setColour(juce::TextButton::buttonOnColourId, master ? colours::accent : partColour(part));
        b.setColour(juce::TextButton::textColourOnId, colours::background);
        b.onClick = [this, part, master] {
            if (page_ == kCirclesPage && part < gristo::kNumVoices) // on the Circles page a drum picks its ring
            {
                selectedPart_ = lastRingPart_ = selectedRing_ = part;
                applyPatternMode();
                repaint();
                return;
            }
            selectedPart_ = part;
            // Master / FX only exists as an Edit page; a part keeps the screen you are on.
            setEditMode(editMode_ || master);
        };
        addAndMakeVisible(b);
        setHelp(b, part == kMixerPart ? juce::String("Mixer") : part == kRingsPart ? juce::String("Rings") : master ? juce::String("FX / Beads") : juce::String(gristo::partName(part)),
                part == kMixerPart ? "Every channel side by side: levels, mutes, solos and sends, with the delay and reverb returns. Beads sends can be taken before the fader."
                : part == kRingsPart ? "Mutable Instruments' Rings: a resonator (modal, strings, FM) strummed by the notes of an arp or the chords, so it plays in the song's key."
                : master ? "Reverb, delay, output settings, and Beads: a granular processor fed by the synths and gated by the drums."
                         : "Selects this part. Edit (top right) shows its detailed controls.");
        if (master)
            continue;
        setupToggle(partMute_[part], p::voiceId(p::partMute, part), "M");
        setupToggle(partSolo_[part], p::voiceId(p::partSolo, part), "S");
        partSolo_[part].button.setColour(juce::TextButton::buttonOnColourId, colours::random);
        setHelp(partMute_[part].button, "Mute", "Silences this part. A muted drum still clocks the arps and chords that listen to it; a muted arp or chord part still plays Rings and a pre-fader Beads send, but sends no MIDI.");
        setHelp(partSolo_[part].button, "Solo", "Only soloed parts sound.");
        const juce::String levelId = part < gristo::kNumVoices ? p::voiceId(p::drumLevel, part)
                                                                : p::laneId(p::synthLevel, part - gristo::kNumVoices);
        setupSmallKnob(partLevel_[part], levelId, {});
        partLevel_[part].label.setVisible(false);
        setHelp(partLevel_[part], "Level", "Volume of this part's built-in sound.");
    }
    setupToggle(separateOuts_, p::separateOuts, "Separate outputs");
    setHelp(separateOuts_.button, "Separate outputs",
            "Sends Kit, Arp 1-3, Chords, Reverb, Beads, Rings and Delay to their own outputs of the plugin (enable them in your DAW) instead of the main mix.");

    tempoBar_.setSliderStyle(juce::Slider::LinearBar);
    tempoBar_.setTextValueSuffix(" bpm");
    tempoBar_.setColour(juce::Slider::trackColourId, colours::cool);
    addAndMakeVisible(tempoBar_);
    tempoAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor_.state, p::freeTempo, tempoBar_);
    setHelp(tempoBar_, "Tempo", "Tempo of Gristo's own clock (Play). In a DAW that is running, the DAW's tempo is used.");
    levelBar_.setSliderStyle(juce::Slider::LinearBar);
    levelBar_.setColour(juce::Slider::trackColourId, colours::cool);
    levelBar_.textFromValueFunction = [](double v) { return "Level " + juce::String(juce::roundToInt(v * 100.0)) + "%"; };
    addAndMakeVisible(levelBar_);
    levelAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor_.state, p::kitGain, levelBar_);
    levelBar_.textFromValueFunction = [](double v) { return "Level " + juce::String(juce::roundToInt(v * 100.0)) + "%"; };
    levelBar_.updateText();
    setHelp(levelBar_, "Level", "Volume of the built-in sounds.");

    // Drag the pattern to a DAW track as MIDI.
    for (int bars : { 1, 2, 4, 8, 16 })
        dragBars_.addItem(juce::String(bars) + (bars == 1 ? " bar" : " bars"), bars);
    dragBars_.setSelectedId(4, juce::dontSendNotification);
    addAndMakeVisible(dragBars_);
    setHelp(dragBars_, "MIDI length", "How many bars the dragged MIDI clip holds.");
    dragPart_.onDrag = [this] { dragMidi(selectedPart_ < gristo::kNumVoices ? GristoProcessor::kAllDrums
                                         : selectedPart_ < gristo::kNumParts ? selectedPart_ : GristoProcessor::kAllParts); };
    dragAll_.onDrag = [this] { dragMidi(GristoProcessor::kAllParts); };
    dragAll_.text = "All parts";
    addAndMakeVisible(dragPart_);
    addAndMakeVisible(dragAll_);
    setHelp(dragPart_, "Drag MIDI", "Drag this onto a track in your DAW: the selected part as a MIDI clip, exactly as it plays now.");
    setHelp(dragAll_, "Drag MIDI (all)", "Drag onto your DAW: every sounding part as its own MIDI track.");
}

void GristoView::setupPerformance()
{
    // Undo / redo / dice
    for (int side = 0; side < 2; ++side)
    {
        auto& b = abButtons_[side];
        b.setClickingTogglesState(false);
        b.setColour(juce::TextButton::buttonOnColourId, colours::accent);
        b.setColour(juce::TextButton::textColourOnId, colours::background);
        b.onClick = [this, side] {
            processor_.switchAB(side);
            showMessage(side == 0 ? "A" : "B", "Compare two versions: change things on one side, switch to hear the other. "
                                               "Each side keeps its own settings, drawn lanes and steps (B starts as a copy of A).");
        };
        addAndMakeVisible(b);
        setHelp(b, side == 0 ? "A" : "B", "A/B: two versions of everything musical to compare. Switch sides to hear the difference; each keeps its own edits.");
    }
    undoButton_.onClick = [this] { processor_.undo(); };
    redoButton_.onClick = [this] { processor_.redo(); };
    diceAllButton_.setButtonText("Mutate");
    diceAllButton_.onClick = [this] { processor_.mutate(processor_.mutateAmount.load()); };
    for (auto* b : { &undoButton_, &redoButton_, &diceAllButton_ })
        addAndMakeVisible(*b);
    addChildComponent(variationBar_);
    variationBar_.onPick = [this](int k) { processor_.pickVariation(k); };
    variationBar_.onDistance = [this](float d) {
        processor_.regenerateVariations(d);
        variationBar_.setPicked(0);
    };
    variationBar_.onMore = [this] {
        processor_.startVariations(processor_.variationSection(), variationBar_.distance());
        variationBar_.setPicked(0);
    };
    variationBar_.onKeep = [this] { closeVariations(true); };
    variationBar_.onBack = [this] { closeVariations(false); };
    setHelp(variationBar_, "Takes", "Four takes on this section: click 1-4 to hear each (it keeps playing). Near..Far: how far they go from what you had "
                                    "(let go to roll new ones). New: four more. Use keeps the one you hear; Back restores what you had.");
    setHelp(undoButton_, "Undo", "Steps back through your edits, preset loads, scene recalls and dice rolls.");
    setHelp(redoButton_, "Redo", "Steps forward again.");
    setHelp(diceAllButton_, "Mutate", "Nudges everything that isn't set to Keep, by the amount under the big knobs: a variation, or at 100 % all new. Undo goes back.");
    const char* const sectionNames[GristoProcessor::NumSections] = { "the map and fills", "the groove", "the kit", "this arp's notes",
                                                                     "this arp's notes", "this arp's notes", "the progression",
                                                                     "this sound", "this sound", "this sound", "this sound" };
    for (int section = 0; section < GristoProcessor::NumSections; ++section)
    {
        auto& dice = diceButtons_[section];
        dice.setButtonText("Dice");
        dice.onClick = [this, section] { openVariations(section); };
        addAndMakeVisible(dice);
        setHelp(dice, "Dice", juce::String("Rolls new values for ") + sectionNames[section]
                                  + ", and offers four takes (1-4) to compare while it plays, from Near to Far. Use keeps the one you hear; Back restores what you had.");
        auto& keep = keepButtons_[section];
        keep.setButtonText("Keep");
        keep.setClickingTogglesState(true);
        keep.setColour(juce::TextButton::buttonOnColourId, colours::accent);
        keep.setColour(juce::TextButton::textColourOnId, colours::background);
        keep.setToggleState((processor_.diceLocks.load() & (1 << section)) != 0, juce::dontSendNotification);
        keep.onClick = [this, section] {
            const int bit = 1 << section;
            processor_.diceLocks.store(keepButtons_[section].getToggleState() ? (processor_.diceLocks.load() | bit)
                                                                              : (processor_.diceLocks.load() & ~bit));
        };
        addAndMakeVisible(keep);
        setHelp(keep, "Keep", "The big Dice button in the top bar leaves this section alone.");
    }

    // Scenes
    for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
    {
        auto& b = sceneButtons_[i];
        b.setButtonText(juce::String(i + 1));
        b.onClick = [this, i] {
            if (morphing_ >= 0) // the end of a morph drag, not a click
                return;
            if (juce::ModifierKeys::currentModifiers.isShiftDown() || !processor_.sceneUsed(i))
                processor_.storeScene(i);
            else
                processor_.recallScene(i);
        };
        b.addMouseListener(this, false);
        addAndMakeVisible(b);
        setHelp(b, "Scene " + juce::String(i + 1),
                "Empty: click to store everything as it is now. Stored: click to recall (on the next bar while playing), or drag sideways to morph towards it. "
                "Right-click to store again or clear. MIDI: channel 16, C1 upwards.");
    }
    chainButton_.setClickingTogglesState(true);
    chainButton_.setColour(juce::TextButton::buttonOnColourId, colours::accent);
    chainButton_.setColour(juce::TextButton::textColourOnId, colours::background);
    chainButton_.setToggleState(processor_.chainScenes.load(), juce::dontSendNotification);
    chainButton_.onClick = [this] { processor_.chainScenes.store(chainButton_.getToggleState()); };
    addAndMakeVisible(chainButton_);
    setHelp(chainButton_, "Chain", "Plays the stored scenes one after the other, each for the number of bars next to this: a simple song.");
    for (int bars : { 1, 2, 4, 8, 16 })
        chainBars_.addItem(juce::String(bars) + (bars == 1 ? " bar" : " bars"), bars);
    chainBars_.setSelectedId(processor_.chainBars.load(), juce::dontSendNotification);
    chainBars_.onChange = [this] { processor_.chainBars.store(std::max(1, chainBars_.getSelectedId())); };
    addAndMakeVisible(chainBars_);
    setHelp(chainBars_, "Chain length", "How long each scene plays in a chain.");

    // Macros
    for (int m = 0; m < gristo::kNumMacros; ++m)
    {
        setupSmallKnob(macros_[m], p::laneId(p::macroValue, m), {});
        macros_[m].label.setVisible(false);
        macros_[m].slider.setColour(juce::Slider::rotarySliderFillColourId, colours::accent);
        macros_[m].slider.onContextMenu = [this, m] { showMacroMenu(m); };
        setHelp(macros_[m], "Macro " + juce::String(m + 1),
                "One knob for several settings: right-click any knob and choose Control with macro. Right-click here for MIDI learn.");
    }

    // Routing source: a lane or a macro
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        sourceBox_.addItem("Lane " + juce::String(lane + 1), lane + 1);
    for (int m = 0; m < gristo::kNumMacros; ++m)
        sourceBox_.addItem("Macro " + juce::String(m + 1), gristo::kNumModLanes + m + 1);
    sourceBox_.onChange = [this] {
        const int source = sourceBox_.getSelectedId() - 1;
        if (source < 0 || source == selectedSource_)
            return;
        if (source < gristo::kNumModLanes)
            laneTabs_[source].triggerClick();
        else
            selectSource(source);
    };
    addAndMakeVisible(sourceBox_);
    setHelp(sourceBox_, "Routing of", "Which lane's or macro's destinations the four rows below show.");
    selectSource(selectedSource_);
}

void GristoView::showMacroMenu(int macro)
{
    juce::PopupMenu menu;
    menu.addSectionHeader("Macro " + juce::String(macro + 1));
    menu.addItem(1, "Show its routing");
    addMidiItems(menu, macros_[macro].slider);
    juce::Component::SafePointer<GristoView> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&macros_[macro].slider), [safe, macro](int result) {
        if (safe == nullptr)
            return;
        if (result == 1)
            safe->selectSource(gristo::kNumModLanes + macro);
        else
            safe->handleMidiItem(result, safe->macros_[macro].slider);
    });
}

void GristoView::addMidiItems(juce::PopupMenu& menu, juce::Component& component)
{
    const auto it = learnables_.find(&component);
    if (it == learnables_.end())
        return;
    auto& controls = processor_.controls;
    const int key = controls.keyFor(it->second);
    menu.addSeparator();
    menu.addItem(9001, controls.learning(it->second) ? "Waiting: move a knob or press a button on your controller..." : "MIDI learn (then move a control)");
    menu.addItem(9002, key >= 0 ? "Forget MIDI (" + ControlMap::describe(key) + ")" : juce::String("Forget MIDI"), key >= 0);
}

bool GristoView::handleMidiItem(int result, juce::Component& component)
{
    const auto it = learnables_.find(&component);
    if (it == learnables_.end() || (result != 9001 && result != 9002))
        return false;
    auto& controls = processor_.controls;
    if (result == 9001)
    {
        // A button learned onto a knob holds it at full while pressed; onto a switch, it flips it.
        controls.learnAsToggle = dynamic_cast<juce::AudioParameterBool*>(processor_.state.getParameter(it->second.paramA)) != nullptr;
        controls.startLearn(it->second);
    }
    else if (const int key = controls.keyFor(it->second); key >= 0)
        controls.unbind(key);
    return true;
}

void GristoView::showLearnMenu(juce::Component& component)
{
    juce::PopupMenu menu;
    addMidiItems(menu, component);
    juce::Component::SafePointer<GristoView> safe(this);
    juce::Component::SafePointer<juce::Component> target(&component);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&component), [safe, target](int result) {
        if (safe != nullptr && target != nullptr)
            safe->handleMidiItem(result, *target);
    });
}

void GristoView::showMidiMenu()
{
    using P = GristoProcessor;
    juce::PopupMenu menu, lcxl1, lcxl2, apc;
    menu.addSectionHeader("MIDI controllers");
    menu.addItem(1, "Any control: right-click it, MIDI learn, move a knob or button", false);
    lcxl1.addItem(10, "On channel 15 (Live: a MIDI track sending to 15-Gristo)");
    lcxl1.addItem(11, "On channel 1 (plugged straight into this track)");
    lcxl2.addItem(20, "On channel 14 (Live: a MIDI track sending to 14-Gristo)");
    lcxl2.addItem(21, "On channel 1 (plugged straight into this track)");
    apc.addItem(30, "Columns on channels 5-12 (Live: eight MIDI tracks)");
    apc.addItem(31, "Columns on channels 1-8 (standalone app)");
    menu.addSubMenu("Launch Control XL: rhythm layout", lcxl1);
    menu.addSubMenu("Launch Control XL: melody and sound layout", lcxl2);
    menu.addSubMenu("APC40: harmony grid layout", apc);
    menu.addSeparator();
    const int count = static_cast<int>(processor_.controls.bindings().size());
    menu.addItem(2, "Stop waiting for a controller", processor_.controls.learning());
    menu.addItem(3, "Forget all " + juce::String(count) + " MIDI bindings", count > 0);
    menu.addSeparator();
    menu.addItem(4, "The layouts are described in docs/CONTROLLERS.md", false);
    juce::Component::SafePointer<GristoView> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&midiButton_), [safe](int result) {
        if (safe == nullptr)
            return;
        auto& proc = safe->processor_;
        switch (result)
        {
            case 2: proc.controls.cancelLearn(); break;
            case 3: proc.controls.clearChannel(0); break;
            case 10: proc.loadControllerLayout(P::LaunchControlRhythm, 15); break;
            case 11: proc.loadControllerLayout(P::LaunchControlRhythm, 1); break;
            case 20: proc.loadControllerLayout(P::LaunchControlMelody, 14); break;
            case 21: proc.loadControllerLayout(P::LaunchControlMelody, 1); break;
            case 30: proc.loadControllerLayout(P::Apc40, 5); break;
            case 31: proc.loadControllerLayout(P::Apc40, 1); break;
            default: break;
        }
    });
}

void GristoView::showSceneMenu(int scene)
{
    juce::PopupMenu menu;
    menu.addSectionHeader("Scene " + juce::String(scene + 1));
    menu.addItem(1, "Store the current state here");
    menu.addItem(2, "Clear", processor_.sceneUsed(scene));
    addMidiItems(menu, sceneButtons_[scene]);
    juce::Component::SafePointer<GristoView> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&sceneButtons_[scene]), [safe, scene](int result) {
        if (safe == nullptr)
            return;
        if (result == 1)
            safe->processor_.storeScene(scene);
        else if (result == 2)
            safe->processor_.clearScene(scene);
        else
            safe->handleMidiItem(result, safe->sceneButtons_[scene]);
    });
}

void GristoView::showSampleMenu(int voice)
{
    juce::PopupMenu menu;
    const auto current = processor_.drumSampleName(voice);
    menu.addSectionHeader(juce::String(gristo::voiceName(voice)) + (current.isEmpty() ? juce::String() : ": " + current));
    menu.addItem(1, "Load a sample...");
    menu.addItem(2, "Back to the kit's sound", current.isNotEmpty());
    // Samples used before, straight from the samples folder.
    const auto files = GristoProcessor::samplesFolder().findChildFiles(juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    if (!files.isEmpty())
        menu.addSeparator();
    for (int i = 0; i < std::min(files.size(), 40); ++i)
        menu.addItem(100 + i, files[i].getFileNameWithoutExtension(), true, files[i].getFileName() == current);
    juce::Component::SafePointer<GristoView> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&sampleButtons_[voice]), [safe, voice, files](int result) {
        if (safe == nullptr || result <= 0)
            return;
        auto failed = [safe] {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Sample",
                                                   "That file couldn't be read as audio (WAV, AIFF, FLAC, OGG or MP3).", "OK", safe.getComponent());
        };
        if (result == 2)
            safe->processor_.clearDrumSample(voice);
        else if (result >= 100)
        {
            if (!safe->processor_.loadDrumSample(voice, juce::URL(files[result - 100])))
                failed();
        }
        else if (result == 1)
        {
            safe->chooser_ = std::make_unique<juce::FileChooser>("Load a drum sample", juce::File(),
                                                                 kIsMobile ? juce::String() : juce::String("*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"));
            safe->chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                        [safe, voice, failed](const juce::FileChooser& fc) {
                                            const auto url = fc.getURLResult();
                                            if (safe != nullptr && !url.isEmpty() && !safe->processor_.loadDrumSample(voice, url))
                                                failed();
                                        });
        }
    });
}

juce::Colour GristoView::partColour(int part)
{
    if (part < gristo::kNumVoices)
        return voiceColours[part];
    if (part < gristo::kChordVoice)
        return arpColours[part - gristo::kNumVoices];
    return colours::random;
}

int GristoView::pageOfPart(int part)
{
    if (part < gristo::kNumVoices)
        return 0;
    if (part < gristo::kChordVoice)
        return 1 + part - gristo::kNumVoices;
    return part == gristo::kChordVoice ? kChordsPage : part == kRingsPart ? kRingsPage : part == kMixerPart ? kMixerPage : kMasterPage;
}

void GristoView::dragMidi(int part)
{
    const auto file = processor_.exportMidiToTempFile(dragBars_.getSelectedId(), part);
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this);
}

std::vector<juce::Component*> GristoView::drumsPageComponents()
{
    std::vector<juce::Component*> list { &mapPad_, &nodeLabel_, &linear_.button, &lock_.button, &timing_.box, &timing_.label,
                                         &feeling_.box, &feeling_.label, &soundKit_.box };
    auto addKnob = [&list](Knob& k) {
        list.push_back(&k.slider);
        list.push_back(&k.label);
    };
    for (Knob* k : { &chaos_, &variation_, &mapRandom_, &shuffle_, &shuffleRandom_, &feelMs_, &feelRandom_, &humanize_, &dynamics_,
                     &kitTune_, &kitDecay_, &kitTone_, &kitDrive_, &kitReverb_, &kitDelay_ })
        addKnob(*k);
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        for (Knob* k : { &fills_[v], &fillRandoms_[v], &probabilities_[v], &probabilityRandoms_[v], &voiceHumanize_[v], &voiceDynamics_[v],
                         &voiceRatchet_[v], &voiceSwing_[v] })
            list.push_back(&k->slider);
        list.push_back(voiceLengths_[v].get());
        list.push_back(voiceDivides_[v].get());
        list.push_back(velocityRanges_[v].get());
        list.push_back(notes_[v].get());
        list.push_back(channels_[v].get());
        list.push_back(&sampleButtons_[v]);
    }
    for (auto& tab : voiceTabs_)
        list.push_back(&tab);
    return list;
}

void GristoView::showVoiceTab(int tab)
{
    voiceTab_ = tab;
    const bool drums = page_ == 0;
    for (int t = 0; t < 3; ++t)
        voiceTabs_[t].setColour(juce::TextButton::buttonColourId, t == tab ? colours::accent.withAlpha(0.55f) : colours::panel);
    for (auto& k : drumSound_)
    {
        k.slider.setVisible(drums && tab == 2);
        k.label.setVisible(drums && tab == 2);
    }
    for (Choice* c : { &drumCondition_, &drumEngine_, &drumFilter_, &drumBodyType_ })
    {
        c->box.setVisible(drums && tab == 2);
        c->label.setVisible(drums && tab == 2);
    }
    drumCutoff_.slider.setVisible(drums && tab == 2);
    drumCutoff_.label.setVisible(drums && tab == 2);
    if (drums && tab == 2)
        bindDrumSound(selectedPart_ < gristo::kNumVoices ? selectedPart_ : 0);
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        for (Knob* k : { &fills_[v], &fillRandoms_[v], &probabilities_[v], &probabilityRandoms_[v], &voiceRatchet_[v] })
            k->slider.setVisible(drums && tab == 0);
        voiceLengths_[v]->setVisible(drums && tab == 0);
        voiceDivides_[v]->setVisible(drums && tab == 0);
        for (Knob* k : { &voiceHumanize_[v], &voiceDynamics_[v], &voiceSwing_[v] })
            k->slider.setVisible(drums && tab == 1);
        for (juce::Component* c : std::initializer_list<juce::Component*> { velocityRanges_[v].get(), notes_[v].get(), channels_[v].get(), &sampleButtons_[v] })
            c->setVisible(drums && tab == 1);
    }
    repaint();
}

void GristoView::bindDrumSound(int voice)
{
    if (voice == soundVoice_)
        return;
    soundVoice_ = voice;
    const juce::String ids[10] = { p::drumTune, p::drumDecay, p::drumTone, p::drumPunch, p::drumNoise, p::drumDrive, p::drumPan,
                                   p::drumBody, p::drumBodyTune, p::drumBodyDecay };
    auto& st = processor_.state;
    for (int i = 0; i < 10; ++i)
    {
        const auto id = p::voiceId(ids[i], voice);
        drumSound_[i].attachment.reset();
        drumSound_[i].attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(st, id, drumSound_[i].slider);
        learnables_[&drumSound_[i].slider] = ControlTarget::param(id);
    }
    drumEngine_.attachment.reset();
    drumEngine_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, p::voiceId(p::drumEngine, voice), drumEngine_.box);
    drumFilter_.attachment.reset();
    drumFilter_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, p::voiceId(p::drumFilter, voice), drumFilter_.box);
    drumBodyType_.attachment.reset();
    drumBodyType_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, p::voiceId(p::drumBodyType, voice), drumBodyType_.box);
    drumCutoff_.attachment.reset();
    drumCutoff_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(st, p::voiceId(p::drumCutoff, voice), drumCutoff_.slider);
    learnables_[&drumCutoff_.slider] = ControlTarget::param(p::voiceId(p::drumCutoff, voice));
    drumCondition_.attachment.reset();
    drumCondition_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, p::voiceId(p::voiceCondition, voice), drumCondition_.box);
}

// A knob the engine has no lane target for: lanes and macros reach it as a parameter.
void GristoView::showKnobMenu(juce::Slider& knob)
{
    const auto it = learnables_.find(&knob);
    const int target = it != learnables_.end() ? p::parameterTarget(it->second.paramA) : -1;
    if (target >= 0)
        showModMenu(target, knob);
    else
        showLearnMenu(knob);
}

std::vector<juce::Component*> GristoView::masterPageComponents()
{
    std::vector<juce::Component*> list { &fxSize_.slider, &fxSize_.label, &fxFeedback_.slider, &fxFeedback_.label, &fxTime_.box, &fxTime_.label,
                                         &noteLength_.slider, &noteLength_.label, &separateOuts_.button, &alive_.slider, &alive_.label,
                                         &fxShimmer_.slider, &fxShimmer_.label, &reverbNote_, &delayType_.box, &delayType_.label,
                                         &delayAge_.slider, &delayAge_.label, &delayPing_.button };
    for (auto& k : beadsKnobs_)
    {
        list.push_back(&k.slider);
        list.push_back(&k.label);
    }
    for (auto& k : beadsRandom_)
    {
        list.push_back(&k.slider);
        list.push_back(&k.label);
    }
    for (auto& k : beadsSends_)
    {
        list.push_back(&k.slider);
        list.push_back(&k.label);
    }
    for (auto& t : beadsGates_)
        list.push_back(&t.button);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &beadsFreeze_.button, &beadsMusical_.button, &beadsQuality_.box, &beadsQuality_.label })
        list.push_back(c);
    return list;
}

std::vector<juce::Component*> GristoView::synthComponents(int synth)
{
    auto& row = synthRows_[synth];
    std::vector<juce::Component*> list { &row.sound, row.octave.get(), &row.bodyType.box, &row.filter.box, &row.filter.label, &row.algo.box, &row.algo.label };
    for (Knob* k : { &row.cutoff, &row.resonance, &row.env, &row.attack, &row.release, &row.glide, &row.level, &row.reverb, &row.delay, &row.duck, &row.body,
                     &row.bodyTune, &row.bodyDecay })
    {
        list.push_back(&k->slider);
        list.push_back(&k->label);
    }
    for (auto& k : row.tone)
    {
        list.push_back(&k.slider);
        list.push_back(&k.label);
    }
    return list;
}

void GristoView::updateToneLabels(int synth)
{
    auto& row = synthRows_[synth];
    const int sound = row.sound.getSelectedId() - 1;
    if (sound < 0 || sound == row.toneSound)
        return;
    row.toneSound = sound;
    namespace snd = gristo::sound;
    const auto s = static_cast<snd::SynthSound>(sound);
    const bool fm = juce::String(snd::synthToneName(s, 0)) == "Ratio A";
    const int arp = mod::arpOfSynth(synth);
    const juce::String part = arp < 0 ? juce::String("Chords ") : "Arp " + juce::String(arp + 1) + " ";
    // What some of the knobs do, where the name alone doesn't say.
    static const std::pair<const char*, const char*> hints[] = {
        { "Wave", "Morphs the oscillator: sine, triangle, saw, square." },
        { "Osc 2", "The second oscillator's level (detuned, or at its interval)." },
        { "Detune", "Spreads the oscillators apart: slow beating, then a wide chorus." },
        { "PWM", "Pulse-width modulation: a slow sweep of the square wave's width (turn Wave towards square to hear it)." },
        { "PW", "Pulse width of the pulse waves (the sets with pulses)." },
        { "Analog", "How much the oscillators drift and each voice differs, as on an old polysynth." },
        { "Drive", "Saturates the filter (or the output): warmth, then grit." },
        { "Ratio A", "Operator A's frequency ratio, in the Digitone's steps." },
        { "Ratio B", "B1's and B2's frequency ratios, in steps." },
        { "Harm", "Grows harmonics on the operators: left on C and A (hollow, odd), right on B1 and B2 (towards a saw)." },
        { "Feedback", "Feedback on the algorithm's top operator: from sine towards saw and noise." },
        { "Mix", "From the algorithm's X output to its Y output." },
        { "Level A", "How hard A modulates (or how loud it is, where it is heard)." },
        { "Level B", "How hard B1 and B2 modulate (or how loud they are, where heard)." },
        { "Set", "TRIO's oscillator set: saws, pulses, triangles, the combined waves, noise, sync and ring." },
        { "Chip", "LOFI's chip: 4-bit, 4-bit at half rate, 8-bit, 1-bit." },
        { "Crush", "Drops the chip's sample rate." },
        { "Depth", "How far the phase is bent (the brightness); Cutoff moves it too." },
        { "Fold", "A wavefolder after the phase distortion." },
        { "Ring", "Turn right: the two lines ring-modulate; left: they mix." },
    };
    for (int k = 0; k < snd::kSynthToneKnobs; ++k)
    {
        const juce::String knob = snd::synthToneName(s, k);
        juce::String hint;
        for (const auto& [name, text] : hints)
            if (knob == name)
                hint = juce::String(text) + " ";
        row.tone[k].label.setText(knob, juce::dontSendNotification);
        setHelp(row.tone[k], part + knob, juce::String(snd::synthSoundName(s)) + ": " + knob + ". " + hint
                                              + "One of the sound's own controls (they follow its engine). "
                                                "50% is the sound as designed; double-click to go back there.");
    }
    row.algo.box.setEnabled(fm);
    row.algo.box.setAlpha(fm ? 1.0f : 0.35f);
    row.algo.label.setAlpha(fm ? 1.0f : 0.35f);
}

void GristoView::openVariations(int section)
{
    static const char* const titles[GristoProcessor::NumSections] = { "Pattern", "Groove", "Kit", "Arp 1", "Arp 2", "Arp 3",
                                                                      "Chords", "Sound", "Sound", "Sound", "Sound" };
    processor_.startVariations(section, variationBar_.distance());
    variationBar_.setTitle(juce::String("TAKES  ") + titles[section]);
    variationBar_.setPicked(0);
    // By the Dice that opened it: below, or above near the bottom; always on screen.
    const auto dice = diceButtons_[section].getBounds();
    const int w = 470, h = 38;
    const int x = juce::jlimit(8, getWidth() - w - 8, dice.getX() - 8);
    const int y = dice.getBottom() + 6 + h < getHeight() - 8 ? dice.getBottom() + 6 : dice.getY() - h - 6;
    variationBar_.setBounds(x, y, w, h);
    variationBar_.setVisible(true);
    variationBar_.toFront(false);
}

void GristoView::closeVariations(bool keep)
{
    if (keep)
        processor_.keepVariations();
    else
        processor_.cancelVariations();
    variationBar_.setVisible(false);
}

void GristoView::showPage(int page)
{
    if (variationBar_.isVisible()) // leaving the page keeps the take you hear
        closeVariations(true);
    page_ = page;
    if (isArpPage())
    {
        lastArpPage_ = page;
        bindArp(page - 1);
    }
    for (auto* c : drumsPageComponents())
        c->setVisible(page == 0);
    for (auto* c : arpPageComponents())
        if (c != nullptr)
            c->setVisible(isArpPage());
    for (auto* c : chordPageComponents())
        if (c != nullptr)
            c->setVisible(page == kChordsPage);
    for (auto* c : masterPageComponents())
        c->setVisible(page == kMasterPage);
    for (auto* c : ringsPageComponents())
        c->setVisible(page == kRingsPage);
    for (auto* c : mixerPageComponents())
        c->setVisible(page == kMixerPage);
    addChord_.setVisible(page == kChartPage || page == kChordsPage);
    if (page == kChordsPage)
        updateChordPageLayout(p::readEngineParams(processor_.state, processor_.modPoints).chords);
    backFromChart_.setVisible(page == kChartPage);
    chartButton_.setVisible(page == kChordsPage || page == kPlayPage);
    if (page == kChartPage)
        for (juce::Component* c : std::initializer_list<juce::Component*> { &harmonyPad_, &progression_, &useWalk_, &clearProgression_, &chordOn_.button,
                                                                            &chordKey_.box, &chordMinor_.box, &chordMode_.box, &chordRate_.box,
                                                                            &chordPlay_.box, &chordVoicing_.box, &chordReset_.box })
            c->setVisible(true);
    styleBox_.setVisible(page == kChartPage);
    styleList_.setVisible(page == kChartPage);
    for (int s = 0; s < gristo::sound::kNumSynths; ++s)
        for (auto* c : synthComponents(s))
            c->setVisible(isArpPage() ? s == page - 1 : page == kChordsPage && s == gristo::sound::kChordSynth);
    // Not part of this layout: the part strip and the timeline replace them.
    for (auto& t : pageTabs_)
        t.setVisible(false);
    for (auto& m : mutes_)
        m.button.setVisible(false);
    for (auto& k : drumLevels_)
    {
        k.slider.setVisible(false);
        k.label.setVisible(false);
    }
    for (auto* handles : { arpLaneHandles_, soundLaneHandles_ })
        for (int i = 0; i < gristo::kNumModLanes; ++i)
            handles[i].setVisible(false);
    kitGain_.slider.setVisible(false);
    kitGain_.label.setVisible(false);
    chordWander_.slider.setVisible(false); // the Play page's (the chords page has its bar)
    chordWander_.label.setVisible(false);
    freeTempo_.slider.setVisible(false);
    freeTempo_.label.setVisible(false);
    // The Play screen: both pads, the big knobs and a few choices borrowed from the pages.
    const bool play = page == kPlayPage;
    for (auto* c : playPageComponents())
        c->setVisible(play);
    if (play)
        for (juce::Component* c : std::initializer_list<juce::Component*> { &mapPad_, &nodeLabel_, &soundKit_.box, &timing_.box, &timing_.label,
                                                                            &feeling_.box, &feeling_.label, &linear_.button,
                                                                            &harmonyPad_, &chordNowLabel_, &chordOn_.button, &chordKey_.box,
                                                                            &chordMinor_.box, &chordMode_.box, &chordWander_.slider,
                                                                            &chordWander_.label, &catchButton_, &progression_, &useWalk_,
                                                                            &clearProgression_ })
            c->setVisible(true);
    applyPatternMode();
    // Lanes, routing, MIDI drag and the macro knobs belong to Edit.
    for (auto* c : modulationPageComponents())
        c->setVisible(!play);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &laneWave_, &dragBars_, &dragPart_, &dragAll_, &sourceBox_ })
        c->setVisible(!play);
    for (auto& m : macros_)
        m.slider.setVisible(!play);
    for (int section = 0; section < GristoProcessor::NumSections; ++section)
    {
        const bool show = section <= GristoProcessor::DiceKit ? page == 0
                        : section <= GristoProcessor::DiceArp3 ? page == 1 + section - GristoProcessor::DiceArp1
                        : section == GristoProcessor::DiceChords ? page == kChordsPage
                        : section == GristoProcessor::DiceSound4 ? page == kChordsPage
                                                                 : page == 1 + section - GristoProcessor::DiceSound1;
        diceButtons_[section].setVisible(show);
        keepButtons_[section].setVisible(show);
    }
    dragPart_.text = selectedPart_ < gristo::kNumVoices ? juce::String("Drums")
                   : selectedPart_ < gristo::kNumParts ? juce::String(gristo::partName(selectedPart_)) : juce::String("All parts");
    showVoiceTab(voiceTab_);
    resized();
    repaint();
}

void GristoView::setupArpPage()
{
    setupToggle(arpOn_, p::laneId(p::arpOn, 0), "On");
    setupToggle(arpLatch_, p::laneId(p::arpLatch, 0), "Latch");
    for (int v = 0; v < gristo::kNumVoices; ++v)
        setupToggle(arpTriggers_[v], p::slotId(p::arpTrigger, 0, v), kTriggerNames[v]);
    setupChoice(arpMode_, p::laneId(p::arpMode, 0), "Mode");
    setupChoice(arpReset_, p::laneId(p::arpReset, 0), "Reset");
    setupChoice(arpOrder_, p::laneId(p::arpOrder, 0), "Order");
    setupChoice(arpScale_, p::laneId(p::arpScale, 0), "Scale");
    setupChoice(arpDivide_, p::laneId(p::arpDivide, 0), "Step on");
    setupChoice(arpTrigMute_, p::laneId(p::arpTrigMute, 0), "Triggers");
    arpTrigMute_.label.setVisible(false);
    setHelp(arpTrigMute_.box, "Triggers: pre or post mute/solo",
            "Pre: the arp steps on its trigger drums as written, even while they're muted or another part is soloed (mute a kick, keep the bassline). "
            "Post: a muted or un-soloed drum stops stepping the arp.");
    setHelp(arpDivide_.box, "Step on", "The arp plays on every trigger hit, or only on every 2nd, 3rd... hit: a slower line over the same drums.");
    arpMode_.label.setVisible(false);
    arpReset_.label.setVisible(false);
    setupKnob(arpOctaves_, p::laneId(p::arpOctaves, 0), "Octaves");
    setupKnob(arpGate_, p::laneId(p::arpGate, 0), "Gate");
    setupKnob(arpLength_, p::laneId(p::arpLength, 0), "Length");
    setupKnob(arpDensity_, p::laneId(p::arpDensity, 0), "Density");
    setupKnob(arpAccent_, p::laneId(p::arpAccent, 0), "Accent");
    setupKnob(arpSlide_, p::laneId(p::arpSlide, 0), "Slide");
    setupKnob(arpMutate_, p::laneId(p::arpMutate, 0), "Mutate");
    setupKnob(arpProb_, p::laneId(p::arpProbability, 0), "Prob");
    setupRandomKnob(arpProbRandom_, p::laneId(p::arpProbabilityRandom, 0), "Random");
    setupToggle(arpFollow_, p::laneId(p::arpFollow, 0), "Chords");
    arpNew_.setButtonText("New");
    arpNew_.onClick = [this] {
        // Roll a new pattern: a different seed for the generator.
        if (isArpPage())
            setParameter(p::laneId(p::arpSeed, page_ - 1), static_cast<float>(juce::Random::getSystemRandom().nextInt({ 1, 10000 })));
    };
    addAndMakeVisible(arpNew_);
    arpRootLabel_.setText("Root", juce::dontSendNotification);
    arpRootLabel_.setFont(juce::FontOptions(12.0f));
    arpRootLabel_.setColour(juce::Label::textColourId, colours::dim);
    addAndMakeVisible(arpRootLabel_);
    arpShiftLabel_.setText("Shift", juce::dontSendNotification);
    arpShiftLabel_.setFont(juce::FontOptions(12.0f));
    arpShiftLabel_.setColour(juce::Label::textColourId, colours::dim);
    addAndMakeVisible(arpShiftLabel_);
    arpOutLabel_.setFont(juce::FontOptions(11.5f));
    addAndMakeVisible(arpOutLabel_);
    addAndMakeVisible(arpView_);
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        arpLaneHandles_[lane].setLane(lane);
        arpLaneHandles_[lane].setCompact(true);
        addAndMakeVisible(arpLaneHandles_[lane]);
        setHelp(arpLaneHandles_[lane], "Lane " + juce::String(lane + 1),
                "Drag onto Prob, Density, Accent, Slide, Gate, Octaves, Length, Velocity, or the note view (Transpose). Draw the curve on the Modulation tab.");
    }

    setHelp(arpOn_.button, "Arp on", "Switch this arp on. It plays on its own MIDI channel; the drums keep playing.");
    setHelp(arpMode_.box, "Mode", "Arp: plays the notes held on MIDI in. Generate: a Sting-style pattern over the held notes, or the Root + Scale when nothing is held.");
    for (int v = 0; v < gristo::kNumVoices; ++v)
        setHelp(arpTriggers_[v].button, juce::String("Trigger: ") + gristo::voiceName(v),
                "Hits of this drum voice step the arp forward. Several voices can drive it; hits on the same step count once.");
    setHelp(arpReset_.box, "Reset", "The arp starts its phrase over every N bars (counted from the song start).");
    setHelp(arpLatch_.button, "Latch", "On: keeps playing the last chord after you let go. Off: plays only while keys are held.");
    setHelp(arpOrder_.box, "Order", "Arp mode: the order the held notes are played in.");
    setHelp(arpScale_.box, "Scale", "Generate mode: the scale used when no notes are held.");
    setHelp(arpShiftLabel_, "Out Shift", "Moves this arp's MIDI out into its own note range, so Live can split it from the drums and the other arps by key zone.");
    setHelp(arpOutLabel_, "MIDI out range", "Where this arp's notes land, and how to set up the Instrument Rack chain in Live. Red = it overlaps the drums, another arp or the chords.");
    setHelp(arpRootLabel_, "Root", "Generate mode: key root and lowest note when no notes are held.");
    setHelp(arpOctaves_, "Octaves", "How many octaves the notes are spread over.");
    setHelp(arpGate_, "Gate", "Note length in 16ths. Slides hold until the next note.");
    setHelp(arpLength_, "Length", "Generate: number of steps in the pattern before it repeats (within the reset).");
    setHelp(arpDensity_, "Density", "Generate: share of steps that play. Lower = more rests, even if the drum is busy.");
    setHelp(arpAccent_, "Accent", "Generate: share of steps played at full velocity.");
    setHelp(arpSlide_, "Slide", "Generate: share of steps that overlap into the next note (glide on a mono synth).");
    setHelp(arpMutate_, "Mutate", "Generate: share of steps re-rolled at every reset, so the pattern slowly evolves.");
    setHelp(arpNew_, "New pattern", "Roll a new generated pattern. It is saved with the project.");
    setHelp(arpProb_, "Probability", "Chance each arp step plays, independent of the drums' Probability (the arp follows the drum pattern as written). Skipped steps still move it on.");
    setHelp(arpProbRandom_, "Probability Random", "Moves Probability up and down from bar to bar (up to +-50%).");
    setHelp(arpFollow_.button, "Follow chords", "Use the Chords page's progression as this arp's notes, instead of the keys / MIDI in.");
    setHelp(arpView_, "Arp notes", "Bars = pitch, outlines = rests, dots = accents, lines = slides; bright column = current step. Drop a lane here to transpose (up to an octave).");
}

void GristoView::bindArp(int arp)
{
    auto& st = processor_.state;
    auto bindToggle = [&](Toggle& t, const juce::String& id) {
        t.attachment.reset();
        t.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(st, id, t.button);
        learnables_[&t.button] = ControlTarget::toggle(id);
    };
    auto bindChoice = [&](Choice& c, const juce::String& id) {
        c.attachment.reset();
        c.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, id, c.box);
    };
    auto bindKnob = [&](Knob& k, const juce::String& id) {
        k.attachment.reset();
        k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(st, id, k.slider);
        learnables_[&k.slider] = ControlTarget::param(id);
    };
    bindToggle(arpOn_, p::laneId(p::arpOn, arp));
    bindToggle(arpLatch_, p::laneId(p::arpLatch, arp));
    for (int v = 0; v < gristo::kNumVoices; ++v)
        bindToggle(arpTriggers_[v], p::slotId(p::arpTrigger, arp, v));
    bindChoice(arpMode_, p::laneId(p::arpMode, arp));
    bindChoice(arpReset_, p::laneId(p::arpReset, arp));
    bindChoice(arpDivide_, p::laneId(p::arpDivide, arp));
    bindChoice(arpTrigMute_, p::laneId(p::arpTrigMute, arp));
    bindChoice(arpOrder_, p::laneId(p::arpOrder, arp));
    bindChoice(arpScale_, p::laneId(p::arpScale, arp));
    bindKnob(arpOctaves_, p::laneId(p::arpOctaves, arp));
    bindKnob(arpGate_, p::laneId(p::arpGate, arp));
    bindKnob(arpLength_, p::laneId(p::arpLength, arp));
    bindKnob(arpDensity_, p::laneId(p::arpDensity, arp));
    bindKnob(arpAccent_, p::laneId(p::arpAccent, arp));
    bindKnob(arpSlide_, p::laneId(p::arpSlide, arp));
    bindKnob(arpMutate_, p::laneId(p::arpMutate, arp));
    bindKnob(arpProb_, p::laneId(p::arpProbability, arp));
    bindKnob(arpProbRandom_, p::laneId(p::arpProbabilityRandom, arp));
    bindToggle(arpFollow_, p::laneId(p::arpFollow, arp));

    // Widgets with a ParameterAttachment are rebuilt for the new arp.
    arpChannel_ = std::make_unique<NumberSelector>(*st.getParameter(p::laneId(p::arpChannel, arp)), "MIDI ch ", 1, 16);
    arpShift_ = std::make_unique<NumberSelector>(*st.getParameter(p::laneId(p::arpShift, arp)), "Shift ", -60, 60, " st", 12, true);
    arpRoot_ = std::make_unique<NoteSelector>(*st.getParameter(p::laneId(p::arpRoot, arp)));
    arpVelocity_ = std::make_unique<VelocityRange>(*st.getParameter(p::laneId(p::arpVelMin, arp)),
                                                   *st.getParameter(p::laneId(p::arpVelMax, arp)), arpColours[arp]);
    addAndMakeVisible(*arpChannel_);
    addAndMakeVisible(*arpShift_);
    addAndMakeVisible(*arpRoot_);
    addAndMakeVisible(*arpVelocity_);
    setHelp(*arpChannel_, "Arp MIDI channel", "MIDI channel this arp is sent on, for DAWs that keep channels. Ableton merges them: use Shift there.");
    setHelp(*arpShift_, "MIDI out shift", "MIDI only: moves the notes this arp sends up or down (semitones) into their own range, so Live can split the parts by key zone. In Live, undo it with a Pitch device before the synth. The built-in sound doesn't move (that is Sound octave).");
    setHelp(*arpRoot_, "Root", "Generate mode: key root and lowest note when no notes are held. Click for a list, scroll to step.");
    setHelp(*arpVelocity_, "Arp velocity", "Velocity range. Notes follow the triggering drum hit (accents at the top); generator accents play at the top.");
    arpView_.setArp(arp);
    bindArpTargets(arp);
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        arpTriggers_[v].button.setColour(juce::ToggleButton::tickColourId, voiceColours[v]);
    }
}

void GristoView::paint(juce::Graphics& g)
{
    g.fillAll(colours::background);
    // The wordmark: spaced capitals and a small amber mark.
    g.setColour(colours::accent);
    g.fillEllipse(17.0f, 18.0f, 7.0f, 7.0f);
    g.setColour(colours::text);
    g.setFont(juce::Font(juce::FontOptions(16.0f, juce::Font::bold)).withExtraKerningFactor(0.28f));
    g.drawText("GRISTO", 30, 0, 90, 44, juce::Justification::centredLeft);
    g.setColour(colours::dim);
    g.setFont(theme::titleFont());
    g.drawText("SCENES", 16, 44, 60, 28, juce::Justification::centredLeft);

    // Help line
    const juce::Rectangle<int> help { 590, 44, 682, 28 };
    g.setColour(colours::panel);
    g.fillRoundedRectangle(help.toFloat(), 8.0f);
    g.setColour(juce::Colours::white.withAlpha(0.04f));
    g.drawRoundedRectangle(help.toFloat().reduced(0.5f), 8.0f, 1.0f);
    auto helpArea = help.reduced(10, 0);
    g.setColour(colours::accent);
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    const int titleWidth = juce::GlyphArrangement::getStringWidthInt(juce::FontOptions(12.0f, juce::Font::bold), helpTitle_) + 12;
    g.drawText(helpTitle_, helpArea.removeFromLeft(titleWidth), juce::Justification::centredLeft);
    g.setColour(colours::text);
    g.setFont(juce::FontOptions(11.5f));
    g.drawFittedText(helpText_, helpArea, juce::Justification::centredLeft, 2, 0.8f);

    // Part strip
    drawPanel(g, { 8, kPageY, 184, page_ == kPlayPage ? kHeight - kPageY - 6 : kPageH }, {});
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        g.setColour(partColour(part));
        g.fillRoundedRectangle(juce::Rectangle<float>(12.0f, static_cast<float>(partRowY(part)) + 3.0f, 3.0f, 26.0f), 1.5f);
    }
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(9.5f));
    if (page_ != kPlayPage)
        for (int m = 0; m < gristo::kNumMacros; ++m) // macro numbers under their knobs
            g.drawText("M" + juce::String(m + 1), 14 + (m % 4) * 44, kMacroY + (m / 4) * 38 + 26, 44, 10, juce::Justification::centred);

    const int px = kPageX, py = kPageY;
    if (page_ == kPlayPage)
    {
        drawPanel(g, { px, py, 532, kPadPanelH }, "Rhythm");
        drawPanel(g, { px + 540, py, 532, kPadPanelH }, "Harmony");
        drawPanel(g, { px, py + kPadPanelH + 8, kPageW, kKnobPanelH }, {});
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.5f));
        g.drawText("Kit", px + 414, py + 28, 106, 14, juce::Justification::centredLeft);
        g.drawText("Key", px + 962, py + 62, 100, 14, juce::Justification::centredLeft);
        g.drawText("Played by", px + 962, py + 286, 100, 14, juce::Justification::centredLeft);
        // What each big knob sweeps through.
        static const char* const ends[5][2] = { { "sparse", "full" }, { "tight", "drunk" }, { "steady", "restless" }, { "clean", "wrecked" }, { "dry", "far away" } };
        g.setFont(juce::FontOptions(10.5f));
        for (int i = 0; i < 5; ++i)
        {
            const int x = px + 8 + i * kKnobSlotW;
            g.drawText(ends[i][0], x, py + kPadPanelH + 8 + kKnobPanelH - 22, 60, 14, juce::Justification::centredLeft);
            g.drawText(ends[i][1], x + kKnobSlotW - 72, py + kPadPanelH + 8 + kKnobPanelH - 22, 60, 14, juce::Justification::centredRight);
        }
        g.setFont(juce::FontOptions(11.5f));
        g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        g.drawText("Mutate by", px + 8 + 5 * kKnobSlotW, py + kPadPanelH + 22, kKnobSlotW - 24, 18, juce::Justification::centred);
        g.setFont(juce::FontOptions(10.5f));
        g.drawText("a variation", px + 8 + 5 * kKnobSlotW, py + kPadPanelH + 8 + kKnobPanelH - 22, 70, 14, juce::Justification::centredLeft);
        g.drawText("all new", px + 8 + 6 * kKnobSlotW - 94, py + kPadPanelH + 8 + kKnobPanelH - 22, 70, 14, juce::Justification::centredRight);
    }
    else if (page_ == 0)
    {
        drawPanel(g, { px, py, 300, kPageH }, circlesShown_ ? "Pattern" : "Map");
        drawPanel(g, { px + 308, py, 504, 392 }, "Voices");
        drawPanel(g, { px + 820, py, 252, 392 }, "Kit");
        drawPanel(g, { px + 308, py + 400, 764, 100 }, {});
        g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        for (int v = 0; v < gristo::kNumVoices; ++v)
        {
            g.setColour(voiceColours[v]);
            g.drawText(gristo::voiceName(v), kVoiceX0 + v * kVoiceColW, py + 22, kVoiceColW, 16, juce::Justification::centred);
            if (v == selectedPart_) // the drum picked in the strip
            {
                g.setColour(voiceColours[v].withAlpha(0.08f));
                g.fillRoundedRectangle(juce::Rectangle<int>(kVoiceX0 + v * kVoiceColW + 1, py + 20, kVoiceColW - 2, 366).toFloat(), 5.0f);
            }
        }
        g.setFont(juce::FontOptions(11.5f));
        static const char* const patternRows[] = { "Fill", "Random", "Probability", "Random", "Ratchet", "Length / clock" };
        static const char* const playRows[] = { "Humanize", "Dynamics", "Swing", "Velocity", "Note", "Channel", "Sample" };
        const int count = voiceTab_ == 0 ? 6 : voiceTab_ == 1 ? 7 : 0;
        if (voiceTab_ == 2)
        {
            const int voice = selectedPart_ < gristo::kNumVoices ? selectedPart_ : 0;
            g.setColour(voiceColours[voice]);
            g.setFont(juce::FontOptions(15.0f, juce::Font::bold));
            g.drawText(juce::String(gristo::voiceName(voice)) + " sound", px + 326, py + 48, 300, 20, juce::Justification::centredLeft);
            g.setColour(colours::dim);
            g.setFont(juce::FontOptions(11.5f));
            g.drawText("Pick another drum on the left. Right-click a knob to modulate it.", px + 326, py + 380, 470, 16, juce::Justification::centredLeft);
        }
        for (int r = 0; r < count; ++r)
        {
            const int y = voiceTab_ == 0 ? kVoiceRowY[r] : kPlayRowY[r];
            g.setColour(voiceTab_ == 0 && (r == 1 || r == 3) ? colours::random : colours::dim);
            g.drawText(voiceTab_ == 0 ? patternRows[r] : playRows[r], px + 318, y + 17, 66, 16, juce::Justification::centredLeft);
            if (r > 0)
            {
                g.setColour(colours::outline.withAlpha(0.35f));
                g.drawHorizontalLine(y - 1, static_cast<float>(px + 318), static_cast<float>(px + 804));
            }
        }
    }
    else if (page_ == kMasterPage)
    {
        drawPanel(g, { px, py, 330, 200 }, "Reverb");
        drawPanel(g, { px + 338, py, 430, 200 }, "Delay  -  its own return (Mixer page)");
        drawPanel(g, { px + 776, py, 296, 200 }, "Output");
        drawPanel(g, { px, py + 208, kPageW, kPageH - 208 }, "Beads  -  grains of the synths, gated by the drums");
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.5f));
        g.drawText("Gates", px + 760, py + 236 + 64, 56, 24, juce::Justification::centredLeft);
        g.drawText("Input", px + 760, py + 236 + 120, 56, 24, juce::Justification::centredLeft);
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.0f));
        g.drawFittedText("Separate outputs: Kit, Arp 1-3, Chords, Reverb, Beads, Rings and Delay each get their own plugin output.",
                         { px + 790, py + 160, 270, 34 }, juce::Justification::topLeft, 3);
    }
    else if (page_ == kCirclesPage)
    {
        drawPanel(g, { px, py, kPageW, kPageH }, "Circles");
        const int rx = px + 504;
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText("Steps", rx, py + 222, 50, 26, juce::Justification::centredLeft);
        g.drawText("Rate", rx + 552 - 182, py + 222, 40, 26, juce::Justification::centredLeft);
        g.setColour(voiceColours[selectedRing_]);
        g.drawText(gristo::voiceName(selectedRing_), rx + 130, py + 26, 200, 26, juce::Justification::centredLeft);
    }
    else if (page_ == kChartPage)
    {
        drawPanel(g, { px, py, kPageW, kPageH }, "Chord chart");
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.5f));
        g.drawFittedText("Hold a chord to hear it; double-click it, drag it onto a slot or press Add to keep it.  "
                         "Drag a slot's right edge to change its length (in quarter notes); right-click a slot for its length, Duplicate, Remove.",
                         px + 20, py + kPageH - 44, 790, 30, juce::Justification::centredLeft, 2);
    }
    else if (page_ == kMixerPage)
    {
        drawPanel(g, { px, py, kPageW, kPageH }, "Mixer");
        static const char* const names[kMixStrips] = { "Kit", "Arp 1", "Arp 2", "Arp 3", "Chords", "Rings", "Beads", "Delay", "Reverb" };
        const juce::Colour stripColours[kMixStrips] = { voiceColours[0], arpColours[0], arpColours[1], arpColours[2], colours::random,
                                                        colours::cool, colours::accent, colours::dim, colours::dim };
        for (int i = 0; i < kMixStrips; ++i)
        {
            const int x = px + kMixX0 + i * kMixColW;
            if (i == 6) // the returns
            {
                g.setColour(colours::dim.withAlpha(0.35f));
                g.drawVerticalLine(x - 4, static_cast<float>(py + 30), static_cast<float>(py + kPageH - 50));
            }
            g.setColour(stripColours[i]);
            g.fillRoundedRectangle(juce::Rectangle<float>(static_cast<float>(x + 8), static_cast<float>(py + 30), static_cast<float>(kMixColW - 16), 3.0f), 1.5f);
            g.setColour(colours::text);
            g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
            g.drawText(names[i], x, py + 36, kMixColW, 20, juce::Justification::centred);
        }
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.0f));
        const char* const rows[3] = { "Reverb", "Delay", "Beads" };
        const int rowY[3] = { py + 70, py + 130, py + 190 };
        for (int r = 0; r < 3; ++r)
            g.drawText(rows[r], px + 14, rowY[r], 60, 20, juce::Justification::centredLeft);
        g.setFont(theme::titleFont());
        g.setColour(colours::faint);
        g.drawText("SENDS", px + 14, py + 54, 60, 14, juce::Justification::centredLeft);
    }
    else if (page_ == kRingsPage)
    {
        drawPanel(g, { px, py, kPageW, kPageH }, "Rings  -  a resonator strummed by a part's notes, in the song's key");
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText("RESONATOR", px + 24, py + 104, 200, 16, juce::Justification::centredLeft);
        g.drawText("OUT", px + 660, py + 104, 200, 16, juce::Justification::centredLeft);
    }
    else
    {
        drawPanel(g, { px, py, kPageW, 292 }, {});
        drawPanel(g, { px, py + 300, kPageW, 200 }, "Sound");
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.5f));
        if (page_ == kChordsPage)
        {
            g.drawText("MIDI out", kBlockDx + 28, kModBottomY, 64, 22, juce::Justification::centredLeft);
            g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            g.drawText("RHYTHM", kBlockDx + 656, kModRowY + 34, 120, 14, juce::Justification::centredLeft);
            g.drawText("VOICING", kBlockDx + 656, kModRowY + 114, 120, 14, juce::Justification::centredLeft);
            g.setColour(colours::outline.withAlpha(0.5f));
            g.drawVerticalLine(kBlockDx + 644, static_cast<float>(kModRowY + 36), static_cast<float>(kModRowY + 196));
            g.drawHorizontalLine(kModBottomY - 6, static_cast<float>(kBlockDx + 24), static_cast<float>(kBlockDx + 976));
        }
        else
        {
            g.drawText("Triggers", kBlockDx + 204, kModRowY, 56, 26, juce::Justification::centredLeft);
            g.drawText("Velocity", kBlockDx + 764, kModRowY + 170, 56, 24, juce::Justification::centredLeft);
        }
        g.setColour(page_ == kChordsPage ? colours::random : arpColours[page_ - 1]);
        g.fillRoundedRectangle(juce::Rectangle<float>(static_cast<float>(px) + 6.0f, static_cast<float>(py) + 12.0f, 3.0f, 268.0f), 1.5f);
    }

    // Timeline
    if (page_ == kPlayPage)
    {
        drawPanel(g, { kPageX, kPlayTimelineY, kPageW, kHeight - kPlayTimelineY - 6 }, {});
        return;
    }
    drawPanel(g, { 8, kTimelineY, kWidth - 16, kHeight - kTimelineY - 6 }, {});
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText("ROUTING OF", kSlotX, kTimelineY + 8, 80, 24, juce::Justification::centredLeft);
    g.drawText("MIDI", 670, kTimelineY + 8, 30, 24, juce::Justification::centredLeft);
    g.setColour(sourceColour(selectedSource_));
    g.fillRoundedRectangle(juce::Rectangle<float>(static_cast<float>(kSlotX) - 8.0f, static_cast<float>(kSlotRowY[0]), 3.0f, 148.0f), 1.5f);
}

void GristoView::paintOverChildren(juce::Graphics& g)
{
    // Activity lights on the part strip.
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        const float a = activity_[static_cast<size_t>(part)];
        if (a < 0.02f)
            continue;
        g.setColour(juce::Colours::white.withAlpha(juce::jlimit(0.0f, 1.0f, a)));
        g.fillEllipse(86.0f, static_cast<float>(partRowY(part)) + 4.0f, 6.0f, 6.0f);
    }
}

std::vector<juce::Component*> GristoView::headerControls()
{
    return { &presetPrev_, &presetName_, &presetNext_, &presetSave_, &presetShare_, &keysButton_, &sizeButton_ };
}

std::vector<LaneHandle*> GristoView::laneHandles()
{
    std::vector<LaneHandle*> list { &laneHandle_ };
    for (auto& h : arpLaneHandles_)
        list.push_back(&h);
    for (auto& h : soundLaneHandles_)
        list.push_back(&h);
    return list;
}

void GristoView::armLane(int lane)
{
    armedLane_ = lane;
    armCatcher_.colour = laneColours[lane];
    armCatcher_.setBounds(getLocalBounds());
    armCatcher_.setVisible(true);
    armCatcher_.toFront(false);
    for (auto* h : laneHandles())
        h->setArmed(h->lane() == lane);
    helpTitle_ = "Route lane " + juce::String(lane + 1);
    helpText_ = "Tap a knob, a Velocity range or the map to route this lane there. Tap anywhere else to cancel.";
    repaint(586, 40, 694, 34);
    if (onHelpChanged)
        onHelpChanged();
    if (onArmChanged)
        onArmChanged();
}

void GristoView::disarmLane()
{
    armedLane_ = -1;
    armCatcher_.setVisible(false);
    for (auto* h : laneHandles())
        h->setArmed(false);
    if (onArmChanged)
        onArmChanged();
}

void GristoView::showBottomPage(int page)
{
    for (int pg = 0; pg <= kSoundsPage; ++pg)
        pageTabs_[pg].setToggleState(pg == page, juce::dontSendNotification);
    showPage(page);
}

void GristoView::resized()
{
    auto placeLabeled = [](Knob& k, juce::Rectangle<int> area) {
        k.label.setBounds(area.removeFromBottom(14));
        k.slider.setBounds(area);
    };
    // Top bar, row 1: presets and transport
    presetPrev_.setBounds(118, 8, 26, 28);
    presetName_.setBounds(146, 8, 170, 28);
    presetNext_.setBounds(318, 8, 26, 28);
    presetSave_.setBounds(348, 8, 48, 28);
    presetShare_.setBounds(400, 8, 52, 28);
    freeRun_.button.setBounds(466, 8, 64, 28);
    tempoBar_.setBounds(536, 8, 104, 28);
    levelBar_.setBounds(652, 8, 110, 28);
    kitOn_.button.setBounds(768, 8, 66, 28);
    undoButton_.setBounds(846, 8, 50, 28);
    redoButton_.setBounds(900, 8, 50, 28);
    diceAllButton_.setBounds(958, 8, 62, 28);
    editButton_.setBounds(1024, 8, 46, 28);
    midiButton_.setBounds(1074, 8, 46, 28);
    keysButton_.setBounds(1124, 8, 46, 28);
    sizeButton_.setBounds(1174, 8, 96, 28);
    // Row 2: scenes (the help line is painted to their right)
    for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
        sceneButtons_[i].setBounds(78 + i * 34, 45, 30, 26);
    chainButton_.setBounds(360, 45, 60, 26);
    chainBars_.setBounds(424, 45, 88, 26);
    abButtons_[0].setBounds(522, 45, 28, 26);
    abButtons_[1].setBounds(552, 45, 28, 26);

    // Part strip
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        const int y = partRowY(part);
        partSelect_[part].setBounds(18, y, 78, 32);
        partMute_[part].button.setBounds(100, y + 4, 24, 24);
        partSolo_[part].button.setBounds(126, y + 4, 24, 24);
        partLevel_[part].slider.setBounds(152, y, 36, 32);
    }
    partSelect_[gristo::kNumParts].setBounds(18, partRowY(gristo::kNumParts), 72, 28);
    partSelect_[kRingsPart].setBounds(93, partRowY(gristo::kNumParts), 46, 28);
    partSelect_[kMixerPart].setBounds(142, partRowY(gristo::kNumParts), 46, 28);
    for (int m = 0; m < gristo::kNumMacros; ++m)
        macros_[m].slider.setBounds(18 + (m % 4) * 44, kMacroY + (m / 4) * 38 - 4, 36, 32);

    const int px = kPageX, py = kPageY, gy0 = kPageY + 400;
    // Drums page: map
    mapPad_.setBounds(px + 12, py + 24, 276, 276);
    nodeLabel_.setBounds(px + 12, py + 304, 276, 18);
    for (int v = 0; v < gristo::kNumVoices; ++v)
        locks_[v]->setBounds(kVoiceX0 + v * kVoiceColW + kVoiceColW - 18, py + 22, 15, 15);
    // Circles mode: the rings in the map's place.
    patternMode_.box.setBounds(px + 196, py + 4, 92, 20);
    circleView_.setBounds(px + 12, py + 34, 276, 276);
    circlesButton_.setBounds(px + 12, py + 322, 276, 30);
    placeKnob(chaos_, { px + 12, py + 326, 92, 108 });
    placeKnob(mapRandom_, { px + 104, py + 338, 92, 92 });
    placeKnob(variation_, { px + 196, py + 326, 92, 108 });
    linear_.button.setBounds(px + 12, py + 452, 100, 28);
    auto placeDice = [this](int section, int x, int y) {
        diceButtons_[section].setBounds(x, y, 54, 28);
        keepButtons_[section].setBounds(x + 58, y, 54, 28);
    };
    placeDice(GristoProcessor::DicePattern, px + 172, py + 452);
    placeDice(GristoProcessor::DiceGroove, px + 952, gy0 + 8);
    placeDice(GristoProcessor::DiceKit, px + 952, py + 26);
    for (int a = 0; a < gristo::kNumArps; ++a)
    {
        placeDice(GristoProcessor::DiceArp1 + a, px + 24, py + 252);
        placeDice(GristoProcessor::DiceSound1 + a, px + 24, py + 392);
    }
    placeDice(GristoProcessor::DiceChords, px + 24, py + 252);
    placeDice(GristoProcessor::DiceSound4, px + 24, py + 392);

    voiceTabs_[0].setBounds(px + 308 + 76, py + 5, 70, 18);
    voiceTabs_[1].setBounds(px + 308 + 150, py + 5, 56, 18);
    voiceTabs_[2].setBounds(px + 308 + 210, py + 5, 60, 18);
    for (int i = 0; i < 10; ++i)
        placeKnob(drumSound_[i], { px + 322 + (i % 5) * 96, py + 78 + (i / 5) * 132, 90, 118 });
    drumBodyType_.label.setBounds(px + 456, py + 46, 36, 22);
    drumBodyType_.box.setBounds(px + 492, py + 44, 100, 26);
    drumEngine_.label.setBounds(px + 602, py + 46, 46, 22);
    drumEngine_.box.setBounds(px + 648, py + 44, 144, 26);
    drumCondition_.label.setBounds(px + 326, py + 348, 44, 26);
    drumCondition_.box.setBounds(px + 372, py + 348, 150, 26);
    drumFilter_.label.setBounds(px + 540, py + 348, 40, 26);
    drumFilter_.box.setBounds(px + 582, py + 348, 112, 26);
    drumCutoff_.slider.setBounds(px + 702, py + 345, 40, 32);
    drumCutoff_.label.setBounds(px + 744, py + 348, 50, 26);
    // Voices matrix: one column per voice, one row per parameter
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        const int x = kVoiceX0 + v * kVoiceColW;
        // Pattern tab
        Knob* pattern[] = { &fills_[v], &fillRandoms_[v], &probabilities_[v], &probabilityRandoms_[v], &voiceRatchet_[v] };
        for (int r = 0; r < 5; ++r)
            pattern[r]->slider.setBounds(x + 2, kVoiceRowY[r] + 3, kVoiceColW - 4, kVoiceRowH);
        voiceLengths_[v]->setBounds(x + 3, kVoiceRowY[5] + 13, 36, 24);
        voiceDivides_[v]->setBounds(x + 41, kVoiceRowY[5] + 13, 26, 24);
        // Play tab
        Knob* play[] = { &voiceHumanize_[v], &voiceDynamics_[v], &voiceSwing_[v] };
        for (int r = 0; r < 3; ++r)
            play[r]->slider.setBounds(x + 2, kPlayRowY[r] + 3, kVoiceColW - 4, kVoiceRowH);
        velocityRanges_[v]->setBounds(x + 3, kPlayRowY[3] + 13, kVoiceColW - 6, 24);
        notes_[v]->setBounds(x + 3, kPlayRowY[4] + 14, kVoiceColW - 6, 22);
        channels_[v]->setBounds(x + 10, kPlayRowY[5] + 14, kVoiceColW - 20, 22);
        sampleButtons_[v].setBounds(x + 3, kPlayRowY[6] + 14, kVoiceColW - 6, 22);
    }

    // Kit
    soundKit_.box.setBounds(px + 832, py + 26, 114, 28);
    {
        Knob* kitKnobs[] = { &kitTune_, &kitDecay_, &kitTone_, &kitDrive_, &kitReverb_, &kitDelay_ };
        for (int i = 0; i < 6; ++i)
            placeLabeled(*kitKnobs[i], { px + 838 + (i % 2) * 112, py + 66 + (i / 2) * 106, 104, 96 });
    }

    // Groove
    const int gy = py + 400;
    timing_.label.setBounds(px + 320, gy + 6, 100, 14);
    timing_.box.setBounds(px + 320, gy + 20, 104, 24);
    feeling_.label.setBounds(px + 320, gy + 50, 100, 14);
    feeling_.box.setBounds(px + 320, gy + 64, 104, 24);
    placeKnob(shuffle_, { px + 440, gy + 2, 84, 96 });
    placeKnob(shuffleRandom_, { px + 522, gy + 14, 64, 82 });
    placeKnob(feelMs_, { px + 600, gy + 2, 84, 96 });
    placeKnob(feelRandom_, { px + 682, gy + 14, 64, 82 });
    placeKnob(humanize_, { px + 770, gy + 2, 84, 96 });
    placeKnob(dynamics_, { px + 860, gy + 2, 84, 96 });
    lock_.button.setBounds(px + 952, gy + 56, 112, 28);

    // Master page
    // Reverb
    placeLabeled(fxSize_, { px + 16, py + 40, 110, 130 });
    placeLabeled(fxShimmer_, { px + 120, py + 40, 110, 130 });
    reverbNote_.setBounds(px + 230, py + 56, 96, 80);
    // Delay
    fxTime_.label.setBounds(px + 356, py + 40, 90, 14);
    fxTime_.box.setBounds(px + 356, py + 56, 104, 28);
    delayType_.label.setBounds(px + 356, py + 96, 90, 14);
    delayType_.box.setBounds(px + 356, py + 112, 104, 28);
    delayPing_.button.setBounds(px + 356, py + 152, 104, 26);
    placeLabeled(fxFeedback_, { px + 470, py + 40, 110, 130 });
    placeLabeled(delayAge_, { px + 588, py + 40, 110, 130 });
    // Output
    separateOuts_.button.setBounds(px + 790, py + 30, 170, 28);
    placeLabeled(alive_, { px + 786, py + 64, 90, 92 });
    placeKnob(noteLength_, { px + 970, py + 30, 90, 110 });
    // Mixer page
    for (int i = 0; i < kMixStrips; ++i)
    {
        auto& strip = mixStrips_[static_cast<size_t>(i)];
        const int x = px + kMixX0 + i * kMixColW;
        const int cx = x + kMixColW / 2;
        placeSmallKnob(strip.reverb, cx - 22, py + 64);
        placeSmallKnob(strip.delay, cx - 22, py + 124);
        placeSmallKnob(strip.beads, cx - 22, py + 184);
        strip.pre.button.setBounds(cx - 20, py + 232, 40, 20);
        placeKnob(strip.level, { x + 10, py + 262, kMixColW - 20, 110 });
        strip.mute.button.setBounds(cx - 27, py + 384, 26, 26);
        strip.solo.button.setBounds(cx + 1, py + 384, 26, 26);
        if (!strip.hasSolo)
            strip.mute.button.setBounds(cx - 13, py + 384, 26, 26);
    }
    mixerNote_.setBounds(px + 16, py + kPageH - 44, kPageW - 32, 36);
    // Rings page
    {
        const int ry = py + 34;
        ringsOn_.button.setBounds(px + 24, ry + 18, 56, 28);
        Choice* choices[] = { &ringsSource_, &ringsModel_, &ringsPoly_, &ringsExciter_ };
        const int cx[] = { 96, 232, 448, 584 }, cw[] = { 120, 200, 120, 150 };
        for (int i = 0; i < 4; ++i)
        {
            choices[i]->label.setBounds(px + cx[i], ry, cw[i], 16);
            choices[i]->box.setBounds(px + cx[i], ry + 18, cw[i], 28);
        }
        if (ringsOctave_ != nullptr)
            ringsOctave_->setBounds(px + 750, ry + 20, 110, 24);
        for (int i = 0; i < 4; ++i)
            placeLabeled(ringsKnobs_[i], { px + 24 + i * 150, py + 128, 140, 170 });
        for (int i = 0; i < 4; ++i)
            placeLabeled(ringsMix_[i], { px + 660 + i * 100, py + 140, 96, 130 });
        ringsNote_.setBounds(px + 24, py + 320, kPageW - 48, 150);
    }
    // Beads, under the effects
    {
        const int by = py + 236;
        for (int i = 0; i < 8; ++i)
            placeKnob(beadsKnobs_[i], { px + 16 + i * 88 + (i >= 5 ? 16 : 0), by, 84, 104 });
        for (int i = 0; i < 4; ++i)
            placeKnob(beadsRandom_[i], { px + 16 + (i + 1) * 88 + 12, by + 112, 60, 74 });
        const int rx = px + 760;
        beadsQuality_.label.setBounds(rx, by - 4, 70, 16);
        beadsQuality_.box.setBounds(rx, by + 12, 140, 26);
        beadsFreeze_.button.setBounds(rx + 150, by + 12, 70, 26);
        beadsMusical_.button.setBounds(rx + 226, by + 12, 74, 26);
        for (int v = 0; v < gristo::kNumVoices; ++v)
            beadsGates_[v].button.setBounds(rx + 58 + v * 40, by + 64, 38, 24);
        for (int s = 0; s < gristo::sound::kNumSynths; ++s)
            placeSmallKnob(beadsSends_[s], rx + 58 + s * 52, by + 116);
    }

    // Synth of the shown arp / the chords
    for (int s = 0; s < gristo::sound::kNumSynths; ++s)
    {
        auto& row = synthRows_[s];
        row.sound.setBounds(px + 24, py + 352, 190, 30);
        if (row.octave != nullptr)
            row.octave->setBounds(px + 24, py + 432, 110, 24);
        row.bodyType.box.setBounds(px + 138, py + 432, 86, 24);
        row.bodyTune.slider.setBounds(px + 142, py + 388, 38, 28);
        row.bodyTune.label.setBounds(px + 136, py + 415, 50, 12);
        row.bodyDecay.slider.setBounds(px + 186, py + 388, 38, 28);
        row.bodyDecay.label.setBounds(px + 180, py + 415, 50, 12);
        // Two rows: the macros (and the sends), then the sound's own controls.
        Knob* knobs[] = { &row.cutoff, &row.resonance, &row.env, &row.attack, &row.release, &row.glide, &row.level, &row.body, &row.reverb, &row.delay, &row.duck };
        for (int i = 0; i < 11; ++i)
            placeLabeled(*knobs[i], { px + 240 + i * 74 + (i >= 8 ? 14 : 0), py + 318, 68, 80 });
        for (int k = 0; k < gristo::sound::kSynthToneKnobs; ++k)
            placeLabeled(row.tone[k], { px + 240 + k * 74, py + 410, 68, 80 });
        row.filter.label.setBounds(px + 848, py + 414, 200, 14);
        row.filter.box.setBounds(px + 848, py + 430, 200, 24);
        row.algo.label.setBounds(px + 848, py + 456, 200, 14);
        row.algo.box.setBounds(px + 848, py + 470, 200, 24);
    }

    // Timeline: lanes, the pattern, routing
    const int ty = kTimelineY + 8;
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        laneTabs_[lane].setBounds(20 + lane * 60, ty, 56, 24);
    laneHandle_.setBounds(262, ty, 120, 24);
    laneLength_.setBounds(388, ty, 78, 24);
    laneWave_.setBounds(470, ty, 112, 24);
    shapesButton_.setBounds(586, ty, 66, 24); // Drawn: shapes; LFO: its rate
    laneRate_.setBounds(586, ty, 76, 24);
    dragBars_.setBounds(702, ty, 76, 24);
    dragPart_.setBounds(782, ty, 96, 24);
    dragAll_.setBounds(882, ty, 78, 24);
    timelineView_.setBounds(20, ty + 30, 940, 90);
    laneEditor_.setBounds(20 + TimelineView::kLabelWidth, ty + 124, 940 - TimelineView::kLabelWidth, 58); // same time axis
    sourceBox_.setBounds(kSlotX + 84, kTimelineY + 8, 120, 24);
    for (int s = 0; s < gristo::kModSlotsPerLane; ++s)
    {
        slots_[s].target.setBounds(kSlotX, kSlotRowY[s], 190, 28);
        slots_[s].amount.setBounds(kSlotX + 196, kSlotRowY[s], 98, 28);
    }

    // Arp and chord blocks (their own coordinates, then moved into the page)
    arpOn_.button.setBounds(28, kModRowY, 56, 26);
    arpMode_.box.setBounds(92, kModRowY, 104, 26);
    for (int v = 0; v < gristo::kNumVoices; ++v)
        arpTriggers_[v].button.setBounds(262 + v * 40, kModRowY, 38, 26);
    arpReset_.box.setBounds(510, kModRowY, 86, 26);
    arpLatch_.button.setBounds(604, kModRowY, 60, 26);
    arpDivide_.label.setBounds(256, kModRowY + 170, 54, 24);
    arpDivide_.box.setBounds(310, kModRowY + 170, 132, 24);
    arpTrigMute_.box.setBounds(448, kModRowY + 170, 140, 24);
    arpFollow_.button.setBounds(670, kModRowY, 76, 26);
    if (arpChannel_ != nullptr)
        arpChannel_->setBounds(24, kModBottomY - 2, 92, 22);
    const int y1 = kModRowY + 38;
    arpOrder_.label.setBounds(28, y1, 104, 16);
    arpOrder_.box.setBounds(28, y1 + 18, 104, 26);
    arpScale_.label.setBounds(28, y1 + 50, 104, 16);
    arpScale_.box.setBounds(28, y1 + 68, 104, 26);
    arpRootLabel_.setBounds(140, y1, 96, 16);
    if (arpRoot_ != nullptr)
        arpRoot_->setBounds(140, y1 + 18, 96, 26);
    arpShiftLabel_.setBounds(0, 0, 0, 0); // the shift lives on the MIDI out row now
    if (arpShift_ != nullptr)
        arpShift_->setBounds(122, kModBottomY - 2, 100, 22);
    arpOutLabel_.setBounds(228, kModBottomY - 2, 586, 22);
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        arpLaneHandles_[lane].setBounds(820 + lane * 38, kModBottomY - 1, 36, 20);
    {
        Knob* knobs[] = { &arpOctaves_, &arpGate_, &arpLength_, &arpDensity_, &arpAccent_, &arpSlide_, &arpMutate_, &arpProb_ };
        for (int i = 0; i < 8; ++i)
            placeKnob(*knobs[i], { 244 + i * 56, y1, 56, 100 });
    }
    arpNew_.setBounds(700, y1 + 2, 56, 26);
    placeKnob(arpProbRandom_, { 700, y1 + 34, 56, 66 });
    arpView_.setBounds(764, kModRowY, 208, 162);
    if (arpVelocity_ != nullptr)
        arpVelocity_->setBounds(820, kModRowY + 170, 152, 24);
    // Chords page: the harmony on the left (the map, the progression under it), how the
    // chords are played on the right (Rhythm, Voicing), the MIDI out along the bottom.
    {
        const int y = kModRowY;
        chordOn_.button.setBounds(28, y, 48, 26);
        chordKey_.box.setBounds(82, y, 58, 26);
        chordMinor_.box.setBounds(146, y, 84, 26);
        chordMode_.box.setBounds(236, y, 112, 26);
        // The mode's own controls (only the ones that apply show).
        wanderBar_.setBounds(358, y, 118, 26);
        chordRate_.box.setBounds(482, y, 84, 26);
        chordPhrase_.box.setBounds(572, y, 84, 26);
        catchButton_.setBounds(662, y, 74, 26);
        chordReset_.box.setBounds(448, y, 150, 26); // Progression: beside the chord length
        chordNowLabel_.setBounds(744, y, 150, 26);
        chartButton_.setBounds(900, y, 76, 26);
        harmonyPad_.setBounds(24, y + 34, 608, 124);
        progression_.setBounds(22, y + 164, 470, 30);
        addChord_.setBounds(498, y + 164, 70, 30);
        clearProgression_.setBounds(574, y + 164, 58, 30);
        useWalk_.setBounds(498, y + 164, 134, 30);
        // Rhythm
        const int rx = 656;
        chordPlay_.box.setBounds(rx, y + 52, 92, 24);
        chordPush_.box.setBounds(rx + 98, y + 52, 108, 24);
        chordRestrike_.box.setBounds(rx + 212, y + 52, 108, 24);
        chordStabEvery_.box.setBounds(rx + 98, y + 52, 108, 24);
        placeSmallKnob(chordStabChance_, rx + 222, y + 42);
        placeSmallKnob(chordGate_, rx + 274, y + 42);
        for (int v = 0; v < gristo::kNumVoices; ++v)
            chordStabs_[v].button.setBounds(rx + v * 35, y + 84, 33, 22);
        chordStabMute_.box.setBounds(rx + 214, y + 84, 106, 22);
        // Voicing
        chordVoicing_.box.setBounds(rx, y + 132, 140, 24);
        chordOctave_.box.setBounds(rx + 146, y + 132, 62, 24);
        chordStrumDir_.box.setBounds(rx + 214, y + 132, 106, 24);
        placeSmallKnob(chordStrum_, rx + 6, y + 160);
        placeSmallKnob(chordChance_, rx + 66, y + 160);
        // MIDI out
        if (chordVelocity_ != nullptr)
            chordVelocity_->setBounds(96, kModBottomY, 150, 22);
        if (chordChannel_ != nullptr)
            chordChannel_->setBounds(254, kModBottomY, 90, 22);
        if (chordShift_ != nullptr)
            chordShift_->setBounds(350, kModBottomY, 100, 22);
        chordOutLabel_.setBounds(458, kModBottomY, 518, 22);
    }
    for (auto* c : arpPageComponents())
        if (c != nullptr)
            c->setBounds(c->getBounds().translated(kBlockDx, 0));
    arpView_.setBounds(arpView_.getBounds().withRight(kPageX + kPageW - 12)); // the note view takes the spare width
    for (auto* c : chordPageComponents())
        if (c != nullptr)
            c->setBounds(c->getBounds().translated(kBlockDx, 0));

    if (page_ == kPlayPage)
    {
        // Rhythm: the map with the choices that shape it most.
        mapPad_.setBounds(px + 12, py + 26, 392, kPadPanelH - 56);
        nodeLabel_.setBounds(px + 12, py + kPadPanelH - 26, 392, 18);
        circleView_.setBounds(px + 12, py + 26, 392, kPadPanelH - 56);
        circlesButton_.setBounds(px + 414, py + 266, 106, 26);
        patternMode_.box.setBounds(px + 414, py + 230, 106, 26);
        soundKit_.box.setBounds(px + 414, py + 44, 106, 26);
        timing_.label.setBounds(px + 414, py + 80, 106, 14);
        timing_.box.setBounds(px + 414, py + 96, 106, 26);
        feeling_.label.setBounds(px + 414, py + 132, 106, 14);
        feeling_.box.setBounds(px + 414, py + 148, 106, 26);
        linear_.button.setBounds(px + 414, py + 190, 106, 28);
        // Harmony: the map, Wander and Catch.
        harmonyPad_.setBounds(px + 552, py + 26, 400, kPadPanelH - 90);
        progression_.setBounds(px + 550, py + kPadPanelH - 60, 226, 26);
        useWalk_.setBounds(px + 780, py + kPadPanelH - 60, 62, 26);
        clearProgression_.setBounds(px + 845, py + kPadPanelH - 60, 50, 26);
        chartButton_.setBounds(px + 898, py + kPadPanelH - 60, 54, 26);
        chordNowLabel_.setBounds(px + 552, py + kPadPanelH - 26, 400, 18);
        chordOn_.button.setBounds(px + 962, py + 26, 98, 28);
        chordKey_.box.setBounds(px + 962, py + 78, 98, 26);
        chordMinor_.box.setBounds(px + 962, py + 110, 98, 26);
        placeKnob(chordWander_, { px + 962, py + 146, 98, 104 });
        catchButton_.setBounds(px + 962, py + 252, 98, 30);
        chordMode_.box.setBounds(px + 962, py + 302, 98, 26);
        // The big knobs
        const int ky = py + kPadPanelH + 14;
        Knob* big[] = { &busy_, &loose_, &wild_, &dirt_, &space_ };
        for (int i = 0; i < 5; ++i)
            placeKnob(*big[i], { px + 8 + i * kKnobSlotW + (kKnobSlotW - 112) / 2 - (i == 3 ? 30 : 0), ky, 112, kKnobPanelH - 30 });
        grit_.box.setBounds(px + 8 + 3 * kKnobSlotW + 98, ky + 44, 76, 26);
        mutateAmount_.setBounds(px + 8 + 5 * kKnobSlotW, ky + 44, kKnobSlotW - 24, 26);
        timelineView_.setBounds(kPageX + 10, kPlayTimelineY + 8, kPageW - 20, kHeight - kPlayTimelineY - 22);
    }
    if (page_ == kChartPage)
    {
        // The chord chart: the map and the progression big, the harmony settings beside them.
        harmonyPad_.setBounds(px + 20, py + 36, 600, 356);
        styleBox_.setBounds(px + 632, py + 36, 178, 28);
        styleList_.setBounds(px + 632, py + 70, 178, 322);
        progression_.setBounds(px + 18, py + 402, 792, 50);
        const int rx = px + 822, rw = 230, half = (rw - 6) / 2;
        addChord_.setBounds(rx, py + 36, rw, 46);
        chordOn_.button.setBounds(rx, py + 96, 56, 28);
        chordKey_.box.setBounds(rx + 62, py + 96, 70, 28);
        chordMinor_.box.setBounds(rx + 138, py + 96, rw - 138, 28);
        chordMode_.box.setBounds(rx, py + 132, rw, 28);
        chordRate_.box.setBounds(rx, py + 168, half, 28);
        chordPlay_.box.setBounds(rx + half + 6, py + 168, half, 28);
        chordReset_.box.setBounds(rx, py + 204, rw, 28);
        chordVoicing_.box.setBounds(rx, py + 240, rw, 28);
        useWalk_.setBounds(rx, py + 286, half, 30);
        clearProgression_.setBounds(rx + half + 6, py + 286, half, 30);
        backFromChart_.setBounds(rx, py + 422, rw, 30);
    }
    if (page_ == kCirclesPage)
    {
        // The rings big on the left; on the right the list of rings, then the selected
        // ring: its length and rate, its steps in a line, and its tools.
        circleView_.setBounds(px + 16, py + 30, 464, 464);
        const int rx = px + 504, rw = 552;
        patternMode_.box.setBounds(rx, py + 26, 120, 26);
        backFromCircles_.setBounds(rx + rw - 90, py + 26, 90, 26);
        ringList_.setBounds(rx, py + 60, rw, 150);
        stepsChips_.setBounds(rx + 52, py + 222, 280, 26);
        for (int v = 0; v < gristo::kNumVoices; ++v)
            ringLength_[v]->setBounds(rx + 336, py + 222, 64, 26);
        rateChips_.setBounds(rx + rw - 140 - 0, py + 222, 140, 26);
        for (int i = 0; i < 4; ++i)
            circleEdit_[i].setBounds(rx + i * (rw / 4), py + 258, rw / 4 - 4, 26);
        stepLane_.setBounds(rx, py + 290, rw, 120);
        euclidHits_.setBounds(rx, py + 420, 150, 28);
        ringTools_[0].setBounds(rx + 158, py + 420, 74, 28);
        ringTools_[1].setBounds(rx + 236, py + 420, 74, 28);
        ringTools_[2].setBounds(rx + 318, py + 420, 74, 28);
        ringTools_[3].setBounds(rx + 396, py + 420, 74, 28);
        ringTools_[4].setBounds(rx + 474, py + 420, rw - 474, 28);
        ringTools_[5].setBounds(rx, py + 456, 150, 28);
        ringTools_[6].setBounds(rx + 158, py + 456, 152, 28);
    }
}

// ---------------------------------------------------------------------------------
// Editor: hosts the view and scales it

GristoEditor::GristoEditor(GristoProcessor& proc)
    : AudioProcessorEditor(proc), processor_(proc), view_(proc),
      keyboard_(proc.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    addAndMakeVisible(view_);
    view_.onScaleChosen = [this](float s) {
        processor_.uiScale.store(s);
        applyScale(s);
    };
    view_.onKeysToggled = [this] {
        if (kIsMobile)
            resized();
        else
            applyScale(scale_);
    };

    keyboard_.setAvailableRange(24, 96);
    keyboard_.setLowestVisibleKey(36);
    keyboard_.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour(0xffe9e4d8));
    keyboard_.setColour(juce::MidiKeyboardComponent::blackNoteColourId, colours::panel);
    keyboard_.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, colours::accent.withAlpha(0.7f));
    keyboard_.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, colours::accent.withAlpha(0.25f));
    keyboard_.setColour(juce::MidiKeyboardComponent::keySeparatorLineColourId, colours::outline);
    keyboard_.setWantsKeyboardFocus(false);
    addChildComponent(keyboard_);
    addChildComponent(scrollBar_);
    scrollBar_.addListener(this);
    view_.onSettingsRequested = [this] { showSettings(); };

    if (kIsMobile)
    {
        // The standalone window resizes us to the screen; the view scales to fit.
        setSize(GristoView::kWidth, GristoView::kHeight);
        return;
    }
    float scale = processor_.uiScale.load();
    if (scale <= 0.0f)
    {
        // First open: the largest size that fits the screen (but not above 100 %).
        scale = 1.0f;
        if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const float fit = std::min((static_cast<float>(display->userArea.getHeight()) - 90.0f) / static_cast<float>(GristoView::kHeight),
                                       (static_cast<float>(display->userArea.getWidth()) - 20.0f) / static_cast<float>(GristoView::kWidth));
            scale = kScales[0];
            for (float sc : kScales)
                if (sc <= std::min(1.0f, fit))
                    scale = sc;
        }
    }
    applyScale(scale);
}

GristoEditor::~GristoEditor()
{
    scrollBar_.removeListener(this);
}

int GristoEditor::keysHeight() const
{
    if (!processor_.showKeys.load())
        return 0;
    return kIsMobile ? 96 : juce::roundToInt(84.0f * scale_);
}

void GristoEditor::applyScale(float scale)
{
    scale_ = scale;
    view_.setScaleLabel(scale);
    setSize(juce::roundToInt(GristoView::kWidth * scale), juce::roundToInt(GristoView::kHeight * scale) + keysHeight());
    resized();
}

void GristoEditor::paint(juce::Graphics& g) { g.fillAll(colours::background); }

void GristoEditor::resized()
{
    const int keys = keysHeight();
    keyboard_.setVisible(keys > 0);
    auto area = getLocalBounds();
    if (keys > 0)
    {
        auto strip = area.removeFromBottom(keys).reduced(4, 2);
        keyboard_.setBounds(strip);
        // Four octaves across the strip.
        keyboard_.setKeyWidth(static_cast<float>(strip.getWidth()) / 29.0f);
    }
    if (settings_ != nullptr)
        settings_->setBounds(getLocalBounds());
    if (kIsMobile) // fit the whole view on the screen
        scale_ = std::min(static_cast<float>(area.getWidth()) / static_cast<float>(GristoView::kWidth),
                          static_cast<float>(area.getHeight()) / static_cast<float>(GristoView::kHeight));
    viewArea_ = area;
    updateViewTransform();
}

void GristoEditor::mouseEnter(const juce::MouseEvent& e)
{
    view_.showHelp(e.originalComponent);
}

namespace {
// Full-screen audio / MIDI settings with a big Done button (on mobile the standalone's
// own dialog has no way to close).
class SettingsOverlay : public juce::Component
{
public:
    SettingsOverlay(juce::AudioDeviceManager& manager, std::function<void()> onDone)
        : selector_(manager, 0, 0, 1, 2, true, false, true, false), done_("Done")
    {
        addAndMakeVisible(selector_);
        addAndMakeVisible(done_);
        done_.setColour(juce::TextButton::buttonColourId, theme::colours::accent);
        done_.setColour(juce::TextButton::textColourOffId, theme::colours::background);
        done_.onClick = std::move(onDone);
        title_.setText("Audio / MIDI settings", juce::dontSendNotification);
        title_.setFont(juce::FontOptions(18.0f, juce::Font::bold));
        title_.setColour(juce::Label::textColourId, theme::colours::text);
        addAndMakeVisible(title_);
    }
    void paint(juce::Graphics& g) override { g.fillAll(theme::colours::background.withAlpha(0.97f)); }
    void resized() override
    {
        auto r = getLocalBounds().reduced(16);
        auto top = r.removeFromTop(48);
        done_.setBounds(top.removeFromRight(140).reduced(0, 2));
        title_.setBounds(top);
        r.removeFromTop(8);
        selector_.setBounds(r.withWidth(std::min(r.getWidth(), 640)).withX(r.getCentreX() - std::min(r.getWidth(), 640) / 2));
    }

private:
    juce::AudioDeviceSelectorComponent selector_;
    juce::TextButton done_;
    juce::Label title_;
};
} // namespace

void GristoEditor::showSettings()
{
    auto* holder = juce::StandalonePluginHolder::getInstance();
    if (holder == nullptr)
        return;
    juce::Component::SafePointer<GristoEditor> safe(this);
    settings_ = std::make_unique<SettingsOverlay>(holder->deviceManager, [safe] {
        if (safe == nullptr)
            return;
        if (auto* h = juce::StandalonePluginHolder::getInstance())
            h->saveAudioDeviceState();
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr)
                safe->settings_.reset();
        });
    });
    addAndMakeVisible(*settings_);
    settings_->setBounds(getLocalBounds());
}

void GristoEditor::scrollBarMoved(juce::ScrollBar*, double newRangeStart)
{
    scrollY_ = newRangeStart;
    updateViewTransform();
}

void GristoEditor::updateViewTransform()
{
    const float x = static_cast<float>(viewArea_.getX())
                    + std::max(0.0f, (static_cast<float>(viewArea_.getWidth()) - GristoView::kWidth * scale_) * 0.5f);
    const float y = std::max(0.0f, (static_cast<float>(viewArea_.getHeight()) - GristoView::kHeight * scale_) * 0.5f);
    view_.setTransform(juce::AffineTransform::scale(scale_).translated(x, y - static_cast<float>(scrollY_ * scale_)));
}
