// The Digitone edition's own parts of the editor. It is Gristo's editor without the
// sounds: everything that sequences is shared, and what this file adds is where it all
// goes (each part's Digitone track, what the lanes move there, the MIDI output). The
// room the sound panels leave goes to the chords, the arps' notes and the drums' bars.
// (A part of GristoView.)

#include "EditorLayout.h"
#include "DigitoneMidi.h"

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace {

// The Digitone page: the tracks on the left, the lanes and the notes on the right.
constexpr int kTracksW = 400, kSendsX = kPageX + kTracksW + 8, kSendsW = kPageW - kTracksW - 8;
constexpr int kSendsH = 244;
constexpr int trackRowY(int part) { return kPageY + 58 + part * 42; }
constexpr int sendRowY(int lane) { return kPageY + 58 + lane * 42; }

juce::String channelId(int part)
{
    if (part < gristo::kNumVoices)
        return p::voiceId(p::voiceChannel, part);
    if (part < gristo::kNumVoices + gristo::kNumArps)
        return p::laneId(p::arpChannel, part - gristo::kNumVoices);
    return p::chordChannel;
}

} // namespace

void GristoView::setupDigitone()
{
    auto& st = processor_.state;
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        const auto i = static_cast<size_t>(part);
        const juce::String name(gristo::partName(part));
        trackChannel_[i] = std::make_unique<NumberSelector>(*st.getParameter(channelId(part)), "Track ", 1, 16);
        addAndMakeVisible(*trackChannel_[i]);
        setHelp(*trackChannel_[i], name + " track", "The Digitone track this part plays: its MIDI channel (tracks 1-16 are on channels 1-16 unless you changed them there). "
                                                    "Click for a list, scroll to step.");
        if (part < gristo::kNumVoices)
        {
            trackNote_[i] = std::make_unique<NoteSelector>(*st.getParameter(p::voiceId(p::note, part)));
            addAndMakeVisible(*trackNote_[i]);
            setHelp(*trackNote_[i], name + " note", "The note this drum sends. Middle C (60) plays the track's sound at its own pitch.");
            auto& plays = drumPlays_[i];
            setupChoice(plays, p::voiceId(p::voiceCondition, part), "Plays");
            plays.label.setVisible(false);
            setHelp(plays.box, name + " plays", "Which times round this drum plays: always, or only some of the bars.");
        }
        else
        {
            const bool arp = part < gristo::kNumVoices + gristo::kNumArps;
            auto& shift = trackShift_[static_cast<size_t>(part - gristo::kNumVoices)];
            shift = std::make_unique<NumberSelector>(*st.getParameter(arp ? p::laneId(p::arpShift, part - gristo::kNumVoices) : p::chordShift),
                                                     "Shift ", -60, 60, " st", 12, true);
            addAndMakeVisible(*shift);
            setHelp(*shift, name + " shift", "Moves the notes sent to the Digitone up or down, in semitones.");
        }
    }
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        auto& send = laneSends_[static_cast<size_t>(lane)];
        send.target.onClick = [this, lane] { showLaneTargetMenu(lane, laneSends_[static_cast<size_t>(lane)].target); };
        addAndMakeVisible(send.target);
        send.cc = std::make_unique<NumberSelector>(*st.getParameter(p::laneId(p::laneCc, lane)), "CC ", 0, 127);
        send.channel = std::make_unique<NumberSelector>(*st.getParameter(p::laneId(p::laneCcChannel, lane)), "Track ", 1, 16);
        addAndMakeVisible(*send.cc);
        addAndMakeVisible(*send.channel);
        const juce::String name = "Lane " + juce::String(lane + 1);
        setHelp(send.target, name + " moves", "What this lane moves on the Digitone: filter, amp, sends, LFOs, the synth's first page, or an effect.");
        setHelp(*send.cc, name + " CC", "The controller number sent. 0: none. Any number works, also for other gear.");
        setHelp(*send.channel, name + " track", "The track whose sound the lane moves (effects: the Digitone's FX control channel).");
    }
    noteLength_.label.setText("Note Length", juce::dontSendNotification);
    laneSend_.onClick = [this] {
        if (selectedSource_ < gristo::kNumModLanes)
            showLaneTargetMenu(selectedSource_, laneSend_);
    };
    addAndMakeVisible(laneSend_);
    setHelp(laneSend_, "Lane to the Digitone", "What the shown lane also moves on the Digitone itself. The track is on the Digitone page.");
    setupButton_.onClick = [this] {
        if (onSettingsRequested)
            onSettingsRequested();
    };
    addAndMakeVisible(setupButton_);
    setHelp(setupButton_, "MIDI out and setup", "Where the MIDI goes (green: a Digitone). Click to pick the output, and for what to set on the Digitone.");
    setHelp(partSelect_[gristo::kNumParts], "Digitone", "Which track each part plays, and what the lanes move on the Digitone.");
}

