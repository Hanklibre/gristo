// The arp pages: their controls, binding them to the arp shown, the note view and MIDI out line.
// (A part of GristoView, split out of PluginEditor.cpp by page.)

#include "EditorLayout.h"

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

std::vector<juce::Component*> GristoView::arpPageComponents()
{
    std::vector<juce::Component*> list { &arpOn_.button, &arpLatch_.button, &arpMode_.box, &arpReset_.box, &arpOrder_.box,
                                         &arpDivide_.box, &arpDivide_.label, &arpTrigMute_.box, &arpClock_.box,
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
    setupChoice(arpClock_, p::laneId(p::arpClock, 0), "Clock");
    arpClock_.label.setVisible(false);
    setHelp(arpClock_.box, "Clock", "What steps the arp. Drum hits: the drums lit beside it, so the line follows the groove. A note value (1/8, 1/16...): "
                                    "a steady clock, whatever the drums do. Straight values follow the Shuffle, triplets stay even.");
    setupChoice(arpTrigMute_, p::laneId(p::arpTrigMute, 0), "Triggers");
    arpTrigMute_.label.setVisible(false);
    setHelp(arpTrigMute_.box, "Triggers: pre or post mute/solo",
            "Pre: the arp steps on its trigger drums as written, even while they're muted or another part is soloed (mute a kick, keep the bassline). "
            "Post: a muted or un-soloed drum stops stepping the arp.");
    setHelp(arpDivide_.box, "Step on", "The arp plays on every hit (or clock tick), or only on every 2nd, 3rd...: a slower line over the same drums.");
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
    bindChoice(arpClock_, p::laneId(p::arpClock, arp));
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
