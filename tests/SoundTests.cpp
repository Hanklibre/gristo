#include "TestFramework.h"

#include "gristo/sound/Sound.h"
#include "../sound/src/Dsp.h"
#include "../sound/src/Synth.h"
#include "../sound/src/Fx.h"
#include "../sound/src/Drums.h"
#include "../sound/src/Space.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace gristo::sound;

namespace {

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846; // M_PI isn't standard (MSVC lacks it)

struct Rendered
{
    std::vector<float> left, right;
    bool finite = true;
    float peak = 0.0f;
    float rms(size_t from, size_t to) const
    {
        double sum = 0.0;
        to = std::min(to, left.size());
        for (size_t i = from; i < to; ++i)
            sum += static_cast<double>(left[i]) * left[i] + static_cast<double>(right[i]) * right[i];
        return to > from ? static_cast<float>(std::sqrt(sum / (2.0 * static_cast<double>(to - from)))) : 0.0f;
    }
};

void renderInto(SoundEngine& engine, Rendered& out, double seconds)
{
    const auto n = static_cast<size_t>(seconds * kRate);
    std::vector<float> l(n, 0.0f), r(n, 0.0f);
    for (size_t pos = 0; pos < n; pos += 256)
    {
        const int block = static_cast<int>(std::min<size_t>(256, n - pos));
        engine.render(l.data() + pos, r.data() + pos, block, 1.0f);
    }
    for (size_t i = 0; i < n; ++i)
    {
        out.finite = out.finite && std::isfinite(l[i]) && std::isfinite(r[i]);
        out.peak = std::max({ out.peak, std::abs(l[i]), std::abs(r[i]) });
    }
    out.left.insert(out.left.end(), l.begin(), l.end());
    out.right.insert(out.right.end(), r.begin(), r.end());
}

SoundEngine& dryEngine(SoundEngine& e)
{
    e.prepare(kRate);
    FxParams fx;
    e.setFx(fx);
    return e;
}

int zeroCrossings(const std::vector<float>& x, size_t from, size_t to)
{
    int n = 0;
    for (size_t i = from + 1; i < std::min(to, x.size()); ++i)
        n += (x[i - 1] < 0.0f) != (x[i] < 0.0f) ? 1 : 0;
    return n;
}

// The loudest 400 ms, K-weighted (ITU BS.1770 at 48 kHz), in LUFS.
double momentaryLoudness(const Rendered& out)
{
    struct Biquad
    {
        double b0, b1, b2, a1, a2, z1 = 0.0, z2 = 0.0;
        double tick(double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    Biquad shelf[2] { { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 },
                      { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 } };
    Biquad hp[2] { { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 }, { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 } };
    std::vector<double> sum(out.left.size() + 1, 0.0);
    for (size_t i = 0; i < out.left.size(); ++i)
    {
        const double l = hp[0].tick(shelf[0].tick(out.left[i])), r = hp[1].tick(shelf[1].tick(out.right[i]));
        sum[i + 1] = sum[i] + l * l + r * r;
    }
    const size_t window = static_cast<size_t>(0.4 * kRate), hop = static_cast<size_t>(0.01 * kRate);
    double best = 1e-12;
    for (size_t from = 0; from + window < sum.size(); from += hop)
        best = std::max(best, (sum[from + window] - sum[from]) / static_cast<double>(window));
    return -0.691 + 10.0 * std::log10(best);
}

} // namespace

TEST("sound: every drum of every kit sounds, stays finite and dies away")
{
    for (int k = 0; k < static_cast<int>(Kit::Count); ++k)
        for (int v = 0; v < kNumDrumVoices; ++v)
        {
            SoundEngine e;
            dryEngine(e);
            KitParams kit;
            kit.kit = static_cast<Kit>(k);
            kit.reverbSend = 0.0f;
            e.setKit(kit);
            e.triggerDrum(v, 1.0f);
            Rendered out;
            renderInto(e, out, 6.0);
            CHECK_MSG(out.finite, kitName(kit.kit) << " voice " << v << " not finite");
            CHECK_MSG(out.peak > 0.02f, kitName(kit.kit) << " voice " << v << " too quiet: " << out.peak);
            CHECK_MSG(out.rms(static_cast<size_t>(5.5 * kRate), out.left.size()) < 1e-4f,
                      kitName(kit.kit) << " voice " << v << " still ringing");
            CHECK(!e.drumActive(v));
        }
}

TEST("sound: kit Tune raises the kick's pitch, Decay lengthens it")
{
    auto kickCrossings = [](float tune, float decay, float& tail) {
        SoundEngine e;
        dryEngine(e);
        KitParams kit;
        kit.kit = Kit::Eight08;
        kit.tune = tune;
        kit.decay = decay;
        kit.reverbSend = 0.0f;
        e.setKit(kit);
        e.triggerDrum(0, 1.0f);
        Rendered out;
        renderInto(e, out, 1.0);
        tail = out.rms(static_cast<size_t>(0.4 * kRate), static_cast<size_t>(0.6 * kRate));
        return zeroCrossings(out.left, static_cast<size_t>(0.1 * kRate), static_cast<size_t>(0.3 * kRate));
    };
    float tailShort = 0.0f, tailLong = 0.0f, tailMid = 0.0f;
    const int low = kickCrossings(0.0f, 0.5f, tailMid);
    const int high = kickCrossings(12.0f, 0.5f, tailMid);
    CHECK_MSG(high > low * 3 / 2, "tune +12: " << high << " vs " << low);
    kickCrossings(0.0f, 0.1f, tailShort);
    kickCrossings(0.0f, 0.9f, tailLong);
    CHECK(tailLong > tailShort * 2.0f);
}

TEST("sound: the closed hat chokes the open hat")
{
    auto openHatTail = [](bool choke) {
        SoundEngine e;
        dryEngine(e);
        KitParams kit;
        kit.kit = Kit::Eight08;
        kit.reverbSend = 0.0f;
        kit.level[2] = 0.0f; // mute the closed hat itself, only its choke matters
        e.setKit(kit);
        e.triggerDrum(3, 1.0f);
        Rendered out;
        renderInto(e, out, 0.05);
        if (choke)
            e.triggerDrum(2, 1.0f);
        renderInto(e, out, 0.25);
        return out.rms(static_cast<size_t>(0.15 * kRate), static_cast<size_t>(0.3 * kRate));
    };
    CHECK(openHatTail(true) < openHatTail(false) * 0.05f);
}

TEST("sound: every synth sound plays, releases and goes quiet")
{
    for (int s = 0; s < static_cast<int>(SynthSound::Count); ++s)
    {
        SoundEngine e;
        dryEngine(e);
        SynthParams p;
        p.sound = static_cast<SynthSound>(s);
        p.reverbSend = 0.0f;
        e.setSynth(0, p);
        e.noteOn(0, 48, 48.0f, 0.9f);
        Rendered out;
        renderInto(e, out, 1.5);
        e.noteOff(0, 48);
        renderInto(e, out, 8.0);
        const char* name = synthSoundName(p.sound);
        CHECK_MSG(out.finite, name << " not finite");
        CHECK_MSG(out.peak > 0.02f, name << " too quiet: " << out.peak);
        CHECK_MSG(out.rms(static_cast<size_t>(9.0 * kRate), out.left.size()) < 1e-4f, name << " still sounding");
        CHECK_MSG(e.activeSynthVoices(0) == 0, name << " voices left active");
    }
}

TEST("sound: overlapping notes glide in one voice; separate notes let the tail ring")
{
    SoundEngine e;
    dryEngine(e);
    SynthParams p;
    p.sound = SynthSound::WarmPad;
    e.setSynth(0, p);

    // Slide: the second note starts before the first ends -> legato, one voice.
    e.noteOn(0, 48, 48.0f, 0.8f);
    Rendered out;
    renderInto(e, out, 0.3);
    e.noteOn(0, 55, 55.0f, 0.8f);
    e.noteOff(0, 48);
    renderInto(e, out, 0.1);
    CHECK(e.activeSynthVoices(0) == 1);

    // Separate notes: the first is released, its tail rings under the next.
    e.noteOff(0, 55);
    e.noteOn(0, 60, 60.0f, 0.8f);
    renderInto(e, out, 0.1);
    CHECK(e.activeSynthVoices(0) == 2);
    e.allNotesOff();
    renderInto(e, out, 12.0);
    CHECK(e.activeSynthVoices(0) == 0);
}

TEST("sound: the chord synth is polyphonic")
{
    SoundEngine e;
    dryEngine(e);
    SynthParams p;
    p.sound = SynthSound::EPiano;
    e.setSynth(kChordSynth, p);
    for (int n : { 48, 52, 55, 59 })
        e.noteOn(kChordSynth, n, static_cast<float>(n), 0.7f);
    Rendered out;
    renderInto(e, out, 0.2);
    CHECK(e.activeSynthVoices(kChordSynth) == 4);
    for (int n : { 48, 52, 55, 59 })
        e.noteOff(kChordSynth, n);
    renderInto(e, out, 6.0);
    CHECK(e.activeSynthVoices(kChordSynth) == 0);
    CHECK(out.finite);
}

TEST("sound: Cutoff and its modulation brighten the synth")
{
    auto brightness = [](float cutoff, float mod) {
        SoundEngine e;
        dryEngine(e);
        SynthParams p;
        p.sound = SynthSound::ReeseBass;
        p.cutoff = cutoff;
        p.cutoffMod = mod;
        p.reverbSend = 0.0f;
        e.setSynth(0, p);
        e.noteOn(0, 40, 40.0f, 0.8f);
        Rendered out;
        renderInto(e, out, 0.5);
        // Brightness proxy: how much the signal changes per sample.
        double diff = 0.0, level = 0.0;
        for (size_t i = 1; i < out.left.size(); ++i)
        {
            diff += std::abs(out.left[i] - out.left[i - 1]);
            level += std::abs(out.left[i]);
        }
        return diff / std::max(level, 1e-9);
    };
    CHECK(brightness(0.8f, 0.0f) > brightness(0.3f, 0.0f) * 1.5);
    CHECK(brightness(0.3f, 0.5f) > brightness(0.3f, 0.0f) * 1.5);
}

TEST("sound: reverb and delay at maximum stay stable and decay")
{
    SoundEngine e;
    e.prepare(kRate);
    FxParams fx;
    fx.reverbSize = 1.0f;
    fx.delayFeedback = 0.9f;
    fx.delayBeats = 0.25f;
    fx.bpm = 140.0;
    e.setFx(fx);
    KitParams kit;
    kit.kit = Kit::Trap;
    kit.reverbSend = 1.0f;
    kit.delaySend = 1.0f;
    e.setKit(kit);
    for (int v = 0; v < kNumDrumVoices; ++v)
        e.triggerDrum(v, 1.0f);
    Rendered out;
    renderInto(e, out, 40.0);
    CHECK(out.finite);
    CHECK(out.peak <= 0.81f); // soft-clipped output
    CHECK(out.rms(static_cast<size_t>(1.0 * kRate), static_cast<size_t>(2.0 * kRate)) > 1e-3f); // tails audible
    CHECK(out.rms(static_cast<size_t>(38.0 * kRate), out.left.size()) < 1e-4f);
}

TEST("sound: names cover every kit and synth sound")
{
    for (int k = 0; k < static_cast<int>(Kit::Count); ++k)
        CHECK(std::string(kitName(static_cast<Kit>(k))).size() > 1);
    for (int s = 0; s < static_cast<int>(SynthSound::Count); ++s)
    {
        CHECK(std::string(synthSoundName(static_cast<SynthSound>(s))).size() > 1);
        CHECK(std::string(synthCategoryName(static_cast<SynthSound>(s))).size() > 1);
    }
}

TEST("sound: ensemble sounds are stereo, basses stay mono")
{
    auto width = [](SynthSound sound) {
        SoundEngine e;
        dryEngine(e);
        SynthParams p;
        p.sound = sound;
        p.reverbSend = 0.0f;
        e.setSynth(kChordSynth, p); // the centre-panned synth
        e.noteOn(kChordSynth, 60, 60.0f, 0.8f);
        Rendered out;
        renderInto(e, out, 1.0);
        double diff = 0.0, sum = 0.0;
        for (size_t i = 0; i < out.left.size(); ++i)
        {
            diff += std::abs(out.left[i] - out.right[i]);
            sum += std::abs(out.left[i]) + std::abs(out.right[i]);
        }
        return diff / std::max(sum, 1e-9);
    };
    CHECK(width(SynthSound::PolyStrings) > 0.05);
    CHECK(width(SynthSound::SubBass) < 1e-6);
}

TEST("sound: a level jump glides instead of clicking")
{
    SoundEngine e;
    dryEngine(e);
    SynthParams p;
    p.sound = SynthSound::SubBass;
    p.reverbSend = 0.0f;
    p.level = 0.1f;
    e.setSynth(kChordSynth, p);
    e.noteOn(kChordSynth, 45, 45.0f, 0.9f);
    Rendered out;
    renderInto(e, out, 0.5);
    p.level = 1.0f;
    e.setSynth(kChordSynth, p);
    Rendered after;
    renderInto(e, after, 0.002); // 2 ms: still on the way up
    renderInto(e, after, 0.3);
    const size_t twoMs = static_cast<size_t>(0.002 * kRate);
    CHECK(after.rms(0, twoMs) < after.rms(static_cast<size_t>(0.2 * kRate), after.left.size()) * 0.6f);
}

TEST("sound: harder drum hits are brighter, not only louder")
{
    auto brightness = [](float velocity) {
        SoundEngine e;
        dryEngine(e);
        KitParams kit;
        kit.kit = Kit::Eight08;
        kit.reverbSend = 0.0f;
        e.setKit(kit);
        e.triggerDrum(1, velocity); // snare
        Rendered out;
        renderInto(e, out, 0.2);
        double diff = 0.0, level = 0.0;
        for (size_t i = 1; i < out.left.size(); ++i)
        {
            diff += std::abs(out.left[i] - out.left[i - 1]);
            level += std::abs(out.left[i]);
        }
        return diff / std::max(level, 1e-9);
    };
    CHECK(brightness(1.0f) > brightness(0.3f) * 1.1);
}

TEST("sound: the ladder stays stable and bounded at full resonance")
{
    for (float cutoff : { 0.0f, 0.3f, 0.7f, 1.0f })
    {
        SoundEngine e;
        dryEngine(e);
        SynthParams p;
        p.sound = SynthSound::AcidBass;
        p.resonance = 1.0f;
        p.cutoff = cutoff;
        p.envAmount = 1.0f;
        p.reverbSend = 0.0f;
        p.level = 1.0f;
        e.setSynth(0, p);
        for (int n : { 24, 36, 48, 72 })
            e.noteOn(0, n, static_cast<float>(n), 1.0f);
        Rendered out;
        renderInto(e, out, 2.0);
        CHECK(out.finite);
        CHECK(out.peak <= 0.81f);
    }
}

TEST("sound: monophonic sounds reuse their voice; poly ones let tails ring")
{
    auto voicesAfterTwoNotes = [](SynthSound sound) {
        SoundEngine e;
        dryEngine(e);
        SynthParams p;
        p.sound = sound;
        e.setSynth(0, p);
        e.noteOn(0, 48, 48.0f, 0.8f);
        Rendered out;
        renderInto(e, out, 0.2);
        e.noteOff(0, 48);
        renderInto(e, out, 0.005); // the first note is still ringing out
        e.noteOn(0, 50, 50.0f, 0.8f);
        renderInto(e, out, 0.01);
        return e.activeSynthVoices(0);
    };
    CHECK(voicesAfterTwoNotes(SynthSound::AcidBass) == 1);
    CHECK(voicesAfterTwoNotes(SynthSound::Pluck) == 2);
}

TEST("sound: hard sync is band-limited (little energy between the harmonics)")
{
    // Energy away from the harmonics of a high sync-lead note: aliasing.
    SoundEngine e;
    dryEngine(e);
    SynthParams p;
    p.sound = SynthSound::SyncLead;
    p.cutoff = 1.0f;
    p.envAmount = 0.0f;
    p.reverbSend = 0.0f;
    e.setSynth(kChordSynth, p);
    const int note = 84;
    e.noteOn(kChordSynth, note, static_cast<float>(note), 1.0f);
    Rendered out;
    renderInto(e, out, 0.6);
    const size_t n = 8192, start = static_cast<size_t>(0.3 * kRate);
    const double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0);
    double harmonic = 0.0, other = 0.0;
    for (size_t k = 8; k < n / 2; k += 3) // a DFT at every third bin is plenty
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(n));
            const double a = 2.0 * kPi * static_cast<double>(k * i) / static_cast<double>(n);
            re += out.left[start + i] * w * std::cos(a);
            im -= out.left[start + i] * w * std::sin(a);
        }
        const double f = static_cast<double>(k) * kRate / static_cast<double>(n);
        const double h = f / f0;
        const bool nearHarmonic = std::abs(h - std::round(h)) * f0 < std::max(3.0 * kRate / static_cast<double>(n), 0.015 * f0);
        (nearHarmonic ? harmonic : other) += re * re + im * im;
    }
    const double inharmonicDb = 10.0 * std::log10(other / (harmonic + other));
    CHECK_MSG(inharmonicDb < -25.0, "inharmonic energy " << inharmonicDb << " dB");
}