std::vector<juce::Component*> GristoView::soundComponents()
{
    std::vector<juce::Component*> list { &levelBar_, &partSelect_[kRingsPart], &partSelect_[kMixerPart], &voiceTabs_[2], &voiceTabs_[kShapeTab],
                                         &soundKit_.box, &soundKit_.label, &grit_.box };
    for (Knob* k : { &kitTune_, &kitDecay_, &kitTone_, &kitDrive_, &dirt_, &space_ })
    {
        list.push_back(&k->slider);
        list.push_back(&k->label);
    }
    for (int synth = 0; synth < gristo::sound::kNumSynths; ++synth)
        for (auto* c : synthComponents(synth))
            list.push_back(c);
    for (auto* c : masterPageComponents())
        if (c != &noteLength_.slider && c != &noteLength_.label)
            list.push_back(c);
    for (int section : { static_cast<int>(GristoProcessor::DiceKit), static_cast<int>(GristoProcessor::DiceSound1), static_cast<int>(GristoProcessor::DiceSound2),
                         static_cast<int>(GristoProcessor::DiceSound3), static_cast<int>(GristoProcessor::DiceSound4) })
    {
        list.push_back(&diceButtons_[section]);
        list.push_back(&keepButtons_[section]);
    }
    return list;
}

void GristoView::showDigitone()
{
    for (auto* c : soundComponents())
        if (c != nullptr)
            c->setVisible(false);
    if (kIsMobile)
        sizeButton_.setVisible(false); // the MIDI out button opens the same settings
    const bool own = page_ == kMasterPage;
    for (auto& t : trackChannel_)
        t->setVisible(own);
    for (auto& n : trackNote_)
        n->setVisible(own);
    for (auto& s : trackShift_)
        s->setVisible(own);
    for (auto& send : laneSends_)
        for (juce::Component* c : std::initializer_list<juce::Component*> { &send.target, send.cc.get(), send.channel.get() })
            c->setVisible(own);
    for (auto& plays : drumPlays_)
        plays.box.setVisible(page_ == 0);
    updateDigitone();
}

void GristoView::updateDigitone()
{
    auto show = [this](juce::Component& c, bool visible) {
        if (c.isVisible() != visible)
        {
            c.setVisible(visible);
            repaint(); // the captions painted beside it
        }
    };
    // The Play page shows the chord mode's own controls, as the chords page does.
    if (page_ == kPlayPage)
    {
        const auto mode = static_cast<gristo::HarmonyMode>(juce::roundToInt(processor_.state.getRawParameterValue(p::chordMode)->load()));
        const bool wander = mode == gristo::HarmonyMode::Wander, progression = mode == gristo::HarmonyMode::Progression;
        for (juce::Component* c : std::initializer_list<juce::Component*> { &wanderBar_, &catchButton_, &useWalk_ })
            show(*c, wander);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &addChord_, &clearProgression_ })
            show(*c, progression);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &progression_, &chordRate_.box })
            show(*c, wander || progression);
        show(chordPlay_.box, true);
        show(chordWander_.slider, false);
        show(chordWander_.label, false);
    }
    show(laneSend_, page_ != kPlayPage && selectedSource_ < gristo::kNumModLanes);
    if (laneSend_.isVisible())
        if (const auto text = "Digitone: " + laneTargetText(selectedSource_); laneSend_.getButtonText() != text)
            laneSend_.setButtonText(text);
    if (page_ == kMasterPage)
        for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
            if (auto& b = laneSends_[static_cast<size_t>(lane)].target; b.getButtonText() != laneTargetText(lane))
                b.setButtonText(laneTargetText(lane));

    if (midiStatusTicks_-- > 0) // twice a second is plenty
        return;
    midiStatusTicks_ = 15;
    juce::String status = "Setup";
    juce::Colour colour = colours::text;
    if (juce::JUCEApplicationBase::isStandaloneApp())
    {
        status = "No MIDI out";
        colour = colours::hot;
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            if (auto* out = holder->deviceManager.getDefaultMidiOutput())
            {
                status = out->getName();
                colour = status.containsIgnoreCase("digitone") ? juce::Colour(0xff81c784) : colours::accent;
            }
    }
    if (setupButton_.getButtonText() != status)
    {
        setupButton_.setButtonText(status);
        setupButton_.setColour(juce::TextButton::textColourOffId, colour);
    }
}

