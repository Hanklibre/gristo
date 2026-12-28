#include "TestFramework.h"

#include "gristo/sound/Looper.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace gristo::sound;

namespace {

constexpr double kRate = 48000.0, kBpm = 120.0; // a beat: 24000 samples, a bar: 96000

// A looper in a song. The player's part is a function of the song's sample; what comes out
// can be compared with it.
struct Rig
{
    Looper looper;
    LooperParams params;
    double bpm = kBpm;
    std::int64_t song = 0; // samples into the song (at kBpm)
    double beats = 0.0;
    int block = 160, late = 0;
    bool playing = true;
    std::vector<float> out, outR;
    std::function<float(std::int64_t)> part = [](std::int64_t) { return 0.0f; };

    explicit Rig(int size = 160) : block(size)
    {
        looper.prepare(kRate, size);
        for (auto& l : params.loops)
            l.level = 0.8f;
    }
    void samples(std::int64_t n)
    {
        std::vector<float> in(static_cast<size_t>(block)), l(in.size()), r(in.size());
        looper.setParams(params);
        while (n > 0)
        {
            const int k = static_cast<int>(std::min<std::int64_t>(n, block));
            for (int i = 0; i < k; ++i)
                in[static_cast<size_t>(i)] = part(song + i - late); // arrives late by as much as it was heard late
            std::fill(l.begin(), l.end(), 0.0f);
            std::fill(r.begin(), r.end(), 0.0f);
            looper.process({ playing, beats, bpm }, in.data(), in.data(), l.data(), r.data(), k);
            out.insert(out.end(), l.begin(), l.begin() + k);
            outR.insert(outR.end(), r.begin(), r.begin() + k);
            song += k;
            if (playing)
                beats += k * bpm / (60.0 * kRate);
            n -= k;
        }
    }
    void bars(double n) { samples(static_cast<std::int64_t>(std::llround(n * 96000.0))); }
};

float tone(std::int64_t i, double hz) { return 0.3f * static_cast<float>(std::sin(6.283185307 * hz * static_cast<double>(i) / kRate)); }
// Every beat of the bar its own pitch: a loop out of place is another tune.
float tune(std::int64_t i)
{
    static const double pitches[] = { 220.0, 330.0, 277.0, 440.0 };
    const std::int64_t beat = ((i / 24000) % 4 + 4) % 4, in = ((i % 24000) + 24000) % 24000;
    return tone(in, pitches[beat]) * std::min(1.0f, static_cast<float>(std::min(in, 24000 - in)) / 400.0f);
}

float loudest(const std::vector<float>& x, size_t from, size_t to)
{
    float peak = 0.0f;
    for (size_t i = from; i < std::min(to, x.size()); ++i)
        peak = std::max(peak, std::abs(x[i]));
    return peak;
}
// How far the last stretch is from what it should be.
float worst(const Rig& rig, std::int64_t count, const std::function<float(std::int64_t)>& should)
{
    float w = 0.0f;
    for (std::int64_t i = rig.song - count; i < rig.song; ++i)
        if (i % 96000 < 96000 - 260) // a loop's last 5 ms melt into what came before its first
            w = std::max(w, std::abs(rig.out[static_cast<size_t>(i)] - should(i)));
    return w;
}
float bend(const std::vector<float>& x, size_t from) // the sharpest corner: a click shows here
{
    float w = 0.0f;
    for (size_t i = from + 2; i < x.size(); ++i)
        w = std::max(w, std::abs(x[i] - 2.0f * x[i - 1] + x[i - 2]));
    return w;
}

} // namespace

