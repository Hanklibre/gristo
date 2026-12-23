#include "Beads.h"
#include "BeadsReverb.h"
#include "Rings.h"
#include "Drums.h"
#include "Fx.h"
#include "Space.h"
#include "Synth.h"

namespace gristo::sound {

namespace {
constexpr float kSynthPan[kNumSynths] = { -0.15f, 0.2f, -0.3f, 0.0f };
constexpr float kBodyCoupling = 0.12f; // how much of the rest of the kit a drum's body hears
constexpr float kBodyLevel = 0.5f;
constexpr float kSynthBodyLevel = 0.6f;
// Where a noise drum's body sits (a tonal drum's rings at the drum's own pitch).
constexpr float kBodyBaseHz[kNumDrumVoices] = { 70.0f, 190.0f, 620.0f, 620.0f, 330.0f, 330.0f };
constexpr int kOpenHat = 3, kClosedHat = 2;
} // namespace

struct SoundEngine::Impl
{
    float sampleRate = 48000.0f;
    KitParams kit;
    FxParams fx;
    SynthParams synthParams[kNumSynths];
    DrumVoice drums[kNumDrumVoices];
    DrumVoice layers[kNumDrumVoices]; // each drum's second engine
    // User samples: one player per drum voice.
    struct SamplePlayer
    {
        const SampleData* data = nullptr;
        double position = 0.0, increment = 1.0;
        float gain = 0.0f, fade = 1.0f, fadeCoef = 1.0f;
        bool active = false, choked = false;
    };
    const SampleData* samples[kNumDrumVoices] {};
    SamplePlayer players[kNumDrumVoices];
    float chokeCoef = 0.999f;
    Synth synths[kNumSynths];
    Delay delay;
    Chorus chorus[kNumSynths];
    bool chorusOn[kNumSynths] {};
    // Kick ducking: an envelope restarted by every kick, followed smoothly by each synth.
    float duckEnv = 0.0f, duckRelease = 0.0f, duckAttack = 0.0f, duckGain[kNumSynths] { 1.0f, 1.0f, 1.0f, 1.0f };
    float tremoloPhase[kNumSynths] {};
    Glue glue;
    Space space; // every channel makes room for the others
    // Character: grit per part (kit, then each synth), tape on the whole mix.
    CharacterParams character;
    Crusher crusher[1 + kNumSynths];
    Overdrive overdrive[1 + kNumSynths];
    Tape tape;
    Shimmer shimmer;
    Beads beads;
    Rings rings;
    RingsParams ringsParams;
    MixParams mix;
    // Glided mixer gains: the synths' and Rings' mutes, Beads' mute, the two returns.
    float synthOpen[kNumSynths] { 1.0f, 1.0f, 1.0f, 1.0f };
    float ringsOpen = 1.0f, beadsOpen = 1.0f, delayOut = 1.0f, reverbOut = 1.0f;
    float ringsLevel = 0.0f;
    BeadsReverb beadsVerb, vastVerb; // Beads' reverb on the grains; the same as the main reverb
    BeadsParams beadsParams;
    float beadsLevel = 0.0f, beadsReverb = 0.0f;
    DrumBody drumBody[kNumDrumVoices];
    DrumBody synthBody[kNumSynths];
    int synthBodyType[kNumSynths] { -1, -1, -1, -1 };
    float synthBodyTune[kNumSynths] {}, synthBodyDecay[kNumSynths] {};
    std::uint32_t bodyStrikes = 0;
    float drumBodyRing[kNumDrumVoices] {};
    float drumBodyDrive[kNumDrumVoices] { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }; // noise drums have little energy where their body rings
    float shimmerFeed = 0.0f;
    Wobble panDrift[kNumSynths];
    dsp::Noise variation { 0x5eed5u };
    // Sends glide to new settings so lanes don't zipper: kit, then each synth.
    float revSend[1 + kNumSynths] {}, dlySend[1 + kNumSynths] {};
    float sendCoef = 0.0017f;
    dsp::OnePole busToneL, busToneR, busAirL, busAirR, busColourL, busColourR;
    float crushL = 0.0f, crushR = 0.0f;
    int crushCount = 0;
    float configuredTone = -1.0f, configuredLowpass = -1.0f;