juce::String GristoView::laneTargetText(int lane) const
{
    auto value = [this](const juce::String& id) { return juce::roundToInt(processor_.state.getRawParameterValue(id)->load()); };
    const int cc = value(p::laneId(p::laneCc, lane)), channel = value(p::laneId(p::laneCcChannel, lane));
    if (cc <= 0)
        return "nothing";
    const auto* target = digitone::findTarget(cc, channel);
    const juce::String name = target != nullptr ? juce::String(target->name) : "CC " + juce::String(cc);
    return target != nullptr && target->fx ? name : name + ", track " + juce::String(channel);
}

void GristoView::showLaneTargetMenu(int lane, juce::Component& at)
{
    // Grouped as on the Digitone's own pages; a pick sets the CC, and the channel when it
    // moves between a track and the FX channel.
    auto value = [this](const juce::String& id) { return juce::roundToInt(processor_.state.getRawParameterValue(id)->load()); };
    const auto* current = digitone::findTarget(value(p::laneId(p::laneCc, lane)), value(p::laneId(p::laneCcChannel, lane)));
    juce::PopupMenu menu, sub;
    menu.addItem(1, "Nothing (no CC)", true, value(p::laneId(p::laneCc, lane)) <= 0);
    juce::String group;
    auto flush = [&] {
        if (group.isNotEmpty())
            menu.addSubMenu(group, sub);
        sub = {};
    };
    for (size_t i = 0; i < digitone::kCcTargets.size(); ++i)
    {
        const auto& t = digitone::kCcTargets[i];
        if (group != t.group)
        {
            flush();
            group = t.group;
        }
        sub.addItem(100 + static_cast<int>(i), juce::String(t.name) + "  (CC " + juce::String(t.cc) + ")", true, &t == current);
    }
    flush();
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&at),
                       [safe = juce::Component::SafePointer<GristoView>(this), lane](int result) {
                           if (safe == nullptr || result <= 0)
                               return;
                           if (result == 1)
                           {
                               safe->setParameter(p::laneId(p::laneCc, lane), 0.0f);
                               return;
                           }
                           const auto& t = digitone::kCcTargets[static_cast<size_t>(result - 100)];
                           safe->setParameter(p::laneId(p::laneCc, lane), static_cast<float>(t.cc));
                           const auto id = p::laneId(p::laneCcChannel, lane);
                           if (t.fx)
                               safe->setParameter(id, static_cast<float>(digitone::kFxChannel));
                           else if (juce::roundToInt(safe->processor_.state.getRawParameterValue(id)->load()) == digitone::kFxChannel)
                               safe->setParameter(id, 1.0f); // back from the effects: the kick's track
                       });
}

