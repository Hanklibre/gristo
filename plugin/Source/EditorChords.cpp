// The chords page and the chord chart: the harmony map, the progression strip, styles and suggestions.
// (A part of GristoView, split out of PluginEditor.cpp by page.)

#include "EditorLayout.h"
#include "gristo/ChordStyles.h"

void GristoView::setupChordPage()
{
    setupToggle(chordOn_, p::chordOn, "On");
    chordOn_.button.getProperties().set("kind", "power");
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
        setHelp(chordStabs_[v].button, juce::String("Stab / cue: ") + gristo::voiceName(v),
                "Stabs: the chord plays on hits of this drum. Held with Comp up: the chords answer this drum's hits.");
    }
    auto& st = processor_.state;
    chordChannel_ = std::make_unique<NumberSelector>(*st.getParameter(p::chordChannel), digitone_ ? "Track " : "MIDI ch ", 1, 16);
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
    setupSmallKnob(chordComp_, p::chordComp, "Comp");
    setHelp(chordComp_, "Comp", "The chords improvise as a keyboard player comps: grace notes into the top note, the upper notes struck again "
                                "while the bass holds, answering the drums lit under Rhythm. 0 = exactly as set.");
    setupSmallKnob(chordStabChance_, p::chordStabChance, "Stab %");
    setHelp(chordStabChance_, "Stab chance", "Stabs: the chance of each stab to play at all (the notes of the ones that play still roll Chance).");
    setupChoice(chordPush_, p::chordPush, "Push");
    setHelp(chordPush_.box, "Push", "Held: when the chords change. On the 1, or early (pushed, anticipating the bar: a 16th, an 8th, a beat ahead) or late (laid back: a 16th, an 8th or a beat behind).");
    setupChoice(chordRestrike_, p::chordRestrike, "Strike");
    setupChoice(chordReset_, p::chordReset, "Reset");
    setupChoice(chordStabMute_, p::chordStabMute, "Muted drums");
    chordStabMute_.label.setVisible(false);
    setHelp(chordStabMute_.box, "Muted drums",
            "Still count: stabs play on their drums as written, even while those are muted or another part is soloed. Don't count: a muted or un-soloed drum stops triggering stabs.");
    chordReset_.label.setVisible(false);
    setHelp(chordReset_.box, "Back to the 1", "How the progression finds its way back to the first beat of a bar, like a reset into a sequencer. "
                                              "Hold to the bar: the last chord rings on to the next bar line, so the loop is whole bars. "
                                              "Restart every N bars: it starts again from its first chord every N bars (looping inside). "
                                              "Loop as it is: an odd length drifts against the bar.");
    // What you want to feel first, the genres after.
    for (int i = 0; i < static_cast<int>(gristo::chordStyles().size()); ++i)
    {
        const auto& style = gristo::chordStyles()[static_cast<size_t>(i)];
        if (i == 0 || style.feeling != gristo::chordStyles()[static_cast<size_t>(i - 1)].feeling)
            styleBox_.addSectionHeading(style.feeling ? "Feelings" : "Styles");
        styleBox_.addItem(style.name, i + 1);
    }
    styleBox_.setSelectedId(1, juce::dontSendNotification);
    styleBox_.onChange = [this] {
        styleListKey_ = -1; // rebuilt on the next update
        const auto& style = gristo::chordStyles()[static_cast<size_t>(juce::jmax(0, styleBox_.getSelectedId() - 1))];
        showMessage(style.name, juce::String(style.about) + ". Click a progression to hear it and use it; the rings on the map show where to go next.");
    };
    styleList_.onPick = [this](int index) { loadStyleProgression(index); };
    setHelp(styleBox_, "Feeling or style", "Progressions to start from, all in minor: by feeling (Longing, Grief, Hope...) or by style. The map then rings the chords that tend to come next, from the chord you last heard or placed.");
    setHelp(harmonyPad_, "Harmony map", "Hold a chord to hear it; double-click it or drag it to a slot to keep it (in Wander: drag to move home). Left darker, right brighter, up richer. "
                                        "Red: tension, wants to move on. Rings: good next chords; sparks: bolder ones.");
    setHelp(styleList_, "Progressions", "Click one: it goes into the progression (in minor, in your key) and plays once while stopped. Then change it chord by chord.");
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
            const auto role = gristo::chordRole(c, code);
            const juce::String feeling = juce::String(role.feeling).isEmpty() ? juce::String()
                                       : juce::String::fromUTF8(role.numeral) + (juce::String(role.numeral).isEmpty() ? "" : ", ") + role.feeling + ". ";
            showMessage(gristo::Chords::name(c, cell), feeling + "Double-click it, drag it onto a slot, or press Add (Chart) to put it in the progression.");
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
                                         "or shorter in quarter notes; right-click (or hold) it for its length, Duplicate or Remove. Hold chords on the map to hear them; "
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
    setHelp(chordPlay_.box, "Chords played as", "Off: only feeds the arps. Held: chords sustain. Stabs: chords hit with the chosen drum voices.");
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
                                         &chordStrum_.slider, &chordStrum_.label, &chordChance_.slider, &chordChance_.label, &chordComp_.slider, &chordComp_.label, &chordStabChance_.slider, &chordStabChance_.label,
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
        in.minor = true; // as it will be played
        juce::String chords;
        for (const auto& [cell, beats] : gristo::styleProgressionCells(in, progression))
            chords << (chords.isEmpty() ? "" : "  ") << gristo::Chords::name(in, gristo::Chords::cellFromCode(cell));
        items.push_back({ juce::String::fromUTF8(progression.name), chords });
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
    if (!c.minor)
    {
        setParameter(p::chordMinor, 1.0f);
        c.minor = true;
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
    const juce::String why(progression.why);
    showMessage(juce::String::fromUTF8(progression.name), why.isNotEmpty() ? why
                                                   : juce::String("In the progression now. Press Play, or change it: drag chords to move them, drag an edge to change a length."));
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
    chordRate_.box.setTopLeftPosition(kPageX + (wander ? 494 : 368), chordRate_.box.getY()); // beside Played by when alone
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
    // The drums: what stabs play on, or (Held, with Comp up) the cues Comp answers.
    for (auto& t : chordStabs_)
        show(t.button, stabs || (held && c.comp > 0.0f));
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
        if (styleList_.isVisible())
            refreshStyleList(c);
        if (editable && (page_ == kChartPage || page_ == kChordsPage || (digitone_ && page_ == kPlayPage)))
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
        for (int row = 0; row < gristo::kMapRows; ++row)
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
    juce::String text = "MIDI out " + name(lo) + " - " + name(hi) + "\nLive: key zone " + name(lo) + " - " + name(hi);
    if (digitone_)
        text = "Notes " + name(lo) + " - " + name(hi);
    else if (c.shift != 0)
        text << ", Pitch " << (c.shift > 0 ? "-" : "+") << std::abs(c.shift);
    chordOutLabel_.setText(text, juce::dontSendNotification);
}

// ---------------------------------------------------------------------------------
// Play screen
