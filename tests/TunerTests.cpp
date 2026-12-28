#include "TestFramework.h"

#include "gristo/Tuning.h"
#include "gristo/sound/Tuner.h"

#include <cmath>
#include <vector>

using namespace gristo;

namespace {

double hzOf(double note) { return 440.0 * std::exp2((note - 69.0) / 12.0); }

// A sung tone: a bright wave with vibrato around a pitch.
std::vector<float> sing(double note, double seconds, double vibrato = 0.0, double rate = 48000.0)
{
    std::vector<float> out(static_cast<size_t>(seconds * rate));
    double phase = 0.0;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double at = note + vibrato * std::sin(6.2831853 * 5.5 * static_cast<double>(i) / rate);
        phase += 6.2831853 * hzOf(at) / rate;
        double v = 0.0;
        for (int h = 1; h <= 10; ++h) // strongest at the third harmonic, like an open vowel
            v += std::sin(h * phase) * (h == 3 ? 0.5 : 0.3 / h);
        out[i] = static_cast<float>(0.4 * v);
    }
    return out;
}

void runTuner(sound::Tuner& tuner, std::vector<float>& x, int block = 128)
{
    for (size_t at = 0; at < x.size(); at += static_cast<size_t>(block))
        tuner.process(x.data() + at, static_cast<int>(std::min(static_cast<size_t>(block), x.size() - at)));
}

// The pitch of the last part, measured by the strongest of many tried (in notes).
double pitchOf(const std::vector<float>& x, double around, double rate = 48000.0)
{
    const size_t from = x.size() - 16384;
    double best = 0.0, at = 0.0;
    for (double note = around - 3.0; note <= around + 3.0; note += 0.02)
    {
        double power = 0.0;
        for (int h : { 1, 3 })
        {
            double re = 0.0, im = 0.0;
            const double w = 6.2831853 * hzOf(note) * h / rate;
            for (size_t i = 0; i < 16384; ++i)
            {
                const double window = 0.5 - 0.5 * std::cos(6.2831853 * static_cast<double>(i) / 16384.0);
                re += x[from + i] * window * std::cos(w * static_cast<double>(i));
                im += x[from + i] * window * std::sin(w * static_cast<double>(i));
            }
            power += re * re + im * im;
        }
        if (power > best)
        {
            best = power;
            at = note;
        }
    }
    return at;
}

double tunedPitch(double sung, sound::TunerParams p, double vibrato = 0.0)
{
    sound::Tuner tuner;
    tuner.prepare(48000.0);
    tuner.setParams(p);
    auto x = sing(sung, 1.2, vibrato);
    runTuner(tuner, x);
    return pitchOf(x, sung);
}

constexpr int kCMinor = 0b010110101101; // C D Eb F G Ab Bb

} // namespace

TEST("tuner: a voice off the note lands on the nearest allowed one, low and high")
{
    sound::TunerParams p;
    p.amount = 1.0f;
    p.slowness = 0.0f;
    p.notes = kCMinor;
    // 40 cents over C, 30 under G, E natural (between Eb and F: slightly nearer to Eb).
    CHECK_MSG(std::abs(tunedPitch(48.4, p) - 48.0) < 0.06, "C3: " << tunedPitch(48.4, p));
    CHECK_MSG(std::abs(tunedPitch(54.7, p) - 55.0) < 0.06, "G3: " << tunedPitch(54.7, p));
    CHECK_MSG(std::abs(tunedPitch(63.9, p) - 63.0) < 0.06, "Eb4: " << tunedPitch(63.9, p));
    CHECK_MSG(std::abs(tunedPitch(75.35, p) - 75.0) < 0.06, "Eb5: " << tunedPitch(75.35, p));
    CHECK_MSG(std::abs(tunedPitch(41.3, p) - 41.0) < 0.06, "F2: " << tunedPitch(41.3, p));
}

TEST("tuner: the amount goes part of the way, none of it is the voice itself")
{
    sound::TunerParams p;
    p.notes = kCMinor;
    p.slowness = 0.0f;
    p.amount = 0.5f;
    CHECK_MSG(std::abs(tunedPitch(48.4, p) - 48.2) < 0.06, tunedPitch(48.4, p));
    p.amount = 0.0f;
    sound::Tuner tuner;
    tuner.prepare(48000.0);
    tuner.setParams(p);
    auto x = sing(60.3, 0.2);
    const auto before = x;
    runTuner(tuner, x);
    CHECK(x == before);
}