TEST("looper: a press records whole bars from the bar line and plays them back in place")
{
    for (int late : { 0, 2100 })
        for (double pressedAt : { 0.7, 1.05 }) // before the bar line, and a little after it
        {
            Rig rig;
            rig.part = tune;
            rig.late = late;
            rig.params.latencySamples = late;
            rig.params.bars = 2;
            rig.bars(pressedAt);
            rig.looper.press(0);
            rig.bars(3.4 - pressedAt);
            CHECK(rig.looper.state(0) == LoopState::Playing);
            CHECK(rig.looper.bars(0) == 2);
            rig.part = [](std::int64_t) { return 0.0f; };
            rig.bars(4.0); // round more than once, the player silent
            CHECK_MSG(worst(rig, 3 * 96000, tune) < 0.003f, "late " << late << " pressed " << pressedAt << " off by " << worst(rig, 3 * 96000, tune));
        }
}

TEST("looper: until the next press: a press just after the bar line ends it there")
{
    Rig rig;
    rig.part = tune;
    rig.params.bars = 0;
    rig.looper.press(1);
    rig.bars(3.1);
    CHECK(rig.looper.state(1) == LoopState::Recording);
    rig.looper.press(1);
    rig.bars(0.1);
    CHECK(rig.looper.state(1) == LoopState::Playing && rig.looper.bars(1) == 3);
    rig.looper.press(2);
    rig.bars(2.5); // begins at bar 4
    rig.looper.press(2);
    rig.bars(1.0);
    CHECK(rig.looper.state(2) == LoopState::Playing && rig.looper.bars(2) == 2);
}

TEST("looper: keep takes the bars that were already played")
{
    Rig rig;
    rig.part = [](std::int64_t i) { return i < 2 * 96000 ? tone(i, 100.0) : i < 6 * 96000 ? tune(i) : 0.0f; };
    rig.bars(6.2);
    rig.looper.keep(-1, 4);
    rig.bars(5.0);
    CHECK(rig.looper.state(0) == LoopState::Playing && rig.looper.bars(0) == 4);
    CHECK_MSG(worst(rig, 4 * 96000, tune) < 0.003f, worst(rig, 4 * 96000, tune));
    // In the last beat it means the bar that is about to end; the next free loop takes it.
    rig.part = tune;
    rig.bars(2.0);
    rig.samples(96000 - rig.song % 96000 + 96000 - 9600);
    rig.looper.keep(-1, 1);
    rig.samples(4800);
    CHECK(rig.looper.state(1) == LoopState::Empty);
    rig.samples(9600);
    CHECK(rig.looper.state(1) == LoopState::Playing && rig.looper.bars(1) == 1);
    // Nothing more than was played: a song that just began has one bar to give.
    Rig fresh;
    fresh.part = tune;
    fresh.bars(1.3);
    fresh.looper.keep(-1, 8);
    fresh.bars(0.1);
    CHECK(fresh.looper.bars(0) == 1);
}

TEST("looper: overdubs lie where they were meant, and each can be undone and redone")
{
    auto second = [](std::int64_t i) { return tone(i % 96000, 550.0); };
    Rig rig;
    rig.late = rig.params.latencySamples = 1500;
    rig.part = tune;
    rig.params.bars = 1;
    rig.looper.press(0);
    rig.bars(2.5);
    rig.part = second;
    rig.bars(0.5);
    rig.looper.press(0);
    rig.bars(1.0);
    rig.looper.press(0);
    rig.bars(0.5);
    rig.part = [](std::int64_t) { return 0.0f; };
    rig.bars(2.0);
    CHECK(rig.looper.layers(0) == 2 && rig.looper.canUndo(0));
    auto both = [&](std::int64_t i) { return tune(i) + second(i); };
    // Two edges of the overdub lie at the bar line: a few ms there are fades.
    float w = 0.0f;
    for (std::int64_t i = rig.song - 96000; i < rig.song; ++i)
        if (i % 96000 > 2500 && i % 96000 < 93500)
            w = std::max(w, std::abs(rig.out[static_cast<size_t>(i)] - both(i)));
    CHECK_MSG(w < 0.004f, w);
    rig.looper.undo(0);
    rig.bars(1.5);
    CHECK_MSG(worst(rig, 96000, tune) < 0.003f, worst(rig, 96000, tune));
    rig.looper.redo(0);
    rig.bars(0.2);
    CHECK(rig.looper.layers(0) == 2);
    rig.looper.clear(0);
    rig.bars(0.2);
    CHECK(rig.looper.state(0) == LoopState::Empty && loudest(rig.out, rig.out.size() - 9600, rig.out.size()) == 0.0f);
    rig.looper.undo(0);
    rig.bars(0.2);
    CHECK(rig.looper.state(0) == LoopState::Playing && rig.looper.layers(0) == 2);
}