TEST("sound: non-finite settings never reach the output")
{
    SoundEngine e;
    e.prepare(kRate);
    FxParams fx;
    fx.reverbSize = std::numeric_limits<float>::quiet_NaN();
    fx.delayFeedback = std::numeric_limits<float>::infinity();
    e.setFx(fx);
    KitParams kit;
    kit.tone = std::numeric_limits<float>::quiet_NaN();
    kit.reverbSend = 1.0f;
    e.setKit(kit);
    SynthParams p;
    p.cutoff = std::numeric_limits<float>::quiet_NaN();
    p.level = std::numeric_limits<float>::infinity();
    p.reverbSend = 1.0f;
    e.setSynth(0, p);
    e.triggerDrum(0, 1.0f);
    e.noteOn(0, 48, 48.0f, 1.0f);
    Rendered out;
    renderInto(e, out, 1.0);
    CHECK(out.finite);
    CHECK(out.peak > 0.01f); // and it still plays
}

TEST("sound: stems take their part out of the mix")
{
    auto render = [](bool separate, std::vector<float>& mix, std::vector<float>& kit, std::vector<float>& synth) {
        SoundEngine e;
        dryEngine(e);
        SynthParams p;
        p.sound = SynthSound::SubBass;
        p.reverbSend = 0.0f;
        e.setSynth(0, p);
        KitParams k;
        k.reverbSend = 0.0f;
        e.setKit(k);
        e.triggerDrum(0, 1.0f);
        e.noteOn(0, 40, 40.0f, 0.9f);
        const int n = 4800;
        std::vector<float> r(n), kr(n), sr(n);
        mix.assign(n, 0.0f);
        kit.assign(n, 0.0f);
        synth.assign(n, 0.0f);
        Stems stems;
        stems.kit[0] = kit.data();
        stems.kit[1] = kr.data();
        stems.synth[0][0] = synth.data();
        stems.synth[0][1] = sr.data();
        e.render(mix.data(), r.data(), n, 1.0f, separate ? &stems : nullptr);
    };
    auto peak = [](const std::vector<float>& x) {
        float m = 0.0f;
        for (float v : x)
            m = std::max(m, std::abs(v));
        return m;
    };
    std::vector<float> mix, kit, synth;
    render(false, mix, kit, synth);
    CHECK(peak(mix) > 0.1f && peak(kit) == 0.0f && peak(synth) == 0.0f);
    render(true, mix, kit, synth);
    CHECK(peak(mix) < 1.0e-4f); // nothing else is playing
    CHECK(peak(kit) > 0.1f && peak(synth) > 0.1f);
}

TEST("sound: a drum's own output is clean, and leaves the mix when the kit has none")
{
    const int n = 9600;
    struct Out
    {
        std::vector<float> l, r;
        float peak() const
        {
            float m = 0.0f;
            for (float v : l)
                m = std::max(m, std::abs(v));
            return m;
        }
    };
    auto render = [n](std::vector<int> hits, float dirt, bool kitOut, std::vector<int> outputs, Out& mix, Out& kit, Out (&drums)[kNumDrumVoices]) {
        SoundEngine e;
        dryEngine(e);
        KitParams k;
        k.reverbSend = 0.0f;
        k.drive = dirt;
        e.setKit(k);
        CharacterParams c;
        c.grit = Grit::Crunch;
        c.dirt = dirt;
        e.setCharacter(c);
        Stems stems;
        auto connect = [n](Out& out, float** pair, bool on) {
            out.l.assign(static_cast<size_t>(n), 0.0f);
            out.r = out.l;
            pair[0] = on ? out.l.data() : nullptr;
            pair[1] = on ? out.r.data() : nullptr;
        };
        float* unused[2];
        connect(mix, unused, false);
        connect(kit, stems.kit, kitOut);
        for (int v = 0; v < kNumDrumVoices; ++v)
            connect(drums[v], stems.drum[v], std::find(outputs.begin(), outputs.end(), v) != outputs.end());
        for (int v : hits)
            e.triggerDrum(v, 1.0f);
        e.render(mix.l.data(), mix.r.data(), n, 1.0f, &stems);
    };
    Out mix, kit, drums[kNumDrumVoices];
    render({ 1 }, 0.0f, true, { 0, 1 }, mix, kit, drums);
    const auto cleanSnare = drums[1].l, cleanKit = kit.l;
    CHECK(drums[0].peak() == 0.0f && drums[1].peak() > 0.05f && mix.peak() < 1.0e-4f);
    render({ 1 }, 0.8f, true, { 0, 1 }, mix, kit, drums);
    CHECK(kit.l != cleanKit);         // the kit's own output takes the drive and dirt,
    CHECK(drums[1].l == cleanSnare); // the drum's doesn't
    CHECK(mix.peak() < 1.0e-4f);

    // No kit output: the kick goes to its own, the snare stays in the mix.
    render({ 0 }, 0.0f, false, { 0 }, mix, kit, drums);
    CHECK(drums[0].peak() > 0.05f && mix.peak() < 1.0e-4f);
    render({ 1 }, 0.0f, false, { 0 }, mix, kit, drums);
    CHECK(drums[0].peak() == 0.0f && mix.peak() > 0.05f);
}

TEST("sound: Duck makes the kick push a synth down, and it comes back")
{
    auto levels = [](float duck) {
        SoundEngine e;
        dryEngine(e);
        SynthParams p;
        p.sound = SynthSound::Organ;
        p.reverbSend = 0.0f;
        p.duck = duck;
        e.setSynth(kChordSynth, p);
        KitParams kit;
        kit.level[0] = 0.0f; // the kick itself is silent here: only its ducking counts
        kit.reverbSend = 0.0f;
        e.setKit(kit);
        e.noteOn(kChordSynth, 60, 60.0f, 0.8f);
        Rendered out;
        renderInto(e, out, 0.5);
        e.triggerDrum(0, 1.0f);
        renderInto(e, out, 1.5);
        const auto at = [&](double from, double to) { return out.rms(static_cast<size_t>(from * kRate), static_cast<size_t>(to * kRate)); };
        return std::array<float, 3> { at(0.3, 0.5), at(0.51, 0.56), at(1.7, 2.0) };
    };
    const auto off = levels(0.0f), on = levels(1.0f);
    CHECK(off[1] > off[0] * 0.8f);  // no ducking: steady
    CHECK(on[1] < on[0] * 0.35f);   // pushed down right after the kick
    CHECK(on[2] > on[0] * 0.85f);   // and back up
}

TEST("sound: a drum voice can play a user sample instead of its synth")
{
    SampleData sample;
    sample.sampleRate = 24000.0; // half the engine's rate: played at the right speed
    const int n = 2400;          // 0.1 s
    for (int i = 0; i < n; ++i)
    {
        const float s = 0.6f * std::sin(6.2831853f * 200.0f * static_cast<float>(i) / 24000.0f);
        sample.left.push_back(s);
        sample.right.push_back(s);
    }
    SoundEngine e;
    dryEngine(e);
    KitParams kit;
    kit.reverbSend = 0.0f;
    e.setKit(kit);
    e.setDrumSample(1, &sample);
    e.triggerDrum(1, 1.0f);
    Rendered out;
    renderInto(e, out, 0.3);
    CHECK(out.finite && out.peak > 0.1f);
    // 200 Hz for 0.1 s: about 40 zero crossings, then silence.
    const int crossings = zeroCrossings(out.left, 0, static_cast<size_t>(0.1 * kRate));
    CHECK_MSG(crossings >= 36 && crossings <= 44, crossings << " crossings");
    CHECK(out.rms(static_cast<size_t>(0.15 * kRate), out.left.size()) < 2.0e-3f);
    CHECK(!e.drumActive(1));
    // Other voices keep their synth; clearing brings this one's back.
    e.setDrumSample(1, nullptr);
    e.triggerDrum(1, 1.0f);
    Rendered synth;
    renderInto(e, synth, 0.05);
    CHECK(synth.peak > 0.05f && e.drumActive(1));
}

namespace {

// A bar of kick, snare, hats and a held chord, rendered with one character setting.
Rendered characterRun(float dirt, Grit grit, float alive, double tail = 0.0)
{
    SoundEngine e;
    dryEngine(e);
    CharacterParams c;
    c.dirt = dirt;
    c.grit = grit;
    c.alive = alive;
    e.setCharacter(c);
    SynthParams pad;
    pad.sound = SynthSound::PolySynth;
    e.setSynth(kChordSynth, pad);
    Rendered out;
    for (int note : { 48, 55, 60, 64 })
        e.noteOn(kChordSynth, note, static_cast<float>(note), 0.8f);
    for (int step = 0; step < 16; ++step)
    {
        if (step % 4 == 0)
            e.triggerDrum(0, 1.0f);
        if (step % 8 == 4)
            e.triggerDrum(1, 0.9f);
        e.triggerDrum(2, step % 2 == 0 ? 0.8f : 0.4f);
        renderInto(e, out, 0.125);
    }
    for (int note : { 48, 55, 60, 64 })
        e.noteOff(kChordSynth, note);
    if (tail > 0.0)
        renderInto(e, out, tail);
    return out;
}

} // namespace

TEST("sound: every kind of dirt stays finite, bounded and about as loud as clean")
{
    const Rendered clean = characterRun(0.0f, Grit::Tape, 0.5f);
    const float reference = clean.rms(0, clean.left.size());
    CHECK(reference > 0.02f);
    for (int g = 0; g < static_cast<int>(Grit::Count); ++g)
        for (float dirt : { 0.25f, 0.6f, 1.0f })
        {
            const Rendered out = characterRun(dirt, static_cast<Grit>(g), 0.5f);
            const float rms = out.rms(0, out.left.size());
            CHECK(out.finite);
            CHECK(out.peak <= 1.0f);
            CHECK_MSG(rms > reference * 0.5f && rms < reference * 2.2f,
                      gritName(static_cast<Grit>(g)) << " at " << dirt << ": rms " << rms << " against clean " << reference);
            // It is audibly a different sound, not a level change.
            double diff = 0.0;
            for (size_t i = 0; i < out.left.size(); ++i)
                diff += std::abs(out.left[i] - clean.left[i]);
            CHECK(diff / static_cast<double>(out.left.size()) > 0.002);
        }
}

TEST("sound: tape hiss fades out with the music, silence stays silent")
{
    const Rendered out = characterRun(1.0f, Grit::Tape, 0.5f, 12.0);
    const size_t n = out.left.size();
    CHECK(out.rms(n - 24000, n) < 2e-5f);
    // With nothing played there is no hiss at all.
    SoundEngine e;
    dryEngine(e);
    CharacterParams c;
    c.dirt = 1.0f;
    e.setCharacter(c);
    Rendered silent;
    renderInto(e, silent, 1.0);
    CHECK(silent.peak == 0.0f);
}

