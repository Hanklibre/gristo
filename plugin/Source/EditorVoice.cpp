// The Vintage voice's page: the whole classic panel of one synth part (oscillators,
// filter, the two envelopes, voice, modulation, character) and its ready-made patches.
// (A part of GristoView.)

#include "EditorLayout.h"

namespace {
const char* const kPartNames[gristo::sound::kNumSynths] = { "Arp 1", "Arp 2", "Arp 3", "Chords" };
} // namespace

GristoView::Knob& GristoView::vtKnob(const char* id)
{
    const auto& knobs = p::vintageKnobs();
    for (size_t i = 0; i < knobs.size(); ++i)
        if (juce::String(knobs[i].id) == id)
            return vtKnobs_[i];
    jassertfalse;
    return vtKnobs_[0];
}

void GristoView::setupVoicePage()
{
    const auto& knobs = p::vintageKnobs();
    jassert(knobs.size() == vtKnobs_.size());
    // Short names on the panel; the full ones are in the help.
    static const std::pair<const char*, const char*> labels[] = {
        { "vtWave1", "Wave" }, { "vtPw", "PW" }, { "vtLevel1", "Level" }, { "vtWave2", "Wave" }, { "vtLevel2", "Level" },
        { "vtInterval", "Interval" }, { "vtDetune", "Detune" }, { "vtSub", "Sub" }, { "vtNoise", "Noise" }, { "vtSpread", "Spread" },
        { "vtKey", "Key" }, { "vtDrive", "Drive" }, { "vtHpf", "HPF" }, { "vtFA", "Attack" }, { "vtFD", "Decay" }, { "vtFS", "Sustain" },
        { "vtFR", "Release" }, { "vtAD", "Decay" }, { "vtAS", "Sustain" }, { "vtVibHz", "Rate" }, { "vtVib", "Vibrato" },
        { "vtPwmHz", "Rate" }, { "vtPwm", "PWM" }, { "vtVel", "Velocity" }, { "vtAge", "Vintage" }, { "vtVolume", "Volume" } };
    static const std::pair<const char*, const char*> help[] = {
        { "vtWave1", "Morphs oscillator 1: sine, triangle, saw, square (pulse)." },
        { "vtPw", "The pulse's width, when a wave is towards square. 50% is a square; narrower is thinner, nasal." },
        { "vtLevel1", "Oscillator 1 in the mix (0: only oscillator 2, the sub and noise)." },
        { "vtWave2", "Morphs oscillator 2: sine, triangle, saw, square." },
        { "vtLevel2", "Oscillator 2 in the mix." },
        { "vtInterval", "Oscillator 2's interval in semitones: -12 an octave down (the classic fat bass), +7 a fifth, +19 for sync sweeps." },
        { "vtDetune", "Oscillator 2 this many cents off: slow beating, then a thick chorus." },
        { "vtSub", "A sub-oscillator an octave down (sine, or square with Sub Sq)." },
        { "vtNoise", "White noise into the filter: breath, wind, snare-like hits." },
        { "vtSpread", "With Unison above 1: how far the stacked oscillators are spread, in cents." },
        { "vtKey", "How much the cutoff follows the notes: 0 the same everywhere, 100% the filter tracks the keyboard." },
        { "vtDrive", "How hard the oscillators hit the filter: clean, then warm, then saturated." },
        { "vtHpf", "A high-pass before the filter, as on the classic polysynths: thins out the bottom." },
        { "vtFA", "The filter envelope's attack." },
        { "vtFD", "The filter envelope's decay: short for plucks and acid, long for sweeps." },
        { "vtFS", "The level the filter envelope holds while the key is down." },
        { "vtFR", "The filter envelope's release, after the key." },
        { "vtAD", "The amp's decay (to the sustain)." },
        { "vtAS", "The amp's level while the key is held: 0 for plucks." },
        { "vtVibHz", "The vibrato's speed." },
        { "vtVib", "Vibrato depth, up to half a semitone." },
        { "vtPwmHz", "The PWM LFO's speed." },
        { "vtPwm", "Pulse-width modulation: the square's width breathing (turn the waves towards square)." },
        { "vtVel", "How much harder notes open the filter (an accent, as on a bassline)." },
        { "vtAge", "How old the circuit is: the oscillators drift, and every voice's filter and tuning differ a little." },
        { "vtVolume", "The voice's own output, before the mixer (the patches are matched in loudness)." } };
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const juce::String id = knobs[i].id;
        juce::String label = knobs[i].name;
        for (const auto& [key, text] : labels)
            if (id == key)
                label = text;
        setupKnob(vtKnobs_[i], p::laneId(id, 0), label);
        for (const auto& [key, text] : help)
            if (id == key)
                setHelp(vtKnobs_[i], knobs[i].name, text);
    }
    setupKnob(vtCutoff_, p::laneId(p::synthCutoff, 0), "Cutoff");
    setupKnob(vtReso_, p::laneId(p::synthResonance, 0), "Resonance");
    setupKnob(vtEnv_, p::laneId(p::synthEnv, 0), "Env");
    setupKnob(vtAttack_, p::laneId(p::synthAttack, 0), "Attack");
    setupKnob(vtRelease_, p::laneId(p::synthRelease, 0), "Release");
    setupKnob(vtGlide_, p::laneId(p::synthGlide, 0), "Glide");
    setupKnob(vtUnison_, p::laneId(p::vintageUnison, 0), "Unison");
    setHelp(vtCutoff_, "Cutoff", "Where the filter sits: 40 Hz .. 900 Hz (at noon) .. 16 kHz. The same knob as on the part's Sound panel (lanes and LFOs reach it).");
    setHelp(vtReso_, "Resonance", "The filter's peak; the ladders and the K35 sing on their own at the top.");
    setHelp(vtEnv_, "Env amount", "How far the filter envelope opens the filter: 0 to 8 octaves (4 at noon).");
    setHelp(vtAttack_, "Attack", "The amp's attack: 1 ms .. 10 ms (noon) .. 6 s.");
    setHelp(vtRelease_, "Release", "The amp's release after the key: 10 ms .. 300 ms (noon) .. 8 s.");
    setHelp(vtGlide_, "Glide", "Portamento between overlapping notes (in Mono, every legato note).");
    setHelp(vtUnison_, "Unison", "Oscillators stacked per note (1 to 3), spread by Spread.");
    setupToggle(vtSync_, p::laneId(p::vintageSync, 0), "Sync");
    setHelp(vtSync_.button, "Hard sync", "Oscillator 2 restarts with oscillator 1: its Interval becomes a tearing harmonic sweep.");
    setupToggle(vtSubSquare_, p::laneId(p::vintageSubSquare, 0), "Sub Sq");
    setHelp(vtSubSquare_.button, "Sub square", "The sub is a square (hollow, the 101 way) instead of a sine.");
    setupToggle(vtMono_, p::laneId(p::vintageMono, 0), "Mono");
    setHelp(vtMono_.button, "Mono", "One voice: a new note takes over the sounding one (basses, leads); with Glide it slides.");
    setupChoice(vtChorus_, p::laneId(p::vintageChorus, 0), "Chorus");
    setHelp(vtChorus_.box, "Chorus", "The bucket-brigade ensemble of the classic polysynths: I slow and gentle, II deeper, I+II a fast shimmer.");
    setupChoice(vtFilter_, p::laneId(p::synthFilter, 0), "Filter");
    vtFilter_.box.changeItemText(1, "Ladder 24 dB");
    setHelp(vtFilter_.box, "Filter model", "Ladder: the transistor ladder (fat, warm). OTA: the polysynth chips (round). SEM: the 12 dB state variable "
                                           "(open, vocal; low-, band- or high-pass). Diode ladder: the 303 / SH squelch. K35: the MS-20's Sallen-Key, "
                                           "growling and screaming at high resonance.");
    for (int s = 0; s < gristo::sound::kNumSynths; ++s)
    {
        auto& b = vtParts_[s];
        b.setButtonText(kPartNames[s]);
        b.setClickingTogglesState(true);
        b.setRadioGroupId(4811);
        b.setColour(juce::TextButton::buttonOnColourId, (s < gristo::kNumArps ? arpColours[s] : colours::random).withAlpha(0.85f));
        b.setColour(juce::TextButton::textColourOnId, colours::background);
        b.onClick = [this, s] { bindVoice(s); };
        addChildComponent(b);
        setHelp(b, kPartNames[s], "Which part's voice the page shows.");
    }
    // The patches, grouped by kind.
    {
        const auto& patches = gristo::sound::vintagePatches();
        for (const char* kind : { "Bass", "Lead", "Pad", "Brass", "Keys", "FX" })
        {
            vtPatch_.addSectionHeading(kind);
            for (size_t i = 0; i < patches.size(); ++i)
                if (juce::String(patches[i].kind) == kind)
                    vtPatch_.addItem(patches[i].name, static_cast<int>(i) + 1);
        }
        vtPatch_.setTextWhenNothingSelected("Load a patch...");
        vtPatch_.onChange = [this] {
            const int index = vtPatch_.getSelectedId() - 1;
            if (index < 0)
                return;
            processor_.loadVintagePatch(voiceSynth_, index);
            showMessage(gristo::sound::vintagePatches()[static_cast<size_t>(index)].name,
                        "Loaded into " + juce::String(kPartNames[voiceSynth_]) + ": every knob here is now its starting point.");
        };
        addChildComponent(vtPatch_);
        setHelp(vtPatch_, "Patches", "Ready-made vintage sounds: basses, leads, pads, brass, keys. Loading one sets every knob on this page; then shape it.");
    }
    vtUse_.onClick = [this] { adoptVoiceForEdit(); };
    addChildComponent(vtUse_);
    setHelp(vtUse_, "Play the Vintage voice", "This part plays another sound now. Press here, or turn any knob on this page, and it plays the Vintage voice, set up from that sound when it is an analog one.");
    vtBack_.onClick = [this] { showPage(voiceReturnPage_); };
    addChildComponent(vtBack_);
    setHelp(vtBack_, "Back", "Back to the part's page.");
    for (auto* c : voicePageComponents())
        c->setVisible(false);
    adoptOnPress_.onPress = [this] { adoptVoiceForEdit(); };
    for (auto* c : voicePageComponents())
        if (c != &vtPatch_ && c != &vtUse_ && c != &vtBack_ && dynamic_cast<juce::Label*>(c) == nullptr
            && std::none_of(std::begin(vtParts_), std::end(vtParts_), [c](const juce::TextButton& b) { return &b == c; }))
            c->addMouseListener(&adoptOnPress_, true);
}