TEST("looper: into the loop, a changer is printed; on top it is not; replace replaces")
{
    auto energyAfter = [](Overdub mode, bool changer) {
        Rig rig;
        rig.part = tune;
        rig.params.bars = 1;
        rig.params.overdub = mode;
        rig.looper.press(0);
        rig.bars(1.5);
        rig.part = [](std::int64_t) { return 0.0f; };
        if (changer)
        {
            rig.params.loops[0].fx[0] = LoopFx::Filter;
            rig.params.loops[0].on[0] = true;
            rig.params.loops[0].knob[0] = 0.1f; // dark
        }
        rig.bars(1.0);
        rig.looper.press(0);
        rig.bars(3.0);
        rig.looper.press(0);
        rig.params.loops[0].fx[0] = LoopFx::Off;
        rig.bars(2.0);
        double e = 0.0;
        for (size_t i = rig.out.size() - 96000; i < rig.out.size(); ++i)
            e += static_cast<double>(rig.out[i]) * rig.out[i];
        return e;
    };
    const double plain = energyAfter(Overdub::OnTop, false);
    CHECK_MSG(std::abs(energyAfter(Overdub::OnTop, true) / plain - 1.0) < 0.01, "on top");
    CHECK_MSG(std::abs(energyAfter(Overdub::IntoLoop, false) / plain - 1.0) < 0.02, "printed as it is: " << energyAfter(Overdub::IntoLoop, false) / plain);
    CHECK_MSG(energyAfter(Overdub::IntoLoop, true) < 0.5 * plain, "printed dark: " << energyAfter(Overdub::IntoLoop, true) / plain);
    CHECK_MSG(energyAfter(Overdub::Replace, false) < 1.0e-6 * plain, "replaced: " << energyAfter(Overdub::Replace, false) / plain);
}

TEST("looper: printed with a hot, ringing changer for many rounds it stays bounded")
{
    Rig rig;
    rig.part = tune;
    rig.params.bars = 1;
    rig.params.overdub = Overdub::IntoLoop;
    rig.looper.press(0);
    rig.bars(1.5);
    rig.params.loops[0].fx = { LoopFx::Grit, LoopFx::Echo };
    rig.params.loops[0].on = { true, true };
    rig.params.loops[0].knob = { 0.95f, 0.9f };
    rig.params.loops[0].wear = 0.6f;
    rig.looper.press(0);
    rig.bars(20.0);
    CHECK_MSG(loudest(rig.out, 0, rig.out.size()) < 3.0f, loudest(rig.out, 0, rig.out.size()));
    for (float v : rig.out)
        CHECK(std::isfinite(v));
}

TEST("looper: repeats fade while something is played over them, never by themselves")
{
    Rig rig;
    rig.part = tune;
    rig.params.bars = 1;
    rig.looper.press(0);
    rig.bars(1.5);
    rig.part = [](std::int64_t) { return 0.0f; };
    rig.params.loops[0].repeats = 0.5f; // 12 dB a round
    rig.bars(4.0);
    CHECK(loudest(rig.out, rig.out.size() - 24000, rig.out.size()) > 0.25f);
    rig.looper.press(0);
    rig.bars(1.5);
    const float first = loudest(rig.out, rig.out.size() - 24000, rig.out.size());
    rig.bars(1.0);
    const float next = loudest(rig.out, rig.out.size() - 24000, rig.out.size());
    CHECK_MSG(std::abs(next / first - 0.251f) < 0.03f, next / first);
    rig.bars(6.0);
    CHECK(loudest(rig.out, rig.out.size() - 24000, rig.out.size()) < 0.001f);
}