TEST("sound: Crunch folds highs back as grain; Alive makes two hits differ")
{
    // A closed hat alone: with Crunch, energy appears below the hat's own band.
    auto lowShare = [](float dirt) {
        SoundEngine e;
        dryEngine(e);
        CharacterParams c;
        c.dirt = dirt;
        c.grit = Grit::Crunch;
        e.setCharacter(c);
        KitParams kit;
        kit.kit = Kit::Classic; // the 909-style hat: all its energy is high
        kit.reverbSend = 0.0f;
        e.setKit(kit);
        e.triggerDrum(2, 1.0f);
        Rendered out;
        renderInto(e, out, 0.2);
        double low = 0.0, all = 0.0, z = 0.0;
        for (float x : out.left) // one-pole lowpass at about 1.5 kHz
        {
            z += 0.18 * (x - z);
            low += z * z;
            all += static_cast<double>(x) * x;
        }
        return low / std::max(all, 1e-12);
    };
    const double crushed = lowShare(1.0f), clean = lowShare(0.0f);
    CHECK_MSG(crushed > clean * 1.5, crushed << " against " << clean);

    auto difference = [](float alive) {
        SoundEngine e;
        dryEngine(e);
        CharacterParams c;
        c.dirt = 0.0f;
        c.alive = alive;
        e.setCharacter(c);
        KitParams kit;
        kit.reverbSend = 0.0f;
        e.setKit(kit);
        double total = 0.0;
        Rendered first;
        e.triggerDrum(0, 0.9f);
        renderInto(e, first, 1.0);
        for (int hit = 0; hit < 6; ++hit)
        {
            Rendered next;
            e.triggerDrum(0, 0.9f);
            renderInto(e, next, 1.0);
            for (size_t i = 0; i < 9600; ++i)
                total += std::abs(next.left[i] - first.left[i]);
        }
        return total;
    };
    CHECK(difference(1.0f) > difference(0.0f) * 1.5);
}

TEST("sound: the plucked strings are in tune; shimmer adds an octave to the tail and dies away")
{
    for (SynthSound sound : { SynthSound::NylonGuitar, SynthSound::Koto })
        for (float note : { 45.0f, 57.0f, 69.0f, 81.0f })
        {
            SoundEngine e;
            dryEngine(e);
            CharacterParams c;
            c.dirt = 0.0f;
            c.alive = 0.0f;
            e.setCharacter(c);
            SynthParams p;
            p.sound = sound;
            p.reverbSend = 0.0f;
            e.setSynth(kChordSynth, p);
            e.noteOn(kChordSynth, 60, note, 0.9f);
            Rendered out;
            renderInto(e, out, 0.5);
            CHECK(out.finite && out.peak > 0.02f);
            // Autocorrelation peak near the expected period.
            const double period = kRate / (440.0 * std::pow(2.0, (note - 69.0) / 12.0));
            double best = -1.0;
            int bestLag = 0;
            for (int lag = static_cast<int>(period * 0.9); lag <= static_cast<int>(period * 1.1) + 1; ++lag)
            {
                double sum = 0.0;
                for (size_t i = 4800; i < 14400; ++i)
                    sum += static_cast<double>(out.left[i]) * out.left[i + static_cast<size_t>(lag)];
                if (sum > best) { best = sum; bestLag = lag; }
            }
            CHECK_MSG(std::abs(bestLag - period) <= std::max(1.0, period * 0.012), "note " << note << ": period " << bestLag << " for " << period);
        }

    auto tail = [](float shimmer) {
        SoundEngine e;
        e.prepare(kRate);
        FxParams fx;
        fx.reverbSize = 0.8f;
        fx.shimmer = shimmer;
        e.setFx(fx);
        SynthParams p;
        p.sound = SynthSound::SingingBowl;
        p.reverbSend = 0.8f;
        e.setSynth(kChordSynth, p);
        e.noteOn(kChordSynth, 60, 60.0f, 0.9f);
        Rendered out;
        renderInto(e, out, 0.3);
        e.noteOff(kChordSynth, 60);
        renderInto(e, out, 40.0);
        return out;
    };
    const Rendered plain = tail(0.0f), lit = tail(1.0f);
    CHECK(lit.finite && lit.peak <= 1.0f);
    const size_t a = static_cast<size_t>(3.0 * kRate), b = static_cast<size_t>(6.0 * kRate);
    CHECK_MSG(lit.rms(a, b) > plain.rms(a, b) * 1.15f, "tail " << lit.rms(a, b) << " against " << plain.rms(a, b)); // the tail is fed again
    CHECK(lit.rms(lit.left.size() - 48000, lit.left.size()) < 1e-3f);             // and it ends
}

TEST("sound: a drum's own settings reshape it; Body rings at its tuned pitch and dies away")
{
    auto hit = [](const DrumTweak& tweak, int voice, double seconds = 1.0) {
        SoundEngine e;
        dryEngine(e);
        CharacterParams c;
        c.dirt = 0.0f;
        c.alive = 0.0f;
        e.setCharacter(c);
        KitParams kit;
        kit.reverbSend = 0.0f;
        kit.voice[static_cast<size_t>(voice)] = tweak;
        e.setKit(kit);
        e.triggerDrum(voice, 0.9f);
        Rendered out;
        renderInto(e, out, seconds);
        return out;
    };
    const Rendered plain = hit({}, 1);
    DrumTweak t;
    t.decay = 1.0f;
    const Rendered longer = hit(t, 1);
    CHECK(longer.rms(9600, 24000) > plain.rms(9600, 24000) * 2.0f);
    t = {};
    t.tune = 12.0f;
    CHECK(zeroCrossings(hit(t, 0).left, 2400, 9600) > zeroCrossings(hit({}, 0).left, 2400, 9600) * 1.5);
    t = {};
    t.pan = 1.0f;
    const Rendered right = hit(t, 0);
    double l = 0.0, r = 0.0;
    for (size_t i = 0; i < right.left.size(); ++i)
    {
        l += std::abs(right.left[i]);
        r += std::abs(right.right[i]);
    }
    CHECK(r > l * 5.0);

    // Body on the closed hat (a noise drum): the tail now has a pitch, 620 Hz by default;
    // Tube (a harmonic series) rings right at it.
    t = {};
    t.body = 1.0f;
    t.bodyDecay = 0.8f;
    t.bodyType = 3;
    const Rendered body = hit(t, 2, 6.0);
    CHECK(body.finite && body.peak <= 1.0f);
    CHECK(body.rms(14400, 24000) > hit({}, 2).rms(14400, 24000) * 5.0f + 1e-5f);
    const double period = kRate / 620.0;
    double best = -1.0;
    int bestLag = 0;
    for (int lag = 60; lag <= 100; ++lag)
    {
        double sum = 0.0;
        for (size_t i = 9600; i < 19200; ++i)
            sum += static_cast<double>(body.left[i]) * body.left[i + static_cast<size_t>(lag)];
        if (sum > best) { best = sum; bestLag = lag; }
    }
    CHECK_MSG(std::abs(bestLag - period) <= 2.0, "period " << bestLag << " for " << period);
    CHECK(body.rms(body.left.size() - 24000, body.left.size()) < 1e-4f);
    // The four types are four different bodies, and all of them die away.
    std::vector<Rendered> types;
    for (int type = 0; type < 4; ++type)
    {
        t.bodyType = type;
        types.push_back(hit(t, 1, 6.0));
        const Rendered& b = types.back();
        CHECK(b.finite && b.peak <= 1.0f);
        CHECK(b.rms(b.left.size() - 24000, b.left.size()) < 1e-4f);
    }
    for (int a = 0; a < 4; ++a)
        for (int b = a + 1; b < 4; ++b)
        {
            double diff = 0.0, size = 0.0;
            for (size_t i = 2400; i < 24000; ++i)
            {
                diff += std::abs(types[static_cast<size_t>(a)].left[i] - types[static_cast<size_t>(b)].left[i]);
                size += std::abs(types[static_cast<size_t>(a)].left[i]);
            }
            CHECK_MSG(diff > 0.2 * size, "body types " << a << " and " << b << " sound alike");
        }

    // Every extreme of every drum of every kit stays finite and bounded.
    for (int k = 0; k < static_cast<int>(Kit::Count); ++k)
        for (int extreme = 0; extreme < 2; ++extreme)
        {
            SoundEngine e;
            dryEngine(e);
            KitParams kit;
            kit.kit = static_cast<Kit>(k);
            for (auto& v : kit.voice)
            {
                v.tune = extreme ? 24.0f : -24.0f;
                v.decay = v.tone = v.punch = v.noise = v.drive = v.body = v.bodyDecay = extreme ? 1.0f : 0.0f;
                v.body = 1.0f;
                v.bodyTune = extreme ? 24.0f : -24.0f;
            }
            e.setKit(kit);
            Rendered out;
            for (int round = 0; round < 4; ++round)
            {
                for (int v = 0; v < kNumDrumVoices; ++v)
                    e.triggerDrum(v, 1.0f);
                renderInto(e, out, 0.25);
            }
            CHECK(out.finite && out.peak <= 1.0f);
        }

    // Synth body: adds something, stays finite.
    SoundEngine e;
    dryEngine(e);
    SynthParams p;
    p.sound = SynthSound::NylonGuitar;
    p.body = 1.0f;
    e.setSynth(kChordSynth, p);
    e.noteOn(kChordSynth, 60, 60.0f, 0.9f);
    Rendered out;
    renderInto(e, out, 1.0);
    CHECK(out.finite && out.peak > 0.02f && out.peak <= 1.0f);
}

TEST("sound: the modelled drums: pitch sags after the hit, wires ring only while the head moves")
{
    auto hit = [](int voice, float velocity) {
        SoundEngine e;
        dryEngine(e);
        CharacterParams c;
        c.dirt = 0.0f;
        c.alive = 0.0f;
        e.setCharacter(c);
        KitParams kit;
        kit.kit = Kit::Acoustic;
        kit.reverbSend = 0.0f;
        e.setKit(kit);
        e.triggerDrum(voice, velocity);
        Rendered out;
        renderInto(e, out, 3.0);
        return out;
    };
    // Floor tom: more cycles per second right after the hit than later on.
    const Rendered tom = hit(5, 1.0f);
    CHECK(tom.finite && tom.peak > 0.05f && tom.peak <= 1.0f);
    const int early = zeroCrossings(tom.left, 480, 5280), late = zeroCrossings(tom.left, 14400, 19200);
    CHECK_MSG(early > late + 2, "crossings " << early << " then " << late);
    // Snare: bright wire noise well after the stick, gone when the head has stopped.
    const Rendered snare = hit(1, 1.0f);
    double high = 0.0, z = 0.0;
    for (size_t i = 2400; i < 7200; ++i) // 50-150 ms: one-pole highpass at about 3 kHz
    {
        z += 0.33 * (snare.left[i] - z);
        high += (snare.left[i] - z) * (snare.left[i] - z);
    }
    CHECK(high / 4800.0 > 1e-6);
    CHECK(snare.rms(snare.left.size() - 24000, snare.left.size()) < 1e-4f);
    // A soft hit is duller, not just quieter: fewer crossings in the first 20 ms.
    CHECK(zeroCrossings(hit(1, 0.25f).left, 0, 960) < zeroCrossings(snare.left, 0, 960));
}

TEST("sound: modelled cymbals ring and choke; the phase sounds get brighter as Cutoff bends them")
{
    auto hat = [](int voice, bool choke) {
        SoundEngine e;
        dryEngine(e);
        KitParams kit;
        kit.kit = Kit::Acoustic;
        kit.reverbSend = 0.0f;
        e.setKit(kit);
        e.triggerDrum(voice, 1.0f);
        Rendered out;
        renderInto(e, out, 0.1);
        if (choke)
            e.triggerDrum(2, 0.5f);
        renderInto(e, out, 5.9);
        return out;
    };
    const Rendered closed = hat(2, false), open = hat(3, false), choked = hat(3, true);
    for (const Rendered* r : { &closed, &open, &choked })
        CHECK(r->finite && r->peak > 0.03f && r->peak <= 1.0f);
    CHECK(open.rms(14400, 28800) > closed.rms(14400, 28800) * 4.0f);   // the open hat rings on
    CHECK(choked.rms(14400, 28800) < open.rms(14400, 28800) * 0.5f);   // unless the closed one stops it
    CHECK(open.rms(open.left.size() - 24000, open.left.size()) < 1e-4f);

    for (SynthSound sound : { SynthSound::PhaseBass, SynthSound::ResoLead, SynthSound::PhasePad, SynthSound::PhaseKeys, SynthSound::FoldDrone })
    {
        auto crossings = [sound](float cutoff) {
            SoundEngine e;
            dryEngine(e);
            CharacterParams c;
            c.dirt = 0.0f;
            c.alive = 0.0f;
            e.setCharacter(c);
            SynthParams p;
            p.sound = sound;
            p.cutoff = cutoff;
            p.envAmount = 0.0f;
            p.reverbSend = 0.0f;
            e.setSynth(0, p);
            e.noteOn(0, 48, 48.0f, 0.9f);
            Rendered out;
            renderInto(e, out, 3.0);
            CHECK(out.finite && out.peak > 0.01f && out.peak <= 1.0f);
            // Share of the energy above about 500 Hz (two one-pole high-passes; the note is 130 Hz).
            double high = 0.0, all = 1e-12, z1 = 0.0, z2 = 0.0, h1 = 0.0;
            const double a = 1.0 - std::exp(-2.0 * kPi * 500.0 / kRate);
            for (size_t i = 96000; i < 144000; ++i)
            {
                const double x = out.left[i];
                z1 += a * (x - z1);
                h1 = x - z1;
                z2 += a * (h1 - z2);
                const double h2 = h1 - z2;
                high += h2 * h2;
                all += x * x;
            }
            return high / all;
        };
        const double bright = crossings(1.0f), dark = crossings(0.0f);
        CHECK_MSG(bright > dark, synthSoundName(sound) << ": " << bright << " against " << dark);
    }
}

