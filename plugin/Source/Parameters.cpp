#include "Parameters.h"

#include <atomic>
#include <map>
#include <mutex>

namespace gristo::params {

namespace {

struct IdKey
{
    juce::String base;
    int a, b;
    bool operator<(const IdKey& o) const
    {
        if (a != o.a)
            return a < o.a;
        if (b != o.b)
            return b < o.b;
        return base.compare(o.base) < 0;
    }
};

// Parameter ids like "fill3" or "synTone2_5", built once. The cache is filled on the
// message thread while the processor is built (which reads every parameter the audio
// thread reads), then frozen: from then on it is only read, from any thread, so the
// audio thread never allocates for an id. A miss after that builds the id without
// keeping it (only the editor's rarely used ids can miss).
std::map<IdKey, juce::String>& idCache()
{
    static std::map<IdKey, juce::String> cache;
    return cache;
}
std::atomic<bool> idCacheFrozen { false };
std::atomic<int> idCacheMisses { 0 }; // ids built after the freeze (tests check the audio path has none)

juce::String cachedId(const juce::String& base, int a, int b)
{
    auto& cache = idCache();
    IdKey key { base, a, b };
    if (const auto it = cache.find(key); it != cache.end())
        return it->second; // a reference-counted copy: no allocation
    juce::String id = b < 0 ? base + juce::String(a) : base + juce::String(a) + "_" + juce::String(b);
    if (!idCacheFrozen.load(std::memory_order_acquire))
        cache.emplace(key, id);
    else
        idCacheMisses.fetch_add(1, std::memory_order_relaxed);
    return id;
}

} // namespace

void freezeIdCache() { idCacheFrozen.store(true, std::memory_order_release); }
int idCacheMissCount() { return idCacheMisses.load(std::memory_order_relaxed); }

juce::String voiceId(const juce::String& base, int voice) { return cachedId(base, voice, -1); }
juce::String laneId(const juce::String& base, int lane) { return cachedId(base, lane, -1); }
juce::String slotId(const juce::String& base, int lane, int slot) { return cachedId(base, lane, slot); }
const std::vector<VintageKnob>& vintageKnobs()
{
    using V = sound::VintageParams;
    using K = VintageKnob;
    const V d;
    static const std::vector<VintageKnob> knobs = {
        { "vtWave1", "Osc 1 Wave", &V::wave1, -1.0f, 1.0f, d.wave1, 0.0f, K::Wave },
        { "vtPw", "Pulse Width", &V::pw, 0.05f, 0.95f, d.pw, 0.0f, K::Percent },
        { "vtLevel1", "Osc 1 Level", &V::level1, 0.0f, 1.0f, d.level1, 0.0f, K::Percent },
        { "vtWave2", "Osc 2 Wave", &V::wave2, -1.0f, 1.0f, d.wave2, 0.0f, K::Wave },
        { "vtLevel2", "Osc 2 Level", &V::level2, 0.0f, 1.0f, d.level2, 0.0f, K::Percent },
        { "vtInterval", "Osc 2 Interval", &V::interval, -24.0f, 24.0f, d.interval, 0.0f, K::Semitones },
        { "vtDetune", "Osc 2 Detune", &V::detune, 0.0f, 50.0f, d.detune, 10.0f, K::Cents },
        { "vtSub", "Sub", &V::sub, 0.0f, 1.0f, d.sub, 0.0f, K::Percent },
        { "vtNoise", "Noise", &V::noise, 0.0f, 1.0f, d.noise, 0.0f, K::Percent },
        { "vtSpread", "Unison Spread", &V::spread, 0.0f, 50.0f, d.spread, 12.0f, K::Cents },
        { "vtKey", "Key Track", &V::keyTrack, 0.0f, 1.0f, d.keyTrack, 0.0f, K::Percent },
        { "vtDrive", "Drive", &V::drive, 0.0f, 1.0f, d.drive, 0.0f, K::Percent },
        { "vtHpf", "High-pass", &V::hpf, 0.0f, 1.0f, d.hpf, 0.0f, K::Percent },
        { "vtFA", "Filter Attack", &V::filterAttack, 0.001f, 10.0f, d.filterAttack, 0.3f, K::Seconds },
        { "vtFD", "Filter Decay", &V::filterDecay, 0.005f, 10.0f, d.filterDecay, 0.6f, K::Seconds },
        { "vtFS", "Filter Sustain", &V::filterSustain, 0.0f, 1.0f, d.filterSustain, 0.0f, K::Percent },
        { "vtFR", "Filter Release", &V::filterRelease, 0.005f, 10.0f, d.filterRelease, 0.6f, K::Seconds },
        { "vtAD", "Amp Decay", &V::ampDecay, 0.005f, 10.0f, d.ampDecay, 0.6f, K::Seconds },
        { "vtAS", "Amp Sustain", &V::ampSustain, 0.0f, 1.0f, d.ampSustain, 0.0f, K::Percent },
        { "vtVibHz", "Vibrato Rate", &V::vibratoHz, 0.1f, 12.0f, d.vibratoHz, 3.0f, K::Hz },
        { "vtVib", "Vibrato", &V::vibrato, 0.0f, 1.0f, d.vibrato, 0.0f, K::Percent },
        { "vtPwmHz", "PWM Rate", &V::pwmHz, 0.05f, 12.0f, d.pwmHz, 1.0f, K::Hz },
        { "vtPwm", "PWM", &V::pwm, 0.0f, 1.0f, d.pwm, 0.0f, K::Percent },
        { "vtVel", "Velocity", &V::velocity, 0.0f, 1.0f, d.velocity, 0.0f, K::Percent },
        { "vtAge", "Vintage", &V::vintage, 0.0f, 1.0f, d.vintage, 0.0f, K::Percent },
        { "vtVolume", "Volume", &V::volume, 0.0f, 1.0f, d.volume, 0.0f, K::Percent },
    };
    return knobs;
}

juce::String sourceTargetId(int source, int slot)
{
    return source < kNumModLanes     ? slotId(modTarget, source, slot)
           : source < kLfoSourceBase ? slotId(macroTarget, source - kNumModLanes, slot)
                                     : slotId(lfoTarget, source - kLfoSourceBase, slot);
}
juce::String sourceAmountId(int source, int slot)
{
    return source < kNumModLanes     ? slotId(modAmount, source, slot)
           : source < kLfoSourceBase ? slotId(macroAmount, source - kNumModLanes, slot)
                                     : slotId(lfoAmount, source - kLfoSourceBase, slot);
}

namespace {

constexpr int kVersion = 1;

// GM drum notes (kick, snare, CH, OH, clap, low tom) three octaves down, below anything the
// arps play, so Live can split drums from arps by note. A Pitch +36 restores GM.
const int kDefaultNotes[kNumVoices] = { 0, 2, 6, 10, 3, 9 };

thread_local const ParamOffsets* activeOffsets = nullptr;

float load(const juce::AudioProcessorValueTreeState& s, const juce::String& id)
{
    const float raw = s.getRawParameterValue(id)->load(std::memory_order_relaxed);
    if (activeOffsets != nullptr)
        for (int i = 0; i < activeOffsets->count; ++i)
            if (const auto& e = activeOffsets->entries[static_cast<size_t>(i)]; e.id != nullptr && *e.id == id)
                if (auto* param = s.getParameter(id))
                {
                    const auto& range = param->getNormalisableRange();
                    const float moved = juce::jlimit(0.0f, 1.0f, range.convertTo0to1(raw) + e.offset);
                    return range.snapToLegalValue(range.convertFrom0to1(moved));
                }
    return raw;
}

// A routing's amount, as the slot shows it: "+50%", "-25%".
juce::AudioParameterFloatAttributes amountAttributes()
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float v, int) {
            const int pct = juce::roundToInt(v * 100.0f);
            return (pct > 0 ? "+" : "") + juce::String(pct) + "%";
        })
        .withValueFromStringFunction([](const juce::String& t) { return t.getFloatValue() / 100.0f; });
}

std::unique_ptr<juce::AudioParameterBool> boolParam(const juce::String& id, const juce::String& name, bool def);

// The Vintage voice's panel, per synth (see vintageKnobs()): how each value reads.
juce::String vintageText(const VintageKnob& k, float v)
{
    switch (k.unit)
    {
        case VintageKnob::Percent: return juce::String(juce::roundToInt(v * 100.0f)) + "%";
        case VintageKnob::Seconds: return v < 1.0f ? juce::String(juce::roundToInt(v * 1000.0f)) + " ms" : juce::String(v, 2) + " s";
        case VintageKnob::Hz: return juce::String(v, v < 1.0f ? 2 : 1) + " Hz";
        case VintageKnob::Cents: return juce::String(juce::roundToInt(v)) + " ct";
        case VintageKnob::Semitones: return (v > 0.0f ? "+" : "") + juce::String(juce::roundToInt(v)) + " st";
        case VintageKnob::Wave:
        {
            // The morph: sine, triangle, saw, square, and the shades between.
            const struct { float at; const char* name; } waves[] = { { -1.0f, "Sine" }, { 0.0f, "Triangle" }, { 0.5f, "Saw" }, { 1.0f, "Square" } };
            for (const auto& w : waves)
                if (std::abs(v - w.at) < 0.04f)
                    return w.name;
            return v < 0.0f ? "Sine-tri" : v < 0.5f ? "Tri-saw" : "Saw-square";
        }
        case VintageKnob::Plain: break;
    }
    return juce::String(v, 2);
}

void appendVintageParams(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    for (int synth = 0; synth < sound::kNumSynths; ++synth)
    {
        const juce::String name = synth < kNumArps ? "Synth " + juce::String(synth + 1) + " Vintage " : juce::String("Chord Synth Vintage ");
        for (const auto& k : vintageKnobs())
        {
            juce::NormalisableRange<float> range { k.min, k.max };
            if (k.unit == VintageKnob::Semitones)
                range.interval = 1.0f;
            if (k.centre > 0.0f)
                range.setSkewForCentre(k.centre);
            const VintageKnob* knob = &k;
            auto attributes = juce::AudioParameterFloatAttributes().withStringFromValueFunction([knob](float v, int) { return vintageText(*knob, v); });
            layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { laneId(k.id, synth), kVersion }, name + k.name, range, k.def,
                                                                   attributes));
        }
        const sound::VintageParams d;
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { laneId(vintageUnison, synth), kVersion }, name + "Unison", 1, 3, d.unison));
        layout.add(boolParam(laneId(vintageSync, synth), name + "Sync", d.sync));
        layout.add(boolParam(laneId(vintageSubSquare, synth), name + "Sub Square", d.subSquare));
        layout.add(boolParam(laneId(vintageMono, synth), name + "Mono", d.mono));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(vintageChorus, synth), kVersion }, name + "Chorus",
                                                                juce::StringArray { "Off", "I", "II", "I+II" }, d.chorus));
    }
}

std::unique_ptr<juce::AudioParameterFloat> floatParam(const juce::String& id, const juce::String& name,
                                                      juce::NormalisableRange<float> range, float def,
                                                      const juce::String& label = {}, int decimals = 2)
{
    auto attributes = juce::AudioParameterFloatAttributes()
                          .withLabel(label)
                          .withStringFromValueFunction([decimals](float v, int) { return juce::String(v, decimals); });
    return std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { id, kVersion }, name, range, def, attributes);
}