void GristoView::adoptVoiceForEdit()
{
    const int sound = juce::roundToInt(processor_.state.getRawParameterValue(p::laneId(p::synthSound, voiceSynth_))->load());
    if (sound == static_cast<int>(gristo::sound::SynthSound::Vintage))
        return;
    const juce::String was = gristo::sound::synthSoundName(static_cast<gristo::sound::SynthSound>(sound));
    const int how = processor_.adoptVintageVoice(voiceSynth_);
    if (how == 1)
        showMessage("Vintage voice", juce::String(kPartNames[voiceSynth_]) + " now plays the Vintage voice, set up from " + was
                                         + ": every knob here edits what you hear.");
    else if (how == 2)
        showMessage("Vintage voice", juce::String(kPartNames[voiceSynth_]) + " now plays the Vintage voice. " + was
                                         + " is built another way (FM, organ, phase...), so the panel starts from where it was left.");
    updateVoicePage();
}

void GristoView::openVoice(int synth)
{
    voiceReturnPage_ = page_ == kVoicePage ? voiceReturnPage_ : page_;
    showPage(kVoicePage);
    vtParts_[synth].setToggleState(true, juce::dontSendNotification);
    bindVoice(synth);
}

void GristoView::bindVoice(int synth)
{
    voiceSynth_ = synth;
    auto& st = processor_.state;
    auto bind = [&](Knob& k, const juce::String& id) {
        k.attachment.reset();
        k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(st, id, k.slider);
        if (auto* param = st.getParameter(id))
            k.slider.setDoubleClickReturnValue(true, param->convertFrom0to1(param->getDefaultValue()));
        learnables_[&k.slider] = ControlTarget::param(id);
    };
    const auto& knobs = p::vintageKnobs();
    for (size_t i = 0; i < knobs.size(); ++i)
        bind(vtKnobs_[i], p::laneId(knobs[i].id, synth));
    bind(vtCutoff_, p::laneId(p::synthCutoff, synth));
    bind(vtReso_, p::laneId(p::synthResonance, synth));
    bind(vtEnv_, p::laneId(p::synthEnv, synth));
    bind(vtAttack_, p::laneId(p::synthAttack, synth));
    bind(vtRelease_, p::laneId(p::synthRelease, synth));
    bind(vtGlide_, p::laneId(p::synthGlide, synth));
    bind(vtUnison_, p::laneId(p::vintageUnison, synth));
    // The shared knobs drive the smooth sound targets, as on the Sound panel.
    makeTarget(vtCutoff_.slider, vtCutoff_.slider, mod::synthTarget(synth, mod::kSynthCutoff));
    makeTarget(vtReso_.slider, vtReso_.slider, mod::synthTarget(synth, mod::kSynthReso));
    makeTarget(vtEnv_.slider, vtEnv_.slider, mod::synthTarget(synth, mod::kSynthEnv));
    makeTarget(vtAttack_.slider, vtAttack_.slider, mod::synthTarget(synth, mod::kSynthAttack));
    makeTarget(vtRelease_.slider, vtRelease_.slider, mod::synthTarget(synth, mod::kSynthRelease));
    auto bindToggle = [&](Toggle& t, const juce::String& id) {
        t.attachment.reset();
        t.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(st, id, t.button);
        learnables_[&t.button] = ControlTarget::toggle(id);
    };
    bindToggle(vtSync_, p::laneId(p::vintageSync, synth));
    bindToggle(vtSubSquare_, p::laneId(p::vintageSubSquare, synth));
    bindToggle(vtMono_, p::laneId(p::vintageMono, synth));
    vtChorus_.attachment.reset();
    vtChorus_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, p::laneId(p::vintageChorus, synth), vtChorus_.box);
    vtFilter_.attachment.reset();
    vtFilter_.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(st, p::laneId(p::synthFilter, synth), vtFilter_.box);
    // On this page the shared knobs read what they set for this voice (they are 0..1
    // around the sound's design elsewhere): set after the attachments, which set theirs.
    auto log3 = [](double v, double lo, double mid, double hi) {
        return v < 0.5 ? lo * std::pow(mid / lo, 2.0 * v) : mid * std::pow(hi / mid, 2.0 * v - 1.0);
    };
    auto seconds = [](double s) { return s < 1.0 ? juce::String(juce::roundToInt(s * 1000.0)) + " ms" : juce::String(s, 2) + " s"; };
    vtCutoff_.slider.textFromValueFunction = [log3](double v) {
        const double hz = log3(v, 40.0, 900.0, 16000.0);
        return hz < 1000.0 ? juce::String(juce::roundToInt(hz)) + " Hz" : juce::String(hz / 1000.0, 1) + " kHz";
    };
    vtEnv_.slider.textFromValueFunction = [](double v) { return juce::String(8.0 * v, 1) + " oct"; };
    vtAttack_.slider.textFromValueFunction = [log3, seconds](double v) { return seconds(log3(v, 0.001, 0.01, 6.0)); };
    vtRelease_.slider.textFromValueFunction = [log3, seconds](double v) { return seconds(log3(v, 0.01, 0.3, 8.0)); };
    vtGlide_.slider.textFromValueFunction = [seconds](double v) { return v < 0.01 ? juce::String("Off") : seconds(0.5 * v * v); };
    for (Knob* k : { &vtCutoff_, &vtEnv_, &vtAttack_, &vtRelease_, &vtGlide_ })
        k->slider.updateText();
    vtPatch_.setSelectedId(0, juce::dontSendNotification);
    updateVoicePage();
    repaint();
}

