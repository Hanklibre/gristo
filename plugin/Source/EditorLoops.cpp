// The Loops page: four loops side by side, each with its layers, changers and channel, and
// on the right what is shared, on two tabs: how recording goes and the live input with its
// tuning; and the effects, the reverb and echo everything can be sent to and the tape and
// filter over all loops. (A part of GristoView; the looper itself is gristo/sound/Looper.h.)

#include "EditorLayout.h"

namespace {

using gristo::sound::kNumLoops;
using gristo::sound::Looper;
using gristo::sound::LoopState;
constexpr int kLoopW = 196, kSideX = kPageX + kNumLoops * kLoopW + 6, kSideW = kPageW - kNumLoops * kLoopW - 6;
constexpr int kMeterBands = gristo::sound::kSpaceBands;
constexpr int loopX(int loop) { return kPageX + loop * kLoopW; }
// The side panel's sections
constexpr int kLiveY = kPageY + 206, kTuneY = kPageY + 288;                                                          // Record
constexpr int kReverbY = kPageY + 40, kEchoY = kPageY + 190, kAllY = kPageY + 322, kFilterY = kAllY + 64, kYieldY = kAllY + 114; // Effects

juce::Rectangle<int> cutsArea(int loop) { return { loopX(loop) + 148, kPageY + 452, 38, 22 }; }

juce::String pitchName(float note)
{
    return juce::MidiMessage::getMidiNoteName(juce::roundToInt(note), true, true, 3);
}

} // namespace

