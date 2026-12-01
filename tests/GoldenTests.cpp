#include "TestFramework.h"

#include "gristo/Engine.h"

#include <cstdio>
#include <vector>

// Golden patterns: the engine is deterministic (same parameters and seed, same
// output), so fingerprints of what it plays are pinned here. A change that alters the
// grooves fails these on purpose: if the change is meant, re-record the numbers (run
// the tests, copy the "now" values) and say so in the commit.

using namespace gristo;

namespace {

std::uint64_t fnv(std::uint64_t h, std::uint64_t v)
{
    for (int i = 0; i < 8; ++i)
    {
        h ^= (v >> (8 * i)) & 0xff;
        h *= 1099511628211ull;
    }
    return h;
}

// The hits of 64 steps (on, accent, level in 1/64ths) at a few places on the map.
std::uint64_t patternPrint(const PatternParams& base)
{
    const DrumMap map(defaultMapData());
    const PatternGenerator gen(map);
    std::uint64_t h = 1469598103934665603ull;
    for (float x : { 0.1f, 0.5f, 0.85f })
        for (float y : { 0.2f, 0.6f, 0.95f })
        {
            PatternParams p = base;
            p.mapX = x;
            p.mapY = y;
            for (std::int64_t s = 0; s < 64; ++s)
                for (const auto& hit : gen.evaluate(p, s))
                    h = fnv(h, (hit.on ? 1u : 0u) | (hit.accent ? 2u : 0u) | (static_cast<std::uint64_t>(hit.level * 64.0f) << 2));
        }
    return h;
}

// Every event of 8 bars at 97 bpm (sample, part, note, velocity, on/off).
std::uint64_t enginePrint(const EngineParams& params)
{
    Engine e;
    e.setParams(params);
    std::vector<OutputEvent> out;
    std::uint64_t h = 1469598103934665603ull;
    const double bpm = 97.0, sr = 48000.0;
    const auto total = static_cast<std::int64_t>(8 * 4 * 60.0 / bpm * sr);
    for (std::int64_t pos = 0; pos < total; pos += 256)
    {
        BlockInfo b;
        b.playing = true;
        b.bpm = bpm;
        b.sampleRate = sr;
        b.numSamples = 256;
        b.ppqStart = static_cast<double>(pos) * bpm / (60.0 * sr);
        out.clear();
        e.process(b, out);
        for (const auto& ev : out)
            h = fnv(h, static_cast<std::uint64_t>(pos + ev.sampleOffset) ^ (static_cast<std::uint64_t>(ev.voice) << 40)
                           ^ (static_cast<std::uint64_t>(ev.note + 1) << 48) ^ (static_cast<std::uint64_t>(ev.velocity * 127.0f) << 56)
                           ^ (ev.noteOn ? 1ull << 39 : 0ull));
    }
    return h;
}

// The numbers are pinned for the reference toolchain (GCC, where the engine is developed
// and these were recorded). Other compilers' maths libraries can differ in the last bit,
// enough to move a value across a rounding edge, so there the engine is only held to
// giving the same output twice.
#if defined(__GNUC__) && !defined(__clang__)
constexpr bool kReferenceToolchain = true;
#else
constexpr bool kReferenceToolchain = false;
#endif

void pin(const char* name, std::uint64_t now, std::uint64_t golden, std::uint64_t again)
{
    CHECK_MSG(now == again, name << " differs between two runs");
    if (!kReferenceToolchain)
        return;
    if (now != golden)
        std::printf("  golden %s: now 0x%016llxull\n", name, static_cast<unsigned long long>(now));
    CHECK_MSG(now == golden, name << " changed");
}

} // namespace

TEST("golden: the map's patterns are pinned (default, busy, chaos, linear)")
{
    PatternParams p;
    pin("default", patternPrint(p), 0x1030f82b92a2bbcbull, patternPrint(p));
    p.fill.fill(0.9f);
    pin("busy", patternPrint(p), 0xf5ec99e26cb3fcdbull, patternPrint(p));
    p.chaos = 0.6f;
    pin("chaos", patternPrint(p), 0x72d64619391caf82ull, patternPrint(p));
    p.linear = true;
    pin("linear", patternPrint(p), 0xb428eed1ae04f7ebull, patternPrint(p));
}

TEST("golden: what the engine plays is pinned (drums with groove and humanize, arps, chords)")
{
    EngineParams p;
    p.groove.timing = Timing::Trip;
    p.groove.shuffle = 3.0f;
    p.humanize.amount = 0.6f;
    pin("drums", enginePrint(p), 0x519996df592bb087ull, enginePrint(p));
    p.chords.enabled = true;
    p.chords.wander = 0.6f;
    for (auto& a : p.arps)
    {
        a.enabled = true;
        a.mode = ArpMode::Generate;
        a.triggers[Kick] = a.triggers[HiHat1] = true;
    }
    pin("full", enginePrint(p), 0x92adabc82aafc65bull, enginePrint(p));
}