std::unique_ptr<juce::AudioParameterFloat> percentParam(const juce::String& id, const juce::String& name, float def,
                                                        float max = 1.0f)
{
    auto attributes = juce::AudioParameterFloatAttributes()
                          .withLabel("%")
                          .withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v * 100.0f)) + "%"; })
                          .withValueFromStringFunction([](const juce::String& t) { return t.getFloatValue() / 100.0f; });
    return std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { id, kVersion }, name,
                                                       juce::NormalisableRange<float> { 0.0f, max }, def, attributes);
}

std::unique_ptr<juce::AudioParameterBool> boolParam(const juce::String& id, const juce::String& name, bool def)
{
    return std::make_unique<juce::AudioParameterBool>(juce::ParameterID { id, kVersion }, name, def);
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout(Edition edition)
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // The Digitone edition: each part on its own Digitone track (drums 1-6, arps 7-9, the
    // chords 10), every note at its played pitch (C4 is a track's own pitch), no built-in sound.
    // The arps generate (a tablet has no keys to hold) and the chords play a progression.
    const bool digitone = edition == Edition::Digitone;
    const PatternParams pattern;
    const DynamicsParams dyn;

    // Map
    layout.add(floatParam(mapX, "Map X", { 0.0f, 1.0f }, 0.5f));
    layout.add(floatParam(mapY, "Map Y", { 0.0f, 1.0f }, 0.5f));
    layout.add(percentParam(chaos, "Chaos", 0.0f));
    layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { variation, kVersion }, "Variation", 0, 99, 0));
    layout.add(percentParam(mapRandom, "Map Random", 0.0f));

    // Voices
    for (int v = 0; v < kNumVoices; ++v)
    {
        const juce::String name = voiceName(v);
        layout.add(percentParam(voiceId(fill, v), name + " Fill", pattern.fill[static_cast<size_t>(v)]));
        layout.add(percentParam(voiceId(probability, v), name + " Probability", 1.0f));
        layout.add(percentParam(voiceId(fillRandom, v), name + " Fill Random", 0.0f));
        layout.add(percentParam(voiceId(voiceHumanize, v), name + " Humanize", 1.0f, 2.0f));
        layout.add(percentParam(voiceId(voiceDynamics, v), name + " Dynamics", 1.0f, 2.0f));

        layout.add(percentParam(voiceId(probabilityRandom, v), name + " Probability Random", 0.0f));
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { voiceId(voiceLength, v), kVersion }, name + " Length", 1, kPatternSteps, kPatternSteps));
        layout.add(percentParam(voiceId(voiceRatchet, v), name + " Ratchet", 0.0f));
        layout.add(percentParam(voiceId(voiceSwing, v), name + " Swing", 1.0f));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { voiceId(voiceCondition, v), kVersion }, name + " Plays",
                                                                juce::StringArray { "Every bar", "1st of 2 bars", "2nd of 2 bars", "1st of 4 bars", "4th of 4 bars" }, 0));
        layout.add(floatParam(voiceId(drumTune, v), name + " Tune", { -24.0f, 24.0f, 0.1f }, 0.0f, "st", 1));
        layout.add(percentParam(voiceId(drumDecay, v), name + " Decay", 0.5f));
        layout.add(percentParam(voiceId(drumTone, v), name + " Tone", 0.5f));
        layout.add(percentParam(voiceId(drumPunch, v), name + " Punch", 0.5f));
        layout.add(percentParam(voiceId(drumNoise, v), name + " Noise", 0.5f));
        layout.add(percentParam(voiceId(drumDrive, v), name + " Drive", 0.0f));
        layout.add(floatParam(voiceId(drumPan, v), name + " Pan", { -1.0f, 1.0f, 0.01f }, 0.0f));
        layout.add(percentParam(voiceId(drumBody, v), name + " Body", 0.0f));
        layout.add(floatParam(voiceId(drumBodyTune, v), name + " Body Tune", { -24.0f, 24.0f, 0.1f }, 0.0f, "st", 1));
        layout.add(percentParam(voiceId(drumBodyDecay, v), name + " Body Decay", 0.5f));
        {
            juce::StringArray engines { "Kit's own" };
            for (int e = 0; e < static_cast<int>(sound::DrumEngine::Count); ++e)
                engines.add(sound::drumEngineName(static_cast<sound::DrumEngine>(e)));
            layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { voiceId(drumEngine, v), kVersion }, name + " Engine", engines, 0));
        }
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { voiceId(drumFilter, v), kVersion }, name + " Filter",
                                                                juce::StringArray { "Off", "Low-pass", "Band-pass", "High-pass" }, 0));
        layout.add(percentParam(voiceId(drumCutoff, v), name + " Cutoff", 0.5f));
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { voiceId(velMin, v), kVersion }, name + " Velocity Min", 1, 127,
                                                             juce::roundToInt(dyn.velMin[static_cast<size_t>(v)] * 127.0f)));
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { voiceId(velMax, v), kVersion }, name + " Velocity Max", 1, 127,
                                                             juce::roundToInt(dyn.velMax[static_cast<size_t>(v)] * 127.0f)));
        auto noteAttributes = juce::AudioParameterIntAttributes()
                                  .withStringFromValueFunction([](int n, int) { return noteDisplayName(n); })
                                  .withValueFromStringFunction([](const juce::String& t) {
                                      // Accept "36", "C1" or "C1 · 36": a trailing number wins.
                                      const auto digits = t.fromLastOccurrenceOf(" ", false, false).trim();
                                      if (digits.containsOnly("0123456789") && digits.isNotEmpty())
                                          return digits.getIntValue();
                                      for (int n = 0; n < 128; ++n)
                                          if (juce::MidiMessage::getMidiNoteName(n, true, true, 3).equalsIgnoreCase(t.trim()))
                                              return n;
                                      return t.getIntValue();
                                  });
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { voiceId(note, v), kVersion },
                                                             name + " Note", 0, 127, digitone ? 60 : kDefaultNotes[v], noteAttributes));
    }
    layout.add(boolParam(linear, "Linear", false));

    // Groove
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { timing, kVersion }, "Timing",
                                                            juce::StringArray { "Trip", "Shake", "Push", "Clave" }, 1));
    layout.add(floatParam(shuffle, "Shuffle", { 0.0f, 6.0f }, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { feeling, kVersion }, "Feeling",
                                                            juce::StringArray { "Tight", "Rolls", "Flam", "Slop" }, 0));
    layout.add(floatParam(feelMs, "Flam / Slop", { 0.0f, 30.0f }, 9.0f, "ms", 1));
    layout.add(percentParam(shuffleRandom, "Shuffle Random", 0.0f));
    layout.add(percentParam(feelRandom, "Flam Random", 0.0f));

    // Humanize + dynamics
    layout.add(percentParam(humanize, "Humanize", 0.0f));
    // The big knobs
    layout.add(percentParam(busy, "Busy", 0.5f));
    layout.add(percentParam(loose, "Loose", 0.4f));
    layout.add(percentParam(wild, "Wild", 0.1f));
    layout.add(percentParam(dirt, "Dirt", 0.3f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { grit, kVersion }, "Grit", juce::StringArray { "Tape", "Crunch", "Drive" }, 0));
    layout.add(percentParam(alive, "Alive", 0.5f));
    layout.add(percentParam(space, "Space", 0.5f));
    layout.add(boolParam(humanizeLock, "Humanize Lock", false));
    layout.add(percentParam(dynamics, "Dynamics", 0.6f));

    // Output
    layout.add(floatParam(noteLength, "Note Length", { 0.02f, 1.0f }, 0.125f, "beats"));
    for (int v = 0; v < kNumVoices; ++v)
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { voiceId(voiceChannel, v), kVersion },
                                                             juce::String(voiceName(v)) + " MIDI Channel", 1, 16, digitone ? v + 1 : 10));

    // Arps
    juce::StringArray orders, scales;
    for (int i = 0; i < static_cast<int>(ArpOrder::Count); ++i)
        orders.add(arpOrderName(static_cast<ArpOrder>(i)));
    for (int i = 0; i < static_cast<int>(ArpScale::Count); ++i)
        scales.add(arpScaleName(static_cast<ArpScale>(i)));
    auto noteAttributes = juce::AudioParameterIntAttributes().withStringFromValueFunction([](int n, int) { return noteDisplayName(n); });
    for (int a = 0; a < kNumArps; ++a)
    {
        const juce::String name = "Arp " + juce::String(a + 1);
        auto id = [a](const juce::String& base) { return juce::ParameterID { laneId(base, a), kVersion }; };
        layout.add(std::make_unique<juce::AudioParameterBool>(id(arpOn), name + " On", false));
        layout.add(std::make_unique<juce::AudioParameterChoice>(id(arpMode), name + " Mode", juce::StringArray { "Arp", "Generate" }, digitone ? 1 : 0));
        for (int v = 0; v < kNumVoices; ++v)
            layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { slotId(arpTrigger, a, v), kVersion },
                                                                  name + " Trigger " + voiceName(v), v == (a == 0 ? Kick : a == 1 ? HiHat1 : Snare)));
        layout.add(std::make_unique<juce::AudioParameterChoice>(id(arpReset), name + " Reset",
                                                                juce::StringArray { "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" }, 2));
        layout.add(std::make_unique<juce::AudioParameterChoice>(id(arpDivide), name + " Step On",
                                                                juce::StringArray { "Every hit", "Every 2nd hit", "Every 3rd hit", "Every 4th hit", "Every 6th hit", "Every 8th hit" }, 0));
        layout.add(std::make_unique<juce::AudioParameterInt>(id(arpChannel), name + " MIDI Channel", 1, 16, digitone ? kNumVoices + 1 + a : a < 2 ? a + 1 : a + 2)); // 3 = chords
        layout.add(std::make_unique<juce::AudioParameterBool>(id(arpLatch), name + " Latch", true));
        layout.add(std::make_unique<juce::AudioParameterChoice>(id(arpOrder), name + " Order", orders, 0));
        layout.add(std::make_unique<juce::AudioParameterInt>(id(arpOctaves), name + " Octaves", 1, 4, 1));
        layout.add(std::make_unique<juce::AudioParameterInt>(id(arpRoot), name + " Root", 24, 96, a == 0 ? 36 : a == 1 ? 60 : 72, noteAttributes));
        layout.add(std::make_unique<juce::AudioParameterChoice>(id(arpScale), name + " Scale", scales, 1));
        layout.add(std::make_unique<juce::AudioParameterInt>(id(arpLength), name + " Length", 1, kMaxArpSteps, 8));
        layout.add(percentParam(laneId(arpDensity, a), name + " Density", 0.8f));
        layout.add(percentParam(laneId(arpAccent, a), name + " Accent", 0.25f));
        layout.add(percentParam(laneId(arpSlide, a), name + " Slide", 0.15f));
        layout.add(percentParam(laneId(arpMutate, a), name + " Mutate", 0.0f));
        layout.add(std::make_unique<juce::AudioParameterInt>(id(arpSeed), name + " Pattern", 1, 9999, a + 1));
        layout.add(floatParam(laneId(arpGate, a), name + " Gate", { 0.25f, 8.0f, 0.25f }, 2.0f, "16ths"));
        layout.add(std::make_unique<juce::AudioParameterInt>(id(arpVelMin), name + " Velocity Min", 1, 127, 40));
        layout.add(std::make_unique<juce::AudioParameterInt>(id(arpVelMax), name + " Velocity Max", 1, 127, 127));
        layout.add(percentParam(laneId(arpProbability, a), name + " Probability", 1.0f));
        layout.add(percentParam(laneId(arpProbabilityRandom, a), name + " Probability Random", 0.0f));
        layout.add(std::make_unique<juce::AudioParameterBool>(id(arpFollow), name + " Follow Chords", false));
        layout.add(std::make_unique<juce::AudioParameterInt>(
            id(arpShift), name + " Out Shift", -60, 60, digitone ? 0 : a == 1 ? 36 : 0, // arp 3 (from C4) sits between arps 1 and 2
            juce::AudioParameterIntAttributes().withStringFromValueFunction(
                [](int v, int) { return (v > 0 ? "+" : "") + juce::String(v) + " st"; })));
    }
    for (int part = 0; part < kNumParts; ++part)
    {
        layout.add(boolParam(voiceId(partMute, part), juce::String(partName(part)) + " Mute", false));
        layout.add(boolParam(voiceId(partSolo, part), juce::String(partName(part)) + " Solo", false));
    }
    layout.add(boolParam(kitOn, "Sound On", !digitone));
    layout.add(boolParam(separateOuts, "Separate Outputs", false));
    layout.add(percentParam(kitGain, "Sound Level", 0.7f));

    // Built-in sounds
    {
        juce::StringArray kits, sounds;
        for (int k = 0; k < static_cast<int>(sound::Kit::Count); ++k)
            kits.add(sound::kitName(static_cast<sound::Kit>(k)));
        for (int s = 0; s < static_cast<int>(sound::SynthSound::Count); ++s)
            sounds.add(sound::synthSoundName(static_cast<sound::SynthSound>(s)));
        auto semis = juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            const int st = juce::roundToInt(v);
            return (st > 0 ? "+" : "") + juce::String(st) + " st";
        });
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { kitType, kVersion }, "Drum Kit", kits, 1));
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { kitTune, kVersion }, "Kit Tune",
                                                               juce::NormalisableRange<float> { -12.0f, 12.0f, 0.1f }, 0.0f, semis));
        layout.add(percentParam(kitDecay, "Kit Decay", 0.5f));
        layout.add(percentParam(kitTone, "Kit Tone", 0.5f));
        layout.add(percentParam(kitDrive, "Kit Drive", 0.0f));
        for (int v = 0; v < kNumVoices; ++v)
            layout.add(percentParam(voiceId(drumLevel, v), juce::String(voiceName(v)) + " Level", 0.8f));
        layout.add(percentParam(kitReverb, "Kit Reverb", 0.08f));
        layout.add(percentParam(kitDelay, "Kit Delay", 0.0f));
        for (int a = 0; a < sound::kNumSynths; ++a)
        {
            const int arp = mod::arpOfSynth(a);
            const juce::String name = arp < 0 ? juce::String("Chords ") : "Arp " + juce::String(arp + 1) + " ";
            const int defaultSound = static_cast<int>(a == 0 ? sound::SynthSound::AcidBass
                                                      : a == 1 ? sound::SynthSound::Pluck
                                                      : a == sound::kChordSynth ? sound::SynthSound::WarmPad : sound::SynthSound::SoftLead);
            layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(synthSound, a), kVersion },
                                                                    name + "Sound", sounds, defaultSound));
            layout.add(percentParam(laneId(synthCutoff, a), name + "Cutoff", 0.5f));
            layout.add(percentParam(laneId(synthResonance, a), name + "Resonance", 0.5f));
            layout.add(percentParam(laneId(synthEnv, a), name + "Env Amount", 0.5f));
            layout.add(percentParam(laneId(synthAttack, a), name + "Attack", 0.5f));
            layout.add(percentParam(laneId(synthRelease, a), name + "Release", 0.5f));
            layout.add(percentParam(laneId(synthGlide, a), name + "Glide", 0.3f));
            layout.add(percentParam(laneId(synthLevel, a), name + "Level", 0.7f));
            layout.add(percentParam(laneId(synthReverb, a), name + "Reverb", a == 0 ? 0.1f : a == 1 ? 0.25f : 0.3f));
            layout.add(percentParam(laneId(synthDelay, a), name + "Delay", a == 1 || a == 2 ? 0.2f : 0.0f));
            layout.add(percentParam(laneId(synthDuck, a), name + "Duck", 0.0f));
            layout.add(percentParam(laneId(synthBody, a), name + "Body", 0.0f));
            layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { laneId(synthOctave, a), kVersion }, name + "Octave", -3, 3, 0,
                juce::AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return (v > 0 ? "+" : "") + juce::String(v) + " oct"; })));
        }
        // Chord sequencer
        {
            juce::StringArray keys;
            for (int k = 0; k < 12; ++k)
                keys.add(pitchClassName(k));
            auto pid = [](const juce::String& id) { return juce::ParameterID { id, kVersion }; };
            layout.add(std::make_unique<juce::AudioParameterBool>(pid(chordOn), "Chords On", false));
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid(chordKey), "Chord Key", keys, 9));
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid(chordMinor), "Chord Mode", juce::StringArray { "Major", "Minor" }, 1));
            layout.add(floatParam(chordHomeX, "Harmony X", { 0.0f, 1.0f }, 0.5f));
            layout.add(floatParam(chordHomeY, "Harmony Y", { 0.0f, 1.0f }, 0.0f));
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid(chordMode), "Chords Played By", juce::StringArray { "Wander", "Keys", "Progression" }, digitone ? 2 : 0));
            layout.add(percentParam(chordWander, "Wander", 0.3f));
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid(chordRate), "Chord Length", juce::StringArray { "1/2 bar", "1 bar", "2 bars" }, 1));
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid(chordPhrase), "Harmony Phrase", juce::StringArray { "2 bars", "4 bars", "8 bars" }, 1));
            layout.add(std::make_unique<juce::AudioParameterBool>(pid(chordFrozen), "Harmony Caught", false));
            layout.add(std::make_unique<juce::AudioParameterInt>(pid(chordLoop), "Harmony Loop", 0, 1000000, 0));
            layout.add(std::make_unique<juce::AudioParameterInt>(pid(chordSeed), "Chord Pattern", 1, 9999, 1));
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid(chordOctave), "Chord Octave", juce::StringArray { "C1", "C2", "C3", "C4" }, 1));
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid(chordPlay), "Chord Play", juce::StringArray { "Off", "Held", "Stabs" }, 1));
            for (int v = 0; v < kNumVoices; ++v)
                layout.add(std::make_unique<juce::AudioParameterBool>(pid(voiceId(chordStab, v)), "Chord Stab " + juce::String(voiceName(v)), v == Snare));
            layout.add(floatParam(chordGate, "Chord Stab Gate", { 0.25f, 8.0f, 0.25f }, 2.0f, "16ths"));
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid(chordVoicing), "Chord Voicing", juce::StringArray { "Close", "Smooth", "Smooth + bass", "Drop 2", "Open", "Rootless", "Shell", "Upper + bass" }, 2));
            layout.add(floatParam(chordStrum, "Chord Strum", { 0.0f, 80.0f, 1.0f }, 0.0f, "ms"));
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid(chordStrumDir), "Chord Strum Direction", juce::StringArray { "Strum up", "Strum down", "Up and down" }, 0));
            layout.add(std::make_unique<juce::AudioParameterInt>(pid(chordVelMin), "Chord Velocity Min", 1, 127, 50));
            layout.add(std::make_unique<juce::AudioParameterInt>(pid(chordVelMax), "Chord Velocity Max", 1, 127, 100));
            layout.add(std::make_unique<juce::AudioParameterInt>(pid(chordChannel), "Chord MIDI Channel", 1, 16, digitone ? kNumVoices + kNumArps + 1 : 3));
            layout.add(std::make_unique<juce::AudioParameterInt>(
                pid(chordShift), "Chord Out Shift", -60, 60, digitone ? 0 : -36,
                juce::AudioParameterIntAttributes().withStringFromValueFunction(
                    [](int v, int) { return (v > 0 ? "+" : "") + juce::String(v) + " st"; })));
        }
        layout.add(percentParam(fxSize, "Reverb Size", 0.5f));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { fxTime, kVersion }, "Delay Time",
                                                                juce::StringArray { "1/16", "1/8", "1/8D", "1/4" }, 2));
        layout.add(percentParam(fxFeedback, "Delay Feedback", 0.35f, 0.9f));
        layout.add(percentParam(fxShimmer, "Shimmer", 0.0f));
        // Beads
        layout.add(percentParam(beadsLevel, "Beads Level", 0.0f));
        layout.add(percentParam(beadsReverb, "Beads Reverb", 0.3f));
        layout.add(percentParam(beadsDensity, "Beads Density", 0.1f));
        layout.add(percentParam(beadsTime, "Beads Time", 0.5f));
        layout.add(percentParam(beadsSize, "Beads Size", 0.5f));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { beadsPitch, kVersion }, "Beads Pitch",
            juce::StringArray { "-2 oct", "-oct -5th", "-oct -4th", "-1 oct", "-5th", "-4th", "Unison", "+4th", "+5th", "+1 oct", "+oct +4th", "+oct +5th", "+2 oct" }, 6));
        layout.add(percentParam(beadsShape, "Beads Shape", 0.5f));
        layout.add(percentParam(beadsTimeRandom, "Beads Time Random", 0.0f));
        layout.add(percentParam(beadsSizeRandom, "Beads Size Random", 0.0f));
        layout.add(percentParam(beadsPitchRandom, "Beads Pitch Random", 0.0f));
        layout.add(percentParam(beadsShapeRandom, "Beads Shape Random", 0.0f));
        layout.add(percentParam(beadsFeedback, "Beads Feedback", 0.0f));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { beadsQuality, kVersion }, "Beads Quality",
                                                                juce::StringArray { "Digital", "Vintage digital", "Clean tape", "Dirty tape" }, 0));
        layout.add(boolParam(beadsFreeze, "Beads Freeze", false));
        layout.add(boolParam(beadsMusical, "Beads Musical Pitch", true));
        for (int v = 0; v < kNumVoices; ++v)
            layout.add(boolParam(voiceId(beadsTrigger, v), "Beads Gate " + juce::String(voiceName(v)), v == HiHat1));
        for (int s = 0; s < sound::kNumSynths; ++s)
            layout.add(percentParam(laneId(beadsSend, s), (s < kNumArps ? "Beads In Arp " + juce::String(s + 1) : juce::String("Beads In Chords")), 0.5f));
    }

    // Free-running clock for standalone use / auditioning without host transport.
    layout.add(boolParam(freeRun, "Free Run", false));
    layout.add(floatParam(freeTempo, "Free Tempo", { 40.0f, 240.0f, 0.1f }, 95.0f, "bpm", 1));
    // Modulation lanes
    const auto targetAttributes = juce::AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return targetDisplayName(v); });
    for (int lane = 0; lane < kNumModLanes; ++lane)
    {
        const juce::String laneName = "Lane " + juce::String(lane + 1);
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(modBars, lane), kVersion }, laneName + " Length",
                                                                juce::StringArray { "1 bar", "2 bars", "4 bars" }, 0));
        {
            juce::StringArray waves, rates;
            for (int w = 0; w < static_cast<int>(LaneWave::Count); ++w)
                waves.add(laneWaveName(static_cast<LaneWave>(w)));
            for (int r = 0; r < kNumLfoRates; ++r)
                rates.add(lfoRateName(r));
            layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(modWave, lane), kVersion }, laneName + " Mode", waves, 0));
            layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(modRate, lane), kVersion }, laneName + " LFO Rate", rates, 3));
        }
        for (int slot = 0; slot < kModSlotsPerLane; ++slot)
        {
            const juce::String slotName = laneName + " Slot " + juce::String(slot + 1);
            layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { slotId(modTarget, lane, slot), kVersion }, slotName + " Target",
                                                                 0, kMaxTargets - 1, 0, targetAttributes));
            layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { slotId(modAmount, lane, slot), kVersion },
                                                                   slotName + " Amount", juce::NormalisableRange<float> { -1.0f, 1.0f }, 0.0f,
                                                                   amountAttributes()));
        }
    }
    for (int m = 0; m < kNumMacros; ++m)
    {
        const juce::String name = "Macro " + juce::String(m + 1);
        layout.add(percentParam(laneId(macroValue, m), name, 0.0f));
        for (int slot = 0; slot < kModSlotsPerLane; ++slot)
        {
            const juce::String slotName = name + " Slot " + juce::String(slot + 1);
            layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { slotId(macroTarget, m, slot), kVersion }, slotName + " Target",
                                                                 0, kMaxTargets - 1, 0, targetAttributes));
            layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { slotId(macroAmount, m, slot), kVersion },
                                                                   slotName + " Amount", juce::NormalisableRange<float> { -1.0f, 1.0f }, 0.0f,
                                                                   amountAttributes()));
        }
    }
    // Added later: at the end, so saved routings to the parameters above keep pointing
    // at the same ones (routings are stored by position).
    layout.add(floatParam(chordNoteChance, "Chord Note Chance", { 0.0f, 100.0f, 1.0f }, 100.0f, "%"));
    for (int v = 0; v < kNumVoices; ++v)
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { voiceId(drumBodyType, v), kVersion },
                                                                juce::String(voiceName(v)) + " Body Type",
                                                                juce::StringArray { "Shell", "Box", "Metal", "Tube", "Wood", "Glass" }, 0));
    // Rings
    layout.add(boolParam(ringsOn, "Rings On", false));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { ringsSource, kVersion }, "Rings Played By",
                                                            juce::StringArray { "Arp 1", "Arp 2", "Arp 3", "Chords" }, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { ringsModel, kVersion }, "Rings Model",
        juce::StringArray { "Modal", "Sympathetic strings", "String", "FM voice", "Sympathetic (chords)", "String + reverb" }, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { ringsPolyphony, kVersion }, "Rings Polyphony",
                                                            juce::StringArray { "1 voice", "2 voices", "4 voices" }, 1));
    layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { ringsOctave, kVersion }, "Rings Octave", -2, 2, 0));
    layout.add(percentParam(ringsStructure, "Rings Structure", 0.4f));
    layout.add(percentParam(ringsBrightness, "Rings Brightness", 0.5f));
    layout.add(percentParam(ringsDamping, "Rings Damping", 0.6f));
    layout.add(percentParam(ringsPosition, "Rings Position", 0.3f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { ringsExciter, kVersion }, "Rings Exciter",
                                                            juce::StringArray { "Pluck", "Drums", "Pluck + drums" }, 0));
    layout.add(percentParam(ringsLevel, "Rings Level", 0.6f));
    layout.add(percentParam(ringsReverb, "Rings Reverb", 0.25f));
    layout.add(percentParam(ringsDelay, "Rings Delay", 0.0f));
    layout.add(percentParam(ringsBeads, "Rings Into Beads", 0.0f));
    // The mixer and the delay as its own effect
    for (int s = 0; s < sound::kNumSynths; ++s)
        layout.add(boolParam(laneId(beadsPre, s), (s < kNumArps ? "Arp " + juce::String(s + 1) : juce::String("Chords")) + " Beads Pre-Fader", false));
    layout.add(boolParam(ringsMute, "Rings Mute", false));
    layout.add(boolParam(ringsSolo, "Rings Solo", false));
    layout.add(boolParam(ringsBeadsPre, "Rings Beads Pre-Fader", false));
    layout.add(boolParam(beadsMute, "Beads Mute", false));
    layout.add(boolParam(beadsSolo, "Beads Solo", false));
    layout.add(percentParam(beadsToReverb, "Beads To Reverb", 0.0f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { delayType, kVersion }, "Delay Type",
                                                            juce::StringArray { "Tape", "BBD", "Clean" }, 0));
    layout.add(percentParam(delayAge, "Delay Age", 0.3f));
    layout.add(boolParam(delayPing, "Delay Ping-Pong", true));
    layout.add(percentParam(delayLevel, "Delay Level", 1.0f));
    layout.add(boolParam(delayMute, "Delay Mute", false));
    layout.add(percentParam(delayToReverb, "Delay To Reverb", 0.15f));
    layout.add(percentParam(delayToBeads, "Delay To Beads", 0.0f));
    layout.add(percentParam(reverbLevel, "Reverb Level", 1.0f));
    layout.add(boolParam(reverbMute, "Reverb Mute", false));
    // Rhythm
    for (int v = 0; v < kNumVoices; ++v)
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { voiceId(voiceDivide, v), kVersion },
                                                             juce::String(voiceName(v)) + " Clock Divide", 1, kMaxClockDivide, 1));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { chordStabEvery, kVersion }, "Chord Stab Every",
        juce::StringArray { "Stab every hit", "Every 2nd hit", "Every 3rd hit", "Every 4th hit", "Every 6th hit", "Every 8th hit" }, 0));
    layout.add(percentParam(chordStabChance, "Chord Stab Chance", 1.0f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { chordPush, kVersion }, "Chord Push",
        juce::StringArray { "Change on the 1", "Early 1/16", "Early 1/8", "Early 1/4", "Late 1/16", "Late 1/8", "Late 1/4" }, 0));
    // The Digitone edition is for sequencing chords, not for letting them wander: it starts
    // on a progression to change (i VI III VII: Am F C G in A minor).
    static constexpr int startColumns[] = { 0, -1, 1, 3 };
    for (int slot = 0; slot < kLegacyProgressionSlots; ++slot)
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { laneId(chordProgression, slot), kVersion },
                                                             "Progression Chord " + juce::String(slot + 1), -1, cellCode((kHarmonyColumns - 1) / 2, kHarmonyRows - 1), digitone && slot < 4 ? cellCode(startColumns[slot], 0) : -1));
    for (int synth = 0; synth < sound::kNumSynths; ++synth)
    {
        const juce::String name = synth < kNumArps ? "Synth " + juce::String(synth + 1) + " " : juce::String("Chord Synth ");
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(synthBodyType, synth), kVersion }, name + "Body Type",
                                                                juce::StringArray { "Shell", "Box", "Metal", "Tube", "Wood", "Glass" }, 4));
        layout.add(floatParam(laneId(synthBodyTune, synth), name + "Body Tune", { -24.0f, 24.0f, 0.1f }, 0.0f, "st", 1));
        layout.add(percentParam(laneId(synthBodyDecay, synth), name + "Body Decay", 0.4f));
    }
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { chordRestrike, kVersion }, "Chord Re-strike",
        juce::StringArray { "No re-strike", "Strike 1/8", "Strike dotted 1/8", "Strike 1/4", "Strike dotted 1/4", "Strike 1/2", "Strike every bar" }, 0));
    // The synths' own controls: eight Tone knobs (what each does depends on the sound's
    // engine), the filter model and the FM algorithm.
    for (int synth = 0; synth < sound::kNumSynths; ++synth)
    {
        const juce::String name = synth < kNumArps ? "Synth " + juce::String(synth + 1) + " " : juce::String("Chord Synth ");
        for (int k = 0; k < sound::kSynthToneKnobs; ++k)
            layout.add(percentParam(slotId(synthTone, synth, k), name + "Tone " + juce::String(k + 1), 0.5f));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(synthFilter, synth), kVersion }, name + "Filter",
            juce::StringArray { "As designed", "Ladder 24 dB", "OTA 24 dB", "SEM low-pass", "SEM band-pass", "SEM high-pass",
                                "Diode ladder", "K35 low-pass", "K35 high-pass" }, 0));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(synthAlgo, synth), kVersion }, name + "FM Algorithm",
            juce::StringArray { "As designed", "1 Stack", "2 Two pairs", "3 Y", "4 Branch", "5 Fan", "6 Three into C", "7 Two into A", "8 Two carriers" }, 0));
    }
    // Sixteen progression slots, each with its own length in quarter notes.
    for (int slot = kLegacyProgressionSlots; slot < kMaxProgression; ++slot)
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { laneId(chordProgression, slot), kVersion },
                                                             "Progression Chord " + juce::String(slot + 1), -1, cellCode((kHarmonyColumns - 1) / 2, kHarmonyRows - 1), -1));
    for (int slot = 0; slot < kMaxProgression; ++slot)
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { laneId(chordProgBeats, slot), kVersion },
                                                             "Progression Length " + juce::String(slot + 1), 0, kMaxSlotBeats, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { patternMode, kVersion }, "Pattern Mode",
                                                            juce::StringArray { "Map", "Circles" }, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { chordReset, kVersion }, "Chord Progression Reset",
        juce::StringArray { "Loop as it is", "Hold to the bar", "Restart every bar", "Restart every 2 bars", "Restart every 4 bars", "Restart every 8 bars" }, 1));
    for (int v = 0; v < kNumVoices; ++v)
        layout.add(boolParam(voiceId(voiceLock, v), juce::String(voiceName(v)) + " Lock", false));
    for (int a = 0; a < kNumArps; ++a)
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(arpTrigMute, a), kVersion },
                                                                "Arp " + juce::String(a + 1) + " Triggers", juce::StringArray { "Still count", "Don't count" }, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { chordStabMute, kVersion }, "Chord Stab Triggers",
                                                            juce::StringArray { "Still count", "Don't count" }, 0));
    layout.add(percentParam(chordComp, "Chord Comp", 0.0f));
    for (int k = 0; k < kNumLfos; ++k)
    {
        const juce::String name = "LFO " + juce::String(k + 1);
        juce::StringArray waves, rates;
        for (int w = 0; w < static_cast<int>(LfoWave::Count); ++w)
            waves.add(lfoWaveName(static_cast<LfoWave>(w)));
        for (int r = 0; r < kNumLfoSyncRates; ++r)
            rates.add(lfoSyncRateName(r));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(lfoWave, k), kVersion }, name + " Wave", waves, 0));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(lfoSync, k), kVersion }, name + " Clock",
                                                                juce::StringArray { "Synced", "Free" }, 0));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(lfoRate, k), kVersion }, name + " Rate", rates, 8));
        juce::NormalisableRange<float> hz { 0.02f, 20.0f };
        hz.setSkewForCentre(1.0f);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { laneId(lfoHz, k), kVersion }, name + " Hz", hz, 0.5f,
            juce::AudioParameterFloatAttributes().withLabel("Hz").withStringFromValueFunction([](float v, int) {
                return v < 1.0f ? juce::String(v, 2) + " Hz" : juce::String(v, 1) + " Hz";
            })));
        layout.add(percentParam(laneId(lfoDejaVu, k), name + " Deja Vu", 0.0f));
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { laneId(lfoLength, k), kVersion }, name + " Length", 1,
                                                             kMaxDejaVuLength, 8));
        for (int slot = 0; slot < kModSlotsPerLane; ++slot)
        {
            const juce::String slotName = name + " Slot " + juce::String(slot + 1);
            layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { slotId(lfoTarget, k, slot), kVersion }, slotName + " Target",
                                                                 0, kMaxTargets - 1, 0, targetAttributes));
            layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { slotId(lfoAmount, k, slot), kVersion },
                                                                   slotName + " Amount", juce::NormalisableRange<float> { -1.0f, 1.0f }, 0.0f,
                                                                   amountAttributes()));
        }
    }
    appendVintageParams(layout); // the Vintage voice's panels
    // Space, on the mixer: last
    layout.add(percentParam(yieldKit, "Kit Yield", 0.0f));
    for (int synth = 0; synth < sound::kNumSynths; ++synth)
        layout.add(percentParam(laneId(yieldSynth, synth),
                                (synth < kNumArps ? "Synth " + juce::String(synth + 1) : juce::String("Chord Synth")) + " Yield", 0.0f));
    layout.add(percentParam(yieldRings, "Rings Yield", 0.0f));
    layout.add(floatParam(yieldDepth, "Yield Depth", { 0.0f, 24.0f, 0.1f }, 12.0f, "dB", 1));
    layout.add(percentParam(yieldSpeed, "Yield Speed", 0.5f));
    // Pads, last
    layout.add(boolParam(padRecord, "Pad Record", false));
    layout.add(boolParam(padRepeat, "Note Repeat", false));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { padRate, kVersion }, "Note Repeat Rate",
                                                            juce::StringArray { "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T" }, 2));
    layout.add(percentParam(padQuantize, "Pad Quantize", 0.5f));
    {
        juce::StringArray channels { "Off" };
        for (int c = 1; c <= 16; ++c)
            channels.add("Ch " + juce::String(c));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { padChannel, kVersion }, "Pad Channel", channels, 10));
    }
    for (int v = 0; v < kNumVoices; ++v) // C1 upwards: where most pad controllers and drum racks start
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { voiceId(padNote, v), kVersion },
                                                             juce::String(voiceName(v)) + " Pad Note", 0, 127, 36 + v));
    // Space per drum and its Time, last
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { yieldTime, kVersion }, "Yield Time", juce::NormalisableRange<float> { 0.0f, 1.0f }, sound::kSpaceDefaultTime,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            const float seconds = sound::spaceReleaseSeconds(v);
            if (!std::isfinite(seconds))
                return juce::String(juce::CharPointer_UTF8("\xe2\x88\x9e"));
            return seconds < 1.0f ? juce::String(juce::roundToInt(seconds * 1000.0f)) + " ms" : juce::String(seconds, 1) + " s";
        })));
    for (int v = 0; v < kNumVoices; ++v)
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { voiceId(drumYield, v), kVersion }, juce::String(voiceName(v)) + " Yield", juce::NormalisableRange<float> { 0.0f, 1.0f },
            0.5f, juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float x, int) {
                const int offset = juce::roundToInt((x - 0.5f) * 200.0f);
                return offset == 0 ? juce::String("Kit") : (offset > 0 ? "+" : "") + juce::String(offset) + "%";
            })));
    // Each drum's Shape and Layer, last
    for (int v = 0; v < kNumVoices; ++v)
    {
        const juce::String name = voiceName(v);
        layout.add(percentParam(voiceId(drumResonance, v), name + " Resonance", 0.2f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { voiceId(drumFilterEnv, v), kVersion }, name + " Filter Env", juce::NormalisableRange<float> { -1.0f, 1.0f }, 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float x, int) {
                const int percent = juce::roundToInt(x * 100.0f);
                return (percent > 0 ? "+" : "") + juce::String(percent) + "%";
            })));
        layout.add(percentParam(voiceId(drumAttack, v), name + " Attack", 0.0f));
        layout.add(percentParam(voiceId(drumVelocity, v), name + " Velocity", 0.5f));
        layout.add(percentParam(voiceId(drumCrush, v), name + " Crush", 0.0f));
        juce::StringArray layers { "Off" };
        for (int e = 0; e < static_cast<int>(sound::DrumEngine::Count); ++e)
            layers.add(sound::drumEngineName(static_cast<sound::DrumEngine>(e)));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { voiceId(drumLayer, v), kVersion }, name + " Layer", layers, 0));
        layout.add(percentParam(voiceId(drumLayerLevel, v), name + " Layer Level", 0.5f));
        layout.add(floatParam(voiceId(drumLayerTune, v), name + " Layer Tune", { -24.0f, 24.0f, 0.1f }, 0.0f, "st", 1));
        layout.add(percentParam(voiceId(drumLayerDecay, v), name + " Layer Decay", 0.5f));
    }
    // MIDI clock out and the lanes as CCs, last
    layout.add(boolParam(clockOut, "Send MIDI Clock", digitone));
    for (int lane = 0; lane < kNumModLanes; ++lane)
    {
        const juce::String name = "Lane " + juce::String(lane + 1);
        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID { laneId(laneCc, lane), kVersion }, name + " CC", 0, 127, 0,
            juce::AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return v == 0 ? juce::String("Off") : "CC " + juce::String(v); })));
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { laneId(laneCcChannel, lane), kVersion }, name + " CC Channel", 1, 16,
                                                             digitone ? 1 : 10));
    }
    // The returns' Yield, last
    layout.add(percentParam(yieldDelay, "Delay Yield", 0.0f));
    layout.add(percentParam(yieldBeads, "Beads Yield", 0.0f));
    layout.add(percentParam(yieldReverb, "Reverb Yield", 0.0f));
    // What steps each arp, last
    juce::StringArray clocks;
    for (int i = 0; i < static_cast<int>(ArpClock::Count); ++i)
        clocks.add(arpClockName(static_cast<ArpClock>(i)));
    for (int a = 0; a < kNumArps; ++a)
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { laneId(arpClock, a), kVersion },
                                                                "Arp " + juce::String(a + 1) + " Clock", clocks, 0));
    // The generated line's own note lengths, last
    for (int a = 0; a < kNumArps; ++a)
        layout.add(percentParam(laneId(arpGateVar, a), "Arp " + juce::String(a + 1) + " Gate Variation", 0.0f));
    // The loop station, last
    {
        const sound::LooperParams d;
        const auto& one = d.loops[0];
        auto choice = [&layout](const juce::String& id, const juce::String& name, const juce::StringArray& names, int def) {
            layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id, kVersion }, name, names, def));
        };
        juce::StringArray changers, dubs, follows;
        for (int i = 0; i < static_cast<int>(sound::LoopFx::Count); ++i)
            changers.add(sound::loopFxName(static_cast<sound::LoopFx>(i)));
        for (int i = 0; i < static_cast<int>(sound::Overdub::Count); ++i)
            dubs.add(sound::overdubName(static_cast<sound::Overdub>(i)));
        for (int i = 0; i < static_cast<int>(TuneFollow::Count); ++i)
            follows.add(tuneFollowName(static_cast<TuneFollow>(i)));
        for (int k = 0; k < sound::kNumLoops; ++k)
        {
            const juce::String name = "Loop " + juce::String(k + 1);
            layout.add(percentParam(laneId(loopLevel, k), name + " Level", one.level));
            layout.add(boolParam(laneId(loopMute, k), name + " Mute", false));
            layout.add(percentParam(laneId(loopYield, k), name + " Yield", 0.0f));
            layout.add(percentParam(laneId(loopReverb, k), name + " Reverb", 0.0f));
            layout.add(percentParam(laneId(loopEcho, k), name + " Echo", 0.0f));
            layout.add(percentParam(laneId(loopRepeats, k), name + " Repeats", 1.0f));
            layout.add(percentParam(laneId(loopWear, k), name + " Wear", 0.0f));
            choice(laneId(loopSpeed, k), name + " Speed", { "Half", "Normal", "Double" }, 1);
            layout.add(boolParam(laneId(loopReverse, k), name + " Reverse", false));
            for (int slot = 0; slot < 2; ++slot)
            {
                const juce::String changer = name + " Changer " + juce::String(slot + 1);
                choice(slotId(loopFx, k, slot), changer, changers, static_cast<int>(slot == 0 ? sound::LoopFx::Filter : sound::LoopFx::Stutter));
                layout.add(boolParam(slotId(loopFxOn, k, slot), changer + " On", true)); // at rest at 12 o'clock: turn it and it works
                layout.add(std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID { slotId(loopFxKnob, k, slot), kVersion }, changer + " Amount", juce::NormalisableRange<float> { 0.0f, 1.0f }, 0.5f,
                    juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
                        const int percent = juce::roundToInt((v - 0.5f) * 200.0f);
                        return (percent > 0 ? "+" : "") + juce::String(percent) + "%";
                    })));
            }
        }
        choice(loopLength, "Loop Length", { "Until next press", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" }, 3);
        choice(loopDub, "Loop Overdub", dubs, 0);
        layout.add(boolParam(loopStraightOn, "Loop Straight Into Overdub", false));
        choice(loopInput, "Loop Input", { "Stereo", "Left", "Right" }, 0);
        layout.add(floatParam(loopLate, "Loop Input Delay", { 0.0f, 500.0f, 0.1f }, 0.0f, "ms", 1));
        layout.add(percentParam(loopLiveLevel, "Live Level", 0.0f)); // off: a mic by a speaker would howl
        layout.add(percentParam(loopLiveYield, "Live Yield", 0.0f));
        layout.add(percentParam(loopLiveReverb, "Live Reverb", 0.0f));
        layout.add(percentParam(loopLiveEcho, "Live Echo", 0.0f));
        layout.add(percentParam(loopTune, "Tune Amount", 0.0f));
        layout.add(percentParam(loopTuneSlow, "Tune Slowness", d.tune.slowness));
        choice(loopTuneFollow, "Tune To", follows, 0);
        juce::StringArray reverbs;
        for (int i = 0; i < sound::kLoopReverbKinds; ++i)
            reverbs.add(sound::loopReverbName(i));
        choice(loopReverbKind, "Loop Reverb Kind", reverbs, sound::kBeadsKinds);
        layout.add(percentParam(loopReverbSize, "Loop Reverb Size", d.reverbSize));
        layout.add(percentParam(loopReverbLevel, "Loop Reverb Level", d.reverbLevel));
        layout.add(percentParam(loopReverbYield, "Loop Reverb Yield", 0.0f));
        choice(loopEchoTime, "Loop Echo Time", { "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" }, 1);
        layout.add(percentParam(loopEchoFeedback, "Loop Echo Feedback", d.echoFeedback, 0.95f));
        layout.add(percentParam(loopEchoLevel, "Loop Echo Level", d.echoLevel));
        layout.add(percentParam(loopEchoYield, "Loop Echo Yield", 0.0f));
        layout.add(floatParam(loopYieldDepth, "Loop Yield Depth", { 0.0f, 24.0f, 0.1f }, d.yieldDepthDb, "dB", 1));
        layout.add(percentParam(loopYieldTime, "Loop Yield Time", d.yieldTime));

        juce::StringArray media, tapes, filters;
        for (int i = 0; i < 4; ++i)
            media.add(sound::loopReverbMediumName(i));
        for (int i = 0; i < sound::kLoopTapes; ++i)
            tapes.add(sound::loopTapeName(i));
        for (int i = 0; i < sound::kLoopFilters; ++i)
            filters.add(sound::loopFilterName(i));
        choice(loopReverbMedium, "Loop Reverb Medium", media, d.reverbMedium);
        layout.add(percentParam(loopReverbRoom, "Loop Reverb Room", d.reverbRoom));
        layout.add(percentParam(loopReverbSmear, "Loop Reverb Smear", d.reverbSmear));
        layout.add(percentParam(loopReverbCharacter, "Loop Reverb Character", d.reverbCharacter));
        layout.add(percentParam(loopReverbTone, "Loop Reverb Tone", d.reverbTone));
        layout.add(boolParam(loopFreeze, "Loop Reverb Freeze", false));
        choice(loopEchoKind, "Loop Echo Kind", { "Clean echo", "Analogue echo" }, 1);
        layout.add(percentParam(loopEchoTone, "Loop Echo Tone", d.echoTone));
        layout.add(percentParam(loopEchoWobble, "Loop Echo Wobble", d.echoWobble));
        for (int i = 0; i < 2; ++i)
            choice(laneId(loopEchoStep, i), i == 0 ? "Loop Echo 2nd Step" : "Loop Echo 3rd Step",
                   { "-2 octaves", "-1 octave", "-7", "-5", "No step", "+5", "+7", "+1 octave", "+2 octaves" }, 4);
        choice(loopTape, "Loops Tape", tapes, d.tape);
        layout.add(percentParam(loopTapeAge, "Loops Tape Age", d.tapeAge));
        layout.add(percentParam(loopTapeDrive, "Loops Tape Drive", d.tapeDrive));
        choice(loopFilter, "Loops Filter", filters, d.filter);
        layout.add(percentParam(loopFilterCutoff, "Loops Filter Cutoff", d.filterCutoff));
        layout.add(percentParam(loopFilterRing, "Loops Filter Ring", d.filterRing));
        layout.add(percentParam(loopFilterTouch, "Loops Filter Touch", d.filterTouch));
    }
    return layout;
}