TEST("sound: every TRIO, LOFI and FM6 sound plays in tune, finite and bounded; FM Cutoff opens the modulators")
{
    for (SynthSound sound : { SynthSound::TrioBass, SynthSound::TrioSync, SynthSound::RingBell, SynthSound::ChipChoir, SynthSound::TrioArp,
                              SynthSound::ChipLead, SynthSound::ChipBass, SynthSound::ChipArp, SynthSound::WaveVox, SynthSound::FmRhodes,
                              SynthSound::DxBass, SynthSound::FmBells, SynthSound::FmMarimba, SynthSound::FmBrass, SynthSound::FmGlass })
        for (float note : { 36.0f, 60.0f, 84.0f })
        {
            SoundEngine e;
            dryEngine(e);
            SynthParams p;
            p.sound = sound;
            p.reverbSend = 0.0f;
            e.setSynth(0, p);
            e.noteOn(0, 60, note, 1.0f);
            Rendered out;
            renderInto(e, out, 1.0);
            e.noteOff(0, 60);
            renderInto(e, out, 6.0);
            CHECK_MSG(out.finite && out.peak > 0.01f && out.peak <= 1.0f, synthSoundName(sound) << " at " << note << ": peak " << out.peak);
            CHECK_MSG(out.rms(out.left.size() - 24000, out.left.size()) < 1e-3f, synthSoundName(sound) << " does not stop");
        }
    auto highs = [](float cutoff) {
        SoundEngine e;
        dryEngine(e);
        SynthParams p;
        p.sound = SynthSound::FmRhodes;
        p.cutoff = cutoff;
        p.reverbSend = 0.0f;
        e.setSynth(0, p);
        e.noteOn(0, 60, 48.0f, 0.9f);
        Rendered out;
        renderInto(e, out, 0.3);
        double high = 0.0, all = 1e-12, z = 0.0;
        for (size_t i = 2400; i < out.left.size(); ++i)
        {
            z += 0.06 * (out.left[i] - z);
            high += (out.left[i] - z) * (out.left[i] - z);
            all += static_cast<double>(out.left[i]) * out.left[i];
        }
        return high / all;
    };
    CHECK(highs(1.0f) > highs(0.0f) * 1.5);
}

TEST("sound: Beads grains the synths, gated by the drums it listens to, divided or by chance")
{
    auto run = [](BeadsParams b, int hits, double gap) {
        SoundEngine e;
        dryEngine(e);
        SynthParams p;
        p.sound = SynthSound::WarmPad;
        p.reverbSend = 0.0f;
        e.setSynth(kChordSynth, p);
        b.level = 1.0f;
        b.reverb = 0.0f;
        b.send[kChordSynth] = 1.0f;
        e.setBeads(b);
        for (int note : { 48, 55, 60 })
            e.noteOn(kChordSynth, note, static_cast<float>(note), 0.8f);
        Rendered out;
        renderInto(e, out, 1.0); // fill the buffer
        int grains = 0;
        for (int h = 0; h < hits; ++h)
        {
            const int before = e.beadsGrains();
            e.triggerDrum(1, 0.8f);
            renderInto(e, out, 0.003);
            grains += e.beadsGrains() > before ? 1 : 0;
            renderInto(e, out, gap - 0.003);
        }
        return std::make_pair(grains, out);
    };
    BeadsParams b;
    b.size = 0.55f;
    b.triggers[1] = true; // the snare gates
    b.density = 0.0f;     // every hit
    auto [every, sound] = run(b, 16, 0.12);
    CHECK(every == 16);
    CHECK(sound.finite && sound.peak > 0.01f && sound.peak <= 1.0f);
    b.density = 0.23f; // 0.23 * 2.15 * 8 = 3.9: every 4th
    CHECK(run(b, 16, 0.12).first == 4);
    b.density = 0.5f; // noon: none
    CHECK(run(b, 16, 0.12).first == 0);
    b.density = 0.75f; // by chance, about a quarter
    const int some = run(b, 64, 0.03).first;
    CHECK(some > 4 && some < 32);
    // Not listening to the snare: its hits do nothing; the free clock left of noon makes grains anyway.
    b.triggers[1] = false;
    b.triggers[0] = true;
    b.density = 0.0f;
    CHECK(run(b, 8, 0.12).first == 0);
    BeadsParams free;
    free.density = 0.3f; // a steady clock, ~3.4 Hz
    for (int q = 0; q < 4; ++q)
    {
        free.quality = q;
        free.feedback = 0.8f;
        free.pitchRandom = 1.0f;
        free.timeRandom = 0.5f;
        free.size = q == 1 ? 0.2f : 0.6f; // backwards grains too
        const auto r = run(free, 1, 3.0).second;
        CHECK(r.finite && r.peak <= 1.0f);
        CHECK(r.rms(48000, r.left.size()) > 1e-3f);
    }
}

TEST("sound: fuzz: random sounds, settings and Beads, changed while playing, stay finite and in bounds")
{
    dsp::Noise rng(0xf022u);
    auto u = [&rng] { return 0.5f + 0.5f * rng.next(); };
    for (int round = 0; round < 6; ++round)
    {
        SoundEngine e;
        e.prepare(round % 2 ? 44100.0 : 96000.0);
        std::vector<float> l(256), r(256);
        for (int block = 0; block < 400; ++block)
        {
            if (block % 7 == 0)
            {
                for (int s = 0; s < kNumSynths; ++s)
                {
                    SynthParams p;
                    p.sound = static_cast<SynthSound>(static_cast<int>(u() * static_cast<float>(SynthSound::Count)) % static_cast<int>(SynthSound::Count));
                    p.cutoff = u(); p.resonance = u(); p.envAmount = u(); p.attack = u(); p.release = u(); p.glide = u();
                    p.level = u(); p.reverbSend = u(); p.delaySend = u(); p.duck = u(); p.body = u(); p.cutoffMod = 2.0f * u() - 1.0f;
                    e.setSynth(s, p);
                }
                KitParams k;
                k.kit = static_cast<Kit>(static_cast<int>(u() * static_cast<float>(Kit::Count)) % static_cast<int>(Kit::Count));
                for (auto& t : k.voice)
                {
                    t.tune = 48.0f * u() - 24.0f; t.decay = u(); t.tone = u(); t.punch = u(); t.noise = u(); t.drive = u();
                    t.pan = 2.0f * u() - 1.0f; t.body = u(); t.bodyTune = 48.0f * u() - 24.0f; t.bodyDecay = u();
                }
                e.setKit(k);
                BeadsParams b;
                b.density = u(); b.time = u(); b.size = u(); b.pitch = 48.0f * u() - 24.0f; b.shape = u();
                b.timeRandom = u(); b.sizeRandom = u(); b.pitchRandom = u(); b.shapeRandom = u(); b.feedback = u();
                b.level = u(); b.reverb = u(); b.quality = static_cast<int>(u() * 4.0f) % 4; b.freeze = u() > 0.7f; b.musicalPitch = u() > 0.5f;
                for (auto& s : b.send) s = u();
                for (auto& t : b.triggers) t = u() > 0.5f;
                e.setBeads(b);
                FxParams fx;
                fx.reverbSize = u(); fx.delayFeedback = 0.9f * u(); fx.shimmer = u(); fx.bpm = 40.0 + 200.0 * u();
                e.setFx(fx);
                CharacterParams c;
                c.dirt = u(); c.alive = u(); c.grit = static_cast<Grit>(static_cast<int>(u() * 3.0f) % 3);
                e.setCharacter(c);
            }
            for (int n = 0; n < 3; ++n)
            {
                const int synth = static_cast<int>(u() * 4.0f) % 4, note = 24 + static_cast<int>(u() * 80.0f);
                if (u() > 0.5f) e.noteOn(synth, note, static_cast<float>(note), u()); else e.noteOff(synth, note);
            }
            if (u() > 0.5f)
                e.triggerDrum(static_cast<int>(u() * 6.0f) % 6, u());
            std::fill(l.begin(), l.end(), 0.0f);
            std::fill(r.begin(), r.end(), 0.0f);
            e.render(l.data(), r.data(), 256, 1.0f);
            for (int i = 0; i < 256; ++i)
                CHECK(std::isfinite(l[static_cast<size_t>(i)]) && std::abs(l[static_cast<size_t>(i)]) <= 1.0f);
        }
    }
}

TEST("sound: the Beads reverb gives a long, vast tail that still ends, as the main reverb and on Beads, on every medium")
{
    auto tail = [](int quality) {
        SoundEngine e;
        e.prepare(kRate);
        FxParams fx;
        fx.reverbSize = 1.0f;
        e.setFx(fx);
        BeadsParams media; // the main reverb follows Beads' Quality, even with Beads silent
        media.quality = quality;
        e.setBeads(media);
        CharacterParams c;
        c.dirt = 0.0f;
        e.setCharacter(c);
        KitParams kit;
        kit.reverbSend = 1.0f;
        e.setKit(kit);
        e.triggerDrum(1, 1.0f);
        Rendered out;
        renderInto(e, out, 40.0);
        return out;
    };
    const Rendered vast = tail(0);
    CHECK(vast.finite && vast.peak <= 1.0f);
    const size_t at3 = static_cast<size_t>(3.0 * kRate), at4 = static_cast<size_t>(4.0 * kRate);
    CHECK(vast.rms(at3, at4) > 1e-4f);
    CHECK(vast.rms(vast.left.size() - 48000, vast.left.size()) < 1e-4f);
    // It is a stereo reverb: the two sides differ.
    double diff = 0.0;
    for (size_t i = at3; i < at4; ++i)
        diff += std::abs(vast.left[i] - vast.right[i]);
    CHECK(diff > 1.0);
    // The other media: darker and longer, and Clean tape (the module at 32 kHz) longer still.
    std::array<double, 4> late {};
    for (int q = 0; q < 4; ++q)
    {
        const Rendered r = q == 0 ? vast : tail(q);
        CHECK(r.finite && r.peak <= 1.0f);
        CHECK(r.rms(r.left.size() - 48000, r.left.size()) < 1e-4f);
        late[static_cast<size_t>(q)] = r.rms(static_cast<size_t>(6.0 * kRate), static_cast<size_t>(7.0 * kRate));
    }
    CHECK(late[1] > late[0]);
    CHECK(late[2] > late[1]);

    // On Beads: full Reverb keeps the grains ringing after they stop.
    SoundEngine e;
    dryEngine(e);
    SynthParams p;
    p.sound = SynthSound::WarmPad;
    p.reverbSend = 0.0f;
    e.setSynth(kChordSynth, p);
    BeadsParams b;
    b.level = 1.0f;
    b.reverb = 1.0f;
    b.density = 0.3f;
    b.time = 0.05f; // grains of what just played
    b.send[kChordSynth] = 1.0f;
    e.setBeads(b);
    e.noteOn(kChordSynth, 60, 60.0f, 0.8f);
    Rendered out;
    renderInto(e, out, 2.0);
    e.noteOff(kChordSynth, 60);
    b.density = 0.5f; // no new grains
    e.setBeads(b);
    renderInto(e, out, 8.0);
    CHECK(out.finite && out.peak <= 1.0f);
    CHECK(out.rms(static_cast<size_t>(5.0 * kRate), static_cast<size_t>(6.0 * kRate)) > 1e-4f);
}

namespace {
// Fundamental by autocorrelation between 60 and 1000 Hz.
float pitchOf(const std::vector<float>& x, double rate)
{
    const int lo = static_cast<int>(rate / 1000.0), hi = static_cast<int>(rate / 60.0);
    double best = -1.0;
    int lag = lo;
    const size_t n = std::min<size_t>(x.size() - static_cast<size_t>(hi), static_cast<size_t>(rate * 0.2));
    std::vector<double> r(static_cast<size_t>(hi + 1), 0.0);
    for (int k = lo; k <= hi; ++k)
        for (size_t i = 0; i < n; ++i)
            r[static_cast<size_t>(k)] += static_cast<double>(x[i]) * x[i + static_cast<size_t>(k)];
    double top = 0.0;
    for (int k = lo; k <= hi; ++k)
        top = std::max(top, r[static_cast<size_t>(k)]);
    for (int k = lo; k <= hi; ++k) // the first lag close to the best one (not a multiple of the period)
        if (r[static_cast<size_t>(k)] > 0.9 * top && r[static_cast<size_t>(k)] > best)
        {
            best = r[static_cast<size_t>(k)];
            lag = k;
            while (k + 1 <= hi && r[static_cast<size_t>(k + 1)] > best)
                best = r[static_cast<size_t>(++k)], lag = k;
            break;
        }
    return static_cast<float>(rate / lag);
}
} // namespace

TEST("sound: Rings rings in tune at any host rate, on every model, strummed by its part's notes")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
        for (int model = 0; model < 6; ++model)
        {
            SoundEngine e;
            e.prepare(rate);
            CharacterParams c;
            c.dirt = 0.0f;
            c.alive = 0.0f;
            e.setCharacter(c);
            SynthParams quiet;
            quiet.level = 0.0f;
            quiet.reverbSend = quiet.delaySend = 0.0f;
            e.setSynth(1, quiet);
            RingsParams r;
            r.on = true;
            r.source = 1;
            r.model = model;
            r.polyphony = 1;
            r.level = 1.0f;
            r.reverb = 0.0f;
            r.structure = model == 0 ? 0.25f : 0.25f; // harmonic partials
            r.brightness = 0.5f;
            r.damping = 0.7f;
            r.position = 0.3f;
            e.setRings(r);
            e.noteOn(1, 57, 57.0f, 0.8f); // A3: 220 Hz
            const auto n = static_cast<size_t>(rate * 1.0);
            std::vector<float> l(n, 0.0f), rr(n, 0.0f);
            for (size_t pos = 0; pos < n; pos += 128)
                e.render(l.data() + pos, rr.data() + pos, static_cast<int>(std::min<size_t>(128, n - pos)), 1.0f);
            float peak = 0.0f;
            bool finite = true;
            for (size_t i = 0; i < n; ++i)
            {
                finite = finite && std::isfinite(l[i]) && std::isfinite(rr[i]);
                peak = std::max(peak, std::max(std::abs(l[i]), std::abs(rr[i])));
            }
            CHECK_MSG(finite && peak > 0.01f && peak <= 1.0f, "rate " << rate << " model " << model << " peak " << peak);
            if (model == 2 || model == 0)
            {
                std::vector<float> mono(n);
                for (size_t i = 0; i < n; ++i)
                    mono[i] = l[i] + rr[i];
                const std::vector<float> part(mono.begin() + static_cast<long>(rate * 0.05), mono.end());
                const float hz = pitchOf(part, rate);
                CHECK_MSG(std::abs(12.0f * std::log2(hz / 220.0f)) < 0.3f, "rate " << rate << " model " << model << " pitch " << hz);
            }
        }
    // Off: silent and cheap.
    SoundEngine e;
    e.prepare(kRate);
    dryEngine(e);
    RingsParams r;
    r.level = 1.0f;
    e.setRings(r);
    e.noteOn(0, 57, 57.0f, 0.8f);
    e.noteOff(0, 57);
    Rendered out;
    SynthParams quiet;
    quiet.level = 0.0f;
    e.setSynth(0, quiet);
    renderInto(e, out, 0.5);
    CHECK(out.peak < 1e-6f);
}