void GristoView::setupLoops()
{
    using T = ControlTarget;
    auto action = [this](juce::Component& c, int what, int arg) { learnables_[&c] = T::act(what, arg); };
    for (int k = 0; k < kNumLoops; ++k)
    {
        auto& s = loopStrips_[static_cast<size_t>(k)];
        const juce::String name = "Loop " + juce::String(k + 1);
        s.pad.onPress = [this, k] { processor_.loopAction(T::LoopPress, k); };
        s.pad.onLayer = [this, k](int layers) {
            if (auto* l = processor_.looper())
                l->toLayer(k, layers);
        };
        addAndMakeVisible(s.pad);
        action(s.pad, T::LoopPress, k);
        setHelp(s.pad, name, "Tap: record from the bar line. Then: play, overdub, play... A little late still catches the whole bar. "
                             "The blocks under it are its layers: tap one to go back or forward to it.");
        const struct { juce::TextButton& button; const char* text; int what; const char* help; } buttons[] = {
            { s.undo, "Undo", T::LoopUndo, "Takes the last layer off. Again: the one before. Also brings a cleared loop back." },
            { s.redo, "Redo", T::LoopRedo, "Puts the layer back on. Playing something new after an undo drops what was undone." },
            { s.once, "Once", T::LoopOnce, "Overdubs exactly one round and stops by itself. With Overdub on Into the loop it prints the changers all the way round, without playing a thing." },
            { s.clear, "Clear", T::LoopClear, "Empties the loop. Undo brings it back." },
        };
        for (const auto& b : buttons)
        {
            b.button.setButtonText(b.text);
            b.button.onClick = [this, k, what = b.what] { processor_.loopAction(what, k); };
            addAndMakeVisible(b.button);
            action(b.button, b.what, k);
            setHelp(b.button, name + " " + juce::String(b.text).toLowerCase(), b.help);
        }
        for (int slot = 0; slot < 2; ++slot)
        {
            auto& c = s.changers[static_cast<size_t>(slot)];
            setupChoice(c.fx, p::slotId(p::loopFx, k, slot), {});
            c.fx.label.setVisible(false);
            setHelp(c.fx.box, name + " changer", "What the knob under it does. Every changer rests at 12 o'clock and does one thing to the left, another to the right.");
            setupKnob(c.knob, p::slotId(p::loopFxKnob, k, slot), {});
            c.knob.label.setVisible(false);
            c.knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, true, 84, 15);
            c.knob.slider.textFromValueFunction = [this, k, slot](double v) {
                const auto* choice = processor_.state.getRawParameterValue(p::slotId(p::loopFx, k, slot));
                return juce::String(gristo::sound::loopFxText(static_cast<gristo::sound::LoopFx>(juce::roundToInt(choice->load())), static_cast<float>(v)));
            };
            c.knob.slider.updateText();
            setHelp(c.knob, name + " changer amount", "12 o'clock: nothing. Double-click goes back there. Drop a lane on it to move it with the song.");
            c.on.setButtonText("On");
            addAndMakeVisible(c.on);
            c.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor_.state, p::slotId(p::loopFxOn, k, slot), c.on);
            learnables_[&c.on] = T::toggle(p::slotId(p::loopFxOn, k, slot));
            setHelp(c.on, name + " changer on", "Tap: on or off. Hold: only for as long as you hold it.");
        }
        setupSmallKnob(s.repeats, p::laneId(p::loopRepeats, k), "Repeats");
        setHelp(s.repeats, name + " repeats", "How much of the loop is left after each round of overdubbing. Full: it stacks for ever. Less: old layers fade as you play new ones, like a long echo. A loop that only plays never fades.");
        setupSmallKnob(s.wear, p::laneId(p::loopWear, k), "Wear");
        setHelp(s.wear, name + " wear", "An old tape: it wows, flutters, darkens and hisses more the further up.");
        setupSmallKnob(s.reverb, p::laneId(p::loopReverb, k), "Reverb");
        setHelp(s.reverb, name + " reverb", "How much of it goes to the loops' reverb.");
        setupSmallKnob(s.echo, p::laneId(p::loopEcho, k), "Echo");
        setHelp(s.echo, name + " echo", "How much of it goes to the loops' echo.");
        setupKnob(s.level, p::laneId(p::loopLevel, k), "Level");
        setHelp(s.level, name + " level", "How loud it is. 80 %: as it was recorded.");
        setupSmallKnob(s.yield, p::laneId(p::loopYield, k), "Yield");
        setHelp(s.yield, name + " yield", "How much this loop gives way to the others, the voice and Gristo, band by band: where they are louder it is pulled down there and only there. Beside it: its cuts, low to high.");
        setupChoice(s.speed, p::laneId(p::loopSpeed, k), {});
        s.speed.label.setVisible(false);
        setHelp(s.speed.box, name + " speed", "Half: an octave down and twice as long. Double: an octave up. What you overdub goes in at that speed.");
        setupToggle(s.reverse, p::laneId(p::loopReverse, k), "Rev");
        setHelp(s.reverse.button, name + " reverse", "Runs it backwards. Overdub now and it is what you play that turns up backwards, once this is off again.");
        setupToggle(s.mute, p::laneId(p::loopMute, k), "M");
        setHelp(s.mute.button, name + " mute", "Silences the loop. It keeps its place in the song.");
    }

    setupChoice(loopLength_, p::loopLength, "Length");
    setHelp(loopLength_.box, "Length", "How long a new loop is. Until next press: tap again to close it, on the nearest bar.");
    setupChoice(loopDub_, p::loopDub, "Overdub");
    setHelp(loopDub_.box, "Overdub", "On top: a new layer beside the others. Into the loop: also prints what you hear of it, changers and wear, round after round. Replace: takes the place of what was there.");
    setupToggle(loopStraightOn_, p::loopStraightOn, "Then overdub");
    setHelp(loopStraightOn_.button, "Then overdub", "On: a new loop goes straight on into overdubbing. Off: it plays.");
    setupChoice(loopInput_, p::loopInput, {});
    loopInput_.label.setVisible(false);
    setHelp(loopInput_.box, "Input", "What to listen to: both sides, or a mic on one of them (it then sits in the middle).");
    const int keeps[] = { 1, 2, 4, 8 };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = loopKeep_[static_cast<size_t>(i)];
        b.setButtonText(juce::String(keeps[i]) + (keeps[i] == 1 ? " bar" : " bars"));
        b.onClick = [this, bars = keeps[i]] { processor_.loopAction(T::LoopKeep, bars); };
        addAndMakeVisible(b);
        action(b, T::LoopKeep, keeps[i]);
        setHelp(b, "Keep", "It always listens: this makes a loop of the bars you just played, in the first empty one. Nothing to plan.");
    }

    setupSmallKnob(liveLevel_, p::loopLiveLevel, "Level");
    setHelp(liveLevel_, "Live level", "Hears the input through Gristo, tuned and with its reverb and echo. The loops record it with this at zero too. With a mic near speakers, take care: turn it up slowly.");
    setupSmallKnob(liveYield_, p::loopLiveYield, "Yield");
    setHelp(liveYield_, "Live yield", "How much the live input gives way to the loops, band by band.");
    setupSmallKnob(liveReverb_, p::loopLiveReverb, "Reverb");
    setHelp(liveReverb_, "Live reverb", "How much of the live input goes to the reverb. It is heard with Level at zero as well: only the reverb of a voice you hear another way.");
    setupSmallKnob(liveEcho_, p::loopLiveEcho, "Echo");
    setHelp(liveEcho_, "Live echo", "How much of the live input goes to the echo, also with Level at zero.");
    setupSmallKnob(tuneAmount_, p::loopTune, "Tune");
    setHelp(tuneAmount_, "Tune", "Pulls the voice to the notes of the song. A little: nudged. All the way: right on the note. The loops record it tuned.");
    setupSmallKnob(tuneSlow_, p::loopTuneSlow, "Slowness");
    setHelp(tuneSlow_, "Tune slowness", "How long a note takes to get there. 0: at once, the robot. Up: it keeps its slides and vibrato.");
    setupChoice(tuneFollow_, p::loopTuneFollow, {});
    tuneFollow_.label.setVisible(false);
    setHelp(tuneFollow_.box, "Tune to", "Key + chord: the key's notes, and the chord that sounds now pulls harder; a chord from outside the key brings its own notes. Or only the key, only the chord, or every semitone.");
    tuneNote_.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    tuneNote_.setColour(juce::Label::textColourId, colours::text);
    addAndMakeVisible(tuneNote_);

    setupSmallKnob(loopRevSize_, p::loopReverbSize, "Length");
    setupSmallKnob(loopRevLevel_, p::loopReverbLevel, "Level");
    setupSmallKnob(loopRevYield_, p::loopReverbYield, "Yield");
    setupChoice(loopRevKind_, p::loopReverbKind, {});
    loopRevKind_.label.setVisible(false);
    setHelp(loopRevSize_, "Reverb length", "How long the reverb rings. Haze all the way up hardly ends.");
    setHelp(loopRevLevel_, "Reverb level", "How loud it comes back.");
    setHelp(loopRevYield_, "Reverb yield", "The reverb steps aside, band by band, where the loops and the voice play, and blooms in the gaps.");
    setHelp(loopRevKind_.box, "Reverb kind", "The first four are Beads' reverb, clean to dirty. Haze is Wayward's: a room; worn, which slips and tears; shimmer, which climbs or sinks by octaves; and black, which holds the last loud thing you played until the next one wipes it.");
    setupChoice(loopRevMedium_, p::loopReverbMedium, {});
    setHelp(loopRevMedium_.box, "Haze medium", "What the room is stored on: bright or cold digital, sunny tape, or a scorched cassette.");
    setupSmallKnob(loopRevRoom_, p::loopReverbRoom, "Room");
    setHelp(loopRevRoom_, "Haze room", "How big the room is. Turn it while it rings and everything in it bends in pitch.");
    setupSmallKnob(loopRevSmear_, p::loopReverbSmear, "Smear");
    setHelp(loopRevSmear_, "Haze smear", "Full: a smooth reverb. Down: it comes apart into a cluster of echoes.");
    setupSmallKnob(loopRevCharacter_, p::loopReverbCharacter, "Stir");
    setHelp(loopRevCharacter_, "Haze character", "Haze: how much the room moves. Worn: how worn. Shimmer: an octave down to the left, up to the right, nothing in the middle. Black: how much is left when something new wipes it.");
    setupSmallKnob(loopRevTone_, p::loopReverbTone, "Tone");
    setHelp(loopRevTone_, "Haze tone", "Dark to bright.");
    loopFreeze_.setButtonText("Freeze");
    addAndMakeVisible(loopFreeze_);
    loopFreezeAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor_.state, p::loopFreeze, loopFreeze_);
    learnables_[&loopFreeze_] = T::toggle(p::loopFreeze);
    setHelp(loopFreeze_, "Freeze", "Holds what is in the Haze for as long as it is on, and lets nothing new in. Tap: on or off. Hold: only while you hold it.");
    setupSmallKnob(loopEchoFeedback_, p::loopEchoFeedback, "Feedback");
    setupSmallKnob(loopEchoLevel_, p::loopEchoLevel, "Level");
    setupSmallKnob(loopEchoYield_, p::loopEchoYield, "Yield");
    setupChoice(loopEchoTime_, p::loopEchoTime, {});
    loopEchoTime_.label.setVisible(false);
    setHelp(loopEchoFeedback_, "Echo feedback", "How many times it repeats. The analogue echo starts to sing by itself in the last quarter.");
    setHelp(loopEchoLevel_, "Echo level", "How loud it comes back.");
    setHelp(loopEchoYield_, "Echo yield", "The echo steps aside, band by band, where the loops and the voice play.");
    setHelp(loopEchoTime_.box, "Echo time", "The note length between two echoes, at the song's tempo.");
    setupChoice(loopEchoKind_, p::loopEchoKind, {});
    setHelp(loopEchoKind_.box, "Echo kind", "Clean, or analogue: Wayward's two bucket-brigade chips, darker and noisier the longer the time.");
    setupSmallKnob(loopEchoTone_, p::loopEchoTone, "Tone");
    setHelp(loopEchoTone_, "Echo tone", "The analogue echo's filter: every repeat goes through it again.");
    setupSmallKnob(loopEchoWobble_, p::loopEchoWobble, "Wobble");
    setHelp(loopEchoWobble_, "Echo wobble", "How unsteady the analogue echo's clock is.");
    setupChoice(loopEchoStep2_, p::laneId(p::loopEchoStep, 0), {});
    setupChoice(loopEchoStep3_, p::laneId(p::loopEchoStep, 1), {});
    setHelp(loopEchoStep2_.box, "2nd echo step", "Every second echo time the analogue echo's clock jumps, and what is in it moves by this many semitones.");
    setHelp(loopEchoStep3_.box, "3rd echo step", "The jump after that, on top of the first. Then it goes home.");
    setupChoice(loopTape_, p::loopTape, {});
    setHelp(loopTape_.box, "Tape", "Records all loops, with their reverb and echo, onto one worn machine. The voice stays off it, so that singing along is never late.");
    setupSmallKnob(loopTapeAge_, p::loopTapeAge, "Age");
    setHelp(loopTapeAge_, "Tape age", "Wow, flutter and hiss; past a third it also starts to drop out, snag and crinkle.");
    setupSmallKnob(loopTapeDrive_, p::loopTapeDrive, "Drive");
    setHelp(loopTapeDrive_, "Tape drive", "How hard it is recorded: thicker, then squashed.");
    setupChoice(loopFilter_, p::loopFilter, {});
    setHelp(loopFilter_.box, "Filter", "One filter for all loops, with their reverb and echo. The gate turns the volume down with the tone, like an acoustic thing dying away.");
    setupSmallKnob(loopFilterCutoff_, p::loopFilterCutoff, "Cutoff");
    setHelp(loopFilterCutoff_, "Filter cutoff", "How open it is at rest.");
    setupSmallKnob(loopFilterRing_, p::loopFilterRing, "Ring");
    setHelp(loopFilterRing_, "Filter ring", "How much it rings at the cutoff.");
    setupSmallKnob(loopFilterTouch_, p::loopFilterTouch, "Touch");
    setHelp(loopFilterTouch_, "Filter touch", "How much the loops open it by being loud.");
    for (Choice* c : { &loopRevMedium_, &loopEchoKind_, &loopEchoStep2_, &loopEchoStep3_, &loopTape_, &loopFilter_ })
        c->label.setVisible(false);

    const char* const tabs[] = { "Record", "Effects" };
    for (int t = 0; t < 2; ++t)
    {
        loopTabs_[t].setButtonText(tabs[t]);
        loopTabs_[t].setColour(juce::TextButton::buttonOnColourId, colours::accent);
        loopTabs_[t].onClick = [this, t] { showLoopTab(t); };
        addAndMakeVisible(loopTabs_[t]);
    }
    setHelp(loopTabs_[0], "Record", digitone_ ? "How a loop is recorded, the live input and its tuning." : "How a loop is recorded.");
    setHelp(loopTabs_[1], "Effects", "The reverb and the echo the loops and the voice are sent to, and the tape and the filter over all loops.");
    setupSmallKnob(loopYieldDepth_, p::loopYieldDepth, "Depth");
    setHelp(loopYieldDepth_, "Yield depth", "The deepest cut a channel here makes on a band when it yields.");
    setupSmallKnob(loopYieldTime_, p::loopYieldTime, "Time");
    setHelp(loopYieldTime_, "Yield time", "How long the cuts hold before they let go.");

    loopInputButton_.onClick = [this] {
        if (onSettingsRequested)
            onSettingsRequested();
    };
    addAndMakeVisible(loopInputButton_);
    setHelp(loopInputButton_, "Audio input", "What the loops are made of: the Digitone over USB, or a mic through it. Opens Setup, where it is switched on (Audio input).");

    if (!digitone_) // no input here: the loops are Gristo's own sound
        for (juce::Component* c : std::initializer_list<juce::Component*> { &loopInput_.box, &tuneFollow_.box, &tuneNote_, &loopInputButton_, &liveLevel_.slider,
                                                                            &liveLevel_.label, &liveYield_.slider, &liveYield_.label, &liveReverb_.slider,
                                                                            &liveReverb_.label, &liveEcho_.slider, &liveEcho_.label, &tuneAmount_.slider,
                                                                            &tuneAmount_.label, &tuneSlow_.slider, &tuneSlow_.label })
            c->setVisible(false);
}

