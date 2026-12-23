#include "DigitoneEditor.h"
#include "Theme.h"
#include "DigitoneMidi.h"

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace p = gristo::params;
using namespace theme;

namespace {

// Layout (design size 1200 x 750): the top bar with the scenes, then three panels
// (groove, tracks, chords) and along the bottom the drum pattern and the lanes.
constexpr int kTopH = 92;
constexpr int kPanelY = kTopH + 8, kPanelH = 400;
constexpr int kGrooveX = 8, kGrooveW = 340;
constexpr int kTracksX = kGrooveX + kGrooveW + 8, kTracksW = 472;
constexpr int kChordsX = kTracksX + kTracksW + 8, kChordsW = DigitoneView::kWidth - kChordsX - 8;
constexpr int kBottomY = kPanelY + kPanelH + 8, kBottomH = DigitoneView::kHeight - kBottomY - 8;
constexpr int kPatternW = 560;
constexpr int kRowH = 34;

juce::Colour partColour(int part)
{
    if (part < gristo::kNumVoices)
        return voiceColours[part];
    if (part < gristo::kNumVoices + gristo::kNumArps)
        return arpColours[part - gristo::kNumVoices];
    return colours::cool;
}

// What the part's one knob is: how busy a drum is, how many notes an arp plays, how
// many of a chord's notes sound.
juce::String amountId(int part)
{
    if (part < gristo::kNumVoices)
        return p::voiceId(p::fill, part);
    if (part < gristo::kNumVoices + gristo::kNumArps)
        return p::laneId(p::arpDensity, part - gristo::kNumVoices);
    return p::chordNoteChance;
}

juce::String channelId(int part)
{
    if (part < gristo::kNumVoices)
        return p::voiceId(p::voiceChannel, part);
    if (part < gristo::kNumVoices + gristo::kNumArps)
        return p::laneId(p::arpChannel, part - gristo::kNumVoices);
    return p::chordChannel;
}

void styleButton(juce::TextButton& b)
{
    b.setColour(juce::TextButton::buttonColourId, colours::surface);
    b.setColour(juce::TextButton::buttonOnColourId, colours::accent);
    b.setColour(juce::TextButton::textColourOffId, colours::text);
    b.setColour(juce::TextButton::textColourOnId, colours::background);
}

void styleCombo(juce::ComboBox& box)
{
    box.setColour(juce::ComboBox::backgroundColourId, colours::surface);
    box.setColour(juce::ComboBox::outlineColourId, colours::outline);
    box.setColour(juce::ComboBox::textColourId, colours::text);
}

} // namespace

// ---------------------------------------------------------------------------------