TEST("looper: speeds, backwards and a stop keep it with the song, without clicks")
{
    Rig rig;
    rig.part = [](std::int64_t i) { return tone(i, 200.0); }; // a whole number of waves in a bar
    rig.params.bars = 2;
    rig.bars(0.5); // so that something came before the loop's first sample
    rig.looper.press(0);
    rig.bars(3.0);
    rig.part = [](std::int64_t) { return 0.0f; };
    const size_t from = rig.out.size() - 1000;
    const float smooth = 0.3f * std::pow(6.2831853f * 400.0f / 48000.0f, 2.0f); // at double speed
    for (const auto& [speed, reverse] : { std::pair { 0.5f, false }, { 2.0f, false }, { 1.0f, true }, { 0.5f, true }, { 1.0f, false } })
    {
        rig.params.loops[0].speed = speed;
        rig.params.loops[0].reverse = reverse;
        rig.bars(1.3);
    }
    CHECK_MSG(bend(rig.out, from) < 2.5f * smooth, bend(rig.out, from) << " against " << smooth);
    CHECK_MSG(loudest(rig.out, rig.out.size() - 9600, rig.out.size()) > 0.29f, "still there");
    // Stopped, and on again from another bar: in place at once.
    Rig other;
    other.part = tune;
    other.params.bars = 1;
    other.looper.press(0);
    other.bars(1.5);
    other.part = [](std::int64_t) { return 0.0f; };
    other.playing = false;
    other.bars(1.0);
    CHECK(loudest(other.out, other.out.size() - 24000, other.out.size()) == 0.0f);
    other.playing = true;
    other.beats = 8.0;
    other.bars(1.5); // song samples: 2.5 bars gone, the song says 3.5: the same place in the bar + a half
    float w = 0.0f;
    for (size_t i = other.out.size() - 96000; i < other.out.size(); ++i)
        if ((i + 48000) % 96000 < 96000 - 260)
            w = std::max(w, std::abs(other.out[i] - tune(static_cast<std::int64_t>(i) + 48000)));
    CHECK_MSG(w < 0.003f, w);
}

TEST("looper: after a tempo change the loop still fills its bars")
{
    Rig rig;
    rig.part = [](std::int64_t i) { return i % 96000 < 200 ? 0.5f : 0.0f; }; // a click on every bar
    rig.params.bars = 1;
    rig.looper.press(0);
    rig.bars(2.0);
    rig.part = [](std::int64_t) { return 0.0f; };
    rig.bpm = 90.0; // a bar: 128000 samples
    rig.samples(4 * 128000);
    std::vector<size_t> hits;
    for (size_t i = rig.out.size() - 3 * 128000; i < rig.out.size(); ++i)
        if (std::abs(rig.out[i]) > 0.25f && (hits.empty() || i - hits.back() > 1000))
            hits.push_back(i);
        else if (std::abs(rig.out[i]) > 0.25f)
            hits.back() = i;
    CHECK_MSG(hits.size() >= 3, hits.size());
    for (size_t i = 1; i < hits.size(); ++i)
        CHECK_MSG(std::abs(static_cast<double>(hits[i] - hits[i - 1]) - 128000.0) < 70.0, hits[i] - hits[i - 1]);
}

TEST("looper: more layers than it can keep apart melt together without a change")
{
    Rig rig;
    rig.part = [](std::int64_t i) { return tone(i % 96000, 200.0) * 0.2f; };
    rig.params.bars = 1;
    rig.looper.press(0);
    rig.bars(1.5);
    for (int k = 0; k < 12; ++k)
    {
        rig.looper.press(0);
        rig.bars(1.0);
        rig.looper.press(0);
        rig.bars(1.0);
    }
    rig.part = [](std::int64_t) { return 0.0f; };
    rig.bars(3.0);
    CHECK_MSG(rig.looper.layers(0) >= 4 && rig.looper.layers(0) <= 8, rig.looper.layers(0));
    const float peak = loudest(rig.out, rig.out.size() - 48000 - 12000, rig.out.size() - 48000);
    CHECK_MSG(std::abs(peak - 13 * 0.06f) < 0.02f, peak); // all thirteen rounds are there
    CHECK(!rig.looper.takeMemoryFull());
}

