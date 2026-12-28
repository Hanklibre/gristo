#include "PluginEditor.h"
#include "gristo/ChordStyles.h"

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "EditorLayout.h"

// ---------------------------------------------------------------------------------
// View

GristoView::GristoView(GristoProcessor& proc)
    : processor_(proc), digitone_(proc.isDigitoneEdition()), mapPad_(proc.state, previewEngine_.map()), timelineView_(proc), harmonyPad_(proc.state), arpView_(proc), laneEditor_(proc), lfoView_(proc)
{
    setLookAndFeel(&lookAndFeel_.get());

    addAndMakeVisible(mapPad_);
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
    setHelp(keysButton_, "Keys", "Shows a keyboard, for when there is no MIDI keyboard. With the chords Played by Keys, the white keys from C1 pick the chord (the seven around home, the next octave one row richer), also while stopped; other keys play into the arps (Arp mode).");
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
        sampleButtons_[v].onClick = [this, v] { showSampleMenu(v); };
        addAndMakeVisible(sampleButtons_[v]);
        setHelp(sampleButtons_[v], juce::String(gristo::voiceName(v)) + " sample",
                "Load your own one-shot for this drum instead of the kit's sound. Kit Tune, Decay (below 50% = shorter) and level still apply.");
    }
    for (int t = 0; t < 5; ++t)
    {
        static const char* const tabNames[5] = { "Pattern", "Feel", "Sound", "Pads", "Shape" };
        voiceTabs_[t].setButtonText(tabNames[t]);
        voiceTabs_[t].setClickingTogglesState(false);
        voiceTabs_[t].setColour(juce::TextButton::buttonOnColourId, colours::accent);
        voiceTabs_[t].onClick = [this, t] { showVoiceTab(t); };
        addAndMakeVisible(voiceTabs_[t]);
    }
    setHelp(voiceTabs_[0], "Pattern", "What each drum plays: how many notes, how likely, ratchets and its loop length.");
    setHelp(voiceTabs_[1], "Feel", "How each drum is played and sent: its share of the humanize, dynamics and swing, its velocity range, MIDI note and channel, your own sample.");
    setHelp(voiceTabs_[2], "Sound", "The sound of the drum selected on the left: tune, decay, tone, punch, noise, drive, pan and its resonant Body.");
    setHelp(voiceTabs_[3], "Pads", "Finger drumming: play the drums from a pad controller or on screen, record what you play into the loop, note repeat.");
    setHelp(voiceTabs_[kShapeTab], "Shape", "What happens to the selected drum after its engine: its filter and sweep, attack, velocity, crush, "
                                            "a second engine layered with it, and how much it gives way to the rest of the mix (Yield).");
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
                                           "808 / 909 hats, a cymbal, tom, cowbell, shaker, bell, an FM drum, marimba, conga, rimshot, a zap, "
                                           "a game console's drum, tabla or a finger snap. Kit's own: whatever the kit uses here.");
        setupChoice(drumFilter_, p::voiceId(p::drumFilter, 0), "Filter");
        setupChoice(drumBodyType_, p::voiceId(p::drumBodyType, 0), "Body");
        setHelp(drumBodyType_.box, "Body type", "What the Body is made of. Shell: a drum's membrane and wooden shell. Box: a cajon-like box, a low air thump under dull panels. "
                                                "Metal: a struck plate, inharmonic and long. Tube: a tuned pipe (harmonic). The bodies of the kit also ring a little with each other.");
        setHelp(drumFilter_.box, "Filter", "This drum's own filter, after its engine: low-, band- or high-pass. Off: Cutoff, Resonance and Env do nothing.");
        const char* const shapeNames[10] = { "Cutoff", "Resonance", "Filter Env", "Attack", "Velocity",
                                             "Layer Level", "Layer Tune", "Layer Decay", "Crush", "Yield" };
        const char* const shapeHelp[10] = {
            "Where this drum's filter sits, from 40 Hz to 18 kHz (pick the filter type above).",
            "The filter's peak: gentle at the left, ringing and whistling to the right.",
            "Sweeps the cutoff with each hit: to the right it starts above and falls (a zap, a wah), to the left it starts below and opens.",
            "Softens the start: from the engine's own click (left) to a fade-in of 50 ms (a swell, a brushed hit).",
            "How much the hit's velocity counts. Left: every hit full. Middle: as played. Right: soft hits softer still.",
            "How loud the Layer is: the middle is as loud as that engine would be on its own.",
            "Pitch of the Layer, in semitones, on top of this drum's Tune. A sub an octave under the kick: -12.",
            "Length of the Layer. The middle is the engine's own.",
            "Fewer samples and fewer bits, for this drum alone: from a little grain to a game console.",
            "How much this drum gives way, band by band, to the rest of the mix (and the other drums): the middle is the Kit's Yield on the mixer, "
            "left less, right more. A snare turned up here steps out of the kick's way." };
        const juce::String shapeIds[10] = { p::drumCutoff, p::drumResonance, p::drumFilterEnv, p::drumAttack, p::drumVelocity,
                                            p::drumLayerLevel, p::drumLayerTune, p::drumLayerDecay, p::drumCrush, p::drumYield };
        for (int i = 0; i < 10; ++i)
        {
            setupKnob(drumShape_[i], p::voiceId(shapeIds[i], 0), shapeNames[i]);
            setHelp(drumShape_[i], shapeNames[i], shapeHelp[i]);
        }
        setupChoice(drumLayer_, p::voiceId(p::drumLayer, 0), "Layer");
        setHelp(drumLayer_.box, "Layer", "A second engine struck with this drum and shaped with it: a clap on the snare, a sub or a click on the kick, "
                                         "a rim on the tom. Off: none.");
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
    setupToggle(kitOn_, digitone_ ? p::clockOut : p::kitOn, digitone_ ? "Clock" : "Built-in");
    setupToggle(freeRun_, p::freeRun, "Play");
    freeRun_.button.getProperties().set("kind", "play");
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
        juce::Component::SafePointer<GristoView> safe(this);
        LaneEditor::shapeMenu().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&shapesButton_),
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
        fillTargetMenu(slot.target);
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
    if (digitone_)
        setHelp(kitOn_.button, "MIDI clock", "Play sends Start, the clock and Stop, so the Digitone's sequencer, LFOs and delays follow Gristo's tempo.");
    else
        setHelp(kitOn_.button, "Built-in sounds", "Gristo's own drums and synths. Turn off when only your own instruments should play (the MIDI still goes out).");
    setHelp(freeRun_.button, "Play", "Plays at Gristo's own Tempo while the DAW is stopped, or in the app.  (Space in the app)");
    setHelp(noteLength_, "Note Length", "Length of the MIDI notes, in beats.");
    setHelp(laneHandle_, "Assign lane", "Drag onto a knob (Fill, Probability, Chaos, Shuffle, Flam ms, Humanize), a Velocity range or the map to route this lane there. Or tap it, then tap the knob.");
    setHelp(laneEditor_, "Lane curve", "Draw the modulation curve, one value per 16th. Right-click for shapes. The bright column is the current step.");
    setHelp(laneLength_, "Lane length", "How many bars the lane's curve spans before it loops.");
    setHelp(shapesButton_, "Shapes", "Fill the lane with a ready-made pattern: basic curves, rhythms (gates, tresillo, clave, accents), movement "
                                     "(a sidechain pump, decays, stairs, a bouncing ball), builds over 2 or 4 bars (a riser, a build into the next 1, a swell) "
                                     "or musical randomness. Also on a right-click in the lane.");
    setHelp(sizeButton_, "UI size", "Scale the whole window.");

    setWantsKeyboardFocus(true);
    helpTitle_ = "Gristo";
    helpText_ = "Hover over any control to see what it does. Right-click a knob to modulate it or learn a MIDI control.";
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

    setupLfos();
    laneTabs_[0].setToggleState(true, juce::dontSendNotification);
    selectLane(0);
    setupPartStrip();
    setupPerformance();
    setupPlayPage();
    setupBeads();
    setupRings();
    setupMixer();
    setupLoops();
    setupPads();
    setupVoicePage();
    if (digitone_)
        setupDigitone();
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
    messageShown_ = true;
    messageAt_ = juce::Time::getMillisecondCounter();
    repaint(524, 44, 748, 28);
    if (onHelpChanged)
        onHelpChanged();
}