TEST("tuner: slow keeps the vibrato, fast flattens it")
{
    auto wobble = [](float slowness) {
        sound::Tuner tuner;
        tuner.prepare(48000.0);
        sound::TunerParams p;
        p.amount = 1.0f;
        p.slowness = slowness;
        p.notes = kCMinor;
        tuner.setParams(p);
        auto x = sing(60.0, 1.5, 0.35);
        runTuner(tuner, x);
        sound::Tuner ear; // hears what came out
        ear.prepare(48000.0);
        sound::TunerParams quiet;
        quiet.amount = 1.0e-6f;
        ear.setParams(quiet);
        float low = 1000.0f, high = 0.0f;
        for (size_t at = 0; at + 256 <= x.size(); at += 256)
        {
            ear.process(x.data() + at, 256);
            if (at > 36000 && ear.heard() > 0.0f)
            {
                low = std::min(low, ear.heard());
                high = std::max(high, ear.heard());
            }
        }
        return high - low;
    };
    const float fast = wobble(0.0f), slow = wobble(1.0f);
    CHECK_MSG(fast < 0.4f * slow, "fast " << fast << " slow " << slow);
    CHECK_MSG(slow > 0.4f, slow);
}

TEST("tuner: no clicks: the tuned tone is as smooth as the sung one")
{
    sound::Tuner tuner;
    tuner.prepare(48000.0);
    sound::TunerParams p;
    p.amount = 1.0f;
    p.slowness = 0.0f;
    p.notes = kCMinor;
    tuner.setParams(p);
    auto x = sing(56.6, 1.5);
    float before = 0.0f, after = 0.0f;
    for (size_t i = 2; i < x.size(); ++i)
        before = std::max(before, std::abs(x[i] - 2.0f * x[i - 1] + x[i - 2]));
    runTuner(tuner, x);
    for (size_t i = 6000; i < x.size(); ++i)
        after = std::max(after, std::abs(x[i] - 2.0f * x[i - 1] + x[i - 2]));
    CHECK_MSG(after < 1.6f * before, "bend " << after << " against " << before);
}

TEST("tuner: silence and noise pass, and nothing depends on the block size")
{
    sound::TunerParams p;
    p.amount = 1.0f;
    p.notes = kCMinor;
    std::vector<std::vector<float>> results;
    for (int block : { 1, 64, 480 })
    {
        sound::Tuner tuner;
        tuner.prepare(48000.0);
        tuner.setParams(p);
        auto x = sing(50.3, 0.5);
        std::uint32_t h = 1;
        for (size_t i = 12000; i < 18000; ++i)
        {
            h = h * 1664525u + 1013904223u;
            x[i] = (static_cast<float>(h >> 8) / 8388608.0f - 1.0f) * 0.2f;
        }
        runTuner(tuner, x, block);
        for (float v : x)
            CHECK(std::isfinite(v) && std::abs(v) < 2.0f);
        results.push_back(x);
    }
    float worst = 0.0f;
    for (size_t i = 0; i < results[0].size(); ++i)
        worst = std::max(worst, std::abs(results[0][i] - results[2][i]));
    CHECK_MSG(worst < 0.02f, worst);
}

TEST("tuning: the allowed notes follow the key and the chord that sounds")
{
    ChordParams p;
    p.key = 0;
    p.minor = true;
    auto has = [](int notes, int pitch) { return ((notes >> pitch) & 1) != 0; };
    const auto key = tuneNotes(p, {}, false, TuneFollow::KeyAndChord);
    CHECK(key.notes == kCMinor && key.strong == 0);
    CHECK(tuneNotes(p, {}, true, TuneFollow::AllNotes).notes == 0xfff);

    // The tonic: the key, with C, Eb and G pulling hardest.
    const auto home = tuneNotes(p, { 0, 0 }, true, TuneFollow::KeyAndChord);
    CHECK(home.notes == kCMinor);
    CHECK(has(home.strong, 0) && has(home.strong, 3) && has(home.strong, 7));

    // Every chord on the map: its notes are allowed, and a dominant's raised third takes
    // the key's own seventh away.
    bool raised = false;
    for (int column = -5; column <= 5; ++column)
        for (int row = 0; row <= 5; ++row)
        {
            const HarmonyCell cell { column, row };
            const auto n = tuneNotes(p, cell, true, TuneFollow::KeyAndChord);
            CHECK((n.notes & n.strong) == n.strong && n.strong != 0);
            CHECK(tuneNotes(p, cell, true, TuneFollow::Chord).notes == n.strong);
            CHECK(tuneNotes(p, cell, true, TuneFollow::Key).notes == kCMinor);
            if (has(n.strong, 7) && has(n.strong, 11) && has(n.strong, 5)) // G7
            {
                raised = true;
                CHECK(!has(n.notes, 10) && has(n.notes, 0));
            }
        }
    CHECK(raised);
}