TEST("looper: every changer is finite, does something, and nothing hangs on the block size")
{
    std::vector<float> plain;
    for (int fx = 0; fx < static_cast<int>(LoopFx::Count); ++fx)
    {
        std::vector<std::vector<float>> results;
        for (int block : { 64, 480 })
        {
            Rig rig(block);
            rig.part = tune;
            rig.params.bars = 1;
            rig.looper.press(0);
            rig.samples(96000 + 48000);
            rig.params.loops[0].fx[0] = static_cast<LoopFx>(fx);
            rig.params.loops[0].on[0] = true;
            rig.samples(48000); // at rest at 12 o'clock
            if (fx > 0 && block == 64)
                for (size_t i = 150000; i < rig.out.size(); ++i)
                    CHECK(std::abs(rig.out[i] - plain[i]) < 1.0e-4f);
            rig.params.loops[0].knob[0] = 0.12f;
            rig.samples(2 * 96000);
            rig.params.loops[0].knob[0] = 0.88f;
            rig.samples(2 * 96000);
            for (float v : rig.out)
                CHECK(std::isfinite(v) && std::abs(v) < 3.0f);
            results.push_back(rig.out);
        }
        float differs = 0.0f, change = 0.0f, other = 0.0f;
        for (size_t i = 0; i < results[0].size(); ++i)
        {
            differs = std::max(differs, std::abs(results[0][i] - results[1][i]));
            if (fx > 0)
                (i < 384000 ? change : other) = std::max(i < 384000 ? change : other, std::abs(results[0][i] - plain[i]));
        }
        CHECK_MSG(differs < 0.02f, loopFxName(static_cast<LoopFx>(fx)) << " by block size: " << differs);
        if (fx == 0)
            plain = results[0];
        else
            CHECK_MSG(change > 0.03f && other > 0.03f, loopFxName(static_cast<LoopFx>(fx)) << " left " << change << " right " << other);
    }
}

TEST("looper: the loops make room for the voice, band by band")
{
    auto loopLevel = [](float yield, double voiceHz) {
        Rig rig;
        rig.part = [](std::int64_t i) { return tone(i, 400.0); };
        rig.params.bars = 1;
        rig.looper.press(0);
        rig.bars(1.5);
        rig.params.loops[0].yield = yield;
        rig.part = [voiceHz](std::int64_t i) { return 2.5f * tone(i, voiceHz); }; // the player sings on; not heard here
        rig.bars(1.0);
        return loudest(rig.out, rig.out.size() - 9600, rig.out.size());
    };
    CHECK_MSG(loopLevel(1.0f, 430.0) < 0.4f * loopLevel(0.0f, 430.0), loopLevel(1.0f, 430.0));
    CHECK_MSG(loopLevel(1.0f, 5000.0) > 0.85f * loopLevel(0.0f, 5000.0), loopLevel(1.0f, 5000.0));
}

TEST("looper: Gristo's own sound can be the source, and passes through untouched")
{
    Looper looper;
    looper.prepare(kRate, 256);
    LooperParams p;
    p.source = LoopSource::Gristo;
    p.bars = 1;
    p.latencySamples = 3000; // the input is late, Gristo's own sound is not
    looper.setParams(p);
    looper.press(0);
    std::vector<float> l(256), r(256), out;
    float changed = 0.0f;
    for (std::int64_t at = 0; at < 4 * 96000; at += 256)
    {
        const bool plays = at < 96000 + 24000;
        for (int i = 0; i < 256; ++i)
            l[static_cast<size_t>(i)] = r[static_cast<size_t>(i)] = plays ? tune(at + i) : 0.0f;
        const auto before = l;
        looper.process({ true, static_cast<double>(at) / 24000.0, kBpm }, nullptr, nullptr, l.data(), r.data(), 256);
        if (at + 256 < 96000)
            for (size_t i = 0; i < 256; ++i)
                changed = std::max(changed, std::abs(l[i] - before[i]));
        out.insert(out.end(), l.begin(), l.end());
    }
    CHECK(changed == 0.0f);
    float w = 0.0f;
    for (std::int64_t i = 2 * 96000; i < 3 * 96000 - 260; ++i)
        w = std::max(w, std::abs(out[static_cast<size_t>(i)] - tune(i)));
    CHECK_MSG(w < 0.003f, w);
}