EngineParams readEngineParams(const juce::AudioProcessorValueTreeState& s, const ModPointStore& lanes, const StepEditStore* edits, const CircleStore* circles,
                              const CircleStore* played)
{
    EngineParams p;
    p.pattern.mapX = load(s, mapX);
    p.pattern.mapY = load(s, mapY);
    p.pattern.chaos = load(s, chaos);
    p.pattern.linear = load(s, linear) > 0.5f;
    const auto seedOffset = static_cast<std::uint32_t>(load(s, variation));
    p.pattern.seed += seedOffset * 7919u;
    p.groove.seed += seedOffset * 6151u;
    p.humanize.seed += seedOffset * 104729u;

    for (int v = 0; v < kNumVoices; ++v)
    {
        const auto i = static_cast<size_t>(v);
        p.pattern.fill[i] = load(s, voiceId(fill, v));
        p.pattern.probability[i] = load(s, voiceId(probability, v));
        p.pattern.fillRandom[i] = load(s, voiceId(fillRandom, v));
        p.humanize.voiceAmount[i] = load(s, voiceId(voiceHumanize, v));
        p.dynamics.voiceDynamics[i] = load(s, voiceId(voiceDynamics, v));
        p.pattern.probabilityRandom[i] = load(s, voiceId(probabilityRandom, v));
        p.pattern.length[i] = static_cast<int>(load(s, voiceId(voiceLength, v)));
        p.pattern.divide[i] = juce::jlimit(1, kMaxClockDivide, juce::roundToInt(load(s, voiceId(voiceDivide, v))));
        p.groove.ratchet[i] = load(s, voiceId(voiceRatchet, v));
        p.groove.swing[i] = load(s, voiceId(voiceSwing, v));
        p.pattern.condition[i] = static_cast<int>(load(s, voiceId(voiceCondition, v)));
        const float lo = load(s, voiceId(velMin, v)) / 127.0f;
        const float hi = load(s, voiceId(velMax, v)) / 127.0f;
        p.dynamics.velMin[i] = std::min(lo, hi);
        p.dynamics.velMax[i] = std::max(lo, hi);
    }

    p.groove.timing = static_cast<Timing>(juce::jlimit(0, kNumTimings - 1, static_cast<int>(load(s, timing))));
    p.groove.shuffle = load(s, shuffle);
    p.groove.feeling = static_cast<Feeling>(juce::jlimit(0, kNumFeelings - 1, static_cast<int>(load(s, feeling))));
    p.groove.feelMs = load(s, feelMs);
    p.groove.shuffleRandom = load(s, shuffleRandom);
    p.groove.feelRandom = load(s, feelRandom);
    p.pattern.mapRandom = load(s, mapRandom);

    p.humanize.amount = load(s, humanize);
    p.humanize.lock = load(s, humanizeLock) > 0.5f;
    p.dynamics.dynamics = load(s, dynamics);
    p.noteLengthBeats = load(s, noteLength);
    for (int lane = 0; lane < kNumModLanes; ++lane)
    {
        ModLane& l = p.modulation.lanes[static_cast<size_t>(lane)];
        l.bars = barsForChoice(static_cast<int>(load(s, laneId(modBars, lane))));
        l.wave = static_cast<LaneWave>(juce::jlimit(0, static_cast<int>(LaneWave::Count) - 1, static_cast<int>(load(s, laneId(modWave, lane)))));
        l.lfoRate = juce::jlimit(0, kNumLfoRates - 1, static_cast<int>(load(s, laneId(modRate, lane))));
        for (int k = 0; k < kMaxModPoints; ++k)
            l.points[static_cast<size_t>(k)] = lanePoint(lanes, lane, k).load(std::memory_order_relaxed);
        for (int slot = 0; slot < kModSlotsPerLane; ++slot)
        {
            ModSlot& sl = l.slots[static_cast<size_t>(slot)];
            sl.target = static_cast<int>(load(s, slotId(modTarget, lane, slot)));
            sl.amount = load(s, slotId(modAmount, lane, slot));
        }
    }
    for (int m = 0; m < kNumMacros; ++m)
    {
        ModLane& l = p.modulation.lanes[static_cast<size_t>(kNumModLanes + m)];
        l.bars = 1;
        p.modulation.setMacro(m, load(s, laneId(macroValue, m)));
        for (int slot = 0; slot < kModSlotsPerLane; ++slot)
        {
            l.slots[static_cast<size_t>(slot)].target = static_cast<int>(load(s, slotId(macroTarget, m, slot)));
            l.slots[static_cast<size_t>(slot)].amount = load(s, slotId(macroAmount, m, slot));
        }
    }
    for (int k = 0; k < kNumLfos; ++k)
    {
        ModLane& l = p.modulation.lanes[static_cast<size_t>(kLfoSourceBase + k)];
        l.isLfo = true;
        LfoParams& lfo = l.lfo;
        lfo.wave = static_cast<LfoWave>(juce::jlimit(0, static_cast<int>(LfoWave::Count) - 1, static_cast<int>(load(s, laneId(lfoWave, k)))));
        lfo.sync = load(s, laneId(lfoSync, k)) < 0.5f;
        lfo.rate = juce::jlimit(0, kNumLfoSyncRates - 1, static_cast<int>(load(s, laneId(lfoRate, k))));
        lfo.hz = load(s, laneId(lfoHz, k));
        lfo.dejaVu = load(s, laneId(lfoDejaVu, k));
        lfo.length = juce::jlimit(1, kMaxDejaVuLength, static_cast<int>(load(s, laneId(lfoLength, k))));
        lfo.seed = 0x1F0u + static_cast<std::uint32_t>(k) * 7919u; // each LFO its own random line
        for (int slot = 0; slot < kModSlotsPerLane; ++slot)
        {
            l.slots[static_cast<size_t>(slot)].target = static_cast<int>(load(s, slotId(lfoTarget, k, slot)));
            l.slots[static_cast<size_t>(slot)].amount = load(s, slotId(lfoAmount, k, slot));
        }
    }
    for (int a = 0; a < kNumArps; ++a)
    {
        ArpParams& ap = p.arps[static_cast<size_t>(a)];
        ap.enabled = load(s, laneId(arpOn, a)) > 0.5f;
        ap.mode = static_cast<ArpMode>(juce::jlimit(0, 1, static_cast<int>(load(s, laneId(arpMode, a)))));
        for (int v = 0; v < kNumVoices; ++v)
            ap.triggers[static_cast<size_t>(v)] = load(s, slotId(arpTrigger, a, v)) > 0.5f;
        ap.clock = static_cast<ArpClock>(juce::jlimit(0, static_cast<int>(ArpClock::Count) - 1, static_cast<int>(load(s, laneId(arpClock, a)))));
        ap.resetBars = kResetBarChoices[juce::jlimit(0, 4, static_cast<int>(load(s, laneId(arpReset, a))))];
        ap.divide = kArpDivideChoices[juce::jlimit(0, 5, static_cast<int>(load(s, laneId(arpDivide, a))))];
        ap.order = static_cast<ArpOrder>(juce::jlimit(0, static_cast<int>(ArpOrder::Count) - 1, static_cast<int>(load(s, laneId(arpOrder, a)))));
        ap.octaves = static_cast<int>(load(s, laneId(arpOctaves, a)));
        ap.root = static_cast<int>(load(s, laneId(arpRoot, a)));
        ap.scale = static_cast<ArpScale>(juce::jlimit(0, static_cast<int>(ArpScale::Count) - 1, static_cast<int>(load(s, laneId(arpScale, a)))));
        ap.length = static_cast<int>(load(s, laneId(arpLength, a)));
        ap.density = load(s, laneId(arpDensity, a));
        ap.accent = load(s, laneId(arpAccent, a));
        ap.slide = load(s, laneId(arpSlide, a));
        ap.mutate = load(s, laneId(arpMutate, a));
        ap.seed = static_cast<std::uint32_t>(load(s, laneId(arpSeed, a)));
        ap.gateSteps = load(s, laneId(arpGate, a));
        ap.gateVariation = load(s, laneId(arpGateVar, a));
        ap.shift = static_cast<int>(load(s, laneId(arpShift, a)));
        ap.probability = load(s, laneId(arpProbability, a));
        ap.probabilityRandom = load(s, laneId(arpProbabilityRandom, a));
        ap.followChords = load(s, laneId(arpFollow, a)) > 0.5f;
        ap.triggersFollowMute = load(s, laneId(arpTrigMute, a)) > 0.5f;
        const float lo = load(s, laneId(arpVelMin, a)) / 127.0f;
        const float hi = load(s, laneId(arpVelMax, a)) / 127.0f;
        ap.velMin = std::min(lo, hi);
        ap.velMax = std::max(lo, hi);
    }

    // Mute and solo: with any part (or Rings, or Beads) soloed, only soloed ones sound.
    bool anySolo = load(s, ringsSolo) > 0.5f || load(s, beadsSolo) > 0.5f;
    for (int part = 0; part < kNumParts; ++part)
        anySolo = anySolo || load(s, voiceId(partSolo, part)) > 0.5f;
    for (int part = 0; part < kNumParts; ++part)
        p.partMute[static_cast<size_t>(part)] = load(s, voiceId(partMute, part)) > 0.5f
                                             || (anySolo && load(s, voiceId(partSolo, part)) <= 0.5f);

    ChordParams& c = p.chords;
    c.enabled = load(s, chordOn) > 0.5f;
    c.key = static_cast<int>(load(s, chordKey));
    c.minor = load(s, chordMinor) > 0.5f;
    c.homeX = load(s, chordHomeX);
    c.homeY = load(s, chordHomeY);
    c.mode = static_cast<HarmonyMode>(juce::jlimit(0, 2, static_cast<int>(load(s, chordMode))));
    for (int slot = 0; slot < kMaxProgression; ++slot)
    {
        c.progression[static_cast<size_t>(slot)] = juce::roundToInt(load(s, laneId(chordProgression, slot)));
        c.progressionBeats[static_cast<size_t>(slot)] = juce::roundToInt(load(s, laneId(chordProgBeats, slot)));
    }
    {
        static constexpr int resets[] = { 0, -1, 1, 2, 4, 8 };
        c.progressionReset = resets[juce::jlimit(0, 5, static_cast<int>(load(s, chordReset)))];
    }
    c.wander = load(s, chordWander);
    c.chordSteps = kChordRateSteps[juce::jlimit(0, 2, static_cast<int>(load(s, chordRate)))];
    c.phraseBars = kChordPhraseBars[juce::jlimit(0, 2, static_cast<int>(load(s, chordPhrase)))];
    c.frozen = load(s, chordFrozen) > 0.5f;
    c.frozenPhrase = static_cast<int>(load(s, chordLoop));
    c.voicing = static_cast<ChordVoicing>(juce::jlimit(0, kNumChordVoicings - 1, static_cast<int>(load(s, chordVoicing))));
    c.noteChance = load(s, chordNoteChance) / 100.0f;
    c.strumMs = load(s, chordStrum);
    c.strumDirection = static_cast<StrumDirection>(juce::jlimit(0, 2, static_cast<int>(load(s, chordStrumDir))));
    c.seed = static_cast<std::uint32_t>(load(s, chordSeed));
    c.lowestNote = kChordLowestNotes[juce::jlimit(0, 3, static_cast<int>(load(s, chordOctave)))];
    c.play = static_cast<ChordPlay>(juce::jlimit(0, 2, static_cast<int>(load(s, chordPlay))));
    for (int v = 0; v < kNumVoices; ++v)
        c.stabTriggers[static_cast<size_t>(v)] = load(s, voiceId(chordStab, v)) > 0.5f;
    c.stabGateSteps = load(s, chordGate);
    {
        static const int every[] = { 1, 2, 3, 4, 6, 8 };
        c.stabEvery = every[juce::jlimit(0, 5, static_cast<int>(load(s, chordStabEvery)))];
    }
    c.stabChance = load(s, chordStabChance);
    c.heldPush = kChordPushSteps[juce::jlimit(0, 6, static_cast<int>(load(s, chordPush)))];
    c.restrikeSteps = kRestrikeSteps[juce::jlimit(0, 6, static_cast<int>(load(s, chordRestrike)))];
    {
        const float lo = load(s, chordVelMin) / 127.0f, hi = load(s, chordVelMax) / 127.0f;
        c.velMin = std::min(lo, hi);
        c.velMax = std::max(lo, hi);
    }
    c.shift = static_cast<int>(load(s, chordShift));
    c.stabsFollowMute = load(s, chordStabMute) > 0.5f;
    c.comp = load(s, chordComp);
    if (edits != nullptr)
        for (int v = 0; v < kNumVoices; ++v)
            for (int k = 0; k < kPatternSteps; ++k)
                p.pattern.edits[static_cast<size_t>(v)][static_cast<size_t>(k)]
                    = static_cast<std::int8_t>(juce::jlimit(0, 2, (*edits)[static_cast<size_t>(v * kPatternSteps + k)].load(std::memory_order_relaxed)));
    p.pattern.mode = load(s, patternMode) > 0.5f ? PatternMode::Circles : PatternMode::Map;
    for (int v = 0; v < kNumVoices; ++v)
        p.pattern.locked[static_cast<size_t>(v)] = load(s, voiceId(voiceLock, v)) > 0.5f;
    if (circles != nullptr)
        for (int v = 0; v < kNumVoices; ++v)
            for (int k = 0; k < kPatternSteps; ++k)
                p.pattern.circles[static_cast<size_t>(v)][static_cast<size_t>(k)] = (*circles)[static_cast<size_t>(v * kPatternSteps + k)].load(std::memory_order_relaxed);
    if (played != nullptr)
        for (int v = 0; v < kNumVoices; ++v)
            for (int k = 0; k < kPatternSteps; ++k)
                p.pattern.played[static_cast<size_t>(v)][static_cast<size_t>(k)] = (*played)[static_cast<size_t>(v * kPatternSteps + k)].load(std::memory_order_relaxed);
    p.pattern.playedQuantize = load(s, padQuantize);
    MacroParams macros;
    macros.busy = load(s, busy);
    macros.loose = load(s, loose);
    macros.wild = load(s, wild);
    applyMacros(p, macros);
    return p;
}