void GristoView::showHelpFor(juce::Component* component)
{
    for (auto* c = component; c != nullptr && c != this; c = c->getParentComponent())
    {
        if (c->getProperties().contains("helpTitle"))
        {
            // The press that caused a message also asks for help (on touch, for something new).
            const bool samePress = juce::Time::getMillisecondCounter() - messageAt_ < 100;
            if (messageShown_ && (c == helpFor_ || samePress))
            {
                helpFor_ = c;
                return;
            }
            helpFor_ = c;
            messageShown_ = false;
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

void GristoView::mouseMove(const juce::MouseEvent& e)
{
    showHelpFor(e.originalComponent);
    if (e.originalComponent == this)
        setMouseCursor(partAt(e.getPosition()) >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

juce::Rectangle<int> GristoView::voiceNameArea(int voice) { return { kVoiceX0 + voice * kVoiceColW, kPageY + 29, kVoiceColW, 17 }; }

int GristoView::partAt(juce::Point<int> pos) const
{
    if (page_ == 0)
        for (int v = 0; v < gristo::kNumVoices; ++v)
            if (voiceNameArea(v).contains(pos))
                return v;
    if (page_ == kMixerPage) // a strip's name opens where its sound is made
        for (int i = 0; i < kMixStrips; ++i)
            if (juce::Rectangle<int>(kPageX + kMixX0 + i * kMixColW, kPageY + 28, kMixColW, 28).contains(pos))
                return i == 0 ? 0 : i <= gristo::kNumArps + 1 ? gristo::kNumVoices + i - 1 : i == 5 ? kRingsPart : gristo::kNumParts;
    return -1;
}

void GristoView::mouseEnter(const juce::MouseEvent& e) { showHelpFor(e.originalComponent); }
void GristoView::mouseDown(const juce::MouseEvent& e)
{
    showHelpFor(e.originalComponent); // touch has no hover
    if (e.originalComponent == this)
        if (const int part = partAt(e.getPosition()); part >= 0)
        {
            partSelect_[part].triggerClick();
            return;
        }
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

void GristoView::mouseUp(const juce::MouseEvent& e)
{
    // Touch has no right-click: a long press on a scene opens its menu. (The scenes report
    // here twice, as themselves and through the view.)
    if (morphing_ < 0 && !e.mods.isPopupMenu() && e.getLengthOfMousePress() > kLongPressMs && e.mouseDownTime != sceneHeldSince_)
        for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
            if (e.originalComponent == &sceneButtons_[i])
            {
                sceneHeldSince_ = e.mouseDownTime;
                showSceneMenu(i);
                return;
            }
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

bool GristoView::keyPressed(const juce::KeyPress& key)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (key == juce::KeyPress('z', command, 0))
        return processor_.canUndo() && (processor_.undo(), true);
    if (key == juce::KeyPress('y', command, 0) || key == juce::KeyPress('z', command | juce::ModifierKeys::shiftModifier, 0))
        return processor_.canRedo() && (processor_.redo(), true);
    if (key == juce::KeyPress('s', command, 0))
    {
        savePreset(false);
        return true;
    }
    // Plain keys only in the app: in a DAW they are its own (Space plays the song, letters
    // may play notes or switch modes there).
    if (!juce::JUCEApplicationBase::isStandaloneApp() || key.getModifiers().isAnyModifierKeyDown())
        return false;
    if (key.isKeyCode(juce::KeyPress::spaceKey))
        freeRun_.button.triggerClick();
    else if (key == juce::KeyPress('e'))
        editButton_.triggerClick();
    else if (key == juce::KeyPress('m'))
        processor_.mutate(processor_.mutateAmount.load());
    else if (const int scene = key.getKeyCode() - '1'; scene >= 0 && scene < GristoProcessor::kNumScenes)
    {
        // A key only recalls: storing takes a click, so a stray press never overwrites or fills one.
        if (processor_.sceneUsed(scene))
            processor_.recallScene(scene);
        else
            showMessage("Scene " + juce::String(scene + 1), "Empty: click it to store everything as it is now.");
    }
    else
        return false;
    return true;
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
    // A lane dropped on any knob routes to it (knobs with an engine target get theirs
    // from makeTarget). Looked up when dropped: some knobs change parameter with the
    // drum or synth shown.
    if (!k.slider.onLaneDropped)
        k.slider.onLaneDropped = [this, &k](int lane) {
            if (const int target = knobTarget(k.slider); target >= 0)
                assignLane(lane, target);
        };
}

int GristoView::knobTarget(const juce::Component& knob) const
{
    const auto it = learnables_.find(const_cast<juce::Component*>(&knob));
    if (it == learnables_.end() || it->second.kind != ControlTarget::Param)
        return -1;
    const auto cached = paramTargetCache_.find(it->second.paramA);
    if (cached != paramTargetCache_.end())
        return cached->second;
    const int target = p::parameterTarget(it->second.paramA);
    paramTargetCache_[it->second.paramA] = target;
    return target;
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

void GristoView::showModMenu(int target, juce::Component& knob, int macro)
{
    // Which slot of each source (if any) is routed to this knob.
    auto slotOf = [this, target](int source) {
        for (int s = 0; s < gristo::kModSlotsPerLane; ++s)
            if (static_cast<int>(processor_.state.getRawParameterValue(p::sourceTargetId(source, s))->load()) == target)
                return s;
        return -1;
    };
    juce::PopupMenu menu, macros;
    menu.addSectionHeader(macro >= 0 ? "Macro " + juce::String(macro + 1) : p::targetDisplayName(target));
    if (macro >= 0)
    {
        menu.addItem(8001, "Show what it controls");
        menu.addSeparator();
    }
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        menu.addItem(lane + 1, "Modulate with lane " + juce::String(lane + 1), true, slotOf(lane) >= 0);
    for (int k = 0; k < gristo::kNumLfos; ++k)
        menu.addItem(gristo::kLfoSourceBase + k + 1, "Modulate with LFO " + juce::String(k + 1), true, slotOf(gristo::kLfoSourceBase + k) >= 0);
    if (macro < 0) // macros don't move macros
    {
        bool anyMacro = false;
        for (int m = 0; m < gristo::kNumMacros; ++m)
        {
            const bool routed = slotOf(gristo::kNumModLanes + m) >= 0;
            anyMacro = anyMacro || routed;
            macros.addItem(gristo::kNumModLanes + m + 1, "Macro " + juce::String(m + 1), true, routed);
        }
        menu.addSubMenu("Control with macro", macros, true, nullptr, anyMacro);
    }
    addMidiItems(menu, knob);
    juce::Component::SafePointer<GristoView> safe(this);
    juce::Component::SafePointer<juce::Component> safeKnob(&knob);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&knob), [safe, safeKnob, slotOf, target, macro](int result) {
        if (safe == nullptr || result <= 0)
            return;
        if (safeKnob != nullptr && safe->handleMidiItem(result, *safeKnob))
            return;
        if (result == 8001)
        {
            safe->selectSource(gristo::kNumModLanes + macro);
            return;
        }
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
        {
            if (auto* param = processor_.state.getParameter(p::parameterTargetId(target)))
                start = param->getValue() > 0.5f ? -0.5f : 0.5f;
        }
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
    selectAnySource(source);
}

void GristoView::assignLane(int lane, int target) { assignSource(lane, target); }


void GristoView::setupLfos()
{
    for (int k = 0; k < gristo::kNumLfos; ++k)
    {
        auto& tab = lfoTabs_[k];
        tab.setButtonText("LFO " + juce::String(k + 1));
        tab.setClickingTogglesState(true);
        tab.setRadioGroupId(4711); // with the lane tabs: one of them is shown
        tab.setColour(juce::TextButton::buttonOnColourId, lfoColours[k].withAlpha(0.85f));
        tab.setColour(juce::TextButton::textColourOnId, colours::background);
        tab.onClick = [this, k] { selectLfo(k); };
        addAndMakeVisible(tab);
        setHelp(tab, "LFO " + juce::String(k + 1), "An LFO: the usual waves, or random ones with Deja vu, synced to the tempo or free in Hz. "
                                                   "Drag it onto any knob, or pick targets in the routing on the right. It swings around the knob's setting.");
    }
    for (int w = 0; w < static_cast<int>(gristo::LfoWave::Count); ++w)
        lfoWaveBox_.addItem(gristo::lfoWaveName(static_cast<gristo::LfoWave>(w)), w + 1);
    lfoClockBox_.addItem("Synced", 1);
    lfoClockBox_.addItem("Free", 2);
    for (int r = 0; r < gristo::kNumLfoSyncRates; ++r)
        lfoRateBox_.addItem(gristo::lfoSyncRateName(r), r + 1);
    for (auto* box : { &lfoWaveBox_, &lfoClockBox_, &lfoRateBox_ })
        addChildComponent(box);
    for (auto* bar : { &lfoHz_, &lfoDejaVu_, &lfoLength_ })
    {
        bar->setSliderStyle(juce::Slider::LinearBar);
        bar->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 20);
        bar->setColour(juce::Slider::textBoxTextColourId, colours::text);
        addChildComponent(bar);
    }
    addChildComponent(lfoView_);
    setHelp(lfoWaveBox_, "LFO wave", "Sine, triangle, ramps and square swing evenly around the knob. Random holds a new value each cycle; "
                                     "Smooth random glides between them. Deja vu and Length shape the random ones.");
    setHelp(lfoClockBox_, "LFO clock", "Synced: a cycle lasts a note value, locked to the bars. Free: its own rate in Hz, drifting against the beat "
                                       "(counted from the song's start, so it plays the same every time).");
    setHelp(lfoRateBox_, "LFO rate", "How long one cycle lasts, in note values (T: triplet, D: dotted).");
    setHelp(lfoHz_, "LFO rate (Hz)", "Cycles per second, from one every 50 seconds to 20 a second.");
    setHelp(lfoDejaVu_, "Deja vu", "Random waves, as on Marbles: at 0 every value is new; towards the middle values come back more and more "
                                   "often; at the middle a loop of Length values repeats exactly; past it the loop plays out of order.");
    setHelp(lfoLength_, "Length", "Deja vu: how many values the loop holds (1 to 16).");
}

void GristoView::selectLfo(int lfo)
{
    selectedLfo_ = lfo;
    const int source = gristo::kLfoSourceBase + lfo;
    laneHandle_.setLane(source);
    lfoView_.setLfo(lfo);
    auto& st = processor_.state;
    lfoWaveAttachment_.reset();
    lfoClockAttachment_.reset();
    lfoRateAttachment_.reset();
    lfoHzAttachment_.reset();
    lfoDejaVuAttachment_.reset();
    lfoLengthAttachment_.reset();
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    lfoWaveAttachment_ = std::make_unique<ComboAttachment>(st, p::laneId(p::lfoWave, lfo), lfoWaveBox_);
    lfoClockAttachment_ = std::make_unique<ComboAttachment>(st, p::laneId(p::lfoSync, lfo), lfoClockBox_);
    lfoRateAttachment_ = std::make_unique<ComboAttachment>(st, p::laneId(p::lfoRate, lfo), lfoRateBox_);
    lfoHzAttachment_ = std::make_unique<SliderAttachment>(st, p::laneId(p::lfoHz, lfo), lfoHz_);
    lfoDejaVuAttachment_ = std::make_unique<SliderAttachment>(st, p::laneId(p::lfoDejaVu, lfo), lfoDejaVu_);
    lfoLengthAttachment_ = std::make_unique<SliderAttachment>(st, p::laneId(p::lfoLength, lfo), lfoLength_);
    // The bars say what they are (set after the attachments, which set their own text).
    lfoHz_.textFromValueFunction = [](double v) { return juce::String(v, v < 1.0 ? 2 : 1) + " Hz"; };
    lfoDejaVu_.textFromValueFunction = [](double v) { return "Deja vu " + juce::String(juce::roundToInt(v * 100.0)) + " %"; };
    lfoLength_.textFromValueFunction = [](double v) { return "Length " + juce::String(juce::roundToInt(v)); };
    for (auto* bar : { &lfoHz_, &lfoDejaVu_, &lfoLength_ })
    {
        bar->setColour(juce::Slider::trackColourId, lfoColours[lfo].withAlpha(0.45f));
        bar->updateText();
    }
    for (auto* label : { &lfoHz_, &lfoDejaVu_, &lfoLength_ })
        learnables_[label] = ControlTarget::param(label == &lfoHz_ ? p::laneId(p::lfoHz, lfo) : label == &lfoDejaVu_ ? p::laneId(p::lfoDejaVu, lfo)
                                                                                                                         : p::laneId(p::lfoLength, lfo));
    selectSource(source);
    updateModulationPanel();
}

void GristoView::selectAnySource(int source)
{
    if (source < gristo::kNumModLanes)
    {
        laneTabs_[source].setToggleState(true, juce::dontSendNotification);
        selectLane(source);
    }
    else if (source >= gristo::kLfoSourceBase)
    {
        lfoTabs_[source - gristo::kLfoSourceBase].setToggleState(true, juce::dontSendNotification);
        selectLfo(source - gristo::kLfoSourceBase);
    }
    else
        selectSource(source);
}

void GristoView::updateModulationPanel()
{
    // Only in Edit (the timeline area belongs to the lanes there).
    const bool edit = page_ != kPlayPage;
    const bool lfo = edit && selectedLfo_ >= 0;
    const bool lane = edit && selectedLfo_ < 0;
    laneEditor_.setVisible(lane);
    laneLength_.setVisible(lane);
    // The lanes' own LFO modes are from before the LFOs: their menu shows only for a lane
    // still set to one (to set it back to Drawn).
    const bool laneLfoMode = lane && static_cast<int>(processor_.state.getRawParameterValue(p::laneId(p::modWave, selectedLane_))->load()) != 0;
    laneWave_.setVisible(laneLfoMode);
    laneRate_.setVisible(laneLfoMode);
    shapesButton_.setVisible(lane && !laneLfoMode);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &lfoWaveBox_, &lfoClockBox_, &lfoView_, &lfoDejaVu_, &lfoLength_ })
        c->setVisible(lfo);
    const bool free = lfo && processor_.state.getRawParameterValue(p::laneId(p::lfoSync, selectedLfo_))->load() > 0.5f;
    lfoRateBox_.setVisible(lfo && !free);
    lfoHz_.setVisible(free);
    if (lfo)
    {
        // Deja vu and Length shape the random waves only.
        const int wave = juce::roundToInt(processor_.state.getRawParameterValue(p::laneId(p::lfoWave, selectedLfo_))->load());
        const bool random = wave == static_cast<int>(gristo::LfoWave::Random) || wave == static_cast<int>(gristo::LfoWave::SmoothRandom);
        lfoDejaVu_.setAlpha(random ? 1.0f : 0.4f);
        lfoLength_.setAlpha(random ? 1.0f : 0.4f);
    }
}

void GristoView::selectLane(int lane)
{
    selectedLfo_ = -1;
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
    updateModulationPanel();
}

juce::Colour GristoView::sourceColour(int source) { return modSourceColour(source); }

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
    for (auto* s : paramRingSliders_)
    {
        s->rings.clear();
        s->live = -1.0f;
        s->repaint();
    }
    paramRingSliders_.clear();
    paramRingTargets_.clear();
    // Knobs the engine has no target for (Busy, the macros, a drum's sound...): lanes and
    // macros reach them as parameters, and they get the same rings. Only knobs on screen.
    std::map<int, ModSlider*> paramKnobs;
    for (const auto& [component, control] : learnables_)
        if (control.kind == ControlTarget::Param && component->isShowing())
            if (auto* s = dynamic_cast<ModSlider*>(component))
                if (const int target = knobTarget(*s); target >= 0)
                    paramKnobs[target] = s;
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
            if (slot.target <= mod::kNone || std::abs(slot.amount) < 1.0e-6f)
                continue;
            const auto colour = sourceColour(lane);
            // A lane or macro pushes one way from the knob; an LFO swings either side of it.
            const bool swings = lane >= gristo::kLfoSourceBase;
            auto ring = [&](float base) {
                return ModRing { colour, juce::jlimit(0.0f, 1.0f, swings ? base - std::abs(slot.amount) : base),
                                 juce::jlimit(0.0f, 1.0f, swings ? base + std::abs(slot.amount) : base + slot.amount) };
            };
            if (auto* s = slot.target < mod::kNumTargets ? targetSliders_[static_cast<size_t>(slot.target)] : nullptr)
            {
                // Every target's full modulation range equals its knob range, so the
                // amount maps directly onto the knob's travel.
                s->rings.push_back(ring(static_cast<float>(s->valueToProportionOfLength(s->getValue()))));
            }
            else if (const auto knob = paramKnobs.find(slot.target);
                     knob != paramKnobs.end() && !(gristo::sourceKind(lane) == gristo::kMacroSources && isMacroTarget(slot.target)))
            {
                // Amounts are in the parameter's normalised units: its knob's travel.
                auto* turned = knob->second;
                turned->rings.push_back(ring(static_cast<float>(turned->valueToProportionOfLength(turned->getValue()))));
                if (std::find(paramRingSliders_.begin(), paramRingSliders_.end(), turned) == paramRingSliders_.end())
                {
                    paramRingSliders_.push_back(turned);
                    paramRingTargets_.push_back(slot.target);
                }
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
    const double heardStep = processor_.heardPpq() * gristo::kStepsPerBeat; // the LFOs move between steps
    const auto step = static_cast<std::int64_t>(std::floor(heardStep));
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
        for (size_t i = 0; i < paramRingSliders_.size(); ++i)
        {
            auto* s = paramRingSliders_[i];
            const int target = paramRingTargets_[i];
            const float moved = previewEngine_.modulationAt(target, heardStep,
                                                            isMacroTarget(target) ? gristo::kAllSources & ~gristo::kMacroSources : gristo::kAllSources);
            s->live = juce::jlimit(0.0f, 1.0f, static_cast<float>(s->valueToProportionOfLength(s->getValue())) + moved);
        }
        for (const auto& [knob, target] : soundTargets_)
        {
            const auto& s = knob->slider;
            show(target, juce::jlimit(s.getMinimum(), s.getMaximum(),
                                      s.getValue() + previewEngine_.modulationAt(target, heardStep) * mod::targetRange(target)));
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
    setHelp(presetSave_, "Save preset", "Save over your current preset, or name a new one. MIDI notes, channels and Shift aren't stored.  (Ctrl+S)");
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
    keepAppKeyFocus(*this);
    // The standalone app knows its audio device's output latency: the playheads allow for it.
    if (juce::JUCEApplicationBase::isStandaloneApp() && ++latencyTicks_ % 30 == 0)
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            if (auto* device = holder->deviceManager.getCurrentAudioDevice())
            {
                processor_.deviceLatencySeconds.store(device->getOutputLatencyInSamples() / std::max(1.0, device->getCurrentSampleRate()));
                // With its background thread running, the MIDI output sends each message at
                // its place in the block (about a millisecond) instead of all at once.
                if (auto* out = holder->deviceManager.getDefaultMidiOutput(); out != nullptr && !out->isBackgroundThreadRunning())
                    out->startBackgroundThread();
            }
    for (int s = 0; s < gristo::sound::kNumSynths; ++s)
        updateToneLabels(s);
    gristo::EngineParams params = p::readEngineParams(processor_.state, processor_.modPoints, &processor_.stepEdits, &processor_.circleSteps, &processor_.playedSteps);
    for (int k = 0; k < gristo::kNumLfos; ++k) // free LFOs count seconds at the song's tempo
        params.modulation.lanes[static_cast<size_t>(gristo::kLfoSourceBase + k)].lfo.bpm = processor_.displayBpm.load();
    previewEngine_.setParams(params);
    mapPad_.refreshHeat(params);
    updateModulationDisplay(params);
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        float& a = activity_[static_cast<size_t>(part)];
        const float hit = processor_.displayActivity[static_cast<size_t>(part)].exchange(0.0f, std::memory_order_relaxed);
        if (part < gristo::kNumVoices && page_ == 0 && voiceTab_ == 3)
            drumPads_[static_cast<size_t>(part)].flash(hit);
        const float next = std::max(a * 0.8f, hit > 0.0f ? 0.4f + 0.6f * hit : 0.0f);
        if (std::abs(next - a) > 0.01f)
            repaint(84, partRowY(part) + 4, 10, 10);
        a = next < 0.02f ? 0.0f : next;
    }
    for (auto& slot : slots_) // a routing to nowhere has no amount to set
        slot.amount.setAlpha(slot.target.getSelectedId() > 1 ? 1.0f : 0.35f);
    // Parts that are off read as off, on every page.
    for (int part = gristo::kNumVoices; part < gristo::kNumParts; ++part)
    {
        const bool on = partOn_[part - gristo::kNumVoices].button.getToggleState();
        partSelect_[part].setAlpha(on || partSelect_[part].getToggleState() ? 1.0f : 0.55f);
    }
    updateModulationPanel();
    updateVoicePage();
    updateMixer();
    updateLoops();
    updatePads();
    if (lfoView_.isVisible())
        lfoView_.repaint();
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
    if (digitone_)
        updateDigitone();
    if (isArpPage())
    {
        const auto& ap = params.arps[static_cast<size_t>(page_ - 1)];
        arpView_.update(ap);
        updateArpOutput(params, page_ - 1);
        const bool gen = ap.mode == gristo::ArpMode::Generate;
        for (juce::Component* c : std::initializer_list<juce::Component*> { &arpScale_.box, &arpScale_.label, arpRoot_.get(), &arpRootLabel_,
                                                                          &arpLength_.slider, &arpLength_.label, &arpDensity_.slider,
                                                                          &arpDensity_.label, &arpAccent_.slider, &arpAccent_.label,
                                                                          &arpSlide_.slider, &arpSlide_.label, &arpGateVar_.slider, &arpGateVar_.label, &arpMutate_.slider,
                                                                          &arpMutate_.label, &arpNew_ })
            c->setAlpha(gen ? 1.0f : 0.35f);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &arpOrder_.box, &arpOrder_.label })
            c->setAlpha(gen ? 0.35f : 1.0f);
        // On a clock of its own the arp doesn't listen to the drums.
        const bool drums = ap.clock == gristo::ArpClock::Drums;
        for (auto& t : arpTriggers_)
            t.button.setAlpha(drums ? 1.0f : 0.35f);
        arpTrigMute_.box.setAlpha(drums ? 1.0f : 0.35f);
        arpTrigMute_.label.setAlpha(drums ? 1.0f : 0.35f);
    }
}

// ---------------------------------------------------------------------------------
// Bottom panel pages and the arp page

std::vector<juce::Component*> GristoView::modulationPageComponents()
{
    std::vector<juce::Component*> list { &laneHandle_, &laneEditor_, &laneLength_, &shapesButton_ };
    for (auto& tab : laneTabs_)
        list.push_back(&tab);
    for (auto& tab : lfoTabs_)
        list.push_back(&tab);
    for (auto& slot : slots_)
    {
        list.push_back(&slot.target);
        list.push_back(&slot.amount);
    }
    return list;
}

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
    mutateAmount_.textFromValueFunction = [](double v) { return v >= 0.97 ? juce::String("Everything new") : juce::String(juce::roundToInt(v * 100.0)) + "%"; };
    mutateAmount_.updateText();
    mutateAmount_.onValueChange = [this] { processor_.mutateAmount.store(static_cast<float>(mutateAmount_.getValue())); };
    addAndMakeVisible(mutateAmount_);
    mutateButton_.onClick = [this] { processor_.mutate(processor_.mutateAmount.load()); };
    addAndMakeVisible(mutateButton_);
    setHelp(mutateButton_, "Mutate", "Nudges everything that isn't set to Keep, by the amount under it. Undo goes back.  (M in the app)");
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
    setHelp(editButton_, "Edit", "Shows the detailed controls of the part selected on the left (and the lanes and routing below). Off: back to the pads and the big knobs.  (E in the app)");
}

std::vector<juce::Component*> GristoView::playPageComponents()
{
    std::vector<juce::Component*> list { &grit_.box, &mutateAmount_, &mutateButton_ };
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

void GristoView::setupPartStrip()
{
    for (int part = 0; part <= kLoopsPart; ++part)
    {
        auto& b = partSelect_[part];
        const bool master = part >= gristo::kNumParts;
        b.setButtonText(part == kLoopsPart ? "Loops" : part == kMixerPart ? "Mixer" : part == kRingsPart ? "Rings" : master ? (digitone_ ? "Digitone" : "FX") : gristo::partName(part));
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
        setHelp(b, part == kLoopsPart ? juce::String("Loops") : part == kMixerPart ? juce::String("Mixer") : part == kRingsPart ? juce::String("Rings") : master ? juce::String("FX / Beads") : juce::String(gristo::partName(part)),
                part == kLoopsPart ? "Four loops that keep the song's bars, with layers, repeats that fade and changers you can print; the live input and its tuning."
                : part == kMixerPart ? "Every channel side by side: levels, mutes, solos and sends, with the delay and reverb returns. Beads sends can be taken before the fader."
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
        if (part >= gristo::kNumVoices)
        {
            auto& on = partOn_[part - gristo::kNumVoices];
            setupToggle(on, part < gristo::kNumVoices + gristo::kNumArps ? p::laneId(p::arpOn, part - gristo::kNumVoices) : p::chordOn, {});
            on.button.getProperties().set("kind", "led");
            on.button.setColour(juce::TextButton::buttonOnColourId, partColour(part));
            setHelp(on.button, juce::String(gristo::partName(part)) + " on", "Switches this part on or off, from any page.");
        }
        juce::String levelId = part < gristo::kNumVoices ? p::voiceId(p::drumLevel, part) : p::laneId(p::synthLevel, part - gristo::kNumVoices);
        if (digitone_) // the levels are the Digitone's: how much each part plays, instead
            levelId = part < gristo::kNumVoices ? p::voiceId(p::fill, part)
                    : part < gristo::kChordVoice ? p::laneId(p::arpDensity, part - gristo::kNumVoices) : p::chordNoteChance;
        setupSmallKnob(partLevel_[part], levelId, {});
        partLevel_[part].label.setVisible(false);
        if (!digitone_)
            setHelp(partLevel_[part], "Level", "Volume of this part's built-in sound.");
        else if (part < gristo::kNumVoices)
            setHelp(partLevel_[part], "Fill", "How many notes this drum plays.");
        else if (part < gristo::kChordVoice)
            setHelp(partLevel_[part], "Density", "How many of its steps this arp plays (Generate).");
        else
            setHelp(partLevel_[part], "Note chance", "How many of each chord's notes sound.");
    }
    setupToggle(separateOuts_, p::separateOuts, "Separate outputs");
    setHelp(separateOuts_.button, "Separate outputs",
            "Sends the kit, each drum, Arp 1-3, Chords, Reverb, Beads, Rings and Delay to their own outputs of the plugin (pick them in your DAW) instead of the main mix. Kit has all the drums; the single drums come out clean, without the kit's Tone filter, Drive and grit.");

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
    setHelp(undoButton_, "Undo", "Steps back through your edits, preset loads, scene recalls and dice rolls.  (Ctrl+Z)");
    setHelp(redoButton_, "Redo", "Steps forward again.  (Ctrl+Shift+Z)");
    setHelp(diceAllButton_, "Mutate", "Nudges everything that isn't set to Keep, by the amount under the big knobs: a variation, or at 100 % all new. Undo goes back.  (M in the app)");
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
            const auto held = juce::Time::getCurrentTime() - juce::Desktop::getInstance().getMainMouseSource().getLastMouseDownTime();
            if (sceneButtons_[i].isMouseOver() && held.inMilliseconds() > kLongPressMs)
                return; // the menu opens instead (mouseUp)
            if (juce::ModifierKeys::currentModifiers.isShiftDown() || !processor_.sceneUsed(i))
                processor_.storeScene(i);
            else
                processor_.recallScene(i);
        };
        b.addMouseListener(this, false);
        addAndMakeVisible(b);
        setHelp(b, "Scene " + juce::String(i + 1),
                "Empty: click to store everything as it is now. Stored: click to recall (on the next bar while playing), or drag sideways to morph towards it. "
                "Right-click (or hold) to store again or clear. MIDI: channel 16, C1 upwards. Keys 1-8 in the app.");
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
    for (int k = 0; k < gristo::kNumLfos; ++k)
        sourceBox_.addItem("LFO " + juce::String(k + 1), gristo::kLfoSourceBase + k + 1);
    sourceBox_.onChange = [this] {
        const int source = sourceBox_.getSelectedId() - 1;
        if (source < 0 || source == selectedSource_)
            return;
        selectAnySource(source);
    };
    addAndMakeVisible(sourceBox_);
    setHelp(sourceBox_, "Routing of", "Which lane's, macro's or LFO's destinations the four rows below show.");
    selectSource(selectedSource_);
}

void GristoView::showMacroMenu(int macro)
{
    showModMenu(p::parameterTarget(p::laneId(p::macroValue, macro)), macros_[macro].slider, macro);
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
    return part == gristo::kChordVoice ? kChordsPage : part == kRingsPart ? kRingsPage : part == kMixerPart ? kMixerPage : part == kLoopsPart ? kLoopsPage : kMasterPage;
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
                     &kitTune_, &kitDecay_, &kitTone_, &kitDrive_ })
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
    for (auto* c : padComponents())
        list.push_back(c);
    return list;
}