std::vector<juce::Component*> GristoView::voicePageComponents()
{
    std::vector<juce::Component*> list { &vtPatch_, &vtUse_, &vtBack_, &vtSync_.button, &vtSubSquare_.button, &vtMono_.button,
                                         &vtChorus_.box, &vtChorus_.label, &vtFilter_.box, &vtFilter_.label };
    for (auto& b : vtParts_)
        list.push_back(&b);
    for (Knob* k : { &vtCutoff_, &vtReso_, &vtEnv_, &vtAttack_, &vtRelease_, &vtGlide_, &vtUnison_ })
    {
        list.push_back(&k->slider);
        list.push_back(&k->label);
    }
    for (auto& k : vtKnobs_)
    {
        list.push_back(&k.slider);
        list.push_back(&k.label);
    }
    return list;
}

void GristoView::updateVoicePage()
{
    if (page_ != kVoicePage)
        return;
    const int sound = juce::roundToInt(processor_.state.getRawParameterValue(p::laneId(p::synthSound, voiceSynth_))->load());
    const bool vintage = sound == static_cast<int>(gristo::sound::SynthSound::Vintage);
    vtUse_.setVisible(!vintage);
    if (!vintage)
        vtUse_.setButtonText(juce::String(kPartNames[voiceSynth_]) + " plays " + gristo::sound::synthSoundName(static_cast<gristo::sound::SynthSound>(sound))
                             + ": turn any knob to edit it here");
    // What doesn't apply is dimmed: the pulse width away from square, the spread without unison.
    const float w1 = static_cast<float>(vtKnob("vtWave1").slider.getValue()), w2 = static_cast<float>(vtKnob("vtWave2").slider.getValue());
    const bool pulse = w1 > 0.6f || (w2 > 0.6f && vtKnob("vtLevel2").slider.getValue() > 0.01);
    for (const char* id : { "vtPw", "vtPwm", "vtPwmHz" })
        vtKnob(id).slider.setAlpha(pulse ? 1.0f : 0.45f);
    vtKnob("vtSpread").slider.setAlpha(vtUnison_.slider.getValue() > 1.5 ? 1.0f : 0.45f);
    // The chord part always plays chords: Mono is for the arps.
    const bool chords = voiceSynth_ == gristo::sound::kChordSynth;
    vtMono_.button.setEnabled(!chords);
    vtMono_.button.setAlpha(chords ? 0.4f : 1.0f);
}