namespace {
// Space: 0 = dry, 50 % = the sends as set, 100 % = two and a half times as much.
float spaceSend(const juce::AudioProcessorValueTreeState& s, float send)
{
    const float amount = load(s, space);
    return juce::jlimit(0.0f, 1.0f, send * (amount <= 0.5f ? amount * 2.0f : 1.0f + (amount - 0.5f) * 3.0f));
}
} // namespace

sound::KitParams readKitParams(const juce::AudioProcessorValueTreeState& s)
{
    sound::KitParams k;
    k.kit = static_cast<sound::Kit>(juce::jlimit(0, static_cast<int>(sound::Kit::Count) - 1, static_cast<int>(load(s, kitType))));
    k.tune = load(s, kitTune);
    k.decay = load(s, kitDecay);
    k.tone = load(s, kitTone);
    k.drive = load(s, kitDrive);
    for (int v = 0; v < kNumVoices; ++v)
    {
        k.level[static_cast<size_t>(v)] = load(s, voiceId(drumLevel, v));
        auto& t = k.voice[static_cast<size_t>(v)];
        t.tune = load(s, voiceId(drumTune, v));
        t.decay = load(s, voiceId(drumDecay, v));
        t.tone = load(s, voiceId(drumTone, v));
        t.punch = load(s, voiceId(drumPunch, v));
        t.noise = load(s, voiceId(drumNoise, v));
        t.drive = load(s, voiceId(drumDrive, v));
        t.pan = load(s, voiceId(drumPan, v));
        t.body = load(s, voiceId(drumBody, v));
        t.bodyTune = load(s, voiceId(drumBodyTune, v));
        t.bodyDecay = load(s, voiceId(drumBodyDecay, v));
        t.bodyType = juce::jlimit(0, 5, static_cast<int>(load(s, voiceId(drumBodyType, v))));
        t.engine = static_cast<int>(load(s, voiceId(drumEngine, v))) - 1;
        t.filter = static_cast<int>(load(s, voiceId(drumFilter, v)));
        t.cutoff = load(s, voiceId(drumCutoff, v));
        t.resonance = load(s, voiceId(drumResonance, v));
        t.filterEnv = load(s, voiceId(drumFilterEnv, v));
        t.attack = load(s, voiceId(drumAttack, v));
        t.velocity = load(s, voiceId(drumVelocity, v));
        t.crush = load(s, voiceId(drumCrush, v));
        t.layer = static_cast<int>(load(s, voiceId(drumLayer, v))) - 1;
        t.layerLevel = load(s, voiceId(drumLayerLevel, v));
        t.layerTune = load(s, voiceId(drumLayerTune, v));
        t.layerDecay = load(s, voiceId(drumLayerDecay, v));
    }
    k.reverbSend = spaceSend(s, load(s, kitReverb));
    k.delaySend = spaceSend(s, load(s, kitDelay));
    return k;
}