void GristoView::showVoiceTab(int tab)
{
    if (digitone_ && (tab == 2 || tab == kShapeTab)) // the drums' sounds
        tab = 0;
    voiceTab_ = tab;
    const bool drums = page_ == 0;
    for (int t = 0; t < 5; ++t)
        voiceTabs_[t].setToggleState(t == tab, juce::dontSendNotification);
    for (auto* c : padComponents())
        c->setVisible(drums && tab == 3);
    padQuantize_.label.setVisible(drums && tab == 3);
    for (auto& k : drumSound_)
    {
        k.slider.setVisible(drums && tab == 2);
        k.label.setVisible(drums && tab == 2);
    }
    for (auto& k : drumShape_)
    {
        k.slider.setVisible(drums && tab == kShapeTab);
        k.label.setVisible(drums && tab == kShapeTab);
    }
    for (Choice* c : { &drumCondition_, &drumEngine_, &drumBodyType_ })
    {
        c->box.setVisible(drums && tab == 2);
        c->label.setVisible(drums && tab == 2);
    }
    for (Choice* c : { &drumFilter_, &drumLayer_ })
    {
        c->box.setVisible(drums && tab == kShapeTab);
        c->label.setVisible(drums && tab == kShapeTab);
    }
    if (drums && (tab == 2 || tab == kShapeTab))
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
        if (digitone_)
            sampleButtons_[v].setVisible(false);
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
    const juce::String shapeIds[10] = { p::drumCutoff, p::drumResonance, p::drumFilterEnv, p::drumAttack, p::drumVelocity,
                                        p::drumLayerLevel, p::drumLayerTune, p::drumLayerDecay, p::drumCrush, p::drumYield };
    for (int i = 0; i < 10; ++i)
    {
        const auto id = p::voiceId(shapeIds[i], voice);
        drumShape_[i].attachment.reset();
        drumShape_[i].attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(st, id, drumShape_[i].slider);
        learnables_[&drumShape_[i].slider] = ControlTarget::param(id);
    }
    drumLayer_.attachment.reset();
    drumLayer_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, p::voiceId(p::drumLayer, voice), drumLayer_.box);
    drumCondition_.attachment.reset();
    drumCondition_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, p::voiceId(p::voiceCondition, voice), drumCondition_.box);
}

