// The FX / Beads page, the Rings page and the mixer.
// (A part of GristoView, split out of PluginEditor.cpp by page.)

#include "EditorLayout.h"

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
    ringsOn_.button.getProperties().set("kind", "power");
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
    ringsNote_.setText("Rings rings on every note of the part it is played by, at that note's pitch: it follows the song's key "
                       "through the arp or the chords. Try Drums as the exciter with a modal model for tuned percussion, "
                       "or a high Damping with the chords for long, singing strings.\n\n"
                       "Its level and its sends (reverb, delay, into Beads) are on the Mixer, with the other channels.\n\n"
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
    for (int i = 0; i < 4; ++i)
    {
        list.push_back(&ringsKnobs_[i].slider);
        list.push_back(&ringsKnobs_[i].label);
    }
    return list;
}

namespace {
// The mixer's channels, in order, and the parameters each strip has (empty: none).
struct StripSpec
{
    const char* name;
    juce::String reverb, delay, beads, pre, level, mute, solo, space;
    int spaceChannel = -1; // its Space channel in the sound engine
    int spaceCount = 1;    // the kit has one per drum
};
std::vector<StripSpec> mixerSpecs()
{
    std::vector<StripSpec> specs;
    specs.push_back({ "Kit", p::kitReverb, p::kitDelay, {}, {}, {}, {}, {}, p::yieldKit, gristo::sound::kSpaceDrum0, gristo::kNumVoices });
    for (int arp = 0; arp <= gristo::kNumArps; ++arp)
    {
        const int synth = arp == gristo::kNumArps ? gristo::sound::kChordSynth : gristo::mod::synthOfArp(arp);
        const int part = gristo::kNumVoices + arp;
        specs.push_back({ arp == gristo::kNumArps ? "Chords" : arp == 0 ? "Arp 1" : arp == 1 ? "Arp 2" : "Arp 3",
                          p::laneId(p::synthReverb, synth), p::laneId(p::synthDelay, synth), p::laneId(p::beadsSend, synth),
                          p::laneId(p::beadsPre, synth), p::laneId(p::synthLevel, synth), p::voiceId(p::partMute, part),
                          p::voiceId(p::partSolo, part), p::laneId(p::yieldSynth, synth), gristo::sound::kSpaceSynth0 + synth });
    }
    specs.push_back({ "Rings", p::ringsReverb, p::ringsDelay, p::ringsBeads, p::ringsBeadsPre, p::ringsLevel, p::ringsMute, p::ringsSolo, p::yieldRings,
                      gristo::sound::kSpaceRings });
    specs.push_back({ "Beads", p::beadsToReverb, {}, {}, {}, p::beadsLevel, p::beadsMute, p::beadsSolo, p::yieldBeads, gristo::sound::kSpaceBeads });
    specs.push_back({ "Delay", p::delayToReverb, {}, p::delayToBeads, {}, p::delayLevel, p::delayMute, {}, p::yieldDelay, gristo::sound::kSpaceDelay });
    specs.push_back({ "Reverb", {}, {}, {}, {}, p::reverbLevel, p::reverbMute, {}, p::yieldReverb, gristo::sound::kSpaceReverb });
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
        knob(strip.space, spec.space, "Yield", strip.hasSpace,
             i >= 6 ? juce::String("How much this return ducks under the parts, band by band: it steps aside where they play and "
                                   "blooms in the gaps (a clearer mix without less reverb or delay). The parts never duck under it. "
                                   "The bars under it show its cuts, low to high.")
                    : juce::String("How much this channel gives way to the others, band by band: where the rest of the mix is louder than it "
                                   "(a kick under the bass, a lead over the pad), it is pulled down there and only there, so each keeps its own room. "
                                   "0: it stands its ground. The bars under it show its cuts, low to high."));
        strip.spaceChannel = spec.spaceChannel;
        strip.spaceCount = spec.spaceCount;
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
    setupSmallKnob(spaceDepth_, p::yieldDepth, "Depth");
    // (Depth and Time sit bottom right, captioned "Yield, all channels".)
    for (auto& link : toMixer_)
    {
        link.setButtonText("Level + Yield: Mixer");
        link.onClick = [this] { partSelect_[kMixerPart].triggerClick(); };
        addAndMakeVisible(link);
        setHelp(link, "To the Mixer", "This effect's level, mute and sends, and its Yield (how much it ducks under the parts), are on the Mixer with every other channel.");
    }
    setHelp(spaceDepth_, "Yield depth", "The deepest cut a channel makes on a band when it yields (each channel's Yield knob scales it).");
    setupSmallKnob(spaceTime_, p::yieldTime, "Time");
    setHelp(spaceTime_, "Yield time", "How long the cuts hold before they let go: from 10 ms (they breathe with every hit) to 3 s. "
                                       "All the way up there is no envelope: a steady EQ drawn from the long-run balance of the mix.");
    mixerNote_.setText("Every level and send lives here. Order: the parts and Rings feed the Delay, the Delay feeds Beads, "
                       "all of them feed the Reverb. Kit levels are per drum, on the left. Yield: a channel steps aside, band by band, "
                       "where the others are louder (each drum has its own on its Shape tab); on a return it ducks under the parts.",
                       juce::dontSendNotification);
    mixerNote_.setFont(juce::FontOptions(11.5f));
    mixerNote_.setColour(juce::Label::textColourId, colours::dim);
    addAndMakeVisible(mixerNote_);
}

std::vector<juce::Component*> GristoView::mixerPageComponents()
{
    std::vector<juce::Component*> list { &mixerNote_, &spaceDepth_.slider, &spaceDepth_.label, &spaceTime_.slider, &spaceTime_.label };
    for (auto& strip : mixStrips_)
    {
        // The sends' captions are the row labels on the left; only Level keeps its own.
        for (auto [knob, has] : { std::pair<Knob*, bool> { &strip.reverb, strip.hasReverb }, { &strip.delay, strip.hasDelay },
                                  { &strip.beads, strip.hasBeads }, { &strip.space, strip.hasSpace }, { &strip.level, strip.hasLevel } })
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

// Yield's meters: under each channel's Yield knob, its sixteen bands (low to high) hang
// down by how much they are cut.
juce::Rectangle<int> GristoView::spaceMeterBounds(int strip) const
{
    const int x = kPageX + kMixX0 + strip * kMixColW;
    return { x + 12, kPageY + 266, kMixColW - 24, 20 };
}

void GristoView::paintSpaceMeters(juce::Graphics& g)
{
    static constexpr float kFullScaleDb = 24.0f;
    const juce::Colour stripColours[kMixStrips] = { voiceColours[0], arpColours[0], arpColours[1], arpColours[2], colours::random,
                                                    colours::cool, colours::accent, colours::dim, colours::dim };
    for (int i = 0; i < kMixStrips; ++i)
    {
        const auto& strip = mixStrips_[static_cast<size_t>(i)];
        if (strip.spaceChannel < 0)
            continue;
        const auto r = spaceMeterBounds(i).toFloat();
        g.setColour(colours::outline.withAlpha(0.6f));
        g.drawHorizontalLine(juce::roundToInt(r.getY()), r.getX(), r.getRight());
        const float barW = r.getWidth() / gristo::sound::kSpaceBands;
        g.setColour(stripColours[i].withAlpha(0.85f));
        for (int b = 0; b < gristo::sound::kSpaceBands; ++b)
        {
            const float cut = -spaceShown_[static_cast<size_t>(strip.spaceChannel * gristo::sound::kSpaceBands + b)];
            if (cut < 0.1f)
                continue;
            const float h = std::min(1.0f, cut / kFullScaleDb) * r.getHeight();
            g.fillRect(r.getX() + b * barW + 0.5f, r.getY() + 1.0f, barW - 1.0f, h);
        }
    }
}

void GristoView::updateMixer()
{
    if (page_ != kMixerPage)
        return;
    for (int i = 0; i < kMixStrips; ++i)
    {
        const int channel = mixStrips_[static_cast<size_t>(i)].spaceChannel;
        if (channel < 0)
            continue;
        bool changed = false;
        for (int b = 0; b < gristo::sound::kSpaceBands; ++b)
        {
            // The kit's meter shows the deepest cut any of its drums makes on the band.
            float cut = 0.0f;
            for (int c = channel; c < channel + mixStrips_[static_cast<size_t>(i)].spaceCount; ++c)
                cut = std::min(cut, processor_.displaySpaceCut[static_cast<size_t>(c * gristo::sound::kSpaceBands + b)].load(std::memory_order_relaxed));
            const auto index = static_cast<size_t>(channel * gristo::sound::kSpaceBands + b);
            if (std::abs(cut - spaceShown_[index]) > 0.25f)
            {
                spaceShown_[index] = cut;
                changed = true;
            }
        }
        if (changed)
            repaint(spaceMeterBounds(i));
    }
}