TEST("sound: a muted part is silent, but a pre-fader Beads send keeps feeding Beads")
{
    auto run = [](bool mute, bool pre, bool beads) {
        SoundEngine e;
        dryEngine(e);
        CharacterParams c;
        c.dirt = 0.0f;
        e.setCharacter(c);
        SynthParams p;
        p.sound = SynthSound::WarmPad;
        p.reverbSend = p.delaySend = 0.0f;
        e.setSynth(kChordSynth, p);
        BeadsParams b;
        b.level = beads ? 1.0f : 0.0f;
        b.reverb = 0.0f;
        b.density = 0.35f;
        b.time = 0.05f;
        b.send[kChordSynth] = 1.0f;
        e.setBeads(b);
        MixParams m;
        m.synthMute[kChordSynth] = mute;
        m.beadsPre[kChordSynth] = pre;
        e.setMix(m);
        e.noteOn(kChordSynth, 60, 60.0f, 0.8f);
        Rendered out;
        renderInto(e, out, 2.0);
        return out.rms(48000, 96000);
    };
    const float open = run(false, false, false);
    CHECK(open > 1e-3f);
    CHECK(run(true, false, false) < open * 0.01f);  // muted: gone
    CHECK(run(true, false, true) < open * 0.01f);   // post-fader: Beads hears nothing either
    CHECK(run(true, true, true) > open * 0.05f);    // pre-fader: the grains still come
}

TEST("sound: the delay's Tape, BBD and Clean are three echoes; all die away; returns can be muted and routed")
{
    auto echo = [](int type, float age, bool mute = false, float toReverb = 0.0f) {
        SoundEngine e;
        dryEngine(e);
        FxParams fx;
        fx.delayType = type;
        fx.delayAge = age;
        fx.delayFeedback = 0.8f;
        fx.delayBeats = 0.5;
        e.setFx(fx);
        CharacterParams c;
        c.dirt = 0.0f;
        e.setCharacter(c);
        KitParams kit;
        kit.reverbSend = 0.0f;
        kit.delaySend = 1.0f;
        e.setKit(kit);
        MixParams m;
        m.delayMute = mute;
        m.delayToReverb = toReverb;
        e.setMix(m);
        e.triggerDrum(1, 1.0f);
        Rendered out;
        renderInto(e, out, 12.0);
        return out;
    };
    std::vector<Rendered> types { echo(0, 0.5f), echo(1, 0.5f), echo(2, 0.5f) };
    for (const auto& t : types)
    {
        CHECK(t.finite && t.peak <= 1.0f);
        CHECK(t.rms(static_cast<size_t>(0.5 * kRate), static_cast<size_t>(1.5 * kRate)) > 1e-3f); // echoes
        CHECK(t.rms(t.left.size() - 24000, t.left.size()) < 1e-4f);                               // that end
    }
    // BBD and Tape are darker than Clean: less of the echoes' energy in their highs.
    auto brightness = [](const Rendered& r) {
        double hi = 0.0, all = 0.0;
        for (size_t i = static_cast<size_t>(0.6 * kRate); i < static_cast<size_t>(2.0 * kRate); ++i)
        {
            const double d = static_cast<double>(r.left[i]) - r.left[i - 1];
            hi += d * d;
            all += static_cast<double>(r.left[i]) * r.left[i];
        }
        return hi / std::max(all, 1e-12);
    };
    CHECK(brightness(types[1]) < brightness(types[2]) * 0.7);
    CHECK(brightness(types[0]) < brightness(types[2]) * 0.7);
    // Muted: no echoes. Into the reverb: a tail after the echoes would have ended.
    const Rendered muted = echo(0, 0.5f, true);
    CHECK(muted.rms(static_cast<size_t>(0.5 * kRate), static_cast<size_t>(1.5 * kRate)) < 1e-4f);
    const Rendered reverb = echo(2, 0.0f, false, 1.0f);
    CHECK(reverb.rms(static_cast<size_t>(0.5 * kRate), static_cast<size_t>(1.5 * kRate))
          > types[2].rms(static_cast<size_t>(0.5 * kRate), static_cast<size_t>(1.5 * kRate)));
}

// ---------------------------------------------------------------------------------
// The synth engine.

namespace {
// One voice at twice the host rate, decimated, as the synth runs it; no drift.
std::vector<float> runVoice(const SynthPatch& patch, float note, double seconds, const SynthParams& macros = {})
{
    SynthVoice v;
    v.prepare(static_cast<float>(2.0 * kRate), 1234u);
    v.setAlive(0.0f);
    dsp::Decimator2 decimator;
    v.start(patch, macros, 1, note, 1.0f);
    std::vector<float> out(static_cast<size_t>(seconds * kRate));
    for (auto& y : out)
    {
        const float a = v.tick(macros, 0.0f);
        y = decimator.process(a, v.tick(macros, 0.0f));
    }
    return out;
}
double rmsOf(const std::vector<float>& x, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to; ++i)
        sum += static_cast<double>(x[i]) * x[i];
    return std::sqrt(sum / static_cast<double>(std::max<size_t>(1, to - from)));
}
double frequencyOf(const std::vector<float>& x, size_t from, size_t to)
{
    double first = -1.0, last = -1.0;
    int crossings = 0;
    for (size_t i = from + 1; i < to; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double t = static_cast<double>(i - 1) + x[i - 1] / (x[i - 1] - x[i]);
            if (first < 0.0)
                first = t;
            last = t;
            ++crossings;
        }
    return crossings > 1 ? (crossings - 1) * kRate / (last - first) : 0.0;
}
SynthPatch plainPatch()
{
    SynthPatch p;
    p.driftCents = 0.0f;
    p.filter = FilterModel::None;
    p.a = 0.0001f;
    p.s = 1.0f;
    return p;
}
} // namespace

TEST("synth: the ladder and the OTA filter ring in tune at full resonance; the SEM peak is held in")
{
    for (FilterModel model : { FilterModel::Ladder, FilterModel::Ota })
        for (float cutoff : { 220.0f, 1000.0f, 4000.0f })
        {
            SynthPatch p = plainPatch();
            p.osc1 = 0.0f;
            p.hammer = 1.0f; // only a burst at the start
            p.filter = model;
            p.cutoffHz = cutoff;
            p.keyTrack = 0.0f;
            p.resonance = 1.0f;
            p.velocityToFilter = 0.0f;
            SynthParams m;
            m.resonance = 1.0f;
            m.envAmount = 0.0f;
            const auto x = runVoice(p, 60.0f, 2.0, m);
            const double f = frequencyOf(x, 48000, 96000);
            CHECK_MSG(std::abs(f / cutoff - 1.0) < 0.06, "rings at " << f << " Hz for " << cutoff);
            const double early = rmsOf(x, 48000, 52800), late = rmsOf(x, 91200, 96000);
            CHECK(early > 0.05 && late > early * 0.8 && late < early * 1.2); // steady, neither dying nor growing
        }
    // A loud saw driven into a resonant SEM: rounded off, not blown up.
    for (int mode = 0; mode < 4; ++mode)
    {
        SynthPatch p = plainPatch();
        p.filter = FilterModel::Sem;
        p.filterMode = mode;
        p.cutoffHz = 800.0f;
        p.resonance = 1.0f;
        p.drive = 6.0f;
        p.keyTrack = 0.0f;
        const auto x = runVoice(p, 36.0f, 0.5);
        float peak = 0.0f;
        for (float v : x)
            peak = std::max(peak, std::abs(v));
        CHECK_MSG(peak < 1.9f, "SEM mode " << mode << " peak " << peak); // (the decimator's overshoot on top)
    }
}

TEST("synth: the oscillators and FM are band-limited (little energy between the harmonics)")
{
    auto inharmonicDb = [](const std::vector<float>& x, double f0) {
        const size_t n = 4096, start = 9600;
        double harmonic = 0.0, other = 0.0;
        for (size_t k = 4; k < n / 2; k += 2)
        {
            double re = 0.0, im = 0.0;
            for (size_t i = 0; i < n; ++i)
            {
                const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(n));
                const double a = 2.0 * kPi * static_cast<double>(k * i) / static_cast<double>(n);
                re += x[start + i] * w * std::cos(a);
                im -= x[start + i] * w * std::sin(a);
            }
            const double h = static_cast<double>(k) * kRate / static_cast<double>(n) / f0;
            const bool near = std::abs(h - std::round(h)) * f0 < 3.0 * kRate / static_cast<double>(n);
            (near ? harmonic : other) += re * re + im * im;
        }
        return 10.0 * std::log10(other / (harmonic + other));
    };
    const float note = 96.0f; // 2093 Hz: plenty of harmonics above Nyquist
    const double f0 = 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
    for (float shape : { 0.0f, 0.5f, 1.0f })
    {
        SynthPatch p = plainPatch();
        p.shape1 = shape;
        CHECK_MSG(inharmonicDb(runVoice(p, note, 0.35), f0) < -28.0, "shape " << shape);
    }
    SynthPatch fm = plainPatch();
    fm.osc = Osc::Fm4;
    fm.fmAlg = 2;
    fm.levelA = 0.5f;
    fm.levelB = 0.4f;
    fm.ratioB1 = 14.0f; // the tine, far above at this note: faded out, not folded back
    fm.envA = { 0.0001f, 100.0f, 1.0f };
    fm.envB = fm.envA;
    CHECK(inharmonicDb(runVoice(fm, note, 0.35), f0) < -28.0);
}

TEST("synth: each FM algorithm is its own sound")
{
    SynthPatch p = plainPatch();
    p.osc = Osc::Fm4;
    p.ratioA = 2.0f;
    p.ratioB1 = 3.0f;
    p.ratioB2 = 1.0f;
    p.levelA = 0.6f;
    p.levelB = 0.5f;
    p.fmMix = 0.5f;
    p.fmFeedback = 0.3f;
    p.envA = { 0.0001f, 100.0f, 1.0f };
    p.envB = p.envA;
    std::vector<std::vector<float>> spectra;
    for (int alg = 0; alg < 8; ++alg)
    {
        p.fmAlg = alg;
        const auto x = runVoice(p, 48.0f, 0.3);
        std::vector<float> s;
        for (int h = 1; h <= 12; ++h) // the first harmonics' levels
        {
            double re = 0.0, im = 0.0;
            const double f = 130.81 * h;
            for (size_t i = 4800; i < 14400; ++i)
            {
                re += x[i] * std::cos(2.0 * kPi * f * static_cast<double>(i) / kRate);
                im += x[i] * std::sin(2.0 * kPi * f * static_cast<double>(i) / kRate);
            }
            s.push_back(static_cast<float>(10.0 * std::log10(re * re + im * im + 1e-9)));
        }
        spectra.push_back(s);
    }
    for (int a = 0; a < 8; ++a)
        for (int b = a + 1; b < 8; ++b)
        {
            double diff = 0.0;
            for (size_t h = 0; h < 12; ++h)
                diff += std::abs(spectra[static_cast<size_t>(a)][h] - spectra[static_cast<size_t>(b)][h]);
            CHECK_MSG(diff / 12.0 > 1.0, "algorithms " << a + 1 << " and " << b + 1 << " sound alike");
        }
}

TEST("synth: the Tone knobs at 50% are the design; turned, they change the sound and stay safe")
{
    for (int s = 0; s < static_cast<int>(SynthSound::Count); ++s)
    {
        const auto sound = static_cast<SynthSound>(s);
        const SynthPatch& design = synthPatch(sound);
        SynthParams params;
        params.sound = sound;
        const SynthPatch same = applyTone(design, params);
        CHECK(same.shape1 == design.shape1 && same.osc2 == design.osc2 && same.levelA == design.levelA && same.ratioA == design.ratioA
              && same.pdWave == design.pdWave && same.trioSet == design.trioSet && same.drive == design.drive && same.filter == design.filter);
        for (int k = 0; k < kSynthToneKnobs; ++k)
            CHECK(std::string(synthToneName(sound, k)).size() > 1);
    }
    // Every knob of a few sounds of each engine moves the sound; at its ends it stays finite.
    for (SynthSound sound : { SynthSound::WarmPad, SynthSound::EPiano, SynthSound::Organ, SynthSound::MonkChoir, SynthSound::Koto,
                              SynthSound::SingingBowl, SynthSound::PhasePad, SynthSound::TrioArp, SynthSound::ChipLead })
    {
        auto render = [sound](int knob, float value, int filterChoice) {
            SoundEngine e;
            dryEngine(e);
            SynthParams p;
            p.sound = sound;
            p.reverbSend = 0.0f;
            p.level = 0.3f;
            if (knob >= 0)
                p.tone[static_cast<size_t>(knob)] = value;
            p.filterChoice = filterChoice;
            e.setSynth(kChordSynth, p);
            for (int n : { 48, 55, 64 })
                e.noteOn(kChordSynth, n, static_cast<float>(n), 0.9f);
            Rendered out;
            renderInto(e, out, 1.2);
            return out;
        };
        const Rendered design = render(-1, 0.5f, 0);
        for (int k = 0; k < kSynthToneKnobs; ++k)
        {
            double change = 0.0;
            for (float value : { 0.0f, 1.0f })
            {
                const Rendered moved = render(k, value, 0);
                CHECK_MSG(moved.finite, synthSoundName(sound) << " tone " << k);
                double d = 0.0;
                for (size_t i = 0; i < moved.left.size(); ++i)
                    d += std::abs(static_cast<double>(moved.left[i]) - design.left[i]);
                change = std::max(change, d / static_cast<double>(moved.left.size()));
            }
            CHECK_MSG(change > 1e-4, synthSoundName(sound) << " tone " << k << " (" << synthToneName(sound, k) << ") does nothing");
        }
        for (int f = 1; f <= 5; ++f)
            CHECK(render(-1, 0.5f, f).finite);
    }
}