DigitoneView::DigitoneView(GristoProcessor& proc)
    : processor_(proc), mapPad_(proc.state, previewEngine_.map()), harmonyPad_(proc.state), patternView_(previewEngine_), laneEditor_(proc)
{
    setLookAndFeel(&lookAndFeel_.get());
    setWantsKeyboardFocus(true);

    // --- Top bar: transport, presets, undo / mutate / dice, the MIDI out and the scenes.
    for (auto* b : { &playButton_, &presetPrev_, &presetName_, &presetNext_, &undo_, &mutate_, &dice_, &clock_, &setup_ })
    {
        styleButton(*b);
        addAndMakeVisible(*b);
    }
    playButton_.setClickingTogglesState(true);
    playAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor_.state, p::freeRun, playButton_);
    clock_.setClickingTogglesState(true);
    clockAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor_.state, p::clockOut, clock_);
    tempo_.setSliderStyle(juce::Slider::LinearBar);
    tempo_.setTextValueSuffix(" bpm");
    tempo_.setColour(juce::Slider::trackColourId, colours::cool.withAlpha(0.5f));
    tempo_.setColour(juce::Slider::textBoxTextColourId, colours::text);
    tempo_.setColour(juce::Slider::textBoxOutlineColourId, colours::outline);
    tempo_.setColour(juce::Slider::backgroundColourId, colours::surface);
    addAndMakeVisible(tempo_);
    tempoAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor_.state, p::freeTempo, tempo_);
    tempo_.setNumDecimalPlacesToDisplay(1);
    presetPrev_.onClick = [this] { processor_.presets.step(-1); };
    presetNext_.onClick = [this] { processor_.presets.step(1); };
    presetName_.onClick = [this] { showPresetMenu(); };
    undo_.onClick = [this] { processor_.undo(); };
    mutate_.onClick = [this] { processor_.mutate(processor_.mutateAmount.load()); };
    dice_.onClick = [this] { processor_.diceAll(); };
    setup_.onClick = [this] {
        if (onSetupRequested)
            onSetupRequested();
    };
    for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
    {
        auto& b = scenes_[static_cast<size_t>(i)];
        b.setButtonText(juce::String(i + 1));
        styleButton(b);
        addAndMakeVisible(b);
        // A tap recalls a stored scene (on the next bar while playing) or stores an empty
        // one; a long press or right-click offers store over it and clear.
        b.onClick = [this, i] {
            const auto held = juce::Time::getCurrentTime() - juce::Desktop::getInstance().getMainMouseSource().getLastMouseDownTime();
            if (sceneMenuPress_ || held.inMilliseconds() > 600)
                return; // the menu opens instead (mouseUp)
            if (processor_.sceneUsed(i))
                processor_.recallScene(i);
            else
                processor_.storeScene(i);
        };
        b.addMouseListener(this, false);
    }

    // --- Groove: the map and three knobs.
    addAndMakeVisible(mapPad_);
    setupKnob(chaos_, p::chaos, "Chaos");
    setupKnob(variation_, p::variation, "Variation");
    setupKnob(shuffle_, p::shuffle, "Shuffle");

    // --- Tracks: each part, the Digitone track (MIDI channel) it plays.
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        auto& row = rows_[static_cast<size_t>(part)];
        const bool drum = part < gristo::kNumVoices;
        const bool arp = !drum && part < gristo::kNumVoices + gristo::kNumArps;
        if (!drum)
        {
            setupSwitch(row.on, row.onAttachment, arp ? p::laneId(p::arpOn, part - gristo::kNumVoices) : p::chordOn);
            row.on.setColour(juce::TextButton::buttonOnColourId, partColour(part));
        }
        if (arp)
        {
            setupSwitch(row.follow, row.followAttachment, p::laneId(p::arpFollow, part - gristo::kNumVoices));
            // Short names, as on the Digitone's own arpeggiator: D dotted, T triplet.
            for (int c = 0; c < static_cast<int>(gristo::ArpClock::Count); ++c)
                row.clock.addItem(c == 0 ? juce::String("Drums")
                                         : juce::String(gristo::arpClockName(static_cast<gristo::ArpClock>(c))).replace(" dotted", "D").replace(" triplet", "T"),
                                  c + 1);
            styleCombo(row.clock);
            addAndMakeVisible(row.clock);
            row.clockAttachment = std::make_unique<ComboIdAttachment>(*processor_.state.getParameter(p::laneId(p::arpClock, part - gristo::kNumVoices)), row.clock);
        }
        setupSwitch(row.mute, row.muteAttachment, p::voiceId(p::partMute, part));
        row.mute.setColour(juce::TextButton::buttonOnColourId, colours::hot);
        setupKnob(row.amount, amountId(part), drum ? "Fill" : arp ? "Notes" : "Chance", true);
        row.channelId = channelId(part);
        row.track.onStep = [this, part](int delta) { stepParameter(rows_[static_cast<size_t>(part)].channelId, delta); };
        addAndMakeVisible(row.track);
    }

    // --- Chords: the chord map and the few choices that shape the progression.
    addAndMakeVisible(harmonyPad_);
    harmonyPad_.onTouched = [this] { setParameter(p::chordOn, 1.0f); };
    const std::array<std::pair<juce::ComboBox*, const juce::String*>, 5> choices { { { &chordKey_, &p::chordKey },
                                                                                   { &chordScale_, &p::chordMinor },
                                                                                   { &chordBy_, &p::chordMode },
                                                                                   { &chordLength_, &p::chordRate },
                                                                                   { &chordPlay_, &p::chordPlay } } };
    for (size_t i = 0; i < choices.size(); ++i)
    {
        auto& [box, id] = choices[i];
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(processor_.state.getParameter(*id)))
            box->addItemList(choice->choices, 1);
        styleCombo(*box);
        addAndMakeVisible(*box);
        chordAttachments_[i] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor_.state, *id, *box);
    }
    setupKnob(wander_, p::chordWander, "Wander");

    // --- The drum pattern and the lanes (each can send a CC to the Digitone).
    addAndMakeVisible(patternView_);
    addAndMakeVisible(laneEditor_);
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        auto& tab = laneTabs_[static_cast<size_t>(lane)];
        tab.setButtonText("Lane " + juce::String(lane + 1));
        styleButton(tab);
        tab.setColour(juce::TextButton::buttonOnColourId, laneColours[lane]);
        tab.onClick = [this, lane] { selectLane(lane); };
        addAndMakeVisible(tab);
    }
    styleButton(shapes_);
    addAndMakeVisible(shapes_);
    // The safe pointer is made out here: MSVC can't take `this` in a nested lambda's capture.
    shapes_.onClick = [this, safe = juce::Component::SafePointer<DigitoneView>(this)] {
        LaneEditor::shapeMenu().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&shapes_),
                                              [safe](int result) {
                                                  if (safe != nullptr && result > 0)
                                                      safe->laneEditor_.applyShape(static_cast<gristo::ModShape>(result - 1));
                                              });
    };
    laneBars_.addItemList({ "1 bar", "2 bars", "4 bars" }, 1);
    styleCombo(laneBars_);
    addAndMakeVisible(laneBars_);
    laneCc_.onStep = [this](int delta) { stepParameter(p::laneId(p::laneCc, selectedLane_), delta); };
    laneChannel_.onStep = [this](int delta) { stepParameter(p::laneId(p::laneCcChannel, selectedLane_), delta); };
    addAndMakeVisible(laneCc_);
    addAndMakeVisible(laneChannel_);
    styleButton(laneTarget_);
    laneTarget_.onClick = [this] { showLaneTargetMenu(); };
    addAndMakeVisible(laneTarget_);
    selectLane(0);

    setSize(kWidth, kHeight); // last: lays out everything made above
    timerCallback();
    startTimerHz(30);
}