TEST("looper: once round prints a changer into the whole loop and stops by itself; straight on overdubs at once")
{
    Rig rig;
    rig.part = tune;
    rig.params.bars = 1;
    rig.looper.press(0);
    rig.bars(1.4);
    rig.part = [](std::int64_t) { return 0.0f; };
    rig.params.overdub = Overdub::IntoLoop;
    rig.params.loops[0].fx[0] = LoopFx::Speed;
    rig.params.loops[0].on[0] = true;
    rig.params.loops[0].knob[0] = 0.25f; // backwards at its own speed
    rig.bars(0.2);
    rig.looper.once(0);
    rig.bars(0.5);
    CHECK(rig.looper.lastRound(0));
    rig.bars(0.6);
    CHECK(rig.looper.state(0) == LoopState::Playing && rig.looper.layers(0) == 2);
    rig.params.loops[0].on[0] = false;
    rig.bars(1.5);
    float w = 0.0f;
    for (std::int64_t i = rig.song - 96000; i < rig.song; ++i)
        if (const auto in = i % 96000; in > 300 && in < 95700 && std::abs(in - 57600) > 600) // the seams
            w = std::max(w, std::abs(rig.out[static_cast<size_t>(i)] - tune(95999 - in)));
    CHECK_MSG(w < 0.01f, "backwards for good: " << w);
    // Back and forth through the layers, as with a knob.
    rig.looper.toLayer(0, 1);
    rig.bars(1.2);
    CHECK_MSG(worst(rig, 96000, tune) < 0.003f && rig.looper.layersKept(0) == 2, worst(rig, 96000, tune));
    rig.looper.toLayer(0, 2);
    rig.bars(0.1);
    CHECK(rig.looper.layers(0) == 2);

    Rig on;
    on.part = tune;
    on.params.bars = 1;
    on.params.straightOn = true;
    on.looper.press(0);
    on.bars(1.2);
    CHECK(on.looper.state(0) == LoopState::Overdubbing);
}

TEST("looper: the sends reach the reverb and the echo, which make room as well")
{
    auto tail = [](float reverb, float echo, float yield) {
        Rig rig;
        rig.part = [](std::int64_t i) { return i % 96000 < 24000 ? tone(i, 400.0) : 0.0f; };
        rig.params.bars = 1;
        rig.params.loops[0].reverb = reverb;
        rig.params.loops[0].echo = echo;
        rig.params.reverbYield = rig.params.echoYield = yield;
        rig.looper.press(0);
        rig.bars(3.0);
        double e = 0.0; // the beat after the sound, and with the loop's own part left out
        for (std::int64_t i = rig.song - 96000 + 26000; i < rig.song - 96000 + 60000; ++i)
            e += static_cast<double>(rig.out[static_cast<size_t>(i)]) * rig.out[static_cast<size_t>(i)];
        return e;
    };
    CHECK(tail(0.0f, 0.0f, 0.0f) < 1.0e-6);
    CHECK_MSG(tail(0.8f, 0.0f, 0.0f) > 0.5, tail(0.8f, 0.0f, 0.0f));
    CHECK_MSG(tail(0.0f, 0.8f, 0.0f) > 0.5, tail(0.0f, 0.8f, 0.0f));
}