// The routing targets, one submenu per part of Gristo instead of one list of hundreds.
// Each knob is listed once: the parameters the engine has its own target for (Fill,
// the arps' Density, the synths' Cutoff...) only under that target.
void GristoView::fillTargetMenu(juce::ComboBox& box)
{
    static const juce::StringArray engineOwned { "fill", "prob", "mapX", "mapY", "chaos", "shuffle", "feelMs", "humanize",
                                                 "arpDens", "arpAcc", "arpSlide", "arpGate", "arpOct", "arpLen", "arpProb",
                                                 "kitTune", "kitDecay", "kitTone", "kitDrive", "kitRev", "kitDly",
                                                 "synCut", "synRes", "synEnv", "synAtk", "synRel", "synLvl", "synRev", "synDly", "fxSize", "fxFb" };
    static const juce::StringArray perDrum { "fillRnd", "probRnd", "ratch", "swing", "human", "dyn", "len", "dDiv", "cond", "lock", "lvl",
                                             "velMin", "velMax", "dTune", "dDecay", "dTone", "dPunch", "dNoise", "dDrive", "dPan", "dBody",
                                             "dBodyTune", "dBodyDec", "dBodyType", "dEngine", "dFilter", "dCut", "note", "chan",
                                             "dYield", "dReso", "dFEnv", "dAttack", "dVelo", "dCrush", "dLayer", "dLayLvl", "dLayTune",
                                             "dLayDec", "padNote" };
    static const juce::StringArray big { "busy", "loose", "wild", "dirt", "grit", "space", "alive", "macro" };
    static const juce::StringArray groove { "mapRnd", "variation", "linear", "patMode", "timing", "feeling", "dynamics",
                                            "shuffleRnd", "feelRnd", "humanizeLock" };
    juce::StringArray order { "Big knobs and macros", "Pattern and groove" };
    for (int v = 0; v < gristo::kNumVoices; ++v)
        order.add(gristo::voiceName(v));
    for (int a = 0; a < gristo::kNumArps; ++a)
        order.add("Arp " + juce::String(a + 1));
    order.addArray({ "Chords", "Kit", "Delay and reverb", "Beads", "Rings", "Loops", "Other" });
    std::vector<juce::PopupMenu> menus(static_cast<size_t>(order.size()));
    static const juce::StringArray soundGroups { "Kit", "Delay and reverb", "Beads", "Rings" };
    static const juce::StringArray soundBases { "dirt", "grit", "space", "alive", "lvl", "dYield" };
    auto add = [&](const juce::String& group, int target) {
        if (digitone_) // no sounds of its own: nothing there to move
        {
            int synth = 0, which = 0;
            const juce::String base = target >= mod::kNumTargets ? p::parameterTargetId(target).trimCharactersAtEnd("0123456789_").trimCharactersAtEnd("0123456789") : juce::String();
            const bool drumSound = base.length() > 1 && base[0] == 'd' && juce::CharacterFunctions::isUpperCase(base[1]) && base != "dDiv";
            if (soundGroups.contains(group) || soundBases.contains(base) || drumSound || base.startsWith("syn")
                || (target < mod::kNumTargets && mod::decodeSynthTarget(target, synth, which)))
                return;
        }
        menus[static_cast<size_t>(juce::jmax(0, order.indexOf(group)))].addItem(target + 1, p::targetDisplayName(target));
    };
    auto partOfSynth = [](int synth) { return synth < gristo::kNumArps ? "Arp " + juce::String(synth + 1) : juce::String("Chords"); };

    box.addItem(p::targetDisplayName(mod::kNone), mod::kNone + 1);
    for (int t = mod::kNone + 1; t < mod::kNumTargets + p::numParameterTargets(); ++t)
    {
        int arp = 0, synth = 0, which = 0;
        if (t < mod::kNumTargets)
        {
            if (t >= mod::kFill && t < mod::kFill + gristo::kNumVoices)
                add(gristo::voiceName(t - mod::kFill), t);
            else if (t >= mod::kProbability && t < mod::kProbability + gristo::kNumVoices)
                add(gristo::voiceName(t - mod::kProbability), t);
            else if (t >= mod::kVelocity && t < mod::kVelocity + gristo::kNumVoices)
                add(gristo::voiceName(t - mod::kVelocity), t);
            else if (mod::decodeArpTarget(t, arp, which))
                add("Arp " + juce::String(arp + 1), t);
            else if (mod::decodeSynthTarget(t, synth, which))
                add(partOfSynth(synth), t);
            else if (t >= mod::kSoundBase && t < mod::kSoundBase + mod::kKitTargets)
                add("Kit", t);
            else if (t == mod::kFxSizeTarget || t == mod::kFxFeedbackTarget)
                add("Delay and reverb", t);
            else
                add("Pattern and groove", t);
            continue;
        }
        const juce::String id = p::parameterTargetId(t);
        const juce::String base = id.trimCharactersAtEnd("0123456789_").trimCharactersAtEnd("0123456789");
        if (id.isEmpty() || base == "fxRevType" || engineOwned.contains(base))
            continue;
        // The part a parameter belongs to: its first number (drum, arp or synth).
        const int index = id.substring(base.length()).getIntValue();
        if (big.contains(base))
            add("Big knobs and macros", t);
        else if (groove.contains(base))
            add("Pattern and groove", t);
        else if (perDrum.contains(base))
            add(gristo::voiceName(juce::jlimit(0, gristo::kNumVoices - 1, index)), t);
        else if (base == "partMute" || base == "partSolo")
            add(index < gristo::kNumVoices ? juce::String(gristo::voiceName(index)) : partOfSynth(index - gristo::kNumVoices), t);
        else if (base.startsWith("arp"))
            add("Arp " + juce::String(juce::jlimit(0, gristo::kNumArps - 1, index) + 1), t);
        else if (base.startsWith("syn"))
            add(partOfSynth(juce::jlimit(0, gristo::sound::kNumSynths - 1, index)), t);
        else if (base.startsWith("ch"))
            add("Chords", t);
        else if (base.startsWith("kit"))
            add("Kit", t);
        else if (base.startsWith("bds"))
            add("Beads", t);
        else if (base.startsWith("rng"))
            add("Rings", t);
        else if (base.startsWith("loop"))
        {
            if (digitone_ || !(base.startsWith("loopLive") || base.startsWith("loopTune"))) // the live input's: not here
                add("Loops", t);
        }
        else if (base.startsWith("dly") || base.startsWith("rev") || base.startsWith("fx"))
            add("Delay and reverb", t);
        else
            add("Other", t);
    }
    for (int g = 0; g < order.size(); ++g)
        if (menus[static_cast<size_t>(g)].getNumItems() > 0)
            box.getRootMenu()->addSubMenu(order[g], menus[static_cast<size_t>(g)]);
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
    std::vector<juce::Component*> list { &toMixer_[0], &toMixer_[1], &toMixer_[2], &fxSize_.slider, &fxSize_.label, &fxFeedback_.slider, &fxFeedback_.label, &fxTime_.box, &fxTime_.label,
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
    for (auto* c : voicePageComponents())
        c->setVisible(page == kVoicePage);
    for (auto* c : loopsPageComponents())
        c->setVisible(page == kLoopsPage);
    if (page == kLoopsPage)
    {
        processor_.useLoops();
        showLoopTab(loopTab_);
    }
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
    const bool styles = page == kChartPage || (digitone_ && page == kChordsPage); // room for them where the sound was
    styleBox_.setVisible(styles);
    styleList_.setVisible(styles);
    for (int s = 0; s < gristo::sound::kNumSynths; ++s)
        for (auto* c : synthComponents(s))
            c->setVisible(isArpPage() ? s == page - 1 : page == kChordsPage && s == gristo::sound::kChordSynth);
    chordWander_.slider.setVisible(false); // the Play page's (the chords page has its bar)
    chordWander_.label.setVisible(false);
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
    for (juce::Component* c : std::initializer_list<juce::Component*> { &dragBars_, &dragPart_, &dragAll_, &sourceBox_ })
        c->setVisible(!play);
    for (auto& tab : lfoTabs_)
        tab.setVisible(!play);
    updateModulationPanel();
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
    dragPart_.setVisible(!play && selectedPart_ < gristo::kNumParts);
    dragPart_.text = selectedPart_ < gristo::kNumVoices ? juce::String("Drums")
                   : selectedPart_ < gristo::kNumParts ? juce::String(gristo::partName(selectedPart_)) : juce::String("All parts");
    showVoiceTab(voiceTab_);
    if (digitone_)
        showDigitone();
    resized();
    repaint();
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
    if (digitone_)
    {
        g.setColour(colours::accent);
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.drawText("DN", 92, 26, 22, 12, juce::Justification::centredRight);
    }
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
        if (!digitone_)
            g.drawText("Kit", px + 414, py + 28, 106, 14, juce::Justification::centredLeft);
        g.drawText("Key", px + 962, py + 62, 100, 14, juce::Justification::centredLeft);
        g.drawText("Played by", px + 962, chordMode_.box.getY() - 16, 100, 14, juce::Justification::centredLeft);
        if (digitone_ && chordRate_.box.isVisible())
            g.drawText(chordMode_.box.getSelectedItemIndex() == 0 ? "Each chord" : "New chords", px + 962, chordRate_.box.getY() - 16, 100, 14,
                       juce::Justification::centredLeft);
        if (digitone_)
            g.drawText("Played as", px + 962, chordPlay_.box.getY() - 16, 100, 14, juce::Justification::centredLeft);
        // What each big knob sweeps through, at the knob's own ends (either side of its value).
        static const char* const ends[5][2] = { { "sparse", "full" }, { "tight", "drunk" }, { "steady", "restless" }, { "clean", "wrecked" }, { "dry", "far away" } };
        const Knob* big[] = { &busy_, &loose_, &wild_, &dirt_, &space_ };
        g.setFont(juce::FontOptions(10.5f));
        for (int i = 0; i < (digitone_ ? 3 : 5); ++i)
        {
            const auto knob = big[i]->slider.getBounds();
            const int y = knob.getBottom() - 16;
            g.drawText(ends[i][0], knob.getCentreX() - 78, y, 50, 14, juce::Justification::centredRight);
            g.drawText(ends[i][1], knob.getCentreX() + 28, y, 56, 14, juce::Justification::centredLeft);
        }
        const auto amount = mutateAmount_.getBounds();
        g.drawText("a variation", amount.getX(), amount.getBottom() + 4, 70, 14, juce::Justification::centredLeft);
        g.drawText("all new", amount.getRight() - 70, amount.getBottom() + 4, 70, 14, juce::Justification::centredRight);
    }
    else if (page_ == 0)
    {
        drawPanel(g, { px, py, 300, kPageH }, circlesShown_ ? "Pattern" : "Map");
        drawPanel(g, { px + 308, py, 504, 392 }, "Voices");
        drawPanel(g, { px + 820, py, 252, 392 }, digitone_ ? "Which bars" : "Kit");
        drawPanel(g, { px + 308, py + 400, 764, 100 }, {});
        g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        for (int v = 0; v < gristo::kNumVoices; ++v)
        {
            g.setColour(voiceColours[v]);
            g.drawText(gristo::voiceName(v), voiceNameArea(v).withTrimmedRight(14), juce::Justification::centred);
            if (v == selectedPart_)
            {
                // The drum picked: its own column, or (Sound and Shape show one drum) just its name.
                const bool oneDrum = voiceTab_ == 2 || voiceTab_ == kShapeTab;
                g.setColour(voiceColours[v].withAlpha(oneDrum ? 0.18f : 0.08f));
                // On the Pads tab only down to its per-drum rows (the controls under them are for every drum).
                g.fillRoundedRectangle(juce::Rectangle<int>(kVoiceX0 + v * kVoiceColW + 1, py + 29, kVoiceColW - 2, oneDrum ? 17 : voiceTab_ == 3 ? 183 : 357).toFloat(), 5.0f);
            }
        }
        g.setFont(juce::FontOptions(11.5f));
        static const char* const patternRows[] = { "Fill", "Random", "Probability", "Random", "Ratchet", "Length / clock" };
        static const char* const playRows[] = { "Humanize", "Dynamics", "Swing", "Velocity", "Note", "Channel", "Sample" };
        const int count = voiceTab_ == 0 ? 6 : voiceTab_ == 1 ? (digitone_ ? 6 : 7) : 0;
        if (voiceTab_ == 2 || voiceTab_ == kShapeTab)
        {
            const int voice = selectedPart_ < gristo::kNumVoices ? selectedPart_ : 0;
            g.setColour(voiceColours[voice]);
            g.setFont(juce::FontOptions(15.0f, juce::Font::bold));
            g.drawText(juce::String(gristo::voiceName(voice)) + (voiceTab_ == 2 ? " sound" : " shape"), px + 326, py + 56, 120, 20,
                       juce::Justification::centredLeft);
        }
        if (voiceTab_ == 3)
            paintPads(g);
        if (digitone_)
        {
            g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
            for (int v = 0; v < gristo::kNumVoices; ++v)
            {
                g.setColour(voiceColours[v]);
                g.drawText(gristo::voiceName(v), px + 834, drumPlays_[static_cast<size_t>(v)].box.getY(), 60, 28, juce::Justification::centredLeft);
            }
            g.setColour(colours::dim);
            g.setFont(juce::FontOptions(11.5f));
            g.drawFittedText("A drum can sit out bars: a crash on the first of four, a fill on the fourth, two snares that take turns.",
                             { px + 834, py + 310, 226, 60 }, juce::Justification::topLeft, 4);
            g.setFont(juce::FontOptions(11.5f));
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
    else if (page_ == kMasterPage && digitone_)
        paintDigitonePage(g);
    else if (page_ == kMasterPage)
    {
        drawPanel(g, { px, py, 330, 200 }, "Reverb");
        drawPanel(g, { px + 338, py, 430, 200 }, "Delay");
        drawPanel(g, { px + 776, py, 296, 200 }, "Output");
        drawPanel(g, { px, py + 208, kPageW, kPageH - 208 }, "Beads  -  grains of the synths, gated by the drums");
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.5f));
        g.drawText("Gates", px + 760, py + 236 + 64, 56, 24, juce::Justification::centredLeft);
        g.drawText("Input", px + 760, py + 236 + 120, 56, 24, juce::Justification::centredLeft);
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.0f));
        g.drawFittedText("Separate outputs: Kit, each drum, Arp 1-3, Chords, Reverb, Beads, Rings and Delay get their own plugin outputs.",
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
                         "Drag a slot's right edge to change its length (in quarter notes); right-click (or hold) a slot for its length, Duplicate, Remove.",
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
        const int rowY[3] = { py + 66, py + 114, py + 162 };
        for (int r = 0; r < 3; ++r)
            g.drawText(rows[r], px + 14, rowY[r], 60, 20, juce::Justification::centredLeft);
        g.setFont(theme::titleFont());
        g.setColour(colours::faint);
        g.drawText("SENDS", px + 14, py + 50, 60, 14, juce::Justification::centredLeft);
        g.drawText("YIELD", px + 14, py + 236, 60, 14, juce::Justification::centredLeft);
        g.drawText("CUTS", px + 14, py + 270, 60, 14, juce::Justification::centredLeft);
        // Yield's two settings for every channel, bottom right.
        g.setColour(colours::faint);
        g.drawFittedText("YIELD, ALL CHANNELS", px + kPageW - 290, py + kPageH - 52, 150, 28, juce::Justification::centredRight, 2);
        paintSpaceMeters(g);
    }
    else if (page_ == kVoicePage)
        paintVoicePage(g);
    else if (page_ == kLoopsPage)
        paintLoopsPage(g);
    else if (page_ == kRingsPage)
    {
        drawPanel(g, { px, py, kPageW, kPageH }, "Rings  -  a resonator strummed by a part's notes, in the song's key");
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText("RESONATOR", px + 24, py + 104, 200, 16, juce::Justification::centredLeft);
    }
    else
    {
        const int part = page_ == kChordsPage ? gristo::kNumParts - 1 : gristo::kNumVoices + page_ - 1;
        const bool tall = digitone_ && page_ == kChordsPage; // the map and the progression take the sound's place
        drawPanel(g, { px, py, kPageW, tall ? kPageH : 292 }, gristo::partName(part));
        if (!tall)
            drawPanel(g, { px, py + 300, kPageW, 200 }, digitone_ ? "Notes" : "Sound");
        g.setColour(partColour(part));
        g.fillRoundedRectangle(juce::Rectangle<float>(static_cast<float>(px) + 6.0f, static_cast<float>(py) + 40.0f, 3.0f, tall ? 446.0f : 240.0f), 1.5f);
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(12.0f));
        // A field's name over it, when it shows.
        auto caption = [&g](const juce::Component& c, const juce::String& text) {
            if (c.isVisible())
                g.drawText(text, c.getX() + 1, c.getY() - 16, std::max(c.getWidth(), 110), 14, juce::Justification::centredLeft);
        };
        if (page_ == kChordsPage)
        {
            caption(chordKey_.box, "Key");
            caption(chordMode_.box, "Played by");
            caption(wanderBar_, "How far");
            caption(chordRate_.box, "Each chord");
            caption(chordPhrase_.box, "Phrase");
            caption(chordReset_.box, "Back to the 1");
            caption(chordNowLabel_, "Now");
            g.drawText("MIDI out", px + 690, py + 264, 60, 20, juce::Justification::centredLeft);
            g.setFont(theme::titleFont());
            g.drawText("RHYTHM", px + 690, py + 82, 120, 14, juce::Justification::centredLeft);
            g.drawText("VOICING", px + 690, py + 166, 120, 14, juce::Justification::centredLeft);
            if (tall)
                g.drawText("PROGRESSIONS TO START FROM", px + 690, py + 304, 240, 14, juce::Justification::centredLeft);
        }
        else
        {
            g.drawText("MIDI out", px + 24, py + 256, 60, 22, juce::Justification::centredLeft);
            g.drawText("Velocity", px + 776, py + 256, 56, 22, juce::Justification::centredLeft);
        }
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
    g.drawText("MIDI", 702, kTimelineY + 8, 30, 24, juce::Justification::centredLeft);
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
    return { &laneHandle_ };
}