DigitoneView::~DigitoneView()
{
    stopTimer();
    for (auto& b : scenes_)
        b.removeMouseListener(this);
    setLookAndFeel(nullptr);
}

void DigitoneView::setupKnob(Knob& k, const juce::String& paramId, const juce::String& text, bool small)
{
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(small ? juce::Slider::NoTextBox : juce::Slider::TextBoxBelow, false, 64, 16);
    k.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    k.slider.setColour(juce::Slider::textBoxTextColourId, colours::text);
    addAndMakeVisible(k.slider);
    k.label.setText(text, juce::dontSendNotification);
    k.label.setJustificationType(small ? juce::Justification::centredLeft : juce::Justification::centred);
    k.label.setFont(juce::FontOptions(12.0f));
    k.label.setColour(juce::Label::textColourId, colours::dim);
    k.label.addMouseListener(&k.slider, false); // the name turns the knob too: a bigger target for a finger
    addAndMakeVisible(k.label);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor_.state, paramId, k.slider);
    if (auto* param = processor_.state.getParameter(paramId))
        k.slider.setDoubleClickReturnValue(true, param->convertFrom0to1(param->getDefaultValue()));
}

void DigitoneView::setupSwitch(juce::TextButton& b, std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& attachment,
                               const juce::String& paramId)
{
    styleButton(b);
    b.setClickingTogglesState(true);
    addAndMakeVisible(b);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor_.state, paramId, b);
}

void DigitoneView::setParameter(const juce::String& id, float value)
{
    if (auto* param = processor_.state.getParameter(id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(value));
        param->endChangeGesture();
    }
}

int DigitoneView::intParameter(const juce::String& id) const
{
    if (const auto* value = processor_.state.getRawParameterValue(id))
        return juce::roundToInt(value->load());
    return 0;
}

void DigitoneView::stepParameter(const juce::String& id, int delta)
{
    if (auto* param = processor_.state.getParameter(id))
    {
        const auto& range = param->getNormalisableRange();
        setParameter(id, juce::jlimit(range.start, range.end, static_cast<float>(intParameter(id) + delta)));
    }
}

void DigitoneView::selectLane(int lane)
{
    selectedLane_ = lane;
    laneEditor_.setLane(lane);
    for (int k = 0; k < gristo::kNumModLanes; ++k)
        laneTabs_[static_cast<size_t>(k)].setToggleState(k == lane, juce::dontSendNotification);
    laneBarsAttachment_.reset();
    laneBarsAttachment_ = std::make_unique<ComboIdAttachment>(*processor_.state.getParameter(p::laneId(p::modBars, lane)), laneBars_);
    repaint();
}