TEST("looper: the live input is heard at its level, and lets go when it howls")
{
    Rig rig;
    rig.part = [](std::int64_t i) { return tone(i, 300.0); };
    rig.params.liveLevel = 0.8f; // as it comes in
    rig.bars(0.5);
    CHECK(std::abs(loudest(rig.out, rig.out.size() - 2400, rig.out.size()) - 0.3f) < 0.01f);
    CHECK(!rig.looper.takeGuarded());
    rig.part = [](std::int64_t i) { return 3.3f * tone(i, 300.0); };
    rig.bars(0.5);
    CHECK(rig.looper.takeGuarded());
    CHECK(loudest(rig.out, rig.out.size() - 2400, rig.out.size()) == 0.0f);
}

// ---- the mixer's effects from Wayward (LoopReturns.h)

namespace {
double loudness(const std::vector<float>& v, std::int64_t from, std::int64_t to)
{
    double e = 0.0;
    for (auto i = from; i < to; ++i)
        e += static_cast<double>(v[static_cast<size_t>(i)]) * v[static_cast<size_t>(i)];
    return 10.0 * std::log10(e / static_cast<double>(to - from) + 1.0e-12);
}
// How much of one pitch is in there.
double pitchLevel(const std::vector<float>& v, std::int64_t from, std::int64_t to, double hz)
{
    double c = 0.0, s = 0.0;
    for (auto i = from; i < to; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos(6.283185307 * static_cast<double>(i - from) / static_cast<double>(to - from));
        const double a = 6.283185307 * hz * static_cast<double>(i) / kRate;
        c += w * v[static_cast<size_t>(i)] * std::cos(a);
        s += w * v[static_cast<size_t>(i)] * std::sin(a);
    }
    return std::sqrt(c * c + s * s) / static_cast<double>(to - from);
}
float hits(std::int64_t i) // a decaying chord on every beat: something for a reverb to do
{
    const double t = static_cast<double>(i % 24000) / kRate;
    return static_cast<float>(std::exp(-8.0 * t)) * (tone(i, 220.0) + tone(i, 330.0) + tone(i, 554.0));
}
} // namespace

TEST("looper effects: every reverb and echo is there, and about as loud as the others")
{
    auto level = [](int reverb, int echo) {
        Rig rig;
        rig.part = hits;
        (reverb >= 0 ? rig.params.liveReverb : rig.params.liveEcho) = 0.8f;
        rig.params.reverbKind = std::max(reverb, 0);
        rig.params.echoKind = std::max(echo, 0);
        rig.bars(3.0);
        return loudness(rig.out, 96000, 288000);
    };
    const double digital = level(0, -1), clean = level(-1, 0), chips = level(-1, 1);
    for (int kind = 1; kind < kLoopReverbKinds; ++kind)
    {
        const double l = level(kind, -1);
        CHECK_MSG(std::abs(l - digital) < 3.5, loopReverbName(kind) << " " << l << " " << digital);
    }
    CHECK_MSG(std::abs(chips - clean) < 3.0, chips << " " << clean);
}

TEST("looper effects: a frozen room holds what is in it and takes nothing new")
{
    Rig rig;
    rig.part = hits;
    rig.params.liveReverb = 0.8f;
    rig.params.reverbKind = kBeadsKinds;
    rig.bars(1.0);
    rig.params.freeze = true;
    rig.bars(1.0);
    const double held = loudness(rig.out, 144000, 192000);
    rig.params.liveReverb = 0.0f; // nobody plays into it any more: it stays, past the time a tail rests
    rig.bars(12.0);
    const double later = loudness(rig.out, rig.song - 48000, rig.song);
    CHECK_MSG(std::abs(later - held) < 4.0, held << " " << later);
    rig.params.freeze = false;
    rig.bars(12.0);
    CHECK(loudest(rig.out, rig.out.size() - 4800, rig.out.size()) == 0.0f);
}