void GristoView::layoutDigitone()
{
    const int px = kPageX, py = kPageY;
    setupButton_.setBounds(652, 8, 110, 28); // in the sounds' Level's place
    partSelect_[gristo::kNumParts].setBounds(18, partRowY(gristo::kNumParts), 84, 28);
    partSelect_[kLoopsPart].setBounds(104, partRowY(gristo::kNumParts), 84, 28);

    // The routing gets a fifth row: what the lane moves on the Digitone.
    for (int s = 0; s < gristo::kModSlotsPerLane; ++s)
    {
        slots_[s].target.setBounds(kSlotX, kTimelineY + 36 + s * 30, 190, 26);
        slots_[s].amount.setBounds(kSlotX + 196, kTimelineY + 36 + s * 30, 98, 26);
    }
    laneSend_.setBounds(kSlotX, kTimelineY + 36 + gristo::kModSlotsPerLane * 30, 294, 26);

    for (int v = 0; v < gristo::kNumVoices; ++v)
        drumPlays_[static_cast<size_t>(v)].box.setBounds(px + 898, py + 40 + v * 42, 160, 28);

    // The Digitone page
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        const auto i = static_cast<size_t>(part);
        trackChannel_[i]->setBounds(px + 130, trackRowY(part), 110, 28);
        if (part < gristo::kNumVoices)
            trackNote_[i]->setBounds(px + 252, trackRowY(part), 126, 28);
        else
            trackShift_[static_cast<size_t>(part - gristo::kNumVoices)]->setBounds(px + 252, trackRowY(part), 126, 28);
    }
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        auto& send = laneSends_[static_cast<size_t>(lane)];
        send.target.setBounds(kSendsX + 90, sendRowY(lane), 300, 28);
        send.cc->setBounds(kSendsX + 402, sendRowY(lane), 100, 28);
        send.channel->setBounds(kSendsX + 514, sendRowY(lane), 128, 28);
    }
    placeKnob(noteLength_, { kSendsX + 20, py + kSendsH + 44, 110, 130 });

    if (page_ == kChordsPage)
    {
        // The map and the progression at a size to work in, the styles under the voicing.
        const int rx = px + 690;
        harmonyPad_.setBounds(px + 22, py + 84, 646, 330);
        progression_.setBounds(px + 20, py + 424, 508, 62);
        addChord_.setBounds(px + 534, py + 424, 134, 29);
        clearProgression_.setBounds(px + 534, py + 457, 134, 29);
        useWalk_.setBounds(px + 534, py + 424, 134, 62);
        styleBox_.setBounds(rx, py + 322, 370, 26);
        styleList_.setBounds(rx, py + 354, 370, 134);
    }
    if (page_ == kPlayPage)
    {
        const int cx = px + 414, hx = px + 962;
        mapPad_.setBounds(px + 12, py + 26, 392, kPadPanelH - 56);
        nodeLabel_.setBounds(px + 12, py + kPadPanelH - 26, 392, 18);
        circleView_.setBounds(px + 12, py + 26, 392, kPadPanelH - 56);
        patternMode_.box.setBounds(cx, py + 28, 106, 26);
        circlesButton_.setBounds(cx, py + 62, 106, 26);
        linear_.button.setBounds(cx, py + 62, 106, 28);
        timing_.label.setBounds(cx, py + 104, 106, 14);
        timing_.box.setBounds(cx, py + 120, 106, 26);
        feeling_.label.setBounds(cx, py + 156, 106, 14);
        feeling_.box.setBounds(cx, py + 172, 106, 26);
        // Harmony: the progression as large as the map allows.
        harmonyPad_.setBounds(px + 552, py + 26, 400, 278);
        progression_.setBounds(px + 550, py + 312, 404, 58);
        chordNowLabel_.setBounds(px + 552, py + kPadPanelH - 27, 230, 18);
        wanderBar_.setBounds(px + 792, py + kPadPanelH - 28, 160, 20);
        chordOn_.button.setBounds(hx, py + 26, 98, 28);
        chordKey_.box.setBounds(hx, py + 78, 98, 26);
        chordMinor_.box.setBounds(hx, py + 108, 98, 26);
        chordMode_.box.setBounds(hx, py + 158, 98, 26);
        chordRate_.box.setBounds(hx, py + 206, 98, 26);
        chordPlay_.box.setBounds(hx, py + 254, 98, 26);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &addChord_, &useWalk_ })
            c->setBounds(hx, py + 296, 98, 28);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &clearProgression_, &catchButton_ })
            c->setBounds(hx, py + 330, 98, 28);
        chartButton_.setBounds(hx, py + 364, 98, 28);
        // Three big knobs: Dirt and Space are the sounds'.
        const int ky = py + kPadPanelH + 14;
        Knob* big[] = { &busy_, &loose_, &wild_ };
        constexpr int slot = 5 * kKnobSlotW / 3;
        for (int i = 0; i < 3; ++i)
            placeKnob(*big[i], { px + 8 + i * slot + (slot - 112) / 2, ky, 112, kKnobPanelH - 30 });
        mutateButton_.setBounds(px + 8 + 5 * kKnobSlotW, ky + 14, kKnobSlotW - 24, 36);
        mutateAmount_.setBounds(px + 8 + 5 * kKnobSlotW, ky + 58, kKnobSlotW - 24, 24);
        timelineView_.setBounds(kPageX + 10, kPlayTimelineY + 8, kPageW - 20, kHeight - kPlayTimelineY - 22);
    }
}