void DigitoneView::showPresetMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, "Init");
    juce::PopupMenu factory;
    const auto& presets = PresetManager::factoryPresets();
    for (int i = 0; i < static_cast<int>(presets.size()); ++i)
        factory.addItem(100 + i, presets[static_cast<size_t>(i)].name);
    menu.addSubMenu("Factory", factory);
    const auto user = processor_.presets.userPresets();
    if (!user.isEmpty())
    {
        juce::PopupMenu mine;
        for (int i = 0; i < user.size(); ++i)
            mine.addItem(1000 + i, user[i].getFileNameWithoutExtension());
        menu.addSubMenu("Yours", mine);
    }
    menu.addSeparator();
    menu.addItem(2, "Save as...");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetName_),
                       [safe = juce::Component::SafePointer<DigitoneView>(this), user](int result) {
                           if (safe == nullptr || result <= 0)
                               return;
                           auto& manager = safe->processor_.presets;
                           if (result == 1)
                               manager.loadInit();
                           else if (result >= 1000)
                               manager.loadFile(user[result - 1000]);
                           else if (result >= 100)
                               manager.loadFactory(result - 100);
                           else if (result == 2)
                           {
                               auto* window = new juce::AlertWindow("Save preset", "A name for it (saved with your Gristo presets):", juce::MessageBoxIconType::NoIcon);
                               window->addTextEditor("name", manager.currentName());
                               window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
                               window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                               window->enterModalState(true, juce::ModalCallbackFunction::create([safe, window](int button) {
                                   if (safe == nullptr || button != 1)
                                       return;
                                   const auto name = juce::File::createLegalFileName(window->getTextEditorContents("name").trim());
                                   if (name.isNotEmpty())
                                       safe->processor_.presets.saveFile(PresetManager::userFolder().getChildFile(name + PresetManager::kExtension), name);
                               }), true);
                           }
                       });
}

void DigitoneView::showLaneTargetMenu()
{
    // Grouped as on the Digitone's own pages; a pick sets the CC, and the channel when it
    // moves between a track and the FX channel.
    juce::PopupMenu menu;
    menu.addItem(1, "Off (no CC)");
    juce::String group;
    juce::PopupMenu sub;
    auto flush = [&] {
        if (group.isNotEmpty())
            menu.addSubMenu(group, sub);
        sub = {};
    };
    const int cc = intParameter(p::laneId(p::laneCc, selectedLane_));
    const int channel = intParameter(p::laneId(p::laneCcChannel, selectedLane_));
    const auto* current = digitone::findTarget(cc, channel);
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
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&laneTarget_),
                       [safe = juce::Component::SafePointer<DigitoneView>(this)](int result) {
                           if (safe == nullptr || result <= 0)
                               return;
                           const int lane = safe->selectedLane_;
                           if (result == 1)
                           {
                               safe->setParameter(p::laneId(p::laneCc, lane), 0.0f);
                               return;
                           }
                           const auto& t = digitone::kCcTargets[static_cast<size_t>(result - 100)];
                           safe->setParameter(p::laneId(p::laneCc, lane), static_cast<float>(t.cc));
                           const auto channelId = p::laneId(p::laneCcChannel, lane);
                           if (t.fx)
                               safe->setParameter(channelId, static_cast<float>(digitone::kFxChannel));
                           else if (safe->intParameter(channelId) == digitone::kFxChannel)
                               safe->setParameter(channelId, 1.0f); // back from the effects: the kick's track
                       });
}

void DigitoneView::showSceneMenu(int scene)
{
    juce::PopupMenu menu;
    menu.addItem(1, "Store here");
    menu.addItem(2, "Clear", processor_.sceneUsed(scene));
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&scenes_[static_cast<size_t>(scene)]),
                       [safe = juce::Component::SafePointer<DigitoneView>(this), scene](int result) {
                           if (safe == nullptr)
                               return;
                           if (result == 1)
                               safe->processor_.storeScene(scene);
                           else if (result == 2)
                               safe->processor_.clearScene(scene);
                       });
}