    void configureBus()
    {
        const KitPatch& patch = kitPatch(kit.kit);
        // Tone below 0.5 closes a lowpass; above 0.5 adds air (see render).
        const float lowpassHz = kit.tone < 0.5f ? 20000.0f * std::exp2((kit.tone - 0.5f) * 8.0f) : 20000.0f;
        if (std::abs(kit.tone - configuredTone) > 1e-4f)
        {
            busToneL.setLowpass(lowpassHz, sampleRate);
            busToneR.setLowpass(lowpassHz, sampleRate);
            busAirL.setLowpass(3000.0f, sampleRate);
            busAirR.setLowpass(3000.0f, sampleRate);
            configuredTone = kit.tone;
        }
        if (std::abs(patch.busLowpassHz - configuredLowpass) > 1e-3f)
        {
            busColourL.setLowpass(patch.busLowpassHz, sampleRate);
            busColourR.setLowpass(patch.busLowpassHz, sampleRate);
            configuredLowpass = patch.busLowpassHz;
        }
    }
};

SoundEngine::SoundEngine() : impl_(std::make_unique<Impl>()) {}
SoundEngine::~SoundEngine() = default;

void SoundEngine::prepare(double sampleRate)
{
    auto& m = *impl_;
    m.sampleRate = static_cast<float>(sampleRate);
    for (auto& d : m.drums)
        d.prepare(m.sampleRate);
    for (auto& d : m.layers)
        d.prepare(m.sampleRate);
    for (auto& s : m.synths)
        s.prepare(m.sampleRate);
    m.synths[kChordSynth].setPoly(true);
    m.delay.prepare(m.sampleRate);
    for (int s = 0; s < kNumSynths; ++s)
        m.chorus[s].prepare(m.sampleRate, 0.25f * static_cast<float>(s)); // staggered LFOs
    m.glue.prepare(m.sampleRate);
    m.space.prepare(m.sampleRate);
    for (auto& c : m.crusher)
        c.prepare(m.sampleRate);
    for (auto& o : m.overdrive)
        o.prepare(m.sampleRate);
    m.tape.prepare(m.sampleRate);
    m.shimmer.prepare(m.sampleRate);
    m.beads.prepare(m.sampleRate);
    m.rings.prepare(m.sampleRate);
    m.beadsVerb.prepare(m.sampleRate);
    m.vastVerb.prepare(m.sampleRate);
    for (auto& r : m.drumBody)
        r.prepare(m.sampleRate);
    for (auto& body : m.synthBody)
        body.prepare(m.sampleRate);
    for (auto& type : m.synthBodyType)
        type = -1; // tuned on the next setSynth
    for (int s = 0; s < kNumSynths; ++s)
        m.panDrift[s].prepare(m.sampleRate, 0.25f, 0xa11ceu + static_cast<std::uint32_t>(s) * 977u);
    setCharacter(m.character);
    m.sendCoef = 1.0f - std::exp(-1.0f / (0.012f * m.sampleRate));
    m.chokeCoef = dsp::decayCoef(0.03f, m.sampleRate);
    m.duckRelease = std::exp(-1.0f / (0.11f * m.sampleRate)); // back up over ~250 ms
    m.duckAttack = 1.0f - std::exp(-1.0f / (0.004f * m.sampleRate));
    m.configuredTone = m.configuredLowpass = -1.0f;
    reset();
}

void SoundEngine::reset()
{
    auto& m = *impl_;
    for (auto& d : m.layers)
    {
        d = DrumVoice {};
        d.prepare(m.sampleRate);
    }
    for (auto& d : m.drums)
    {
        d = DrumVoice {};
        d.prepare(m.sampleRate);
    }
    for (auto& s : m.synths)
        s.reset();
    for (auto& player : m.players)
        player.active = false;
    m.delay.reset();
    for (auto& c : m.chorus)
        c.reset();
    m.glue.reset();
    m.space.reset();
    for (auto& c : m.crusher)
        c.reset();
    for (auto& o : m.overdrive)
        o.reset();
    m.tape.reset();
    m.shimmer.reset();
    m.beads.reset();
    m.rings.reset();
    m.ringsLevel = 0.0f;
    m.beadsVerb.reset();
    m.vastVerb.reset();
    for (auto& r : m.drumBody)
        r.reset();
    for (auto& body : m.synthBody)
        body.reset();
    for (auto& ring : m.drumBodyRing)
        ring = 0.0f;
    m.shimmerFeed = 0.0f;
    for (auto* f : { &m.busToneL, &m.busToneR, &m.busAirL, &m.busAirR, &m.busColourL, &m.busColourR })
        f->reset();
    m.configureBus();
}

namespace {
// Non-finite settings must never reach the DSP: a NaN would sit in the reverb forever.
float finite(float v, float fallback) { return std::isfinite(v) ? v : fallback; }
} // namespace

void SoundEngine::setKit(const KitParams& params)
{
    KitParams k = params;
    const KitParams d;
    k.tune = finite(k.tune, d.tune);
    k.decay = finite(k.decay, d.decay);
    k.tone = finite(k.tone, d.tone);
    k.drive = finite(k.drive, d.drive);
    k.reverbSend = finite(k.reverbSend, 0.0f);
    k.delaySend = finite(k.delaySend, 0.0f);
    for (auto& level : k.level)
        level = finite(level, 0.0f);
    for (auto& t : k.voice)
    {
        const DrumTweak clean;
        t.tune = std::clamp(finite(t.tune, 0.0f), -24.0f, 24.0f);
        t.bodyTune = std::clamp(finite(t.bodyTune, 0.0f), -24.0f, 24.0f);
        t.bodyType = std::clamp(t.bodyType, 0, static_cast<int>(DrumBody::Count) - 1);
        t.pan = std::clamp(finite(t.pan, 0.0f), -1.0f, 1.0f);
        t.cutoff = dsp::clamp01(finite(t.cutoff, 0.5f));
        t.engine = std::clamp(t.engine, -1, static_cast<int>(DrumEngine::Count) - 1);
        t.filter = std::clamp(t.filter, 0, 3);
        t.layer = std::clamp(t.layer, -1, static_cast<int>(DrumEngine::Count) - 1);
        t.layerTune = std::clamp(finite(t.layerTune, 0.0f), -24.0f, 24.0f);
        t.filterEnv = std::clamp(finite(t.filterEnv, 0.0f), -1.0f, 1.0f);
        for (auto [value, fallback] : { std::pair<float*, float> { &t.decay, clean.decay }, { &t.tone, clean.tone }, { &t.punch, clean.punch },
                                        { &t.noise, clean.noise }, { &t.drive, 0.0f }, { &t.body, 0.0f }, { &t.bodyDecay, clean.bodyDecay },
                                        { &t.resonance, clean.resonance }, { &t.attack, 0.0f }, { &t.velocity, clean.velocity },
                                        { &t.crush, 0.0f }, { &t.layerLevel, clean.layerLevel }, { &t.layerDecay, clean.layerDecay } })
            *value = dsp::clamp01(finite(*value, fallback));
    }
    impl_->kit = k;
    impl_->configureBus();
}

void SoundEngine::setSynth(int synth, const SynthParams& params)
{
    if (synth < 0 || synth >= kNumSynths)
        return;
    SynthParams p = params;
    const SynthParams d;
    for (auto [value, fallback] : { std::pair<float*, float> { &p.cutoff, d.cutoff }, { &p.resonance, d.resonance },
                                    { &p.envAmount, d.envAmount }, { &p.attack, d.attack }, { &p.release, d.release },
                                    { &p.glide, d.glide }, { &p.level, 0.0f }, { &p.reverbSend, 0.0f },
                                    { &p.delaySend, 0.0f }, { &p.cutoffMod, 0.0f }, { &p.duck, 0.0f }, { &p.body, 0.0f } })
        *value = finite(*value, fallback);
    p.bodyType = std::clamp(p.bodyType, 0, static_cast<int>(DrumBody::Count) - 1);
    p.bodyTune = std::clamp(finite(p.bodyTune, 0.0f), -24.0f, 24.0f);
    p.bodyDecay = dsp::clamp01(finite(p.bodyDecay, d.bodyDecay));
    auto& m = *impl_;
    // The body is an instrument's: its pitch doesn't follow the notes. Bright materials sit higher.
    if (p.bodyType != m.synthBodyType[synth] || p.bodyTune != m.synthBodyTune[synth] || p.bodyDecay != m.synthBodyDecay[synth])
    {
        static const float base[DrumBody::Count] = { 150.0f, 110.0f, 330.0f, 196.0f, 105.0f, 520.0f };
        m.synthBody[synth].strike(base[p.bodyType] * std::exp2(p.bodyTune / 12.0f), dsp::macroLog(p.bodyDecay, 0.05f, 0.3f, 3.0f),
                                  p.bodyType, 0.0f, 1u);
        m.synthBodyType[synth] = p.bodyType;
        m.synthBodyTune[synth] = p.bodyTune;
        m.synthBodyDecay[synth] = p.bodyDecay;
    }
    m.synthParams[synth] = p;
    m.synths[synth].setParams(p);
}

namespace {
// The main reverb is Beads' reverb, all wet, with the module's curves for its Quality:
// Size sets the loop as the module's Reverb knob sets it at full, the tape and vintage
// media are darker and longer, Clean tape runs it as the module's 32 kHz does.
void updateMainReverb(BeadsReverb& verb, int quality, float size)
{
    quality = std::clamp(quality, 0, 3);
    const bool caveman = quality != 0;
    size = dsp::clamp01(size);
    verb.setMix(1.0f);
    verb.setMedium(quality);
    verb.setTime(caveman ? 0.45f + 0.5f * size : 0.3f + 0.6f * size);
    verb.setLowpass(caveman ? 0.4f : 0.6f);
}
} // namespace

void SoundEngine::setFx(const FxParams& params)
{
    auto& m = *impl_;
    FxParams fx = params;
    const FxParams d;
    fx.reverbSize = finite(fx.reverbSize, d.reverbSize);
    fx.delayBeats = finite(fx.delayBeats, d.delayBeats);
    fx.delayFeedback = finite(fx.delayFeedback, d.delayFeedback);
    fx.shimmer = dsp::clamp01(finite(fx.shimmer, 0.0f));
    if (!std::isfinite(fx.bpm))
        fx.bpm = d.bpm;
    m.fx = fx;
    updateMainReverb(m.vastVerb, m.beadsParams.quality, fx.reverbSize);
    const double bpm = std::clamp(fx.bpm, 20.0, 400.0);
    m.delay.set(static_cast<float>(fx.delayBeats * 60.0 / bpm), fx.delayFeedback, fx.delayType, dsp::clamp01(finite(fx.delayAge, 0.3f)),
                fx.delayPingPong);
}

void SoundEngine::setBeads(const BeadsParams& params)
{
    auto& m = *impl_;
    BeadsParams b = params;
    for (float* v : { &b.density, &b.time, &b.size, &b.shape, &b.timeRandom, &b.sizeRandom, &b.pitchRandom, &b.shapeRandom,
                      &b.feedback, &b.level, &b.reverb })
        *v = dsp::clamp01(finite(*v, 0.0f));
    b.pitch = std::clamp(finite(b.pitch, 0.0f), -24.0f, 24.0f);
    for (auto& v : b.send)
        v = dsp::clamp01(finite(v, 0.0f));
    m.beadsParams = b;
    updateMainReverb(m.vastVerb, b.quality, m.fx.reverbSize);
    BeadsSettings s;
    s.density = b.density;
    s.time = b.time;
    s.size = b.size;
    s.pitch = b.pitch;
    s.shape = b.shape;
    s.timeRandom = b.timeRandom;
    s.sizeRandom = b.sizeRandom;
    s.pitchRandom = b.pitchRandom;
    s.shapeRandom = b.shapeRandom;
    s.feedback = b.feedback;
    s.quality = b.quality;
    s.freeze = b.freeze;
    s.musicalPitch = b.musicalPitch;
    s.gated = false;
    for (bool t : b.triggers)
        s.gated = s.gated || t;
    m.beads.set(s);
}

int SoundEngine::beadsGrains() const { return impl_->beads.activeGrains(); }

const char* gritName(Grit grit)
{
    switch (grit)
    {
        case Grit::Tape: return "Tape";
        case Grit::Crunch: return "Crunch";
        case Grit::Drive: return "Drive";
        default: return "";
    }
}

void SoundEngine::setCharacter(const CharacterParams& params)
{
    auto& m = *impl_;
    CharacterParams c = params;
    c.dirt = dsp::clamp01(finite(c.dirt, 0.0f));
    c.alive = dsp::clamp01(finite(c.alive, 0.5f));
    m.character = c;
    // One knob, three machines: the chosen one gets all of it, the others a trace.
    const float d = c.dirt;
    const bool tape = c.grit == Grit::Tape, crunch = c.grit == Grit::Crunch, drive = c.grit == Grit::Drive;
    for (auto& crusher : m.crusher)
        crusher.set(crunch ? d : 0.0f);
    for (auto& overdrive : m.overdrive)
        overdrive.set(drive ? d : 0.15f * d);
    m.tape.set(tape ? d : 0.15f * d);
    m.glue.setPump(drive ? d : 0.2f * d);
    for (auto& synth : m.synths)
        synth.setAlive(c.alive);
}

void SoundEngine::setDrumSample(int voice, const SampleData* sample)
{
    auto& m = *impl_;
    if (voice < 0 || voice >= kNumDrumVoices || m.samples[voice] == sample)
        return;
    if (sample != nullptr && (sample->left.empty() || sample->right.size() != sample->left.size()))
        sample = nullptr;
    m.samples[voice] = sample;
    m.players[voice].active = false; // never keep reading data that may go away
    m.players[voice].data = nullptr;
}

void SoundEngine::triggerDrum(int voice, float velocity)
{
    auto& m = *impl_;
    if (voice < 0 || voice >= kNumDrumVoices)
        return;
    if (voice == kClosedHat && m.drums[kOpenHat].active())
        m.drums[kOpenHat].choke(); // closed hat chokes the open one
    if (voice == kClosedHat && m.layers[kOpenHat].active())
        m.layers[kOpenHat].choke();
    if (voice == kClosedHat)
        m.players[kOpenHat].choked = true;
    if (m.beadsParams.triggers[static_cast<size_t>(voice)])
        m.beads.gate();
    if (voice == 0)
        m.duckEnv = std::max(m.duckEnv, 0.35f + 0.65f * dsp::clamp01(velocity));
    if (const SampleData* sample = m.samples[voice])
    {
        auto& player = m.players[voice];
        const float v = dsp::clamp01(velocity);
        player.data = sample;
        player.position = 0.0;
        player.increment = sample->sampleRate / static_cast<double>(m.sampleRate)
                           * std::exp2(std::clamp(m.kit.tune, -12.0f, 12.0f) / 12.0f + m.variation.next() * 0.006f * m.character.alive);
        player.gain = (0.1f + 0.9f * v * v) * (1.0f + 0.08f * m.character.alive * m.variation.next());
        player.fade = 1.0f;
        // Decay below 50 % shortens the sample (from about 2 s down to 60 ms); above, it plays out.
        player.fadeCoef = m.kit.decay < 0.5f ? dsp::decayCoef(dsp::macroLog(m.kit.decay * 2.0f, 0.06f, 0.4f, 2.0f), m.sampleRate) : 1.0f;
        player.choked = false;
        player.active = true;
        return;
    }
    const KitPatch& patch = kitPatch(m.kit.kit);
    const DrumTweak& t = m.kit.voice[static_cast<size_t>(voice)];
    // The kit's drum, or the engine picked for this drum instead.
    DrumSpec d = patch.voices[voice];
    if (t.engine >= 0 && t.engine < static_cast<int>(DrumEngine::Count) && static_cast<DrumEngine>(t.engine) != d.engine)
    {
        const float pan = d.pan;
        d = engineDefault(static_cast<DrumEngine>(t.engine), voice);
        d.pan = pan;
    }
    // The kit's and the drum's own settings move the engine's controls.
    const float tune = std::clamp(m.kit.tune, -12.0f, 12.0f) + t.tune;
    d.hz *= std::exp2(tune / 12.0f);
    d.decay = dsp::clamp01(d.decay + (m.kit.decay - 0.5f) * 0.6f + (t.decay - 0.5f));
    d.tone = dsp::clamp01(d.tone + (m.kit.tone - 0.5f) * 0.6f + (t.tone - 0.5f));
    d.punch = dsp::clamp01(d.punch + (t.punch - 0.5f));
    d.snap = dsp::clamp01(d.snap + (t.noise - 0.5f));
    d.drive *= 1.0f + 4.0f * t.drive;
    d.pan = std::clamp(d.pan + t.pan, -1.0f, 1.0f);
    // Velocity: 0 plays every hit full, 0.5 as played (the engine's own response, mostly
    // timbre), 1 steeper: soft hits also quieter, down to the velocity squared.
    const float vel = std::pow(dsp::clamp01(velocity), 2.0f * dsp::clamp01(t.velocity));
    const float velLevel = std::pow(std::max(dsp::clamp01(velocity), 1.0e-3f), 4.0f * std::max(0.0f, t.velocity - 0.5f));
    d.gain *= velLevel;
    DrumShape shape;
    shape.filter = t.filter;
    shape.cutoff = t.cutoff;
    shape.resonance = t.resonance;
    shape.filterEnv = t.filterEnv;
    shape.attack = t.attack;
    shape.crush = t.crush;
    m.drums[voice].trigger(d, vel, m.character.alive, shape);
    if (t.layer >= 0 && t.layer < static_cast<int>(DrumEngine::Count) && t.layerLevel > 0.0f)
    {
        DrumSpec layer = engineDefault(static_cast<DrumEngine>(t.layer), voice);
        layer.hz *= std::exp2((tune + t.layerTune) / 12.0f);
        layer.decay = dsp::clamp01(layer.decay + (m.kit.decay - 0.5f) * 0.6f + (t.layerDecay - 0.5f));
        layer.tone = dsp::clamp01(layer.tone + (m.kit.tone - 0.5f) * 0.6f + (t.tone - 0.5f));
        layer.drive = d.drive;
        layer.pan = d.pan;
        layer.gain *= std::pow(2.0f * dsp::clamp01(t.layerLevel), 1.5f) * velLevel;
        m.layers[voice].trigger(layer, vel, m.character.alive, shape);
    }
    if (t.body > 0.0f)
    {
        // Tonal drums ring at their own pitch; noise drums get a mid-range shell.
        const bool tonal = m.drums[voice].tonal() && d.hz > 20.0f;
        const float base = tonal ? d.hz : kBodyBaseHz[voice] * std::exp2(tune / 12.0f);
        m.drumBodyDrive[voice] = tonal ? 1.0f : 3.0f;
        m.drumBody[voice].strike(base * std::exp2(t.bodyTune / 12.0f), dsp::macroLog(t.bodyDecay, 0.04f, 0.3f, 2.5f), t.bodyType,
                                 m.character.alive, ++m.bodyStrikes);
        m.drumBodyRing[voice] = 4.0f * m.sampleRate; // keep it running while it can still ring
    }
    // The other bodies ring along a little (a snare buzzing to the kick): keep them running.
    for (int v = 0; v < kNumDrumVoices; ++v)
        if (v != voice && m.kit.voice[static_cast<size_t>(v)].body > 0.0f)
            m.drumBodyRing[v] = std::max(m.drumBodyRing[v], 1.5f * m.sampleRate);
}

void SoundEngine::noteOn(int synth, int id, float pitch, float velocity)
{
    if (synth >= 0 && synth < kNumSynths)
    {
        impl_->synths[synth].noteOn(id, pitch, velocity);
        const RingsParams& r = impl_->ringsParams;
        if (r.on && r.source == synth)
            impl_->rings.strum(pitch + 12.0f * static_cast<float>(r.octave));
    }
}

void SoundEngine::setMix(const MixParams& params)
{
    MixParams x = params;
    for (float* v : { &x.beadsToReverb, &x.delayLevel, &x.delayToReverb, &x.delayToBeads, &x.reverbLevel })
        *v = dsp::clamp01(finite(*v, 0.0f));
    for (float& y : x.space)
        y = dsp::clamp01(finite(y, 0.0f));
    x.spaceDepthDb = std::clamp(finite(x.spaceDepthDb, 12.0f), 0.0f, 24.0f);
    x.spaceTime = dsp::clamp01(finite(x.spaceTime, kSpaceDefaultTime));
    impl_->mix = x;
    impl_->space.setParams(x.space, x.spaceDepthDb, x.spaceTime);
}

void SoundEngine::setRings(const RingsParams& params)
{
    auto& m = *impl_;
    RingsParams r = params;
    for (float* v : { &r.structure, &r.brightness, &r.damping, &r.position, &r.level, &r.reverb, &r.delay, &r.beads })
        *v = dsp::clamp01(finite(*v, 0.0f));
    r.tonic = finite(r.tonic, 0.0f);
    r.source = std::clamp(r.source, 0, kNumSynths - 1);
    r.octave = std::clamp(r.octave, -2, 2);
    r.exciter = std::clamp(r.exciter, 0, 2);
    m.ringsParams = r;
    RingsSettings s;
    s.model = r.model;
    s.polyphony = r.polyphony;
    s.structure = r.structure;
    s.brightness = r.brightness;
    s.damping = r.damping;
    s.position = r.position;
    s.tonic = r.tonic;
    s.pluck = r.exciter != 1;
    m.rings.set(s);
}

void SoundEngine::noteOff(int synth, int id)
{
    if (synth >= 0 && synth < kNumSynths)
        impl_->synths[synth].noteOff(id);
}

void SoundEngine::allNotesOff()
{
    for (auto& s : impl_->synths)
        s.allNotesOff();
}

int SoundEngine::activeSynthVoices(int synth) const
{
    return synth >= 0 && synth < kNumSynths ? impl_->synths[synth].activeVoices() : 0;
}

bool SoundEngine::drumActive(int voice) const
{
    return voice >= 0 && voice < kNumDrumVoices && (impl_->drums[voice].active() || impl_->layers[voice].active());
}

float SoundEngine::spaceCutDb(int channel, int band) const
{
    if (channel < 0 || channel >= Space::kChannels || band < 0 || band >= Space::kBands)
        return 0.0f;
    return impl_->space.cutDb(channel, band);
}

float spaceReleaseSeconds(float time) { return Space::releaseSeconds(time); }

float SoundEngine::spaceBandHz(int band)
{
    return Space::bandHz(band);
}

void SoundEngine::render(float* left, float* right, int numSamples, float gain, const Stems* stems)
{
    // A stem sample: same gain and ceiling as the mix, without the glue compressor.
    auto toStem = [gain](float* const* out, int i, float l, float r) {
        l *= gain;
        r *= gain;
        if (!std::isfinite(l) || !std::isfinite(r))
            l = r = 0.0f;
        out[0][i] += dsp::outputClip(l) * 0.8f;
        out[1][i] += dsp::outputClip(r) * 0.8f;
    };
    const bool kitStem = stems != nullptr && stems->kit[0] != nullptr && stems->kit[1] != nullptr;
    bool drumStem[kNumDrumVoices] {};
    for (int v = 0; v < kNumDrumVoices; ++v)
        drumStem[v] = stems != nullptr && stems->drum[v][0] != nullptr && stems->drum[v][1] != nullptr;
    const bool fxStem = stems != nullptr && stems->fx[0] != nullptr && stems->fx[1] != nullptr;
    const bool beadsStem = stems != nullptr && stems->beads[0] != nullptr && stems->beads[1] != nullptr;
    const bool ringsStem = stems != nullptr && stems->rings[0] != nullptr && stems->rings[1] != nullptr;
    const bool delayStem = stems != nullptr && stems->delay[0] != nullptr && stems->delay[1] != nullptr;
    bool synthStem[kNumSynths] {};
    for (int s = 0; s < kNumSynths; ++s)
        synthStem[s] = stems != nullptr && stems->synth[s][0] != nullptr && stems->synth[s][1] != nullptr;

    auto& m = *impl_;
    bool poisoned = false;
    const KitPatch& patch = kitPatch(m.kit.kit);
    const float busDrive = patch.busDrive * (1.0f + 5.0f * dsp::clamp01(m.kit.drive));
    const float air = m.kit.tone > 0.5f ? (m.kit.tone - 0.5f) * 1.6f : 0.0f;
    const bool colour = patch.busLowpassHz < 19000.0f;
    // What a quiet drum gains through the kit bus (its drive's small-signal gain, the
    // kit's level): Space weighs each drum against the others as it finally sounds.
    const float busGain = (busDrive <= 1.0f ? 1.0f : busDrive / std::tanh(busDrive)) * patch.gain;

    for (int i = 0; i < numSamples; ++i)
    {
        m.space.beginSample();
        // Drums: each one in stereo (its voice and its sample), through its own Space
        // channel, then onto the kit bus.
        float kl = 0.0f, kr = 0.0f;
        float apartL = 0.0f, apartR = 0.0f; // drums that only play on their own outputs
        float dry[kNumDrumVoices] {};
        float drumL[kNumDrumVoices] {}, drumR[kNumDrumVoices] {};
        bool sounding[kNumDrumVoices] {};
        float kitSum = 0.0f;
        bool struck[kNumDrumVoices] {};
        for (int v = 0; v < kNumDrumVoices; ++v)
        {
            if (m.drums[v].active())
            {
                dry[v] = m.drums[v].tick();
                struck[v] = true;
            }
            if (m.layers[v].active())
            {
                dry[v] += m.layers[v].tick();
                struck[v] = true;
            }
            kitSum += dry[v];
        }
        for (int v = 0; v < kNumDrumVoices; ++v)
        {
            const float amount = m.kit.voice[static_cast<size_t>(v)].body;
            const bool ringing = amount > 0.0f && m.drumBodyRing[v] > 0.0f;
            if (!struck[v] && !ringing)
                continue;
            float s = dry[v];
            if (ringing)
            {
                m.drumBodyRing[v] -= 1.0f;
                // Its own hit, and a little of the rest of the kit (sympathetic resonance).
                const float excite = (s + kBodyCoupling * (kitSum - s)) * m.drumBodyDrive[v];
                s = s * (1.0f - 0.35f * amount) + m.drumBody[v].process(excite) * amount * kBodyLevel;
            }
            s *= m.kit.level[static_cast<size_t>(v)];
            const float pan = m.drums[v].pan();
            drumL[v] = s * (1.0f - pan);
            drumR[v] = s * (1.0f + pan);
            sounding[v] = true;
        }
        for (int v = 0; v < kNumDrumVoices; ++v)
        {
            auto& player = m.players[v];
            if (!player.active)
                continue;
            const auto& data = *player.data;
            const auto index = static_cast<size_t>(player.position);
            if (index + 1 >= data.left.size() || player.fade < 1.0e-4f)
            {
                player.active = false;
                continue;
            }
            const float frac = static_cast<float>(player.position - static_cast<double>(index));
            const float g = player.gain * player.fade * m.kit.level[static_cast<size_t>(v)];
            drumL[v] += (data.left[index] + (data.left[index + 1] - data.left[index]) * frac) * g;
            drumR[v] += (data.right[index] + (data.right[index + 1] - data.right[index]) * frac) * g;
            sounding[v] = true;
            player.position += player.increment;
            player.fade *= player.choked ? m.chokeCoef : player.fadeCoef;
        }
        for (int v = 0; v < kNumDrumVoices; ++v)
            if (sounding[v])
            {
                m.space.process(kSpaceDrum0 + v, drumL[v], drumR[v], busGain);
                if (drumStem[v])
                {
                    toStem(stems->drum[v], i, drumL[v] * patch.gain, drumR[v] * patch.gain);
                    if (!kitStem) // it has left the kit, but still feeds the effects
                    {
                        apartL += drumL[v] * patch.gain;
                        apartR += drumR[v] * patch.gain;
                        continue;
                    }
                }
                kl += drumL[v];
                kr += drumR[v];
            }
        // Kit bus: colour (lo-fi), tone, drive.
        if (colour)
        {
            kl = m.busColourL.lowpass(kl);
            kr = m.busColourR.lowpass(kr);
        }
        if (patch.crush > 1)
        {
            if (m.crushCount++ % patch.crush == 0)
            {
                m.crushL = std::round(kl * 2048.0f) / 2048.0f;
                m.crushR = std::round(kr * 2048.0f) / 2048.0f;
            }
            kl = m.crushL;
            kr = m.crushR;
        }
        kl = m.busToneL.lowpass(kl);
        kr = m.busToneR.lowpass(kr);
        if (air > 0.0f)
        {
            kl += m.busAirL.highpass(kl) * air;
            kr += m.busAirR.highpass(kr) * air;
        }
        kl = dsp::drive(kl, busDrive) * patch.gain;
        kr = dsp::drive(kr, busDrive) * patch.gain;
        if (m.crusher[0].on())
            m.crusher[0].process(kl, kr);
        if (m.overdrive[0].on())
            m.overdrive[0].process(kl, kr);

        auto glide = [&m](float& value, float target) { value += (target - value) * m.sendCoef; };
        glide(m.revSend[0], m.kit.reverbSend);
        glide(m.dlySend[0], m.kit.delaySend);
        const float drumsMono = (kl + kr + apartL + apartR) * 0.5f;
        float revIn = drumsMono * m.revSend[0];
        float dlyIn = drumsMono * m.dlySend[0];
        float l = kl, r = kr;
        if (kitStem)
        {
            toStem(stems->kit, i, kl, kr);
            l = r = 0.0f;
        }

        m.duckEnv *= m.duckRelease;
        // Faders and mutes glide, so nothing clicks.
        const MixParams& mix = m.mix;
        float beadsInL = 0.0f, beadsInR = 0.0f;
        // Synths, each through its inserts (body, ensemble, tremolo, grit), then its fader.
        for (int s = 0; s < kNumSynths; ++s)
        {
            const float duckTarget = 1.0f - dsp::clamp01(m.synthParams[s].duck) * m.duckEnv;
            m.duckGain[s] += (duckTarget - m.duckGain[s]) * m.duckAttack;
            glide(m.revSend[1 + s], m.synthParams[s].reverbSend);
            glide(m.dlySend[1 + s], m.synthParams[s].delaySend);
            glide(m.synthOpen[s], mix.synthMute[static_cast<size_t>(s)] ? 0.0f : 1.0f);
            float y = m.synths[s].tick() * m.duckGain[s];
            if (const float bodyAmount = m.synthParams[s].body; bodyAmount > 0.0f)
            {
                // Each material at about the same loudness.
                static const float trim[DrumBody::Count] = { 0.85f, 1.25f, 0.8f, 0.6f, 0.85f, 0.95f };
                y = y * (1.0f - 0.3f * bodyAmount) + m.synthBody[s].process(y) * bodyAmount * kSynthBodyLevel * trim[m.synthBodyType[s] < 0 ? 4 : m.synthBodyType[s]];
            }
            const float amount = m.synths[s].chorus();
            if (amount > 0.0f && !m.chorusOn[s])
                m.chorus[s].reset(); // back to an ensemble sound: no stale audio from before
            m.chorusOn[s] = amount > 0.0f;
            if (y == 0.0f && amount <= 0.0f)
                continue;
            float yl = y, yr = y;
            if (amount > 0.0f)
                m.chorus[s].process(y, amount, yl, yr, m.synths[s].chorusMode()); // keeps running so its line never holds stale audio
            if (const auto& sp = m.synths[s].patch(); sp.tremolo > 0.0f)
            {
                float& phase = m.tremoloPhase[s];
                phase += sp.tremoloHz / m.sampleRate;
                phase -= std::floor(phase);
                const float lfo = sp.tremolo * std::sin(dsp::kTwoPi * phase);
                yl *= 1.0f + lfo;
                yr *= sp.tremoloPan ? 1.0f - lfo : 1.0f + lfo;
            }
            if (m.crusher[1 + s].on())
                m.crusher[1 + s].process(yl, yr);
            if (m.overdrive[1 + s].on())
                m.overdrive[1 + s].process(yl, yr);
            // Headroom against the drums: at the same fader a bass line sits level with
            // the kit's kick, and the chords (several voices summing) a few LU under it.
            static constexpr float kPartTrim[kNumSynths] = { 0.45f, 0.45f, 0.45f, 0.3f };
            yl *= kPartTrim[s];
            yr *= kPartTrim[s];
            // Pre-fader: Beads hears the part even when its fader is down or it is muted.
            const float fader = m.synths[s].level();
            const float post = fader * m.synthOpen[s];
            const float beadsTap = mix.beadsPre[static_cast<size_t>(s)] ? fader : post;
            beadsInL += yl * beadsTap * m.beadsParams.send[static_cast<size_t>(s)];
            beadsInR += yr * beadsTap * m.beadsParams.send[static_cast<size_t>(s)];
            yl *= post;
            yr *= post;
            if (post <= 0.0f)
                continue;
            m.space.process(kSpaceSynth0 + s, yl, yr);
            if (synthStem[s])
                toStem(stems->synth[s], i, yl, yr);
            else
            {
                // Basses and leads stay put; everything else moves a little in the stereo field.
                const float pan = kSynthPan[s] + (m.synths[s].patch().mono ? 0.0f : 0.14f * m.character.alive * m.panDrift[s].tick());
                l += yl * (1.0f - pan);
                r += yr * (1.0f + pan);
            }
            revIn += (yl + yr) * 0.5f * m.revSend[1 + s];
            dlyIn += (yl + yr) * 0.5f * m.dlySend[1 + s];
        }

        // Rings: strummed by its part's notes (see noteOn), maybe excited by the drums.
        m.ringsLevel += ((m.ringsParams.on ? m.ringsParams.level : 0.0f) - m.ringsLevel) * m.sendCoef;
        glide(m.ringsOpen, mix.ringsMute ? 0.0f : 1.0f);
        if (m.ringsParams.on || m.ringsLevel > 1e-4f)
        {
            const float drive = m.ringsParams.exciter != 0 ? drumsMono : 0.0f;
            if (!m.rings.idle() || std::abs(drive) > 1e-6f)
            {
                float gl = 0.0f, gr = 0.0f;
                m.rings.process(drive, gl, gr);
                const float post = m.ringsLevel * m.ringsOpen;
                const float beadsTap = (mix.ringsBeadsPre ? (m.ringsParams.on ? 1.0f : 0.0f) : post) * m.ringsParams.beads;
                beadsInL += gl * beadsTap;
                beadsInR += gr * beadsTap;
                gl *= post;
                gr *= post;
                m.space.process(kSpaceRings, gl, gr);
                revIn += (gl + gr) * 0.5f * m.ringsParams.reverb;
                dlyIn += (gl + gr) * 0.5f * m.ringsParams.delay;
                if (ringsStem)
                    toStem(stems->rings, i, gl, gr);
                else
                {
                    l += gl;
                    r += gr;
                }
            }
        }

        // Delay: its own return, which can feed Beads and the reverb.
        glide(m.delayOut, mix.delayMute ? 0.0f : mix.delayLevel);
        float dl = 0.0f, dr = 0.0f;
        m.delay.process(dlyIn, dl, dr);
        dl *= m.delayOut;
        dr *= m.delayOut;
        m.space.process(kSpaceDelay, dl, dr);
        beadsInL += dl * mix.delayToBeads;
        beadsInR += dr * mix.delayToBeads;
        revIn += (dl + dr) * 0.5f * mix.delayToReverb;

        // Beads: what is sent to it, its grains back into the mix and to the reverb.
        m.beadsLevel += (m.beadsParams.level - m.beadsLevel) * m.sendCoef;
        m.beadsReverb += (m.beadsParams.reverb - m.beadsReverb) * m.sendCoef;
        glide(m.beadsOpen, mix.beadsMute ? 0.0f : 1.0f);
        float bl = 0.0f, br = 0.0f;
        if (m.beadsLevel > 1e-4f || m.beadsParams.level > 0.0f)
        {
            m.beads.process(beadsInL, beadsInR, bl, br);
            // Beads' own reverb, with the module's curves: more Reverb is both more of it and longer.
            const float amount = m.beadsReverb;
            const bool caveman = m.beadsParams.quality != 0;
            m.beadsVerb.setMix(amount * amount * 0.9f);
            m.beadsVerb.setTime(caveman ? 0.45f + 0.5f * amount * amount * amount : 0.3f + 0.6f * amount * amount * amount);
            m.beadsVerb.setLowpass(caveman ? 0.4f : 0.6f); // as the module's code: every medium but Digital at 0.4
            m.beadsVerb.setMedium(m.beadsParams.quality);
            m.beadsVerb.process(bl, br);
            bl *= m.beadsLevel * 1.5f * m.beadsOpen;
            br *= m.beadsLevel * 1.5f * m.beadsOpen;
            m.space.process(kSpaceBeads, bl, br);
            revIn += (bl + br) * 0.5f * mix.beadsToReverb;
        }

        // Reverb, last: everything may have sent to it.
        glide(m.reverbOut, mix.reverbMute ? 0.0f : mix.reverbLevel);
        float rl = 0.0f, rr = 0.0f;
        rl = rr = (revIn + m.shimmerFeed) * 0.5f;
        m.vastVerb.process(rl, rr);
        m.shimmerFeed = m.fx.shimmer > 0.0f ? dsp::fastTanh(m.shimmer.process((rl + rr) * 0.5f) * 2.5f) * 0.8f * m.fx.shimmer : 0.0f;
        rl *= m.reverbOut;
        rr *= m.reverbOut;
        m.space.process(kSpaceReverb, rl, rr);
        if (beadsStem)
        {
            toStem(stems->beads, i, bl, br);
            bl = br = 0.0f;
        }
        if (delayStem)
        {
            toStem(stems->delay, i, dl, dr);
            dl = dr = 0.0f;
        }
        if (fxStem)
            toStem(stems->fx, i, dl + rl + bl, dr + rr + br);
        else
        {
            l += dl + rl + bl;
            r += dr + rr + br;
        }

        m.tape.process(l, r);
        l *= gain;
        r *= gain;
        if (!std::isfinite(l) || !std::isfinite(r)) // last line of defence: never output NaN,
        {                                            // and start clean rather than stay poisoned
            l = r = 0.0f;
            poisoned = true;
        }
        m.glue.process(l, r);
        left[i] += dsp::outputClip(l) * 0.8f;
        right[i] += dsp::outputClip(r) * 0.8f;
    }
    if (poisoned)
        reset();
}

} // namespace gristo::sound
