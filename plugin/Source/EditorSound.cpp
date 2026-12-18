// The Sound panels: each synth part's sound, macros, Tone knobs, filter and FM algorithm.
// (A part of GristoView, split out of PluginEditor.cpp by page.)

#include "EditorLayout.h"

void GristoView::setupSoundPage()
{
    setupChoice(soundKit_, p::kitType, "Kit");
    soundKit_.label.setVisible(false);
    setupSmallKnob(kitTune_, p::kitTune, "Tune");
    setupSmallKnob(kitDecay_, p::kitDecay, "Decay");
    setupSmallKnob(kitTone_, p::kitTone, "Tone");
    setupSmallKnob(kitDrive_, p::kitDrive, "Drive");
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

    for (int a = 0; a < gristo::sound::kNumSynths; ++a)
    {
        auto& row = synthRows_[a];
        // Sounds grouped by category; item ids stay index + 1 for the attachment.
        for (const char* category : { "Vintage", "Bass", "Keys", "Acoustic", "Pads", "Leads", "Brass" })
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
        row.voice.onClick = [this, a] { openVoice(a); };
        addAndMakeVisible(row.voice);
        setHelp(row.voice, "Voice", "The Vintage voice's whole panel for this part: oscillators, filter models, both envelopes, chorus, and its patches.");
        row.soundAttachment = std::make_unique<ComboIdAttachment>(*processor_.state.getParameter(p::laneId(p::synthSound, a)), row.sound);
        const int arp = mod::arpOfSynth(a);
        const juce::String name = arp < 0 ? juce::String("Chords ") : "Arp " + juce::String(arp + 1) + " ";
        setupSmallKnob(row.cutoff, p::laneId(p::synthCutoff, a), "Cutoff");
        setupSmallKnob(row.resonance, p::laneId(p::synthResonance, a), "Reso");
        setupSmallKnob(row.env, p::laneId(p::synthEnv, a), "Env");
        setupSmallKnob(row.attack, p::laneId(p::synthAttack, a), "Attack");
        setupSmallKnob(row.release, p::laneId(p::synthRelease, a), "Release");
        setupSmallKnob(row.glide, p::laneId(p::synthGlide, a), "Glide");
        setHelp(row.sound, name + "sound", "The built-in synth this arp plays: basses, keys, pads or leads. Pads and keys ring out between notes.");
        setHelp(row.cutoff, name + "Cutoff", "Filter brightness. 50% = as designed. Drag a lane here for filter sweeps.");
        setHelp(row.resonance, name + "Resonance", "Filter emphasis. Turn up on Acid Bass for squelch.");
        setHelp(row.env, name + "Env Amount", "How far the filter opens on each note. Accents (loud hits) open it more.");
        setHelp(row.attack, name + "Attack", "Fade-in time. 50% = as designed; up for swelling pads.");
        setHelp(row.release, name + "Release", "How long notes ring after they end. 50% = as designed.");
        setHelp(row.glide, name + "Glide", "Pitch glide time on slides (overlapping notes from the generator's Slide).");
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

    // Every sound knob can take a lane. Levels and sends are the Mixer's knobs (strip 0
    // the kit, then the arps and the chords).
    soundTargets_ = { { &kitTune_, mod::kitTarget(mod::kKitTune) },     { &kitDecay_, mod::kitTarget(mod::kKitDecay) },
                      { &kitTone_, mod::kitTarget(mod::kKitTone) },     { &kitDrive_, mod::kitTarget(mod::kKitDrive) },
                      { &mixStrips_[0].reverb, mod::kitTarget(mod::kKitReverb) }, { &mixStrips_[0].delay, mod::kitTarget(mod::kKitDelay) },
                      { &fxSize_, mod::kFxSizeTarget },                 { &fxFeedback_, mod::kFxFeedbackTarget },
                      { &synthRows_[gristo::sound::kChordSynth].cutoff, mod::kChordCutoffTarget } };
    for (int a = 0; a < gristo::sound::kNumSynths; ++a)
    {
        auto& row = synthRows_[a];
        auto& strip = mixStrips_[static_cast<size_t>(1 + a)];
        const std::pair<Knob*, int> knobs[] = { { &row.resonance, mod::kSynthReso }, { &row.env, mod::kSynthEnv },
                                                { &row.attack, mod::kSynthAttack },  { &row.release, mod::kSynthRelease },
                                                { &strip.level, mod::kSynthLevel },  { &strip.reverb, mod::kSynthReverb },
                                                { &strip.delay, mod::kSynthDelay } };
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

std::vector<juce::Component*> GristoView::soundPageComponents()
{
    std::vector<juce::Component*> list { &soundKit_.box, &fxTime_.box, &fxTime_.label };
    auto addKnob = [&list](Knob& k) {
        list.push_back(&k.slider);
        list.push_back(&k.label);
    };
    for (Knob* k : { &kitTune_, &kitDecay_, &kitTone_, &kitDrive_, &fxSize_, &fxFeedback_ })
        addKnob(*k);
    for (auto& k : drumLevels_)
        addKnob(k);
    for (auto& row : synthRows_)
    {
        list.push_back(&row.sound);
        for (Knob* k : { &row.cutoff, &row.resonance, &row.env, &row.attack, &row.release, &row.glide, &row.duck, &row.body })
            addKnob(*k);
    }
    for (auto& h : soundLaneHandles_)
        list.push_back(&h);
    return list;
}

std::vector<juce::Component*> GristoView::synthComponents(int synth)
{
    auto& row = synthRows_[synth];
    std::vector<juce::Component*> list { &row.sound, &row.voice, row.octave.get(), &row.bodyType.box, &row.filter.box, &row.filter.label, &row.algo.box, &row.algo.label };
    for (Knob* k : { &row.cutoff, &row.resonance, &row.env, &row.attack, &row.release, &row.glide, &row.duck, &row.body,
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
        { "Hardness", "The hammer's felt (or the pick): soft and round, or hard and bright." },
        { "Dynamics", "How much harder playing brightens and raises the note: left even, right a wide touch." },
        { "Position", "Where the hammer or finger meets the string: near its end thin and bright, towards the middle hollow." },
        { "Strings", "Strings per note and how far apart they're tuned: from one pure string to a honky-tonk shimmer." },
        { "Stiffness", "Stretches the upper partials sharp, as a stiff piano string does: right is more bell-like." },
        { "Board", "The soundboard or guitar body: its low resonances under the strings." },
        { "Bark", "The pickup's growl on hard notes (the tine piano's bark, the clavinet's bite)." },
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