void GristoView::armLane(int lane)
{
    armedLane_ = lane;
    armCatcher_.colour = modSourceColour(lane);
    armCatcher_.setBounds(getLocalBounds());
    armCatcher_.setVisible(true);
    armCatcher_.toFront(false);
    for (auto* h : laneHandles())
        h->setArmed(h->lane() == lane);
    helpTitle_ = lane >= gristo::kLfoSourceBase ? "Route LFO " + juce::String(lane - gristo::kLfoSourceBase + 1) : "Route lane " + juce::String(lane + 1);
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

void GristoView::resized()
{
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
        const bool drum = part < gristo::kNumVoices;
        partSelect_[part].setBounds(drum ? 18 : 40, y, drum ? 78 : 56, 32);
        if (!drum)
            partOn_[part - gristo::kNumVoices].button.setBounds(17, y + 4, 23, 24);
        partMute_[part].button.setBounds(100, y + 4, 24, 24);
        partSolo_[part].button.setBounds(126, y + 4, 24, 24);
        partLevel_[part].slider.setBounds(152, y, 36, 32);
    }
    partSelect_[gristo::kNumParts].setBounds(16, partRowY(gristo::kNumParts), 32, 28);
    partSelect_[kRingsPart].setBounds(50, partRowY(gristo::kNumParts), 44, 28);
    partSelect_[kMixerPart].setBounds(96, partRowY(gristo::kNumParts), 45, 28);
    partSelect_[kLoopsPart].setBounds(143, partRowY(gristo::kNumParts), 46, 28);
    for (int m = 0; m < gristo::kNumMacros; ++m)
        macros_[m].slider.setBounds(18 + (m % 4) * 44, kMacroY + (m / 4) * 38 - 4, 36, 32);

    const int px = kPageX, py = kPageY, gy0 = kPageY + 400;
    // Drums page: map
    mapPad_.setBounds(px + 12, py + 24, 276, 276);
    nodeLabel_.setBounds(px + 12, py + 304, 276, 18);
    for (int v = 0; v < gristo::kNumVoices; ++v)
        locks_[v]->setBounds(kVoiceX0 + v * kVoiceColW + kVoiceColW - 18, py + 30, 15, 15);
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
        placeDice(GristoProcessor::DiceArp1 + a, px + 948, py + 8);
        placeDice(GristoProcessor::DiceSound1 + a, px + 24, py + 392);
    }
    placeDice(GristoProcessor::DiceChords, px + 948, py + 8);
    placeDice(GristoProcessor::DiceSound4, px + 24, py + 392);

    {
        const int order[] = { 0, 1, 2, kShapeTab, 3 };
        for (int i = 0; i < 5; ++i)
            voiceTabs_[order[i]].setBounds(px + 308 + 76 + i * 84, py + 4, 80, 24);
        if (digitone_) // three of them: Pattern, Feel, Pads
            for (int i = 0; i < 3; ++i)
                voiceTabs_[i == 2 ? 3 : i].setBounds(px + 308 + 76 + i * 140, py + 4, 136, 24);
    }
    layoutPads();
    for (int i = 0; i < 10; ++i)
    {
        placeKnob(drumSound_[i], { px + 322 + (i % 5) * 96, py + 88 + (i / 5) * 128, 90, 118 });
        placeKnob(drumShape_[i], { px + 322 + (i % 5) * 96, py + 88 + (i / 5) * 128, 90, 118 });
    }
    drumBodyType_.label.setBounds(px + 456, py + 54, 36, 22);
    drumBodyType_.box.setBounds(px + 492, py + 52, 100, 26);
    drumEngine_.label.setBounds(px + 602, py + 54, 46, 22);
    drumEngine_.box.setBounds(px + 648, py + 52, 144, 26);
    drumCondition_.label.setBounds(px + 326, py + 354, 44, 26);
    drumCondition_.box.setBounds(px + 372, py + 354, 150, 26);
    drumFilter_.label.setBounds(px + 452, py + 54, 40, 22);
    drumFilter_.box.setBounds(px + 492, py + 52, 100, 26);
    drumLayer_.label.setBounds(px + 602, py + 54, 46, 22);
    drumLayer_.box.setBounds(px + 648, py + 52, 144, 26);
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
        Knob* kitKnobs[] = { &kitTune_, &kitDecay_, &kitTone_, &kitDrive_ };
        for (int i = 0; i < 4; ++i)
            placeKnob(*kitKnobs[i], { px + 838 + (i % 2) * 112, py + 76 + (i / 2) * 130, 104, 110 });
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
    toMixer_[0].setBounds(px + 192, py + 6, 128, 22);
    toMixer_[1].setBounds(px + 338 + 292, py + 6, 128, 22);
    toMixer_[2].setBounds(px + kPageW - 138, py + 214, 128, 22);
    // Reverb
    placeKnob(fxSize_, { px + 16, py + 40, 110, 130 });
    placeKnob(fxShimmer_, { px + 120, py + 40, 110, 130 });
    reverbNote_.setBounds(px + 230, py + 56, 96, 80);
    // Delay
    fxTime_.label.setBounds(px + 356, py + 40, 90, 14);
    fxTime_.box.setBounds(px + 356, py + 56, 104, 28);
    delayType_.label.setBounds(px + 356, py + 96, 90, 14);
    delayType_.box.setBounds(px + 356, py + 112, 104, 28);
    delayPing_.button.setBounds(px + 356, py + 152, 104, 26);
    placeKnob(fxFeedback_, { px + 470, py + 40, 110, 130 });
    placeKnob(delayAge_, { px + 588, py + 40, 110, 130 });
    // Output
    separateOuts_.button.setBounds(px + 790, py + 30, 170, 28);
    placeKnob(alive_, { px + 786, py + 64, 90, 92 });
    placeKnob(noteLength_, { px + 970, py + 30, 90, 110 });
    // Mixer page
    for (int i = 0; i < kMixStrips; ++i)
    {
        auto& strip = mixStrips_[static_cast<size_t>(i)];
        const int x = px + kMixX0 + i * kMixColW;
        const int cx = x + kMixColW / 2;
        placeSmallKnob(strip.reverb, cx - 22, py + 60);
        placeSmallKnob(strip.delay, cx - 22, py + 108);
        placeSmallKnob(strip.beads, cx - 22, py + 156);
        strip.pre.button.setBounds(cx - 20, py + 194, 40, 20);
        placeSmallKnob(strip.space, cx - 22, py + 226);
        placeKnob(strip.level, { x + 10, py + 292, kMixColW - 20, 100 });
        strip.mute.button.setBounds(cx - 27, py + 400, 26, 26);
        strip.solo.button.setBounds(cx + 1, py + 400, 26, 26);
        if (!strip.hasSolo)
            strip.mute.button.setBounds(cx - 13, py + 400, 26, 26);
    }
    // Yield's own two, for every channel: bottom right, under their own caption, away
    // from the returns' columns (where a "Time" read as the reverb's).
    placeSmallKnob(spaceDepth_, px + kPageW - 132, py + kPageH - 58);
    placeSmallKnob(spaceTime_, px + kPageW - 72, py + kPageH - 58);
    mixerNote_.setBounds(px + 16, py + kPageH - 44, kPageW - 32 - 300, 36);
    layoutLoopsPage();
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
            placeKnob(ringsKnobs_[i], { px + 24 + i * 200, py + 128, 160, 170 });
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

    layoutVoicePage();
    // Synth of the shown arp / the chords
    for (int s = 0; s < gristo::sound::kNumSynths; ++s)
    {
        auto& row = synthRows_[s];
        row.sound.setBounds(px + 24, py + 352, 128, 30);
        row.voice.setBounds(px + 156, py + 352, 58, 30);
        if (row.octave != nullptr)
            row.octave->setBounds(px + 24, py + 432, 110, 24);
        row.bodyType.box.setBounds(px + 138, py + 432, 86, 24);
        row.bodyTune.slider.setBounds(px + 142, py + 388, 38, 28);
        row.bodyTune.label.setBounds(px + 136, py + 415, 50, 12);
        row.bodyDecay.slider.setBounds(px + 186, py + 388, 38, 28);
        row.bodyDecay.label.setBounds(px + 180, py + 415, 50, 12);
        // Two rows of eight: the shared controls, then the sound's own (its level and sends:
        // the Mixer).
        Knob* knobs[] = { &row.cutoff, &row.resonance, &row.env, &row.attack, &row.release, &row.glide, &row.body, &row.duck };
        for (int i = 0; i < 8; ++i)
            placeKnob(*knobs[i], { px + 240 + i * 74, py + 318, 68, 80 });
        for (int k = 0; k < gristo::sound::kSynthToneKnobs; ++k)
            placeKnob(row.tone[k], { px + 240 + k * 74, py + 410, 68, 80 });
        row.filter.label.setBounds(px + 848, py + 414, 200, 14);
        row.filter.box.setBounds(px + 848, py + 430, 200, 24);
        row.algo.label.setBounds(px + 848, py + 456, 200, 14);
        row.algo.box.setBounds(px + 848, py + 470, 200, 24);
    }

    // Timeline: lanes, the pattern, routing
    const int ty = kTimelineY + 8;
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        laneTabs_[lane].setBounds(20 + lane * 49, ty, 46, 24);
    for (int k = 0; k < gristo::kNumLfos; ++k)
        lfoTabs_[k].setBounds(216 + k * 49, ty, 46, 24);
    laneHandle_.setBounds(364, ty, 108, 24);
    laneLength_.setBounds(476, ty, 66, 24);
    shapesButton_.setBounds(546, ty, 62, 24);
    laneWave_.setBounds(546, ty, 96, 24); // a lane still in an old LFO mode: its mode and rate
    laneRate_.setBounds(646, ty, 54, 24);
    dragBars_.setBounds(732, ty, 68, 24);
    dragPart_.setBounds(804, ty, 80, 24);
    dragAll_.setBounds(888, ty, 72, 24);
    timelineView_.setBounds(20, ty + 30, 940, 90);
    laneEditor_.setBounds(20 + TimelineView::kLabelWidth, ty + 124, 940 - TimelineView::kLabelWidth, 58); // same time axis
    {
        // An LFO in the lane editor's place: its controls, then its wave.
        const int lx = 20, ly = ty + 124;
        lfoWaveBox_.setBounds(lx, ly, 124, 26);
        lfoClockBox_.setBounds(lx + 128, ly, 82, 26);
        lfoRateBox_.setBounds(lx + 214, ly, 96, 26);
        lfoHz_.setBounds(lx + 214, ly, 96, 26);
        lfoDejaVu_.setBounds(lx, ly + 31, 206, 26);
        lfoLength_.setBounds(lx + 214, ly + 31, 96, 26);
        lfoView_.setBounds(lx + 318, ly, 940 - 318, 58);
    }
    sourceBox_.setBounds(kSlotX + 84, kTimelineY + 8, 120, 24);
    for (int s = 0; s < gristo::kModSlotsPerLane; ++s)
    {
        slots_[s].target.setBounds(kSlotX, kSlotRowY[s], 190, 28);
        slots_[s].amount.setBounds(kSlotX + 196, kSlotRowY[s], 98, 28);
    }

    // Arp page: what steps it, which notes, how they play; the MIDI out along the bottom.
    {
        // The Digitone edition has the notes in the sound's place below, so these rows take
        // the whole width.
        auto sx = [this](int x) { return digitone_ ? 22 + (x - 22) * 7 / 5 : x; };
        auto field = [&](Choice& c, int x, int y, int w) {
            const int fx = sx(x), fw = sx(x + w) - fx;
            c.label.setBounds(px + fx - 4, py + y - 16, fw + 4, 14);
            c.box.setBounds(px + fx, py + y, fw, 26);
        };
        auto wide = [&](juce::Component& c, int x, int y, int w, int h) { c.setBounds(px + sx(x), py + y, sx(x + w) - sx(x), h); };
        const int r1 = 48, r2 = 100;
        wide(arpOn_.button, 22, r1, 60, 26);
        field(arpClock_, 92, r1, 112);
        for (int v = 0; v < gristo::kNumVoices; ++v)
            wide(arpTriggers_[v].button, 210 + v * 35, r1, 33, 26);
        field(arpDivide_, 430, r1, 122);
        field(arpTrigMute_, 560, r1, 118);
        field(arpReset_, 686, r1, 74);
        field(arpMode_, 24, r2, 104);
        wide(arpFollow_.button, 136, r2, 108, 26);
        wide(arpLatch_.button, 250, r2, 60, 26);
        field(arpOrder_, 326, r2, 96);
        wide(arpRootLabel_, 434, r2 - 16, 96, 14);
        if (arpRoot_ != nullptr)
            wide(*arpRoot_, 438, r2, 90, 26);
        field(arpScale_, 536, r2, 142);
        wide(arpNew_, 686, r2, 74, 26);
        Knob* knobs[] = { &arpOctaves_, &arpGate_, &arpProb_, &arpProbRandom_, &arpLength_, &arpDensity_, &arpAccent_, &arpSlide_, &arpGateVar_, &arpMutate_ };
        for (int i = 0; i < 10; ++i)
            placeKnob(*knobs[i], { px + sx(20 + i * 74 + (i >= 4 ? 8 : 0)) + (digitone_ ? 12 : 0), py + 140, 74, 104 });
        const int out = py + 256;
        if (arpChannel_ != nullptr)
            arpChannel_->setBounds(px + 84, out, 92, 22);
        if (arpShift_ != nullptr)
            arpShift_->setBounds(px + 182, out, 100, 22);
        arpOutLabel_.setBounds(px + 288, out, 474, 22);
        arpView_.setBounds(px + 776, py + r1, 284, 196);
        if (digitone_)
            arpView_.setBounds(px + 12, py + 326, kPageW - 24, 164);
        if (arpVelocity_ != nullptr)
            arpVelocity_->setBounds(px + 832, out, 228, 22);
    }
    // Chords page: the harmony on the left (the map, the progression under it), how the
    // chords are played on the right (Rhythm, Voicing), the MIDI out along the bottom.
    {
        const int y = py + 48;
        chordOn_.button.setBounds(px + 22, y, 60, 26);
        chordKey_.box.setBounds(px + 92, y, 60, 26);
        chordMinor_.box.setBounds(px + 158, y, 86, 26);
        chordMode_.box.setBounds(px + 250, y, 112, 26);
        // The mode's own controls (only the ones that apply show).
        wanderBar_.setBounds(px + 368, y, 120, 26);
        chordRate_.box.setBounds(px + 494, y, 84, 26); // (updateChordPageLayout moves it beside Played by)
        chordPhrase_.box.setBounds(px + 584, y, 84, 26);
        catchButton_.setBounds(px + 674, y, 74, 26);
        chordReset_.box.setBounds(px + 458, y, 160, 26); // Progression: beside the chord length
        chartButton_.setBounds(px + 756, y, 76, 26);
        chordNowLabel_.setBounds(px + 840, y, 220, 26);
        harmonyPad_.setBounds(px + 22, py + 84, 646, 158);
        progression_.setBounds(px + 20, py + 250, 508, 30);
        addChord_.setBounds(px + 534, py + 250, 70, 30);
        clearProgression_.setBounds(px + 610, py + 250, 58, 30);
        useWalk_.setBounds(px + 534, py + 250, 134, 30);
        // Rhythm
        const int rx = px + 690, w = 370;
        chordPlay_.box.setBounds(rx, py + 100, 100, 26);
        chordPush_.box.setBounds(rx + 106, py + 100, 129, 26);
        chordRestrike_.box.setBounds(rx + 241, py + 100, 129, 26);
        chordStabEvery_.box.setBounds(rx + 106, py + 100, 129, 26);
        placeSmallKnob(chordStabChance_, rx + 258, py + 88);
        placeSmallKnob(chordGate_, rx + 318, py + 88);
        for (int v = 0; v < gristo::kNumVoices; ++v)
            chordStabs_[v].button.setBounds(rx + v * 38, py + 134, 36, 24);
        chordStabMute_.box.setBounds(rx + 241, py + 134, 129, 24);
        // Voicing
        chordVoicing_.box.setBounds(rx, py + 184, 166, 26);
        chordOctave_.box.setBounds(rx + 172, py + 184, 70, 26);
        chordStrumDir_.box.setBounds(rx + 248, py + 184, 122, 26);
        placeSmallKnob(chordStrum_, rx + 4, py + 214);
        placeSmallKnob(chordChance_, rx + 64, py + 214);
        placeSmallKnob(chordComp_, rx + 124, py + 214);
        // MIDI out
        chordOutLabel_.setBounds(rx + 184, py + 218, w - 184, 34);
        if (chordVelocity_ != nullptr)
            chordVelocity_->setBounds(rx + 60, py + 264, 116, 20);
        if (chordChannel_ != nullptr)
            chordChannel_->setBounds(rx + 184, py + 264, 88, 20);
        if (chordShift_ != nullptr)
            chordShift_->setBounds(rx + 278, py + 264, 92, 20);
    }
    if (page_ == kChordsPage) // where the chord length sits depends on the mode: before the captions are painted
        updateChordPageLayout(p::readEngineParams(processor_.state, processor_.modPoints).chords);
    if (digitone_)
        layoutDigitone();
    if (page_ == kPlayPage && !digitone_)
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
        mutateButton_.setBounds(px + 8 + 5 * kKnobSlotW, ky + 14, kKnobSlotW - 24, 36);
        mutateAmount_.setBounds(px + 8 + 5 * kKnobSlotW, ky + 58, kKnobSlotW - 24, 24);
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
        : selector_(manager, 0, 0, 1, 2, true, true, true, false), done_("Done")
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
    const bool digitone = processor_.isDigitoneEdition();
    if (holder == nullptr && !digitone)
        return;
    juce::Component::SafePointer<GristoEditor> safe(this);
    auto done = [safe] {
        if (safe == nullptr)
            return;
        if (auto* h = juce::StandalonePluginHolder::getInstance())
            h->saveAudioDeviceState();
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr)
                safe->settings_.reset();
        });
    };
    if (digitone)
        settings_ = makeDigitoneSetup(processor_, holder != nullptr ? &holder->deviceManager : nullptr, done);
    else
        settings_ = std::make_unique<SettingsOverlay>(holder->deviceManager, done);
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