sound::SynthParams readSynthParams(const juce::AudioProcessorValueTreeState& s, int arp)
{
    sound::SynthParams p;
    p.sound = static_cast<sound::SynthSound>(
        juce::jlimit(0, static_cast<int>(sound::SynthSound::Count) - 1, static_cast<int>(load(s, laneId(synthSound, arp)))));
    p.cutoff = load(s, laneId(synthCutoff, arp));
    p.resonance = load(s, laneId(synthResonance, arp));
    p.envAmount = load(s, laneId(synthEnv, arp));
    p.attack = load(s, laneId(synthAttack, arp));
    p.release = load(s, laneId(synthRelease, arp));
    p.glide = load(s, laneId(synthGlide, arp));
    p.level = load(s, laneId(synthLevel, arp));
    p.reverbSend = spaceSend(s, load(s, laneId(synthReverb, arp)));
    p.delaySend = spaceSend(s, load(s, laneId(synthDelay, arp)));
    p.duck = load(s, laneId(synthDuck, arp));
    p.body = load(s, laneId(synthBody, arp));
    p.bodyType = juce::jlimit(0, 5, static_cast<int>(load(s, laneId(synthBodyType, arp))));
    p.bodyTune = load(s, laneId(synthBodyTune, arp));
    p.bodyDecay = load(s, laneId(synthBodyDecay, arp));
    for (int k = 0; k < sound::kSynthToneKnobs; ++k)
        p.tone[static_cast<size_t>(k)] = load(s, slotId(synthTone, arp, k));
    p.filterChoice = juce::jlimit(0, 8, static_cast<int>(load(s, laneId(synthFilter, arp))));
    p.fmAlgorithm = juce::jlimit(0, 8, static_cast<int>(load(s, laneId(synthAlgo, arp))));
    for (const auto& k : vintageKnobs())
        p.vintage.*k.field = load(s, laneId(k.id, arp));
    p.vintage.unison = juce::jlimit(1, 3, static_cast<int>(load(s, laneId(vintageUnison, arp))));
    p.vintage.sync = load(s, laneId(vintageSync, arp)) > 0.5f;
    p.vintage.subSquare = load(s, laneId(vintageSubSquare, arp)) > 0.5f;
    p.vintage.mono = load(s, laneId(vintageMono, arp)) > 0.5f;
    p.vintage.chorus = juce::jlimit(0, 3, static_cast<int>(load(s, laneId(vintageChorus, arp))));
    return p;
}