void GristoView::layoutVoicePage()
{
    const int px = kPageX, py = kPageY;
    // Header: the part, the patches, back.
    for (int s = 0; s < gristo::sound::kNumSynths; ++s)
        vtParts_[s].setBounds(px + 176 + s * 72, py + 8, 68, 26);
    vtPatch_.setBounds(px + 480, py + 8, 200, 26);
    vtUse_.setBounds(px + 688, py + 8, 290, 26);
    vtBack_.setBounds(px + kPageW - 84, py + 8, 72, 26);
    // A knob with its name above and its value below, in a 66 x 92 cell.
    auto cell = [](Knob& k, int x, int y, int w = 66, int h = 92) {
        k.label.setBounds(x, y, w, 16);
        k.slider.setBounds(x, y + 16, w, h - 16);
    };
    // Oscillators: osc 1, osc 2 and sync; then sub, noise, unison and PWM.
    const int ox = px + 18, oy = py + 74;
    cell(vtKnob("vtWave1"), ox, oy);
    cell(vtKnob("vtPw"), ox + 66, oy);
    cell(vtKnob("vtLevel1"), ox + 132, oy);
    cell(vtKnob("vtWave2"), ox + 214, oy);
    cell(vtKnob("vtLevel2"), ox + 280, oy);
    cell(vtKnob("vtInterval"), ox + 346, oy);
    cell(vtKnob("vtDetune"), ox + 412, oy);
    vtSync_.button.setBounds(ox + 482, oy + 36, 56, 26);
    const int oy2 = oy + 104;
    cell(vtKnob("vtSub"), ox, oy2);
    vtSubSquare_.button.setBounds(ox + 70, oy2 + 36, 60, 26);
    cell(vtKnob("vtNoise"), ox + 138, oy2);
    cell(vtUnison_, ox + 214, oy2);
    cell(vtKnob("vtSpread"), ox + 280, oy2);
    cell(vtKnob("vtPwm"), ox + 346, oy2);
    cell(vtKnob("vtPwmHz"), ox + 412, oy2);
    // Filter: the model; Cutoff and Resonance big; drive and the high-pass on the right,
    // the envelope amount and key tracking under the model.
    const int fx = px + 590, fy = py + 74;
    vtFilter_.label.setBounds(fx, fy, 150, 16);
    vtFilter_.box.setBounds(fx, fy + 18, 150, 26);
    cell(vtEnv_, fx, fy + 104);
    cell(vtKnob("vtKey"), fx + 76, fy + 104);
    vtCutoff_.label.setBounds(fx + 160, fy, 110, 16);
    vtCutoff_.slider.setBounds(fx + 160, fy + 22, 110, 150);
    vtReso_.label.setBounds(fx + 276, fy, 110, 16);
    vtReso_.slider.setBounds(fx + 276, fy + 22, 110, 150);
    cell(vtKnob("vtDrive"), fx + 396, fy);
    cell(vtKnob("vtHpf"), fx + 396, fy + 104);
    // The envelopes, and the voice.
    const int ey = py + 312;
    const int ex = px + 18;
    cell(vtKnob("vtFA"), ex, ey);
    cell(vtKnob("vtFD"), ex + 66, ey);
    cell(vtKnob("vtFS"), ex + 132, ey);
    cell(vtKnob("vtFR"), ex + 198, ey);
    const int ax = px + 314;
    cell(vtAttack_, ax, ey);
    cell(vtKnob("vtAD"), ax + 66, ey);
    cell(vtKnob("vtAS"), ax + 132, ey);
    cell(vtRelease_, ax + 198, ey);
    cell(vtKnob("vtVolume"), ax + 264, ey);
    const int vx = px + 670;
    cell(vtGlide_, vx, ey);
    cell(vtKnob("vtVel"), vx + 64, ey);
    cell(vtKnob("vtAge"), vx + 128, ey);
    cell(vtKnob("vtVib"), vx + 192, ey);
    cell(vtKnob("vtVibHz"), vx + 256, ey);
    vtChorus_.label.setBounds(vx + 322, ey, 70, 16);
    vtChorus_.box.setBounds(vx + 322, ey + 18, 70, 26);
    vtMono_.button.setBounds(vx + 322, ey + 58, 70, 26);
}