void DigitoneView::updateMidiStatus()
{
    // Where the notes go: the standalone app's MIDI output. Its messages are sent on a
    // background thread at their place in the block (about a millisecond), not all at
    // once when the block is handed over.
    juce::String status = "MIDI out: in the host";
    juce::Colour colour = colours::dim;
    if (juce::JUCEApplicationBase::isStandaloneApp())
    {
        status = "No MIDI out - tap Setup";
        colour = colours::hot;
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            if (auto* out = holder->deviceManager.getDefaultMidiOutput())
            {
                if (!out->isBackgroundThreadRunning())
                    out->startBackgroundThread();
                const auto name = out->getName();
                status = name;
                colour = name.containsIgnoreCase("digitone") ? juce::Colour(0xff81c784) : colours::accent;
            }
    }
    if (status != midiStatus_ || colour != midiStatusColour_)
    {
        midiStatus_ = status;
        midiStatusColour_ = colour;
        repaint(0, 0, kWidth, kTopH);
    }
}

void DigitoneView::mouseDown(const juce::MouseEvent& e)
{
    sceneMenuPress_ = e.mods.isPopupMenu();
}

bool DigitoneView::keyPressed(const juce::KeyPress& key)
{
    // The same keys as Gristo's.
    if (key == juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0))
        return processor_.canUndo() && (processor_.undo(), true);
    if (key == juce::KeyPress('y', juce::ModifierKeys::commandModifier, 0)
        || key == juce::KeyPress('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0))
        return processor_.canRedo() && (processor_.redo(), true);
    if (key.getModifiers().isAnyModifierKeyDown())
        return false;
    if (key.isKeyCode(juce::KeyPress::spaceKey))
        playButton_.triggerClick();
    else if (key == juce::KeyPress('m'))
        mutate_.triggerClick();
    else if (const int scene = key.getKeyCode() - '1'; scene >= 0 && scene < GristoProcessor::kNumScenes)
    {
        if (processor_.sceneUsed(scene)) // a key only recalls; storing takes a tap
            processor_.recallScene(scene);
    }
    else
        return false;
    return true;
}

void DigitoneView::mouseUp(const juce::MouseEvent& e)
{
    for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
        if (e.originalComponent == &scenes_[static_cast<size_t>(i)] && (sceneMenuPress_ || e.getLengthOfMousePress() > 600))
        {
            sceneMenuPress_ = false;
            showSceneMenu(i);
            return;
        }
    sceneMenuPress_ = false;
}

void DigitoneView::timerCallback()
{
    keepAppKeyFocus(*this);
    gristo::EngineParams params = p::readEngineParams(processor_.state, processor_.modPoints, &processor_.stepEdits, &processor_.circleSteps, &processor_.playedSteps);
    for (int k = 0; k < gristo::kNumLfos; ++k)
        params.modulation.lanes[static_cast<size_t>(gristo::kLfoSourceBase + k)].lfo.bpm = processor_.displayBpm.load();
    previewEngine_.setParams(params);
    mapPad_.refreshHeat(params);
    mapPad_.repaint();
    harmonyPad_.update(params.chords, processor_.displayChordCell.load());
    const bool playing = processor_.displayPlaying.load();
    patternView_.setPlayhead(processor_.heardPpq(), processor_.displayBpm.load(), playing);
    laneEditor_.repaint();

    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        auto& row = rows_[static_cast<size_t>(part)];
        row.track.setValue(intParameter(row.channelId));
        if (row.onAttachment != nullptr)
            row.on.setButtonText(row.on.getToggleState() ? "On" : "Off");
        float& a = activity_[static_cast<size_t>(part)];
        const float hit = processor_.displayActivity[static_cast<size_t>(part)].exchange(0.0f, std::memory_order_relaxed);
        const float next = std::max(a * 0.8f, hit > 0.0f ? 0.4f + 0.6f * hit : 0.0f);
        if (std::abs(next - a) > 0.01f)
            repaint(trackRowArea(part).removeFromLeft(24));
        a = next < 0.02f ? 0.0f : next;
    }
    {
        const int cc = intParameter(p::laneId(p::laneCc, selectedLane_));
        const int channel = intParameter(p::laneId(p::laneCcChannel, selectedLane_));
        laneCc_.setValue(cc);
        laneChannel_.setValue(channel);
        juce::String target = "Send to: nothing";
        if (cc > 0)
        {
            const auto* t = digitone::findTarget(cc, channel);
            target = t != nullptr ? juce::String(t->name) : "CC " + juce::String(cc);
            target << (channel == digitone::kFxChannel ? "  (FX)" : "  (track " + juce::String(channel) + ")");
        }
        if (laneTarget_.getButtonText() != target)
            laneTarget_.setButtonText(target);
    }

    undo_.setEnabled(processor_.canUndo());
    {
        const int current = processor_.currentScene.load(), pending = processor_.pendingScene.load();
        const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
        for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
        {
            auto& b = scenes_[static_cast<size_t>(i)];
            const auto colour = i == pending ? (blink ? colours::accent : colours::cool)
                              : i == current ? colours::accent
                              : processor_.sceneUsed(i) ? colours::cool : colours::surface;
            if (b.findColour(juce::TextButton::buttonColourId) != colour)
            {
                b.setColour(juce::TextButton::buttonColourId, colour);
                b.setColour(juce::TextButton::textColourOffId, i == current || (i == pending && blink) ? colours::background : colours::text);
            }
        }
    }
    const auto groove = mapPad_.nearestNodeName();
    const auto chord = harmonyPad_.playingName();
    if (groove != nearestGroove_ || chord != chordName_)
    {
        nearestGroove_ = groove;
        chordName_ = chord;
        repaint();
    }
    if (++presetRefresh_ >= 8)
    {
        presetRefresh_ = 0;
        auto& presets = processor_.presets;
        presetName_.setButtonText(presets.currentName() + (presets.isDirty() ? " *" : ""));
    }
    if (++statusRefresh_ >= 15)
    {
        statusRefresh_ = 0;
        updateMidiStatus();
    }
}