void GristoView::paintDigitonePage(juce::Graphics& g)
{
    const int px = kPageX, py = kPageY;
    drawPanel(g, { px, py, kTracksW, kPageH }, "Tracks");
    drawPanel(g, { kSendsX, py, kSendsW, kSendsH }, "The lanes move the Digitone");
    drawPanel(g, { kSendsX, py + kSendsH + 8, kSendsW, kPageH - kSendsH - 8 }, "Notes");
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(11.5f));
    g.drawText("Digitone track", px + 131, py + 40, 110, 14, juce::Justification::centredLeft);
    g.drawText("Note / shift", px + 253, py + 40, 120, 14, juce::Justification::centredLeft);
    g.drawText("Moves", kSendsX + 91, py + 40, 200, 14, juce::Justification::centredLeft);
    g.drawText("or any controller", kSendsX + 403, py + 40, 110, 14, juce::Justification::centredLeft);
    g.drawText("on", kSendsX + 515, py + 40, 110, 14, juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        g.setColour(partColour(part));
        g.drawText(gristo::partName(part), px + 24, trackRowY(part), 100, 28, juce::Justification::centredLeft);
    }
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        g.setColour(sourceColour(lane));
        g.drawText("Lane " + juce::String(lane + 1), kSendsX + 24, sendRowY(lane), 64, 28, juce::Justification::centredLeft);
    }
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(12.0f));
    g.drawFittedText("Note Length is how long the drums' notes last. An arp's is its Gate, a chord's is how it is played (Held, Stabs).\n\n"
                     "Draw the lanes below. A lane can move the Digitone and Gristo's own controls at once (Routing, on the right). "
                     "It sends a value a step, only when it changes.\n\n"
                     "For the effects, set FX CONTROL CH to 16 on the Digitone: the MIDI out button at the top lists all it needs.",
                     { kSendsX + 160, py + kSendsH + 40, kSendsW - 184, 180 }, juce::Justification::topLeft, 12);
}

// ---------------------------------------------------------------------------------
// Setup