sound::FxParams readFxParams(const juce::AudioProcessorValueTreeState& s)
{
    sound::FxParams f;
    // Space above the middle also makes the room larger and the echoes longer.
    const float more = std::max(0.0f, load(s, space) - 0.5f) * 2.0f;
    f.reverbSize = juce::jlimit(0.0f, 1.0f, load(s, fxSize) + 0.35f * more);
    f.delayBeats = kDelayBeatChoices[juce::jlimit(0, 3, static_cast<int>(load(s, fxTime)))];
    f.delayFeedback = juce::jlimit(0.0f, 0.9f, load(s, fxFeedback) + 0.3f * more);
    f.shimmer = load(s, fxShimmer);
    f.delayType = juce::jlimit(0, 2, static_cast<int>(load(s, delayType)));
    f.delayAge = load(s, delayAge);
    f.delayPingPong = load(s, delayPing) > 0.5f;
    return f;
}

sound::BeadsParams readBeadsParams(const juce::AudioProcessorValueTreeState& s)
{
    sound::BeadsParams b;
    b.level = load(s, beadsLevel);
    b.reverb = load(s, beadsReverb);
    b.density = load(s, beadsDensity);
    b.time = load(s, beadsTime);
    b.size = load(s, beadsSize);
    b.pitch = kBeadsIntervals[juce::jlimit(0, 12, static_cast<int>(load(s, beadsPitch)))];
    b.shape = load(s, beadsShape);
    b.timeRandom = load(s, beadsTimeRandom);
    b.sizeRandom = load(s, beadsSizeRandom);
    b.pitchRandom = load(s, beadsPitchRandom);
    b.shapeRandom = load(s, beadsShapeRandom);
    b.feedback = load(s, beadsFeedback);
    b.quality = juce::jlimit(0, 3, static_cast<int>(load(s, beadsQuality)));
    b.freeze = load(s, beadsFreeze) > 0.5f;
    b.musicalPitch = load(s, beadsMusical) > 0.5f;
    for (int v = 0; v < kNumVoices; ++v)
        b.triggers[static_cast<size_t>(v)] = load(s, voiceId(beadsTrigger, v)) > 0.5f;
    for (int i = 0; i < sound::kNumSynths; ++i)
        b.send[static_cast<size_t>(i)] = load(s, laneId(beadsSend, i));
    return b;
}