juce::Rectangle<int> DigitoneView::trackRowArea(int part) const
{
    return { kTracksX + 10, kPanelY + 34 + part * kRowH + (part >= gristo::kNumVoices ? 6 : 0), kTracksW - 20, kRowH - 4 };
}

void DigitoneView::paint(juce::Graphics& g)
{
    g.fillAll(colours::background);
    drawPanel(g, { 0, 0, kWidth, kTopH - 2 }, {});
    g.setColour(colours::dim);
    g.setFont(theme::titleFont());
    g.drawText("SCENES", 16, 56, 60, 28, juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(13.0f));
    g.setColour(midiStatusColour_);
    g.fillEllipse(static_cast<float>(kWidth - 404), 69.0f, 8.0f, 8.0f);
    g.setColour(colours::text);
    g.drawText(midiStatus_, kWidth - 390, 56, 260, 34, juce::Justification::centredLeft);

    drawPanel(g, { kGrooveX, kPanelY, kGrooveW, kPanelH }, "Groove");
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(12.0f));
    g.drawText("Near: " + nearestGroove_, kGrooveX + 14, kPanelY + kPanelH - 132, kGrooveW - 28, 16, juce::Justification::centredLeft);

    drawPanel(g, { kTracksX, kPanelY, kTracksW, kPanelH }, "Tracks");
    g.setColour(colours::faint);
    g.setFont(juce::FontOptions(11.0f));
    g.drawText("Digitone track (MIDI channel)", kTracksX + kTracksW - 200, kPanelY + 8, 186, 14, juce::Justification::centredRight);
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        auto r = trackRowArea(part);
        g.setColour(colours::surface.withAlpha(0.5f));
        g.fillRoundedRectangle(r.toFloat(), 6.0f);
        const auto colour = partColour(part);
        auto led = r.removeFromLeft(24).toFloat().withSizeKeepingCentre(10.0f, 10.0f);
        g.setColour(colour.withAlpha(0.25f + 0.75f * activity_[static_cast<size_t>(part)]));
        g.fillEllipse(led);
        g.setColour(colours::text);
        g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        g.drawText(gristo::partName(part), r.removeFromLeft(part < gristo::kNumVoices + gristo::kNumArps && part >= gristo::kNumVoices ? 46 : 66),
                   juce::Justification::centredLeft);
    }

    drawPanel(g, { kChordsX, kPanelY, kChordsW, kPanelH }, "Chords");
    g.setColour(colours::text);
    g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    g.drawText(chordName_, kChordsX + kChordsW - 150, kPanelY + 4, 136, 24, juce::Justification::centredRight);

    drawPanel(g, { 8, kBottomY, kPatternW, kBottomH }, "Drums");
    drawPanel(g, { 16 + kPatternW, kBottomY, kWidth - kPatternW - 24, kBottomH }, "Lanes");
    g.setColour(colours::faint);
    g.setFont(juce::FontOptions(11.0f));
    g.drawText("the lane moves a Digitone parameter: pick it, or set any CC and channel", 30 + kPatternW, kBottomY + kBottomH - 22, 420, 16,
               juce::Justification::centredLeft);
}