namespace {

// Full-screen: the MIDI and audio devices, and how to set up the Digitone.
class SetupOverlay : public juce::Component
{
public:
    SetupOverlay(juce::AudioDeviceManager* manager, GristoProcessor& processor, std::function<void()> onDone)
        : manager_(manager), processor_(processor), done_("Done")
    {
        audioIn_ = makeAudioInPanel(processor, manager, [this] { makeSelector(); });
        addChildComponent(*audioIn_);
        makeSelector();
        for (auto* tab : { &connectTab_, &audioTab_ })
        {
            tab->setClickingTogglesState(true);
            tab->setRadioGroupId(1);
            tab->setColour(juce::TextButton::buttonOnColourId, colours::accent);
            tab->onClick = [this] {
                help_.setVisible(connectTab_.getToggleState());
                audioIn_->setVisible(audioTab_.getToggleState());
            };
            addAndMakeVisible(*tab);
        }
        connectTab_.setToggleState(true, juce::dontSendNotification);
        done_.setColour(juce::TextButton::buttonColourId, colours::accent);
        done_.setColour(juce::TextButton::textColourOffId, colours::background);
        done_.onClick = std::move(onDone);
        addAndMakeVisible(done_);

        juce::String text;
        // The steps, as the Digitone II manual (OS 1.12) names its menus.
        text << "1. Cable: the Digitone II has a USB-B port. From a tablet: a USB-C to USB-B cable (or a USB-C "
                "adapter on the included A-to-B cable); the tablet is the host. From a computer: the included cable.\n"
                "2. SETTINGS > SYSTEM > USB CONFIG: USB MIDI (or USB AUDIO/MIDI).\n"
                "3. SETTINGS > MIDI CONFIG > PORT CONFIG: INPUT FROM: USB (or MIDI+USB); RECEIVE NOTES and "
                "RECEIVE CC/NRPN on.\n"
                "4. SETTINGS > MIDI CONFIG > SYNC: CLOCK RECEIVE and TRANSPORT RECEIVE on, so it follows Play.\n"
                "5. SETTINGS > MIDI CONFIG > CHANNELS: tracks 1-16 are on channels 1-16 by default, which is "
                "what Gristo plays below. For lanes on the delay, reverb, chorus or compressor set FX CONTROL CH "
                "to " << digitone::kFxChannel << " (track " << digitone::kFxChannel << " then shares it: leave it empty).\n"
                "6. Pick the Digitone as the MIDI output here.\n\n"
                "Gristo part  ->  Digitone track (MIDI channel)\n";
        auto value = [&processor](const juce::String& id) { return juce::roundToInt(processor.state.getRawParameterValue(id)->load()); };
        for (int part = 0; part < gristo::kNumParts; ++part)
            text << "   " << gristo::partName(part) << "  ->  " << value(channelId(part)) << "\n";
        text << "\nEvery drum plays note 60 by default (C5 in Elektron's naming, middle C): the track's own sound "
                "at its own pitch. Arps and chords play their notes as they are. The Digitone's own trigs "
                "still play along with the clock: start from an empty pattern to hear Gristo alone, or layer "
                "them. Each lane can move one Digitone parameter (Filter Frequency, sends, LFO depth...) on a "
                "track, or an effect on the FX channel.";
        help_.setMultiLine(true);
        help_.setReadOnly(true);
        help_.setText(text, false);
        help_.setColour(juce::TextEditor::backgroundColourId, colours::panel);
        help_.setColour(juce::TextEditor::textColourId, colours::text);
        help_.setColour(juce::TextEditor::outlineColourId, colours::outline);
        help_.setFont(juce::FontOptions(14.0f));
        addAndMakeVisible(help_);
        title_.setText("Setup", juce::dontSendNotification);
        title_.setFont(juce::FontOptions(20.0f, juce::Font::bold));
        title_.setColour(juce::Label::textColourId, colours::text);
        addAndMakeVisible(title_);
    }
    void paint(juce::Graphics& g) override { g.fillAll(colours::background.withAlpha(0.98f)); }
    void resized() override
    {
        auto r = getLocalBounds().reduced(16);
        auto top = r.removeFromTop(48);
        done_.setBounds(top.removeFromRight(140).reduced(0, 4));
        title_.setBounds(top);
        r.removeFromTop(8);
        if (selector_ != nullptr)
        {
            auto left = r.removeFromLeft(r.getWidth() / 2);
            selector_->setBounds(left.removeFromTop(std::min(left.getHeight(), 520)));
            r.removeFromLeft(16);
        }
        auto tabs = r.removeFromTop(40);
        connectTab_.setBounds(tabs.removeFromLeft(tabs.getWidth() / 2).reduced(0, 2).withTrimmedRight(4));
        audioTab_.setBounds(tabs.reduced(0, 2).withTrimmedLeft(4));
        r.removeFromTop(8);
        help_.setBounds(r);
        audioIn_->setBounds(r);
    }

private:
    void makeSelector() // with the inputs listed only while the audio input is on
    {
        if (manager_ == nullptr)
            return;
        const int inputs = processor_.getMainBusNumInputChannels();
        selector_ = std::make_unique<juce::AudioDeviceSelectorComponent>(*manager_, 0, inputs, 1, 2, true, true, true, false);
        addAndMakeVisible(*selector_);
        resized();
    }

    juce::AudioDeviceManager* manager_;
    GristoProcessor& processor_;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector_;
    std::unique_ptr<juce::Component> audioIn_;
    juce::TextButton connectTab_ { "Connect the Digitone" }, audioTab_ { "Audio input" };
    juce::TextEditor help_;
    juce::TextButton done_;
    juce::Label title_;
};

} // namespace

std::unique_ptr<juce::Component> makeDigitoneSetup(GristoProcessor& processor, juce::AudioDeviceManager* manager, std::function<void()> onDone)
{
    return std::make_unique<SetupOverlay>(manager, processor, std::move(onDone));
}