sound::MixParams readMixParams(const juce::AudioProcessorValueTreeState& s)
{
    sound::MixParams m;
    bool anySolo = load(s, ringsSolo) > 0.5f || load(s, beadsSolo) > 0.5f;
    for (int part = 0; part < kNumParts; ++part)
        anySolo = anySolo || load(s, voiceId(partSolo, part)) > 0.5f;
    auto muted = [&](const juce::String& mute, const juce::String& solo) {
        return load(s, mute) > 0.5f || (anySolo && load(s, solo) <= 0.5f);
    };
    for (int arp = 0; arp <= kNumArps; ++arp) // the arps, then the chords
    {
        const int part = kNumVoices + arp;
        const int synth = arp == kNumArps ? sound::kChordSynth : mod::synthOfArp(arp);
        m.synthMute[static_cast<size_t>(synth)] = muted(voiceId(partMute, part), voiceId(partSolo, part));
    }
    for (int synth = 0; synth < sound::kNumSynths; ++synth)
        m.beadsPre[static_cast<size_t>(synth)] = load(s, laneId(beadsPre, synth)) > 0.5f;
    m.ringsMute = muted(ringsMute, ringsSolo);
    m.ringsBeadsPre = load(s, ringsBeadsPre) > 0.5f;
    m.beadsMute = muted(beadsMute, beadsSolo);
    m.beadsToReverb = load(s, beadsToReverb);
    // The returns are solo-safe: soloing a part keeps its echoes and reverb.
    m.delayLevel = load(s, delayLevel);
    m.delayMute = load(s, delayMute) > 0.5f;
    m.delayToReverb = load(s, delayToReverb);
    m.delayToBeads = load(s, delayToBeads);
    m.reverbLevel = load(s, reverbLevel);
    m.reverbMute = load(s, reverbMute) > 0.5f;
    // Each drum yields as the kit does, give or take its own knob: a snare can step out
    // of the kick's way while the kick stands its ground.
    static_assert(kNumVoices == sound::kNumDrumVoices);
    const float kitYield = load(s, yieldKit);
    for (int v = 0; v < kNumVoices; ++v)
        m.space[static_cast<size_t>(sound::kSpaceDrum0 + v)] = juce::jlimit(0.0f, 1.0f, kitYield + (load(s, voiceId(drumYield, v)) - 0.5f) * 2.0f);
    for (int synth = 0; synth < sound::kNumSynths; ++synth)
        m.space[static_cast<size_t>(sound::kSpaceSynth0 + synth)] = load(s, laneId(yieldSynth, synth));
    m.space[static_cast<size_t>(sound::kSpaceRings)] = load(s, yieldRings);
    m.space[static_cast<size_t>(sound::kSpaceDelay)] = load(s, yieldDelay);
    m.space[static_cast<size_t>(sound::kSpaceBeads)] = load(s, yieldBeads);
    m.space[static_cast<size_t>(sound::kSpaceReverb)] = load(s, yieldReverb);
    m.spaceDepthDb = load(s, yieldDepth);
    m.spaceTime = load(s, yieldTime);
    return m;
}

