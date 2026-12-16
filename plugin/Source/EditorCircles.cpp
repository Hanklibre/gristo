// Circles: the drums as rings of steps, the Circles page, locking a drum, starting rings from the map.
// (A part of GristoView, split out of PluginEditor.cpp by page.)

#include "EditorLayout.h"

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
    gristo::EngineParams params = p::readEngineParams(processor_.state, processor_.modPoints, &processor_.stepEdits, &processor_.circleSteps, &processor_.playedSteps);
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