void GristoView::paintVoicePage(juce::Graphics& g)
{
    const int px = kPageX, py = kPageY;
    drawPanel(g, { px, py, kPageW, kPageH }, "Vintage voice");
    drawPanel(g, { px + 6, py + 44, 560, 240 }, "Oscillators");
    drawPanel(g, { px + 572, py + 44, 494, 240 }, "Filter");
    drawPanel(g, { px + 6, py + 290, 290, 124 }, "Filter envelope");
    drawPanel(g, { px + 302, py + 290, 356, 124 }, "Amp envelope");
    drawPanel(g, { px + 664, py + 290, 402, 124 }, "Voice");
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    g.drawText("OSC 1", px + 18, py + 60, 80, 12, juce::Justification::centredLeft);
    g.drawText("OSC 2", px + 232, py + 60, 80, 12, juce::Justification::centredLeft);
    g.setColour(colours::outline);
    g.drawVerticalLine(px + 222, static_cast<float>(py + 62), static_cast<float>(py + 168));
    g.drawHorizontalLine(py + 172, static_cast<float>(px + 18), static_cast<float>(px + 554));
    // How the page works.
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(11.5f));
    g.drawFittedText("A classic subtractive voice: two morphing oscillators, a sub and noise into one of the analog filter models "
                     "with its own envelope; an amp envelope; vibrato, PWM and the ensemble chorus. Load a patch to start from, then "
                     "turn anything. Cutoff, Resonance, Env, Attack, Release and Glide are the part's own knobs: lanes, LFOs and macros "
                     "reach them as before.",
                     { px + 18, py + 426, kPageW - 36, 60 }, juce::Justification::topLeft, 4);
    g.setFont(theme::titleFont());
    g.setColour(colours::faint);
    g.drawText("PART", px + 120, py + 14, 50, 14, juce::Justification::centredLeft);
}