sound::LooperParams readLooperParams(const juce::AudioProcessorValueTreeState& s, float& lateMs, TuneFollow& follow)
{
    auto pick = [&s](const juce::String& id, int count) { return juce::jlimit(0, count - 1, static_cast<int>(load(s, id))); };
    sound::LooperParams l;
    for (int k = 0; k < sound::kNumLoops; ++k)
    {
        auto& t = l.loops[static_cast<size_t>(k)];
        t.level = load(s, laneId(loopLevel, k));
        t.mute = load(s, laneId(loopMute, k)) > 0.5f;
        t.yield = load(s, laneId(loopYield, k));
        t.reverb = load(s, laneId(loopReverb, k));
        t.echo = load(s, laneId(loopEcho, k));
        t.repeats = load(s, laneId(loopRepeats, k));
        t.wear = load(s, laneId(loopWear, k));
        t.speed = kLoopSpeeds[pick(laneId(loopSpeed, k), 3)];
        t.reverse = load(s, laneId(loopReverse, k)) > 0.5f;
        for (int slot = 0; slot < 2; ++slot)
        {
            const auto i = static_cast<size_t>(slot);
            t.fx[i] = static_cast<sound::LoopFx>(pick(slotId(loopFx, k, slot), static_cast<int>(sound::LoopFx::Count)));
            t.on[i] = load(s, slotId(loopFxOn, k, slot)) > 0.5f;
            t.knob[i] = load(s, slotId(loopFxKnob, k, slot));
        }
    }
    l.bars = kLoopBars[pick(loopLength, 6)];
    l.overdub = static_cast<sound::Overdub>(pick(loopDub, static_cast<int>(sound::Overdub::Count)));
    l.straightOn = load(s, loopStraightOn) > 0.5f;
    l.inputChannel = pick(loopInput, 3);
    lateMs = load(s, loopLate);
    l.liveLevel = load(s, loopLiveLevel);
    l.liveYield = load(s, loopLiveYield);
    l.liveReverb = load(s, loopLiveReverb);
    l.liveEcho = load(s, loopLiveEcho);
    l.tune.amount = load(s, loopTune);
    l.tune.slowness = load(s, loopTuneSlow);
    follow = static_cast<TuneFollow>(pick(loopTuneFollow, static_cast<int>(TuneFollow::Count)));
    l.reverbKind = pick(loopReverbKind, sound::kLoopReverbKinds);
    l.reverbSize = load(s, loopReverbSize);
    l.reverbLevel = load(s, loopReverbLevel);
    l.reverbYield = load(s, loopReverbYield);
    l.echoBeats = kLoopEchoBeats[pick(loopEchoTime, 5)];
    l.echoFeedback = load(s, loopEchoFeedback);
    l.echoLevel = load(s, loopEchoLevel);
    l.echoYield = load(s, loopEchoYield);
    l.yieldDepthDb = load(s, loopYieldDepth);
    l.yieldTime = load(s, loopYieldTime);
    l.reverbMedium = pick(loopReverbMedium, 4);
    l.reverbRoom = load(s, loopReverbRoom);
    l.reverbSmear = load(s, loopReverbSmear);
    l.reverbCharacter = load(s, loopReverbCharacter);
    l.reverbTone = load(s, loopReverbTone);
    l.freeze = load(s, loopFreeze) > 0.5f;
    l.echoKind = pick(loopEchoKind, 2);
    l.echoTone = load(s, loopEchoTone);
    l.echoWobble = load(s, loopEchoWobble);
    l.echoStep2 = kLoopEchoSteps[pick(laneId(loopEchoStep, 0), 9)];
    l.echoStep3 = kLoopEchoSteps[pick(laneId(loopEchoStep, 1), 9)];
    l.tape = pick(loopTape, sound::kLoopTapes);
    l.tapeAge = load(s, loopTapeAge);
    l.tapeDrive = load(s, loopTapeDrive);
    l.filter = pick(loopFilter, sound::kLoopFilters);
    l.filterCutoff = load(s, loopFilterCutoff);
    l.filterRing = load(s, loopFilterRing);
    l.filterTouch = load(s, loopFilterTouch);
    return l;
}

sound::RingsParams readRingsParams(const juce::AudioProcessorValueTreeState& s)
{
    sound::RingsParams r;
    r.on = load(s, ringsOn) > 0.5f;
    r.source = juce::jlimit(0, sound::kNumSynths - 1, static_cast<int>(load(s, ringsSource)));
    r.model = juce::jlimit(0, 5, static_cast<int>(load(s, ringsModel)));
    const int poly = juce::jlimit(0, 2, static_cast<int>(load(s, ringsPolyphony)));
    r.polyphony = poly == 0 ? 1 : poly == 1 ? 2 : 4;
    r.octave = juce::jlimit(-2, 2, juce::roundToInt(load(s, ringsOctave)));
    r.structure = load(s, ringsStructure);
    r.brightness = load(s, ringsBrightness);
    r.damping = load(s, ringsDamping);
    r.position = load(s, ringsPosition);
    r.exciter = juce::jlimit(0, 2, static_cast<int>(load(s, ringsExciter)));
    r.level = load(s, ringsLevel);
    r.reverb = load(s, ringsReverb);
    r.delay = load(s, ringsDelay);
    r.beads = load(s, ringsBeads);
    r.tonic = static_cast<float>(juce::jlimit(0, 11, static_cast<int>(load(s, chordKey)))); // the song's key
    return r;
}

sound::CharacterParams readCharacterParams(const juce::AudioProcessorValueTreeState& s)
{
    sound::CharacterParams c;
    c.dirt = load(s, dirt);
    c.grit = static_cast<sound::Grit>(juce::jlimit(0, static_cast<int>(sound::Grit::Count) - 1, static_cast<int>(load(s, grit))));
    c.alive = load(s, alive);
    return c;
}

namespace {
struct TargetTable
{
    juce::StringArray ids, names;
};
TargetTable& targetTable()
{
    static TargetTable table;
    return table;
}
} // namespace

void registerParameterTargets(const juce::AudioProcessor& processor)
{
    // Every instance has the same parameters: the table is filled once, and a host
    // that creates two instances at the same moment waits for it to be complete.
    static std::once_flag once;
    std::call_once(once, [&processor] {
    auto& table = targetTable();
    static const char* const excluded[] = { "modTgt", "modAmt", "macTgt", "macAmt", "lfoTgt", "lfoAmt", "note", "chan", "arpChan", "arpShift", "chChan", "chShift",
                                            "kitOn", "freeRun", "partSolo", "sepOuts", "chLoop", "chFrozen", "clkOut", "laneCc", "laneCcCh",
                                            "loopLength", "loopDub", "loopThen", "loopInput", "loopLate", "loopFx", "loopTuneTo", "loopRevKind", "loopEchoTime",
                                            "loopRevMedium", "loopEchoKind", "loopEchoStep", "loopTape", "loopFilter" };
    for (auto* param : processor.getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(param))
        {
            const auto base = withId->paramID.trimCharactersAtEnd("0123456789_").trimCharactersAtEnd("0123456789");
            bool skip = false;
            for (const char* e : excluded)
                skip = skip || base == e;
            if (!skip && table.ids.size() < kMaxTargets - mod::kNumTargets)
            {
                table.ids.add(withId->paramID);
                table.names.add(withId->getName(64));
            }
            // The reverb type is gone (one reverb now): its place stays taken, so routings
            // saved before still point at the parameters that followed it.
            if (withId->paramID == fxShimmer)
            {
                table.ids.add("fxRevType");
                table.names.add("(unused)");
            }
        }
    });
}

int numParameterTargets() { return targetTable().ids.size(); }

int parameterTarget(const juce::String& paramId)
{
    const int index = targetTable().ids.indexOf(paramId);
    return index >= 0 ? mod::kNumTargets + index : -1;
}

const juce::String& parameterTargetId(int target)
{
    static const juce::String none;
    const int index = target - mod::kNumTargets;
    return index >= 0 && index < targetTable().ids.size() ? targetTable().ids.getReference(index) : none;
}

juce::String targetDisplayName(int target)
{
    if (target >= 0 && target < mod::kNumTargets)
        return mod::targetName(target);
    const int index = target - mod::kNumTargets;
    return index >= 0 && index < targetTable().names.size() ? targetTable().names[index] : juce::String("None");
}

void setActiveOffsets(const ParamOffsets* offsets) { activeOffsets = offsets; }

} // namespace gristo::params