TEST("synth: the sounds are loudness-matched (within 2 dB, K-weighted)")
{
    std::vector<double> loudness;
    for (int s = 0; s < static_cast<int>(SynthSound::Count); ++s)
    {
        const auto sound = static_cast<SynthSound>(s);
        const bool bass = std::string(synthCategoryName(sound)) == "Bass";
        SoundEngine e;
        dryEngine(e);
        CharacterParams c;
        c.dirt = 0.0f;
        e.setCharacter(c);
        SynthParams p;
        p.sound = sound;
        p.reverbSend = 0.0f;
        // The chord part sits 3.5 dB under the arps' (its headroom for several voices):
        // the sounds themselves are compared.
        p.level = bass ? 0.1f : 0.15f;
        const int synth = bass ? 0 : kChordSynth;
        e.setSynth(synth, p);
        Rendered out;
        if (bass)
            for (int k = 0; k < 8; ++k)
            {
                const int line[8] = { 36, 36, 43, 36, 41, 36, 39, 43 };
                e.noteOn(synth, 10 + k, static_cast<float>(line[k]), k % 2 ? 0.7f : 0.95f);
                renderInto(e, out, 0.18);
                e.noteOff(synth, 10 + k);
                renderInto(e, out, 0.07);
            }
        else
        {
            for (int n : { 60, 64, 67 })
                e.noteOn(synth, n, static_cast<float>(n), 0.8f);
            renderInto(e, out, 2.0);
        }
        loudness.push_back(momentaryLoudness(out));
    }
    std::vector<double> sorted = loudness;
    std::sort(sorted.begin(), sorted.end());
    const double median = sorted[sorted.size() / 2];
    for (int s = 0; s < static_cast<int>(SynthSound::Count); ++s)
        CHECK_MSG(std::abs(loudness[static_cast<size_t>(s)] - median) < 2.0,
                  synthSoundName(static_cast<SynthSound>(s)) << " at " << loudness[static_cast<size_t>(s)] << " LUFS, the median " << median);
}

TEST("synth: chords clicked in quick succession keep all their notes, however long the tails")
{
    for (SynthSound sound : { SynthSound::WarmPad, SynthSound::FmBells, SynthSound::FeltPiano })
    {
        Synth synth;
        synth.prepare(static_cast<float>(kRate));
        synth.setPoly(true);
        SynthParams p;
        p.sound = sound;
        p.release = 1.0f; // the longest tails
        synth.setParams(p);
        int base = 0;
        for (int chord = 0; chord < 10; ++chord)
        {
            for (int n = 0; n < 6; ++n)
                synth.noteOff(base + n);
            base = 100 * (chord + 1);
            for (int n = 0; n < 6; ++n)
                synth.noteOn(base + n, static_cast<float>(48 + 3 * n + chord % 3), 0.8f);
            for (int i = 0; i < 2400; ++i)
                synth.tick();
            CHECK_MSG(synth.heldVoices() == 6, synthSoundName(sound) << " chord " << chord << ": " << synth.heldVoices() << " notes");
        }
    }
}

TEST("sound: every kit is balanced and its hats are bright")
{
    // One hit of each drum at its default level: snares near the kick, hats well under
    // it (an open hat louder than the kick buries the groove), and hats with their
    // energy up high (a first difference keeps most of a bright signal: about 0.9 of
    // it at 7 kHz, 0.45 at 3.5 kHz).
    for (int k = 0; k < static_cast<int>(Kit::Count); ++k)
    {
        const auto kit = static_cast<Kit>(k);
        double loudness[kNumDrumVoices] {};
        double brightness[kNumDrumVoices] {};
        for (int v = 0; v < kNumDrumVoices; ++v)
        {
            SoundEngine e;
            dryEngine(e);
            CharacterParams c;
            c.dirt = 0.0f;
            c.alive = 0.0f;
            e.setCharacter(c);
            KitParams kp;
            kp.kit = kit;
            kp.reverbSend = 0.0f;
            e.setKit(kp);
            e.triggerDrum(v, 0.9f);
            Rendered out;
            renderInto(e, out, 0.8);
            loudness[v] = momentaryLoudness(out);
            double all = 0.0, diff = 0.0;
            for (size_t i = 1; i < static_cast<size_t>(0.1 * kRate); ++i)
            {
                all += static_cast<double>(out.left[i]) * out.left[i];
                diff += static_cast<double>(out.left[i] - out.left[i - 1]) * (out.left[i] - out.left[i - 1]);
            }
            brightness[v] = std::sqrt(diff / std::max(all, 1e-12));
        }
        const double kick = loudness[0];
        CHECK_MSG(std::abs(kick + 18.0) < 1.5, kitName(kit) << " kick at " << kick << " LUFS");
        if (kit != Kit::Temple) // there the "snare" is a wood fish
            CHECK_MSG(std::abs(loudness[1] - kick) < 3.0, kitName(kit) << " snare " << loudness[1] - kick << " LU from the kick");
        for (int v : { 2, 3 })
        {
            CHECK_MSG(loudness[v] < kick - 4.0, kitName(kit) << " hat " << v << " only " << kick - loudness[v] << " LU under the kick");
            if (kit != Kit::Temple && kit != Kit::Amapiano) // a hand bell; a shaker
                CHECK_MSG(brightness[v] > 0.7, kitName(kit) << " hat " << v << " dull: " << brightness[v]);
        }
        for (int v = 0; v < kNumDrumVoices; ++v)
            CHECK_MSG(loudness[v] > kick - 12.0, kitName(kit) << " drum " << v << " lost at " << loudness[v] - kick << " LU");
    }
}

TEST("synth: chord sounds speak at the note: no loud sub-octave or half-step partials")
{
    // Under a chord, a partial at half the note (and the 1.5 that comes with it) sounds
    // like the chord an octave down with a fifth on top. The pitched sounds keep those
    // at least 12 dB under their own harmonics. Bells and the bowl are inharmonic by
    // design and the basses may carry a sub; they are left out.
    auto magnitude = [](const Rendered& out, double hz) {
        double re = 0.0, im = 0.0;
        const size_t from = static_cast<size_t>(0.8 * kRate), to = static_cast<size_t>(1.8 * kRate);
        for (size_t i = from; i < to; ++i)
        {
            const double x = out.left[i] + out.right[i], a = 2.0 * kPi * hz * static_cast<double>(i) / kRate;
            re += x * std::cos(a);
            im -= x * std::sin(a);
        }
        return std::sqrt(re * re + im * im);
    };
    for (int s = 0; s < static_cast<int>(SynthSound::Count); ++s)
    {
        const auto sound = static_cast<SynthSound>(s);
        if (std::string(synthCategoryName(sound)) == "Bass" || sound == SynthSound::Bell || sound == SynthSound::FmBells
            || sound == SynthSound::RingBell || sound == SynthSound::SingingBowl || sound == SynthSound::ChipArp)
            continue;
        SoundEngine e;
        dryEngine(e);
        CharacterParams c;
        c.dirt = 0.0f;
        c.alive = 0.0f;
        e.setCharacter(c);
        SynthParams p;
        p.sound = sound;
        p.reverbSend = 0.0f;
        p.level = 0.3f;
        e.setSynth(kChordSynth, p);
        e.noteOn(kChordSynth, 69, 69.0f, 0.8f);
        Rendered out;
        renderInto(e, out, 1.9);
        double harmonic = 0.0;
        for (int h = 1; h <= 4; ++h)
            harmonic = std::max(harmonic, magnitude(out, 440.0 * h));
        const double half = std::max(magnitude(out, 220.0), magnitude(out, 660.0));
        CHECK_MSG(half < harmonic * 0.25, synthSoundName(sound) << ": a partial at 0.5 or 1.5 of the note only "
                                                                << 20.0 * std::log10(harmonic / std::max(half, 1e-12)) << " dB under its harmonics");
    }
}

TEST("synth: the diode ladder and the Korg35 ring in tune at full resonance, stay bounded, and filter")
{
    struct Case { FilterModel model; int mode; };
    for (const Case c : { Case { FilterModel::Diode, 0 }, Case { FilterModel::Korg35, 0 }, Case { FilterModel::Korg35, 1 } })
    {
        for (float cutoff : { 220.0f, 1000.0f, 4000.0f })
        {
            SynthPatch p = plainPatch();
            p.osc1 = 0.0f;
            p.hammer = 1.0f; // only a burst at the start
            p.filter = c.model;
            p.filterMode = c.mode;
            p.cutoffHz = cutoff;
            p.keyTrack = 0.0f;
            p.resonance = 1.0f;
            p.velocityToFilter = 0.0f;
            SynthParams m;
            m.resonance = 1.0f;
            m.envAmount = 0.0f;
            const auto x = runVoice(p, 60.0f, 2.0, m);
            const double f = frequencyOf(x, 48000, 96000);
            CHECK_MSG(std::abs(f / cutoff - 1.0) < 0.06, static_cast<int>(c.model) << "/" << c.mode << " rings at " << f << " Hz for " << cutoff);
            const double early = rmsOf(x, 48000, 52800), late = rmsOf(x, 91200, 96000);
            CHECK_MSG(early > 0.02 && late > early * 0.7 && late < early * 1.3, static_cast<int>(c.model) << " ring " << early << " -> " << late);
        }
        // A loud low saw driven in at full resonance: rounded off, not blown up.
        SynthPatch p = plainPatch();
        p.filter = c.model;
        p.filterMode = c.mode;
        p.cutoffHz = 800.0f;
        p.resonance = 1.0f;
        p.drive = 6.0f;
        p.keyTrack = 0.0f;
        const auto x = runVoice(p, 36.0f, 0.5);
        float peak = 0.0f;
        bool finite = true;
        for (float v : x)
        {
            peak = std::max(peak, std::abs(v));
            finite = finite && std::isfinite(v);
        }
        CHECK(finite);
        CHECK_MSG(peak < 2.5f, static_cast<int>(c.model) << " peak " << peak);
    }
    // Without resonance, the low-passes pass a low note and take the top off a saw; the
    // high-pass does the reverse.
    auto level = [](FilterModel model, int mode, float note) {
        SynthPatch p = plainPatch();
        p.shape1 = -1.0f; // a sine
        p.filter = model;
        p.filterMode = mode;
        p.cutoffHz = 1000.0f;
        p.resonance = 0.0f;
        p.keyTrack = 0.0f;
        p.velocityToFilter = 0.0f;
        SynthParams m;
        m.resonance = 0.0f;
        m.envAmount = 0.0f;
        const auto x = runVoice(p, note, 0.6, m);
        return rmsOf(x, 14400, 28800);
    };
    const float low = 36.0f, high = 108.0f; // 65 Hz and 4.2 kHz
    CHECK(level(FilterModel::Diode, 0, high) < level(FilterModel::Diode, 0, low) * 0.1);
    CHECK(level(FilterModel::Korg35, 0, high) < level(FilterModel::Korg35, 0, low) * 0.1);
    CHECK(level(FilterModel::Korg35, 1, low) < level(FilterModel::Korg35, 1, high) * 0.1);
}

TEST("sound: the BBD ensemble's three modes: wide, bounded, the bass kept, I+II the fastest")
{
    for (int mode = 1; mode <= 3; ++mode)
    {
        Chorus c;
        c.prepare(static_cast<float>(kRate), 0.0f);
        // A low and a high sine together.
        double side = 0.0, mid = 0.0, lowL = 0.0, lowR = 0.0;
        float peak = 0.0f;
        const int n = static_cast<int>(kRate * 4.0);
        double lpL = 0.0, lpR = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const float t = static_cast<float>(i / kRate);
            const float x = 0.4f * std::sin(2.0f * static_cast<float>(kPi) * 60.0f * t) + 0.2f * std::sin(2.0f * static_cast<float>(kPi) * 2000.0f * t);
            float l = 0.0f, r = 0.0f;
            c.process(x, 1.0f, l, r, mode);
            peak = std::max({ peak, std::abs(l), std::abs(r) });
            if (i > kRate)
            {
                side += (l - r) * (l - r);
                mid += (l + r) * (l + r);
                lpL += (l - lpL) * 0.002; // the lows of each side
                lpR += (r - lpR) * 0.002;
                lowL += lpL * lpL;
                lowR += lpR * lpR;
            }
        }
        CHECK(peak < 1.2f);
        CHECK_MSG(side > mid * 0.002, "mode " << mode << " too narrow");
        CHECK_MSG(lowR > lowL * 0.7 && lowL > lowR * 0.7, "mode " << mode << " lost the bass on one side");
        // How fast the sides move: on a pure 100 Hz tone (the sweep moves its phase by
        // less than half a cycle), the left-right correlation over 20 ms windows rises
        // and falls with the LFO; count its turns.
        Chorus d;
        d.prepare(static_cast<float>(kRate), 0.0f);
        std::vector<double> corr;
        double lr = 0.0, ll = 0.0, rr = 0.0;
        for (int i = 0; i < static_cast<int>(kRate * 4.0); ++i)
        {
            const float x = 0.3f * std::sin(2.0f * static_cast<float>(kPi) * 100.0f * static_cast<float>(i / kRate));
            float l = 0.0f, r = 0.0f;
            d.process(x, 1.0f, l, r, mode);
            lr += l * r;
            ll += l * l;
            rr += r * r;
            if (i % 960 == 959)
            {
                if (i > kRate)
                    corr.push_back(lr / std::sqrt(ll * rr + 1e-12));
                lr = ll = rr = 0.0;
            }
        }
        double mean = 0.0;
        for (double v : corr)
            mean += v / static_cast<double>(corr.size());
        int swings = 0;
        for (size_t i = 1; i < corr.size(); ++i)
            swings += (corr[i - 1] < mean) != (corr[i] < mean) ? 1 : 0;
        // Over 3 s: I at about half a hertz turns a few times; I+II, near 10 Hz, dozens.
        if (mode == 1)
            CHECK_MSG(swings >= 2 && swings <= 8, "I swings " << swings);
        if (mode == 3)
            CHECK_MSG(swings > 30, "I+II swings " << swings);
    }
}