std::vector<juce::Component*> GristoView::loopsPageComponents()
{
    std::vector<juce::Component*> list;
    auto knob = [&list](Knob& k, bool label = true) {
        list.push_back(&k.slider);
        if (label)
            list.push_back(&k.label);
    };
    for (auto& s : loopStrips_)
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &s.pad, &s.undo, &s.redo, &s.once, &s.clear, &s.speed.box, &s.reverse.button, &s.mute.button })
            list.push_back(c);
        for (auto& c : s.changers)
        {
            list.push_back(&c.fx.box);
            list.push_back(&c.on);
            knob(c.knob, false);
        }
        for (Knob* k : { &s.repeats, &s.wear, &s.reverb, &s.echo, &s.level, &s.yield })
            knob(*k);
    }
    for (auto& tab : loopTabs_)
        list.push_back(&tab);
    for (int tab = 0; tab < 2; ++tab)
        for (auto* c : loopTabComponents(tab))
            list.push_back(c);
    return list;
}

std::vector<juce::Component*> GristoView::loopTabComponents(int tab)
{
    std::vector<juce::Component*> list;
    auto add = [&list](std::initializer_list<juce::Component*> cs) { list.insert(list.end(), cs); };
    auto knobs = [&list](std::initializer_list<Knob*> ks) {
        for (auto* k : ks)
        {
            list.push_back(&k->slider);
            list.push_back(&k->label);
        }
    };
    if (tab == 1)
    {
        add({ &loopRevKind_.box, &loopRevMedium_.box, &loopFreeze_, &loopEchoKind_.box, &loopEchoTime_.box, &loopEchoStep2_.box, &loopEchoStep3_.box, &loopTape_.box,
              &loopFilter_.box });
        knobs({ &loopRevSize_, &loopRevRoom_, &loopRevSmear_, &loopRevCharacter_, &loopRevTone_, &loopRevLevel_, &loopRevYield_, &loopEchoFeedback_, &loopEchoTone_,
                &loopEchoWobble_, &loopEchoLevel_, &loopEchoYield_, &loopTapeAge_, &loopTapeDrive_, &loopFilterCutoff_, &loopFilterRing_, &loopFilterTouch_,
                &loopYieldDepth_, &loopYieldTime_ });
        return list;
    }
    add({ &loopLength_.box, &loopLength_.label, &loopDub_.box, &loopDub_.label, &loopStraightOn_.button });
    for (auto& b : loopKeep_)
        list.push_back(&b);
    if (digitone_) // the edition with an input
    {
        add({ &loopInput_.box, &tuneFollow_.box, &tuneNote_, &loopInputButton_ });
        knobs({ &liveLevel_, &liveYield_, &liveReverb_, &liveEcho_, &tuneAmount_, &tuneSlow_ });
    }
    return list;
}