void DigitoneView::resized()
{
    // Top bar, first row
    int x = 12;
    playButton_.setBounds(x, 10, 84, 40);
    x += 92;
    tempo_.setBounds(x, 12, 140, 36);
    x += 152;
    presetPrev_.setBounds(x, 12, 36, 36);
    presetName_.setBounds(x + 40, 12, 220, 36);
    presetNext_.setBounds(x + 264, 12, 36, 36);
    x += 316;
    undo_.setBounds(x, 12, 72, 36);
    mutate_.setBounds(x + 78, 12, 84, 36);
    dice_.setBounds(x + 168, 12, 72, 36);
    clock_.setBounds(kWidth - 196, 12, 84, 36);
    setup_.setBounds(kWidth - 104, 12, 92, 36);
    // Second row: the scenes, the MIDI out
    for (int i = 0; i < GristoProcessor::kNumScenes; ++i)
        scenes_[static_cast<size_t>(i)].setBounds(84 + i * 48, 56, 42, 30);

    // Groove
    mapPad_.setBounds(kGrooveX + 12, kPanelY + 26, kGrooveW - 24, kPanelH - 166);
    const int knobY = kPanelY + kPanelH - 112;
    const int slot = (kGrooveW - 24) / 3;
    int k = 0;
    for (Knob* knob : { &chaos_, &variation_, &shuffle_ })
    {
        const int kx = kGrooveX + 12 + slot * k++;
        knob->slider.setBounds(kx + (slot - 76) / 2, knobY, 76, 80);
        knob->label.setBounds(kx, knobY + 82, slot, 18);
    }

    // Tracks
    for (int part = 0; part < gristo::kNumParts; ++part)
    {
        auto& row = rows_[static_cast<size_t>(part)];
        auto r = trackRowArea(part);
        r.removeFromLeft(24 + (row.clockAttachment != nullptr ? 46 : 68));
        row.track.setBounds(r.removeFromRight(76).reduced(0, 2));
        r.removeFromRight(6);
        auto knob = r.removeFromRight(84);
        row.amount.slider.setBounds(knob.removeFromLeft(34));
        row.amount.label.setBounds(knob.withTrimmedLeft(4));
        r.removeFromRight(4);
        row.mute.setBounds(r.removeFromRight(30).reduced(0, 2));
        r.removeFromRight(4);
        if (row.followAttachment != nullptr)
            row.follow.setBounds(r.removeFromRight(56).reduced(0, 2));
        r.removeFromRight(4);
        if (row.clockAttachment != nullptr)
        {
            row.clock.setBounds(r.removeFromRight(74).reduced(0, 2));
            r.removeFromRight(4);
        }
        if (row.onAttachment != nullptr)
            row.on.setBounds(r.removeFromRight(40).reduced(0, 2));
    }

    // Chords
    const int cx = kChordsX + 12, cw = kChordsW - 24;
    chordKey_.setBounds(cx, kPanelY + 30, 70, 30);
    chordScale_.setBounds(cx + 76, kPanelY + 30, 90, 30);
    chordBy_.setBounds(cx + 172, kPanelY + 30, cw - 172, 30);
    harmonyPad_.setBounds(cx, kPanelY + 68, cw, kPanelH - 190);
    const int rowY = kPanelY + kPanelH - 114;
    chordLength_.setBounds(cx, rowY + 20, 110, 30);
    chordPlay_.setBounds(cx + 116, rowY + 20, 100, 30);
    wander_.slider.setBounds(cx + cw - 96, rowY, 76, 80);
    wander_.label.setBounds(cx + cw - 116, rowY + 82, 116, 18);

    // Drums, then the lanes
    patternView_.setBounds(20, kBottomY + 26, kPatternW - 24, kBottomH - 38);
    const int lx = 28 + kPatternW, lw = kWidth - kPatternW - 48;
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        laneTabs_[static_cast<size_t>(lane)].setBounds(lx + lane * 70, kBottomY + 24, 64, 28);
    shapes_.setBounds(lx + 4 * 70 + 6, kBottomY + 24, 76, 28);
    laneBars_.setBounds(lx + lw - 86, kBottomY + 24, 86, 28);
    laneEditor_.setBounds(lx, kBottomY + 58, lw, kBottomH - 120);
    laneTarget_.setBounds(lx, kBottomY + kBottomH - 56, lw - 248, 30);
    laneCc_.setBounds(lx + lw - 236, kBottomY + kBottomH - 56, 112, 30);
    laneChannel_.setBounds(lx + lw - 116, kBottomY + kBottomH - 56, 116, 30);
}