TEST("synth: every Vintage patch plays, stops, and is as loud as the other sounds")
{
    std::vector<double> regular;
    auto measure = [](SynthParams p, bool bass, Rendered& out) {
        SoundEngine e;
        dryEngine(e);
        CharacterParams c;
        c.dirt = 0.0f;
        e.setCharacter(c);
        p.reverbSend = 0.0f;
        p.level = bass ? 0.1f : 0.15f;
        const int synth = bass ? 0 : kChordSynth;
        e.setSynth(synth, p);
        if (bass)
            for (int k = 0; k < 8; ++k)
            {
                const int line[8] = { 36, 36, 43, 36, 41, 36, 39, 43 };
                e.noteOn(synth, 10 + k, static_cast<float>(line[k]), k % 2 ? 0.7f : 0.95f);
                renderInto(e, out, 0.18);
                e.noteOff(synth, 10 + k);
                renderInto(e, out, 0.07);
            }
        else
        {
            for (int n : { 60, 64, 67 })
                e.noteOn(synth, n, static_cast<float>(n), 0.8f);
            renderInto(e, out, 2.0);
            for (int n : { 60, 64, 67 })
                e.noteOff(synth, n);
        }
        renderInto(e, out, 9.0); // the longest release ends
        return momentaryLoudness(out);
    };
    for (int s = 0; s < static_cast<int>(SynthSound::Count); ++s)
    {
        SynthParams p;
        p.sound = static_cast<SynthSound>(s);
        Rendered out;
        regular.push_back(measure(p, std::string(synthCategoryName(p.sound)) == "Bass", out));
    }
    std::sort(regular.begin(), regular.end());
    const double median = regular[regular.size() / 2];
    CHECK(vintagePatches().size() >= 16);
    for (const auto& patch : vintagePatches())
    {
        Rendered out;
        const double loudness = measure(vintageSynthParams(patch), std::string(patch.kind) == "Bass", out);
        CHECK_MSG(out.finite && out.peak < 1.0f, patch.name << " peak " << out.peak);
        CHECK_MSG(std::abs(loudness - median) < 2.0, patch.name << " at " << loudness << " LUFS, the sounds' median " << median);
        CHECK_MSG(out.rms(out.left.size() - 24000, out.left.size()) < 1e-3f, patch.name << " does not stop");
    }
}

TEST("synth: the Vintage panel reaches the sound: a mono patch is one voice, its waves and filters change it")
{
    // On an arp's synth (the chords are always polyphonic): notes one after another, each
    // released before the next. Mono restarts the ringing voice; otherwise tails ring on.
    auto render = [](const SynthParams& p, int notes) {
        SoundEngine e;
        dryEngine(e);
        e.setSynth(0, p);
        Rendered out;
        for (int n = 0; n < notes; ++n)
        {
            e.noteOn(0, 60 + 4 * n, static_cast<float>(60 + 4 * n), 0.8f);
            renderInto(e, out, 0.1);
            if (n + 1 < notes)
                e.noteOff(0, 60 + 4 * n);
        }
        const int voices = e.activeSynthVoices(0); // while the released notes still ring
        renderInto(e, out, 0.4);
        return std::make_pair(out, voices);
    };
    SynthParams p;
    p.sound = SynthSound::Vintage;
    p.vintage.mono = true;
    CHECK(render(p, 3).second == 1);
    p.vintage.mono = false;
    CHECK(render(p, 3).second > 1);
    // A saw and a sine differ; every filter model sounds, and differently.
    SynthParams saw = p, sine = p;
    saw.vintage.wave1 = 0.5f;
    sine.vintage.wave1 = -1.0f;
    saw.cutoff = sine.cutoff = 1.0f;
    const auto a = render(saw, 1).first, b = render(sine, 1).first;
    double diff = 0.0;
    for (size_t i = 12000; i < 24000; ++i)
        diff += std::abs(a.left[i] - b.left[i]);
    CHECK(diff > 10.0);
    std::vector<float> levels;
    for (int choice = 1; choice <= 8; ++choice)
    {
        SynthParams f = p;
        f.filterChoice = choice;
        f.resonance = 0.7f;
        const auto out = render(f, 1).first;
        CHECK_MSG(out.finite && out.peak > 0.005f && out.peak < 1.0f, "filter " << choice << " peak " << out.peak);
        levels.push_back(out.rms(12000, 24000));
    }
    std::sort(levels.begin(), levels.end());
    CHECK(levels.back() > levels.front() * 1.2f); // the models are not all the same
}

namespace {
// A tone's level in a signal (dB), by Goertzel.
float toneDb(const std::vector<float>& x, double hz)
{
    const double w = 2.0 * kPi * hz / kRate;
    double s1 = 0.0, s2 = 0.0;
    for (float v : x)
    {
        const double s0 = v + 2.0 * std::cos(w) * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double power = s1 * s1 + s2 * s2 - 2.0 * std::cos(w) * s1 * s2;
    return static_cast<float>(10.0 * std::log10(power / (0.25 * static_cast<double>(x.size()) * static_cast<double>(x.size())) + 1e-20));
}

// Space with a "kick" (60 Hz, loud) on the kit and a "bass" (60 Hz and 2 kHz, quieter)
// on channel 1; returns the bass's output over the last half second.
std::vector<float> spaceBass(float bassYield, float kitLevel, Space* out = nullptr)
{
    Space space;
    space.prepare(static_cast<float>(kRate));
    std::array<float, Space::kChannels> yield {};
    yield[1] = bassYield;
    space.setParams(yield, 12.0f, kSpaceDefaultTime);
    std::vector<float> tail;
    const int n = static_cast<int>(kRate * 1.5);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / kRate;
        space.beginSample();
        float kl = kitLevel * static_cast<float>(std::sin(2.0 * kPi * 60.0 * t)), kr = kl;
        float bl = 0.1f * static_cast<float>(std::sin(2.0 * kPi * 60.0 * t) + std::sin(2.0 * kPi * 2000.0 * t)), br = bl;
        space.process(0, kl, kr);
        space.process(1, bl, br);
        if (i >= n - static_cast<int>(kRate / 2))
            tail.push_back(bl);
    }
    if (out != nullptr)
        *out = space;
    return tail;
}
} // namespace

TEST("sound: Space: a channel gives way where the others are louder, and only there")
{
    const auto dry = spaceBass(0.0f, 0.5f);
    Space space;
    const auto wet = spaceBass(1.0f, 0.5f, &space);
    // Under the kick, the bass's low end is pulled down most of the depth...
    CHECK(toneDb(dry, 60.0) - toneDb(wet, 60.0) > 8.0f);
    // ...its top, where nothing else plays, is left alone,
    CHECK(std::abs(toneDb(dry, 2000.0) - toneDb(wet, 2000.0)) < 1.0f);
    // and the kick, which doesn't yield, is never cut.
    for (int b = 0; b < Space::kBands; ++b)
        CHECK(space.cutDb(0, b) == 0.0f);
    CHECK(space.cutDb(1, 1) < -8.0f);   // 60 Hz
    CHECK(space.cutDb(1, 12) > -0.5f);  // 4.8 kHz
    // A bass that outweighs the kit keeps its low end.
    const auto louder = spaceBass(1.0f, 0.01f);
    CHECK(toneDb(dry, 60.0) - toneDb(louder, 60.0) < 1.0f);
}

TEST("sound: Space at rest changes nothing, and stays bounded with everything yielding")
{
    // Nothing yields: every sample passes untouched.
    Space space;
    space.prepare(static_cast<float>(kRate));
    space.setParams({}, 24.0f, 0.0f);
    bool exact = true;
    for (int i = 0; i < 4800; ++i)
    {
        space.beginSample();
        const float x = static_cast<float>(std::sin(i * 0.05));
        float l = x, r = -x;
        space.process(0, l, r);
        space.process(3, l, r);
        exact = exact && l == x && r == -x;
    }
    CHECK(exact);

    // The whole engine, every channel yielding at full depth and speed: finite, no louder.
    auto render = [](float yield) {
        SoundEngine e;
        dryEngine(e);
        e.setKit(KitParams {});
        for (int s = 0; s < kNumSynths; ++s)
        {
            SynthParams sp;
            sp.sound = SynthSound::Vintage;
            e.setSynth(s, sp);
        }
        MixParams mix;
        mix.space.fill(yield);
        mix.spaceDepthDb = 24.0f;
        mix.spaceTime = 0.0f;
        e.setMix(mix);
        Rendered out;
        for (int bar = 0; bar < 4; ++bar)
        {
            e.triggerDrum(0, 1.0f);
            e.triggerDrum(2, 0.8f);
            for (int s = 0; s < kNumSynths; ++s)
                e.noteOn(s, 40 + 12 * s, static_cast<float>(40 + 12 * s), 0.9f);
            renderInto(e, out, 0.25);
            for (int s = 0; s < kNumSynths; ++s)
                e.noteOff(s, 40 + 12 * s);
            renderInto(e, out, 0.25);
        }
        return out;
    };
    const auto plain = render(0.0f), spaced = render(1.0f);
    CHECK(spaced.finite);
    CHECK(spaced.rms(0, spaced.left.size()) <= plain.rms(0, plain.left.size()) * 1.01f);
    CHECK(spaced.rms(0, spaced.left.size()) > plain.rms(0, plain.left.size()) * 0.3f);
}

TEST("sound: Space's Time: 10 ms to 3 s, then a steady EQ with no envelope")
{
    CHECK(std::abs(Space::releaseSeconds(0.0f) - 0.01f) < 1e-4f);
    CHECK(std::abs(Space::releaseSeconds(kSpaceDefaultTime) - 0.1f) < 0.002f);
    CHECK(std::abs(Space::releaseSeconds(0.9f) - 3.0f) < 0.01f);
    CHECK(std::isinf(Space::releaseSeconds(1.0f)));
    // A kick of 100 ms every half second over a steady bass that yields: at the shortest
    // Time the bass's low end pumps with the kick; at the top it is held at one depth.
    auto swing = [](float time) {
        Space space;
        space.prepare(static_cast<float>(kRate));
        std::array<float, Space::kChannels> yield {};
        yield[1] = 1.0f;
        space.setParams(yield, 12.0f, time);
        float lo = 0.0f, hi = -100.0f;
        const int n = static_cast<int>(kRate * 4.0);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / kRate;
            space.beginSample();
            const bool hit = std::fmod(t, 0.5) < 0.1;
            float kl = hit ? 0.5f * static_cast<float>(std::sin(2.0 * kPi * 60.0 * t)) : 0.0f, kr = kl;
            float bl = 0.1f * static_cast<float>(std::sin(2.0 * kPi * 60.0 * t)), br = bl;
            if (hit)
                space.process(0, kl, kr);
            space.process(1, bl, br);
            if (i > n - static_cast<int>(kRate))
            {
                lo = std::min(lo, space.cutDb(1, 1));
                hi = std::max(hi, space.cutDb(1, 1));
            }
        }
        return std::make_pair(lo, hi);
    };
    const auto pumping = swing(0.0f), steady = swing(1.0f);
    CHECK(pumping.first < -8.0f && pumping.second > -1.0f);
    CHECK(steady.first < -3.0f);                  // it does cut, from the kick's average...
    CHECK(steady.second - steady.first < 1.0f);   // ...and holds still between the hits
}

TEST("sound: Space: each drum is its own channel, so a snare can give way to the kick")
{
    auto render = [](float snareYield, SoundEngine& e) {
        dryEngine(e);
        KitParams kp;
        kp.reverbSend = 0.0f;
        e.setKit(kp);
        MixParams mix;
        mix.space[kSpaceDrum0 + 1] = snareYield;
        mix.spaceDepthDb = 18.0f;
        e.setMix(mix);
        Rendered out;
        for (int beat = 0; beat < 4; ++beat)
        {
            e.triggerDrum(0, 1.0f);
            e.triggerDrum(1, 1.0f);
            renderInto(e, out, 0.03);
            float low = 0.0f;
            for (int b = 0; b < 5; ++b)
                low = std::min(low, e.spaceCutDb(kSpaceDrum0 + 1, b));
            if (beat == 3)
            {
                CHECK_MSG(snareYield == 0.0f ? low == 0.0f : low < -3.0f, "snare's low cut " << low << " dB");
                for (int b = 0; b < kSpaceBands; ++b)
                    CHECK(e.spaceCutDb(kSpaceDrum0, b) == 0.0f); // the kick stands its ground
            }
            renderInto(e, out, 0.47);
        }
        return out;
    };
    SoundEngine plain, yielding;
    const auto a = render(0.0f, plain), b = render(1.0f, yielding);
    CHECK(b.finite);
    CHECK(b.rms(0, b.left.size()) < a.rms(0, a.left.size()));
}