void GristoView::showLoopTab(int tab)
{
    loopTab_ = tab;
    for (int t = 0; t < 2; ++t)
    {
        loopTabs_[t].setToggleState(t == tab, juce::dontSendNotification);
        for (auto* c : loopTabComponents(t))
            c->setVisible(t == tab);
    }
    repaint(kSideX, kPageY, kSideW, kPageH);
}

void GristoView::layoutLoopsPage()
{
    for (int k = 0; k < kNumLoops; ++k)
    {
        auto& s = loopStrips_[static_cast<size_t>(k)];
        const int x = loopX(k) + 8, y = kPageY;
        s.pad.setBounds(x, y + 26, 178, 124);
        juce::TextButton* buttons[] = { &s.undo, &s.redo, &s.once, &s.clear };
        for (int i = 0; i < 4; ++i)
            buttons[i]->setBounds(x + i * 45, y + 154, 43, 28);
        for (int slot = 0; slot < 2; ++slot)
        {
            auto& c = s.changers[static_cast<size_t>(slot)];
            const int cx = x + slot * 91;
            c.fx.box.setBounds(cx, y + 192, 87, 26);
            c.knob.slider.setBounds(cx, y + 222, 87, 66);
            c.on.setBounds(cx + 14, y + 290, 60, 24);
        }
        Knob* sends[] = { &s.repeats, &s.wear, &s.reverb, &s.echo };
        for (int i = 0; i < 4; ++i)
            placeSmallKnob(*sends[i], x + i * 45, y + 326);
        placeKnob(s.level, { x, y + 384, 86, 104 });
        s.speed.box.setBounds(x + 91, y + 382, 87, 26);
        s.reverse.button.setBounds(x + 91, y + 412, 42, 28);
        s.mute.button.setBounds(x + 136, y + 412, 42, 28);
        placeSmallKnob(s.yield, x + 91, y + 446);
    }
    const int x = kSideX + 8, half = (kSideW - 20) / 2;
    const int right = x + half + 4;
    for (int t = 0; t < 2; ++t)
        loopTabs_[t].setBounds(t == 0 ? x : right, kPageY + 5, half, 26);
    auto rowOf = [](std::initializer_list<Knob*> knobs, int left, int step, int y) {
        for (auto* k : knobs)
        {
            placeSmallKnob(*k, left, y);
            left += step;
        }
    };
    // Record
    loopLength_.label.setBounds(x, kPageY + 42, half, 14);
    loopLength_.box.setBounds(x, kPageY + 57, half, 28);
    loopDub_.label.setBounds(right, kPageY + 42, half, 14);
    loopDub_.box.setBounds(right, kPageY + 57, half, 28);
    loopStraightOn_.button.setBounds(x, kPageY + 92, half, 28);
    loopInput_.box.setBounds(right, kPageY + 92, half, 28);
    for (int i = 0; i < 4; ++i)
        loopKeep_[static_cast<size_t>(i)].setBounds(x + i * ((kSideW - 16) / 4), kPageY + 152, (kSideW - 16) / 4 - 4, 36);
    rowOf({ &liveLevel_, &liveYield_, &liveReverb_, &liveEcho_ }, x + 6, 54, kLiveY + 18);
    rowOf({ &tuneAmount_, &tuneSlow_ }, x + 6, 54, kTuneY + 18);
    tuneFollow_.box.setBounds(right - 10, kTuneY + 16, half + 10, 28);
    tuneNote_.setBounds(right - 10, kTuneY + 46, half + 10, 18);
    loopInputButton_.setBounds(x, kPageY + kPageH - 44, kSideW - 16, 32);
    // Effects
    loopRevKind_.box.setBounds(x, kReverbY + 14, half, 26);
    loopRevMedium_.box.setBounds(right, kReverbY + 14, half, 26);
    rowOf({ &loopRevSize_, &loopRevRoom_, &loopRevSmear_, &loopRevCharacter_, &loopRevTone_ }, x, 54, kReverbY + 44);
    rowOf({ &loopRevLevel_, &loopRevYield_ }, x, 54, kReverbY + 94);
    loopFreeze_.setBounds(right, kReverbY + 100, half, 30);
    loopEchoKind_.box.setBounds(x, kEchoY + 14, half, 26);
    loopEchoTime_.box.setBounds(right, kEchoY + 14, half, 26);
    rowOf({ &loopEchoFeedback_, &loopEchoTone_, &loopEchoWobble_, &loopEchoLevel_, &loopEchoYield_ }, x, 54, kEchoY + 44);
    const int stepW = (kSideW - 16 - 48) / 2;
    loopEchoStep2_.box.setBounds(x + 48, kEchoY + 96, stepW - 4, 26);
    loopEchoStep3_.box.setBounds(x + 48 + stepW, kEchoY + 96, stepW, 26);
    const int knobX = x + 108;
    loopTape_.box.setBounds(x, kAllY + 26, 102, 26);
    rowOf({ &loopTapeAge_, &loopTapeDrive_ }, knobX, 54, kAllY + 14);
    loopFilter_.box.setBounds(x, kFilterY + 10, 102, 26);
    rowOf({ &loopFilterCutoff_, &loopFilterRing_, &loopFilterTouch_ }, knobX, 54, kFilterY);
    rowOf({ &loopYieldDepth_, &loopYieldTime_ }, knobX, 54, kYieldY);
}