// ---------------------------------------------------------------------------------

namespace {

// Full-screen: the MIDI and audio devices, and how to set up the Digitone.
class SetupOverlay : public juce::Component
{
public:
    SetupOverlay(juce::AudioDeviceManager* manager, GristoProcessor& processor, std::function<void()> onDone)
        : done_("Done")
    {
        if (manager != nullptr)
        {
            selector_ = std::make_unique<juce::AudioDeviceSelectorComponent>(*manager, 0, 0, 1, 2, true, true, true, false);
            addAndMakeVisible(*selector_);
        }
        styleButton(done_);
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
            selector_->setBounds(left.reduced(0, 0).removeFromTop(std::min(left.getHeight(), 520)));
            r.removeFromLeft(16);
        }
        help_.setBounds(r);
    }

private:
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector_;
    juce::TextEditor help_;
    juce::TextButton done_;
    juce::Label title_;
};

} // namespace

DigitoneEditor::DigitoneEditor(GristoProcessor& proc) : AudioProcessorEditor(proc), processor_(proc), view_(proc)
{
    addAndMakeVisible(view_);
    view_.onSetupRequested = [this] { showSetup(); };
#if JUCE_ANDROID || JUCE_IOS
    // The standalone window gives us the screen; the view scales to fit it.
    setSize(DigitoneView::kWidth, DigitoneView::kHeight);
#else
    setResizable(true, true);
    setResizeLimits(DigitoneView::kWidth / 2, DigitoneView::kHeight / 2, DigitoneView::kWidth * 2, DigitoneView::kHeight * 2);
    getConstrainer()->setFixedAspectRatio(static_cast<double>(DigitoneView::kWidth) / DigitoneView::kHeight);
    float scale = 1.0f;
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        scale = std::min(1.0f, std::min((static_cast<float>(display->userArea.getHeight()) - 90.0f) / DigitoneView::kHeight,
                                        (static_cast<float>(display->userArea.getWidth()) - 20.0f) / DigitoneView::kWidth));
    setSize(juce::roundToInt(DigitoneView::kWidth * scale), juce::roundToInt(DigitoneView::kHeight * scale));
#endif
}

void DigitoneEditor::paint(juce::Graphics& g) { g.fillAll(colours::background); }

void DigitoneEditor::resized()
{
    const float scale = std::min(static_cast<float>(getWidth()) / DigitoneView::kWidth, static_cast<float>(getHeight()) / DigitoneView::kHeight);
    const float dx = (static_cast<float>(getWidth()) - DigitoneView::kWidth * scale) * 0.5f;
    const float dy = (static_cast<float>(getHeight()) - DigitoneView::kHeight * scale) * 0.5f;
    view_.setTransform(juce::AffineTransform::scale(scale).translated(dx, dy));
    if (setup_ != nullptr)
        setup_->setBounds(getLocalBounds());
}

void DigitoneEditor::showSetup()
{
    juce::AudioDeviceManager* manager = nullptr;
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        manager = &holder->deviceManager;
    juce::Component::SafePointer<DigitoneEditor> safe(this);
    setup_ = std::make_unique<SetupOverlay>(manager, processor_, [safe] {
        if (safe == nullptr)
            return;
        if (auto* h = juce::StandalonePluginHolder::getInstance())
            h->saveAudioDeviceState();
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr)
                safe->setup_.reset();
        });
    });
    addAndMakeVisible(*setup_);
    setup_->setBounds(getLocalBounds());
}