TEST("sound: Space: the returns duck under the parts; the parts never duck under a return")
{
    // A loud part and a quieter return in the same band, both asked to yield fully; then
    // the other way round, the return louder than the part.
    auto cuts = [](float partLevel, float returnLevel) {
        Space space;
        space.prepare(48000.0f);
        std::array<float, kSpaceChannels> yield {};
        yield[kSpaceSynth0] = yield[kSpaceReverb] = 1.0f;
        space.setParams(yield, 18.0f, kSpaceDefaultTime);
        for (int i = 0; i < 48000; ++i)
        {
            const float x = static_cast<float>(std::sin(2.0 * 3.14159265358979 * 440.0 * i / 48000.0));
            space.beginSample();
            float pl = partLevel * x, pr = pl, rl = returnLevel * x, rr = rl;
            space.process(kSpaceSynth0, pl, pr);
            space.process(kSpaceReverb, rl, rr);
        }
        float part = 0.0f, ret = 0.0f;
        for (int b = 0; b < kSpaceBands; ++b)
        {
            part = std::min(part, space.cutDb(kSpaceSynth0, b));
            ret = std::min(ret, space.cutDb(kSpaceReverb, b));
        }
        return std::make_pair(part, ret);
    };
    const auto loudPart = cuts(0.5f, 0.1f), loudReturn = cuts(0.05f, 0.5f);
    CHECK_MSG(loudPart.second < -12.0f, "return cut " << loudPart.second << " dB");
    CHECK(loudPart.first == 0.0f);
    CHECK_MSG(loudReturn.first == 0.0f, "part cut " << loudReturn.first << " dB under a loud return");

    // In the engine: every return is wired, and ducks while the kit plays over its tail.
    SoundEngine e;
    e.prepare(48000.0);
    KitParams kp;
    kp.reverbSend = 1.0f;
    kp.delaySend = 1.0f;
    e.setKit(kp);
    MixParams mix;
    mix.space[kSpaceDelay] = mix.space[kSpaceReverb] = 1.0f;
    mix.spaceDepthDb = 18.0f;
    e.setMix(mix);
    Rendered out;
    float delayCut = 0.0f, reverbCut = 0.0f;
    for (int hit = 0; hit < 16; ++hit)
    {
        e.triggerDrum(0, 1.0f);
        e.triggerDrum(1, 1.0f);
        renderInto(e, out, 0.05);
        for (int b = 0; b < kSpaceBands; ++b)
        {
            delayCut = std::min(delayCut, e.spaceCutDb(kSpaceDelay, b));
            reverbCut = std::min(reverbCut, e.spaceCutDb(kSpaceReverb, b));
            CHECK(e.spaceCutDb(kSpaceDrum0, b) == 0.0f);
        }
        renderInto(e, out, 0.2);
    }
    CHECK(out.finite);
    CHECK_MSG(reverbCut < -3.0f, "reverb cut " << reverbCut << " dB");
    CHECK_MSG(delayCut < -3.0f, "delay cut " << delayCut << " dB");
}

namespace {
// One hit of a drum with its tweak, dry, alive off.
Rendered drumHit(int voice, const DrumTweak& tweak, float velocity = 0.9f, double seconds = 0.8)
{
    SoundEngine e;
    dryEngine(e);
    CharacterParams c;
    c.dirt = 0.0f;
    c.alive = 0.0f;
    e.setCharacter(c);
    KitParams kp;
    kp.reverbSend = 0.0f;
    kp.voice[static_cast<size_t>(voice)] = tweak;
    e.setKit(kp);
    e.triggerDrum(voice, velocity);
    Rendered out;
    renderInto(e, out, seconds);
    return out;
}
} // namespace

TEST("sound: the new engines play on every drum, end, and sit at a drum's level")
{
    const double kick = momentaryLoudness(drumHit(0, DrumTweak {}));
    for (int engine = static_cast<int>(DrumEngine::FmDrum); engine < static_cast<int>(DrumEngine::Count); ++engine)
        for (int v = 0; v < kNumDrumVoices; ++v)
        {
            DrumTweak t;
            t.engine = engine;
            const auto name = drumEngineName(static_cast<DrumEngine>(engine));
            const auto out = drumHit(v, t, 0.9f, 3.0);
            CHECK_MSG(out.finite && out.peak < 1.0f, name << " on drum " << v << " peak " << out.peak);
            const double loud = momentaryLoudness(out);
            CHECK_MSG(loud > kick - 12.0 && loud < kick + 3.0, name << " on drum " << v << " at " << loud - kick << " LU from the kick");
            // It ends: the last half second is silent.
            CHECK_MSG(out.rms(out.left.size() - static_cast<size_t>(kRate / 2), out.left.size()) < 1e-4f, name << " on drum " << v << " rings on");
        }
}

TEST("sound: a drum's Shape: attack softens the start, velocity can flatten, crush steps, the filter sweeps, a layer adds")
{
    // On the voice itself (the kit bus after it smooths and colours).
    auto voice = [](const DrumShape& shape) {
        DrumVoice d;
        d.prepare(static_cast<float>(kRate));
        d.trigger(kitPatch(Kit::Eight08).voices[1], 0.9f, 0.0f, shape);
        std::vector<float> out(4800);
        for (auto& x : out)
            x = d.tick();
        return out;
    };
    auto onset = [](const std::vector<float>& x) {
        double sum = 0.0;
        for (size_t i = 0; i < static_cast<size_t>(0.003 * kRate); ++i)
            sum += static_cast<double>(x[i]) * x[i];
        return sum;
    };
    DrumShape slow;
    slow.attack = 1.0f;
    CHECK(onset(voice(slow)) < onset(voice(DrumShape {})) * 0.05);
    DrumShape crushed;
    crushed.crush = 1.0f;
    const auto c = voice(crushed);
    int same = 0;
    for (size_t i = 1; i < 2000; ++i)
        same += c[i] == c[i - 1] ? 1 : 0;
    CHECK(same > 1500);

    DrumTweak plain;

    // Velocity at 0: a soft hit as loud as a hard one; at 1 softer than as played.
    DrumTweak flat;
    flat.velocity = 0.0f;
    CHECK(std::abs(drumHit(1, flat, 0.3f).peak - drumHit(1, flat, 1.0f).peak) < 0.02f);
    DrumTweak steep;
    steep.velocity = 1.0f;
    CHECK(momentaryLoudness(drumHit(1, steep, 0.5f)) < momentaryLoudness(drumHit(1, plain, 0.5f)) - 3.0);

    // A low-pass swept from above: brighter at the start than the same filter standing still.
    auto bright = [](const Rendered& r) {
        double all = 0.0, diff = 0.0;
        for (size_t i = 1; i < r.left.size() && i < static_cast<size_t>(0.04 * kRate); ++i)
        {
            all += static_cast<double>(r.left[i]) * r.left[i];
            diff += static_cast<double>(r.left[i] - r.left[i - 1]) * (r.left[i] - r.left[i - 1]);
        }
        return diff / std::max(all, 1e-12);
    };
    DrumTweak still;
    still.filter = 1;
    still.cutoff = 0.3f;
    DrumTweak swept = still;
    swept.filterEnv = 1.0f;
    CHECK(bright(drumHit(1, swept)) > bright(drumHit(1, still)) * 2.0);

    // A layer: a clap struck with the kick makes it louder; at level 0 it is gone.
    DrumTweak layered;
    layered.layer = static_cast<int>(DrumEngine::Clap);
    const double kick = momentaryLoudness(drumHit(0, plain));
    CHECK(momentaryLoudness(drumHit(0, layered)) > kick + 0.5);
    layered.layerLevel = 0.0f;
    CHECK(std::abs(momentaryLoudness(drumHit(0, layered)) - kick) < 0.01);
}

TEST("sound: the 808 hat is the machine's metal: its energy in the 808's band, nothing folded back")
{
    // Six square oscillators at 205-800 Hz, band-passed around 10 kHz: the hit lives up
    // there, well over its low overtones, and band-limited squares leave the very top clean.
    SoundEngine e;
    dryEngine(e);
    CharacterParams c;
    c.dirt = 0.0f;
    c.alive = 0.0f;
    e.setCharacter(c);
    KitParams kit;
    kit.kit = Kit::Eight08;
    kit.reverbSend = 0.0f;
    e.setKit(kit);
    e.triggerDrum(2, 0.9f);
    Rendered out;
    renderInto(e, out, 0.1);
    auto band = [&](double from, double to) {
        double sum = 0.0;
        int n = 0;
        for (double hz = from; hz <= to; hz += 50.0, ++n)
            sum += std::pow(10.0, toneDb(out.left, hz) / 10.0);
        return 10.0 * std::log10(sum / n + 1e-30); // per Hz: the bands differ in width
    };
    const double metal = band(7000.0, 13000.0), low = band(1000.0, 3000.0), top = band(19000.0, 23500.0);
    CHECK_MSG(metal - low > 15.0, "808 hat: its band only " << metal - low << " dB over 1-3 kHz");
    CHECK_MSG(metal - top > 12.0, "808 hat: the top (aliasing) only " << metal - top << " dB under its band");
}

TEST("synth: an analog sound carried over to the Vintage panel sounds like itself")
{
    // Opening the panel on Poly Strings (or any analog sound) and turning a knob must not
    // swap the sound for another: the carried-over voice is about as loud and as bright.
    auto render = [](const SynthParams& p) {
        SoundEngine e;
        dryEngine(e);
        e.setSynth(kChordSynth, p);
        Rendered out;
        for (int n : { 57, 60, 64 })
            e.noteOn(kChordSynth, n, static_cast<float>(n), 0.8f);
        renderInto(e, out, 1.5);
        return out;
    };
    auto brightness = [](const Rendered& r) { // the first difference's energy against the signal's
        double hi = 0.0, all = 0.0;
        for (size_t i = static_cast<size_t>(0.5 * kRate); i < r.left.size(); ++i)
        {
            const double d = static_cast<double>(r.left[i]) - r.left[i - 1];
            hi += d * d;
            all += static_cast<double>(r.left[i]) * r.left[i];
        }
        return hi / std::max(all, 1e-12);
    };
    int carried = 0;
    for (int s = 0; s < static_cast<int>(SynthSound::Vintage); ++s)
    {
        SynthParams p;
        p.sound = static_cast<SynthSound>(s);
        VintagePatch v;
        if (!vintageFromSound(p, v))
            continue;
        ++carried;
        const Rendered a = render(p), b = render(vintageSynthParams(v));
        const double da = momentaryLoudness(a), db = momentaryLoudness(b);
        CHECK_MSG(std::abs(da - db) < 6.0, synthSoundName(p.sound) << ": " << da << " LUFS, carried over " << db);
        const double ba = brightness(a), bb = brightness(b);
        CHECK_MSG(bb > ba * 0.4 && bb < ba * 2.5, synthSoundName(p.sound) << ": brightness " << ba << ", carried over " << bb);
    }
    CHECK(carried >= 10);
    SynthParams poly;
    poly.sound = SynthSound::PolyStrings;
    VintagePatch v;
    CHECK(vintageFromSound(poly, v));
    CHECK(v.panel.unison == 3 && v.panel.interval == 12.0f && v.panel.chorus > 0);
    SynthParams fm;
    fm.sound = SynthSound::FmRhodes;
    CHECK(!vintageFromSound(fm, v));
}

TEST("synth: the acoustic instruments get brighter and much louder the harder they're played, and ring on")
{
    for (SynthSound sound : { SynthSound::GrandPiano, SynthSound::UprightPiano, SynthSound::TinePiano, SynthSound::Harp,
                              SynthSound::SteelGuitar, SynthSound::Clavinet })
    {
        auto play = [sound](float velocity, double seconds, bool restrike = false) {
            SoundEngine e;
            dryEngine(e);
            CharacterParams c;
            c.dirt = 0.0f; // its hiss would read as brightness on the soft notes
            e.setCharacter(c);
            SynthParams p;
            p.sound = sound;
            p.reverbSend = 0.0f;
            e.setSynth(kChordSynth, p);
            e.noteOn(kChordSynth, 1, 60.0f, velocity);
            Rendered out;
            renderInto(e, out, seconds);
            if (restrike) // the same key again while it rings: a fresh strike, not a pile-up
            {
                e.noteOff(kChordSynth, 1);
                e.noteOn(kChordSynth, 1, 60.0f, velocity);
                renderInto(e, out, 0.5);
            }
            return out;
        };
        // The second difference weighs each partial by its frequency squared: the upper
        // partials a harder hit brings out count, not only the fundamental.
        auto brightness = [](const Rendered& out) {
            double curve = 0.0, level = 0.0;
            for (size_t i = 2; i < std::min<size_t>(out.left.size(), static_cast<size_t>(0.15 * kRate)); ++i)
            {
                const double d2 = out.left[i] - 2.0 * out.left[i - 1] + out.left[i - 2];
                curve += d2 * d2;
                level += static_cast<double>(out.left[i]) * out.left[i];
            }
            return std::sqrt(curve / std::max(level, 1e-12));
        };
        const Rendered soft = play(0.25f, 0.3), hard = play(1.0f, 0.3);
        const auto attack = static_cast<size_t>(0.15 * kRate);
        const double range = 20.0 * std::log10(hard.rms(0, attack) / std::max(soft.rms(0, attack), 1e-9f));
        CHECK_MSG(range > 12.0, synthSoundName(sound) << " spans only " << range << " dB");
        CHECK_MSG(brightness(hard) > brightness(soft) * 1.3, synthSoundName(sound) << " hard " << brightness(hard) << " soft " << brightness(soft));

        // Held, the note dies away on its own (no flat organ sustain), the pianos slowly.
        const Rendered held = play(0.8f, 3.0, true);
        const float start = held.rms(0, static_cast<size_t>(0.3 * kRate));
        const float late = held.rms(static_cast<size_t>(2.5 * kRate), static_cast<size_t>(3.0 * kRate));
        CHECK_MSG(late < start * 0.5f, synthSoundName(sound) << " does not decay");
        if (sound == SynthSound::GrandPiano)
            CHECK(late > start * 0.01f); // ... but a piano still sings after three seconds
        CHECK(held.finite);
        const float restruck = held.rms(static_cast<size_t>(3.0 * kRate), static_cast<size_t>(3.3 * kRate));
        CHECK_MSG(restruck < start * 1.5f && restruck > start * 0.5f, synthSoundName(sound) << " restruck at " << restruck / start);
    }
}