void GristoView::paintLoopsPage(juce::Graphics& g)
{
    for (int k = 0; k < kNumLoops; ++k)
    {
        drawPanel(g, { loopX(k), kPageY, kLoopW - 4, kPageH }, "Loop " + juce::String(k + 1));
        const auto r = cutsArea(k).toFloat();
        g.setColour(colours::outline.withAlpha(0.6f));
        g.drawHorizontalLine(juce::roundToInt(r.getY()), r.getX(), r.getRight());
        const float w = r.getWidth() / kMeterBands;
        g.setColour(colours::accent.withAlpha(0.85f));
        for (int b = 0; b < kMeterBands; ++b)
            if (const float cut = loopCuts_[static_cast<size_t>(k * kMeterBands + b)]; cut > 0.1f)
                g.fillRect(r.getX() + b * w + 0.25f, r.getY() + 1.0f, w - 0.5f, std::min(1.0f, cut / 24.0f) * r.getHeight());
    }
    drawPanel(g, { kSideX, kPageY, kSideW, kPageH }, {});
    g.setFont(theme::titleFont());
    g.setColour(colours::faint);
    auto title = [&g](const char* text, int y) { g.drawText(text, kSideX + 14, y, 240, 12, juce::Justification::centredLeft); };
    if (loopTab_ == 1)
    {
        title("REVERB", kReverbY);
        title("ECHO", kEchoY);
        title("ALL LOOPS", kAllY);
        title("YIELD", kYieldY + 18);
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(12.0f));
        g.drawText("Steps", kSideX + 14, kEchoY + 96, 40, 26, juce::Justification::centredLeft);
        return;
    }
    title("KEEP WHAT WAS JUST PLAYED", kPageY + 134);
    if (digitone_)
    {
        title("LIVE INPUT", kLiveY);
        title("TUNE TO THE SONG", kTuneY);
        return;
    }
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(12.0f));
    g.drawFittedText("The loops are made of Gristo's own sound: loop a bar, then change the kit, the notes or the chords and play over it. "
                     "Gristo DN loops what comes in from outside, and tunes a voice to the chords.",
                     kSideX + 14, kLiveY + 6, kSideW - 28, 110, juce::Justification::topLeft, 7);
}