TEST("looper effects: changing the reverb or the echo lets the old tail ring out, without a click")
{
    Rig rig;
    rig.part = [](std::int64_t i) { return tone(i, 200.0); };
    rig.params.liveReverb = rig.params.liveEcho = 0.5f;
    float jump = 0.0f, still = 0.0f;
    auto steepest = [&rig](size_t from) {
        float most = 0.0f;
        for (size_t i = from + 1; i < rig.out.size(); ++i)
            most = std::max(most, std::abs(rig.out[i] - rig.out[i - 1]));
        return most;
    };
    rig.bars(1.0);
    still = steepest(48000);
    for (int kind : { 4, 6, 1, 7, 0 })
    {
        const size_t from = rig.out.size();
        rig.params.reverbKind = kind;
        rig.params.echoKind = kind & 1;
        rig.bars(1.0);
        jump = std::max(jump, steepest(from));
    }
    CHECK_MSG(jump < 3.0f * still + 0.01f, jump << " " << still);
}

TEST("looper effects: the chips' clock steps in tune")
{
    Rig rig;
    rig.part = [](std::int64_t i) { return i < 12000 ? tone(i, 400.0) : 0.0f; };
    rig.params.liveEcho = 1.0f;
    rig.params.echoKind = 1;
    rig.params.echoBeats = 1.0f;
    rig.params.echoFeedback = 0.0f;
    rig.params.echoWobble = 0.0f;
    rig.params.echoStep2 = 12;
    rig.bars(0.75);
    // The note comes out a beat later, when the clock has just moved an octave up.
    CHECK_MSG(pitchLevel(rig.out, 24500, 29000, 800.0) > 5.0 * pitchLevel(rig.out, 24500, 29000, 400.0), pitchLevel(rig.out, 24500, 29000, 800.0) << " " << pitchLevel(rig.out, 24500, 29000, 400.0));
}

TEST("looper effects: the echo's feedback holds itself in, even wide open")
{
    Rig rig;
    rig.part = [](std::int64_t i) { return i < 48000 ? 3.0f * hits(i) : 0.0f; };
    rig.params.liveEcho = 1.0f;
    rig.params.echoKind = 1;
    rig.params.echoFeedback = 0.7f;
    rig.bars(6.0);
    CHECK(loudness(rig.out, rig.song - 48000, rig.song) < -45.0);
    rig.params.echoFeedback = 0.95f;
    rig.params.echoStep2 = 12;
    rig.params.echoStep3 = -12;
    rig.params.echoWobble = 1.0f;
    rig.part = [](std::int64_t i) { return 2.0f * hits(i); };
    rig.bars(6.0);
    CHECK_MSG(loudest(rig.out, 0, rig.out.size()) < 3.0f, loudest(rig.out, 0, rig.out.size()));
}

TEST("looper effects: the tape and the filter take the loops, never the voice")
{
    auto run = [](bool loop, int tape, int filter) {
        Rig rig;
        rig.part = hits;
        rig.params.bars = 1;
        rig.params.tape = tape;
        rig.params.tapeAge = 0.8f;
        rig.params.filter = filter;
        rig.params.filterCutoff = 0.1f;
        rig.params.filterTouch = 0.0f;
        if (loop)
            rig.looper.press(0);
        else
            rig.params.liveLevel = 0.8f;
        rig.bars(3.0);
        return rig.out;
    };
    const auto voice = run(false, 0, 0);
    CHECK(run(false, 4, 2) == voice);
    const auto loop = run(true, 0, 0);
    const double plain = pitchLevel(loop, 192000, 288000, 554.0);
    CHECK(pitchLevel(run(true, 0, 2), 192000, 288000, 554.0) < 0.3 * plain); // closed: the top is gone
    for (int tape = 1; tape < kLoopTapes; ++tape)
    {
        const auto out = run(true, tape, 0);
        const double l = loudness(out, 192000, 288000), clean = loudness(loop, 192000, 288000);
        CHECK_MSG(l > clean - 12.0 && l < clean + 6.0, loopTapeName(tape) << " " << l << " " << clean);
        CHECK(out != loop);
    }
}