void GristoView::updateLoops()
{
    // From any page: what went wrong is said where it happened.
    auto* looper = processor_.looper();
    if (page_ != kLoopsPage || looper == nullptr)
        return;
    if (looper->takeMemoryFull())
        showMessage("Loops", "The loops are full (four minutes of layers in all). Clear one you don't need.");
    if (processor_.liveGuarded.exchange(false))
        showMessage("Live input", "It got very loud, most likely feedback from the speakers, so its Level went to zero.");
    auto value = [this](const juce::String& id) { return processor_.state.getRawParameterValue(id)->load(); };
    const bool playing = processor_.displayPlaying.load();
    for (int k = 0; k < kNumLoops; ++k)
    {
        auto& s = loopStrips_[static_cast<size_t>(k)];
        LoopPad::State state;
        state.state = looper->state(k);
        state.position = looper->position(k);
        state.bars = looper->bars(k);
        state.layers = looper->layers(k);
        state.kept = looper->layersKept(k);
        state.last = looper->lastRound(k);
        state.aim = p::kLoopBars[juce::jlimit(0, 5, juce::roundToInt(value(p::loopLength)))];
        state.playing = playing;
        state.muted = value(p::laneId(p::loopMute, k)) > 0.5f;
        for (int bin = 0; bin < gristo::sound::kLoopWaveBins; ++bin)
            state.wave[static_cast<size_t>(bin)] = looper->wave(k, bin);
        s.pad.update(state);
        s.undo.setEnabled(looper->canUndo(k));
        s.redo.setEnabled(looper->canRedo(k));
        s.once.setEnabled(state.state == LoopState::Playing && playing);
        s.clear.setEnabled(state.state != LoopState::Empty);
        for (int slot = 0; slot < 2; ++slot) // the knob's text says what its changer does there
        {
            auto& c = s.changers[static_cast<size_t>(slot)];
            if (const int fx = c.fx.box.getSelectedItemIndex(); fx != c.shown)
            {
                c.shown = fx;
                c.knob.slider.updateText();
            }
            c.knob.slider.setAlpha(c.on.getToggleState() && c.shown > 0 ? 1.0f : 0.45f);
        }
        bool moved = false;
        for (int b = 0; b < kMeterBands; ++b)
        {
            auto& shown = loopCuts_[static_cast<size_t>(k * kMeterBands + b)];
            if (const float cut = -looper->cutDb(k, b); std::abs(cut - shown) > 0.25f)
            {
                shown = cut;
                moved = true;
            }
        }
        if (moved)
            repaint(cutsArea(k));
    }
    if (loopTab_ == 1) // what the chosen reverb and echo don't have steps back
    {
        const int kind = juce::roundToInt(value(p::loopReverbKind));
        const bool haze = kind >= gristo::sound::kBeadsKinds, chips = value(p::loopEchoKind) > 0.5f;
        auto has = [](bool on, std::initializer_list<juce::Component*> list) {
            for (auto* c : list)
                if (c->isEnabled() != on)
                {
                    c->setEnabled(on);
                    c->setAlpha(on ? 1.0f : 0.35f);
                }
        };
        has(haze, { &loopRevMedium_.box, &loopRevRoom_.slider, &loopRevSmear_.slider, &loopRevCharacter_.slider, &loopRevTone_.slider, &loopFreeze_ });
        has(chips, { &loopEchoTone_.slider, &loopEchoWobble_.slider, &loopEchoStep2_.box, &loopEchoStep3_.box });
        has(value(p::loopTape) > 0.5f, { &loopTapeAge_.slider, &loopTapeDrive_.slider });
        has(value(p::loopFilter) > 0.5f, { &loopFilterCutoff_.slider, &loopFilterRing_.slider, &loopFilterTouch_.slider });
        if (const juce::String name = gristo::sound::loopReverbCharacterName(kind); loopRevCharacter_.label.getText() != name)
            loopRevCharacter_.label.setText(name, juce::dontSendNotification);
    }
    if (!digitone_)
        return;
    const float heard = looper->tuner().heard(), target = looper->tuner().target();
    juce::String text;
    if (value(p::loopTune) > 0.0f)
        text = heard <= 0.0f ? juce::String("Sing a note") : pitchName(heard) + juce::String::fromUTF8(" \xe2\x86\x92 ") + pitchName(target);
    if (tuneNote_.getText() != text)
        tuneNote_.setText(text, juce::dontSendNotification);
    const bool on = processor_.getMainBusNumInputChannels() > 0;
    const juce::String input = on ? "Audio input: on" : "Audio input: off";
    if (loopInputButton_.getButtonText() != input)
    {
        loopInputButton_.setButtonText(input);
        loopInputButton_.setColour(juce::TextButton::textColourOffId, on ? juce::Colour(0xff81c784) : colours::hot);
        loopInputButton_.repaint();
    }
}
