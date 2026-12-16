#include "gristo/PatternGenerator.h"

#include "gristo/Random.h"

#include <algorithm>

namespace gristo {

namespace {
constexpr std::uint32_t kChaosStream = 0xC4A05u;
constexpr std::uint32_t kProbabilityStream = 0x9B0B0u;
constexpr std::uint32_t kMapXStream = 0x3A9F0u;
constexpr std::uint32_t kMapYStream = 0x3A9F1u;
constexpr float kMapRandomSpan = 0.5f;
constexpr std::uint32_t kFillRandomStream = 0xF111Au;
constexpr std::uint32_t kProbabilityRandomStream = 0x9B0B1u;
constexpr float kChaosDepth = 0.45f;
} // namespace

std::pair<float, float> PatternGenerator::mapPositionAt(const PatternParams& p, std::int64_t absoluteStep)
{
    if (p.mapRandom <= 0.0f)
        return { p.mapX, p.mapY };
    const std::int64_t bar = floorDiv(absoluteStep, kStepsPerBar);
    const float r = std::clamp(p.mapRandom, 0.0f, 1.0f) * kMapRandomSpan;
    const float x = p.mapX + r * rnd::bipolar(rnd::hash(p.seed, kMapXStream, bar));
    const float y = p.mapY + r * rnd::bipolar(rnd::hash(p.seed, kMapYStream, bar));
    return { std::clamp(x, 0.0f, 1.0f), std::clamp(y, 0.0f, 1.0f) };
}

float PatternGenerator::fillAt(const PatternParams& p, int voice, std::int64_t absoluteStep)
{
    const auto v = static_cast<size_t>(voice);
    float fill = p.fill[v];
    if (p.fillRandom[v] > 0.0f)
    {
        const std::int64_t bar = floorDiv(absoluteStep, kStepsPerBar);
        const float u = rnd::bipolar(rnd::hash(p.seed, kFillRandomStream + static_cast<std::uint32_t>(voice), bar));
        fill += std::clamp(p.fillRandom[v], 0.0f, 1.0f) * kFillRandomSpan * u;
    }
    return std::clamp(fill, 0.0f, 1.0f);
}

float PatternGenerator::probabilityAt(const PatternParams& p, int voice, std::int64_t absoluteStep)
{
    const auto v = static_cast<size_t>(voice);
    float probability = p.probability[v];
    if (p.probabilityRandom[v] > 0.0f)
    {
        const std::int64_t bar = floorDiv(absoluteStep, kStepsPerBar);
        const float u = rnd::bipolar(rnd::hash(p.seed, kProbabilityRandomStream + static_cast<std::uint32_t>(voice), bar));
        probability += std::clamp(p.probabilityRandom[v], 0.0f, 1.0f) * kProbabilityRandomSpan * u;
    }
    return std::clamp(probability, 0.0f, 1.0f);
}

StepHits PatternGenerator::evaluate(const PatternParams& p, std::int64_t absoluteStep) const
{
    if (p.mode == PatternMode::Circles)
        return evaluateCircles(p, absoluteStep);
    const auto [mapX, mapY] = mapPositionAt(p, absoluteStep);

    StepHits hits {};
    for (int v = 0; v < kNumVoices; ++v)
    {
        const int length = std::clamp(p.length[static_cast<size_t>(v)], 1, kPatternSteps);
        const int divide = std::clamp(p.divide[static_cast<size_t>(v)], 1, kMaxClockDivide);
        VoiceHit& h = hits[static_cast<size_t>(v)];
        if (floorMod(absoluteStep, divide) != 0)
            continue; // its clock doesn't tick here
        const std::int64_t clockStep = floorDiv(absoluteStep, divide); // the drum's own steps
        const int patternStep = floorMod(clockStep, length);
        const std::int64_t cycle = floorDiv(clockStep, length);
        float level = map_.level(v, patternStep, mapX, mapY);
        if (p.chaos > 0.0f)
        {
            const float n = rnd::bipolar(rnd::hash(p.seed, kChaosStream + static_cast<std::uint32_t>(v), cycle, patternStep));
            level = std::clamp(level + n * p.chaos * kChaosDepth, 0.0f, 1.0f);
        }
        h.level = level;
        h.threshold = 1.0f - fillAt(p, v, absoluteStep);
        h.on = level > h.threshold && level > 0.0f && !p.mute[static_cast<size_t>(v)];
        if (const int condition = p.condition[static_cast<size_t>(v)]; condition > 0)
        {
            const std::int64_t bar = floorDiv(absoluteStep, kStepsPerBar);
            const bool plays = condition == 1 ? floorMod(bar, 2) == 0 : condition == 2 ? floorMod(bar, 2) == 1
                             : condition == 3 ? floorMod(bar, 4) == 0 : floorMod(bar, 4) == 3;
            h.on = h.on && plays;
        }

        const float probability = probabilityAt(p, v, absoluteStep);
        if (h.on && probability < 1.0f)
        {
            const float roll = rnd::unit(rnd::hash(p.seed, kProbabilityStream + static_cast<std::uint32_t>(v), absoluteStep));
            if (roll >= probability)
            {
                h.on = false;
                h.dropped = true;
            }
        }
        h.accent = h.on && level >= kAccentLevel;
    }

    if (p.linear)
        applyLinear(hits);
    for (int v = 0; v < kNumVoices; ++v)
    {
        const int loopStep = voiceLoopStep(absoluteStep, p.length[static_cast<size_t>(v)], p.divide[static_cast<size_t>(v)]);
        if (loopStep < 0)
            continue;
        const int edit = p.edits[static_cast<size_t>(v)][static_cast<size_t>(loopStep)];
        if (edit == 0)
            continue;
        VoiceHit& h = hits[static_cast<size_t>(v)];
        if (edit == 1 && !h.on && !p.mute[static_cast<size_t>(v)])
        {
            h.level = std::max(h.level, 0.6f); // a solid, unaccented hit
            h.threshold = std::min(h.threshold, 0.4f);
            // A hand-placed hit still answers to the drum's Probability (the same roll as a generated one).
            const float probability = probabilityAt(p, v, absoluteStep);
            const bool plays = probability >= 1.0f
                               || rnd::unit(rnd::hash(p.seed, kProbabilityStream + static_cast<std::uint32_t>(v), absoluteStep)) < probability;
            h.on = plays;
            h.dropped = !plays;
        }
        else if (edit == 2)
        {
            h.on = h.accent = false;
            h.dropped = false;
        }
    }
    // Played-in hits: as played (velocity, timing, rolls), over everything above. Like a
    // hand-placed hit they still answer to the drum's Mute and Probability.
    for (int v = 0; v < kNumVoices; ++v)
    {
        const int loopStep = voiceLoopStep(absoluteStep, p.length[static_cast<size_t>(v)], p.divide[static_cast<size_t>(v)]);
        if (loopStep < 0)
            continue;
        const CircleStep played = decodeCircleStep(p.played[static_cast<size_t>(v)][static_cast<size_t>(loopStep)]);
        if (!played.on || p.mute[static_cast<size_t>(v)])
            continue;
        VoiceHit& h = hits[static_cast<size_t>(v)];
        const float probability = probabilityAt(p, v, absoluteStep);
        const bool plays = probability >= 1.0f
                           || rnd::unit(rnd::hash(p.seed, kProbabilityStream + static_cast<std::uint32_t>(v), absoluteStep)) < probability;
        h.on = plays;
        h.dropped = !plays;
        h.velocity = static_cast<float>(played.velocity) / 127.0f;
        h.level = std::max(h.level, h.velocity);
        h.threshold = std::min(h.threshold, 0.4f);
        h.accent = plays && h.velocity >= kAccentLevel;
        const float loose = 1.0f - std::clamp(p.playedQuantize, 0.0f, 1.0f);
        h.nudgeSteps = static_cast<float>(played.nudge) / (2.0f * kMaxNudge) * loose;
        h.repeat = played.repeat > 1 ? played.repeat : 0;
    }
    // Locked drums: their own ring, whatever the map does.
    if (std::any_of(p.locked.begin(), p.locked.end(), [](bool b) { return b; }))
    {
        const StepHits rings = evaluateCircles(p, absoluteStep);
        for (int v = 0; v < kNumVoices; ++v)
            if (p.locked[static_cast<size_t>(v)])
                hits[static_cast<size_t>(v)] = rings[static_cast<size_t>(v)];
    }
    return hits;
}

StepHits PatternGenerator::evaluateCircles(const PatternParams& p, std::int64_t absoluteStep)
{
    StepHits hits {};
    for (int v = 0; v < kNumVoices; ++v)
    {
        const int loopStep = voiceLoopStep(absoluteStep, p.length[static_cast<size_t>(v)], p.divide[static_cast<size_t>(v)]);
        if (loopStep < 0)
            continue;
        const CircleStep step = decodeCircleStep(p.circles[static_cast<size_t>(v)][static_cast<size_t>(loopStep)]);
        if (!step.on || p.mute[static_cast<size_t>(v)])
            continue;
        VoiceHit& h = hits[static_cast<size_t>(v)];
        h.level = static_cast<float>(step.velocity) / 127.0f;
        h.threshold = 0.0f;
        h.on = true;
        if (const int condition = p.condition[static_cast<size_t>(v)]; condition > 0)
        {
            const std::int64_t bar = floorDiv(absoluteStep, kStepsPerBar);
            h.on = condition == 1 ? floorMod(bar, 2) == 0 : condition == 2 ? floorMod(bar, 2) == 1
                 : condition == 3 ? floorMod(bar, 4) == 0 : floorMod(bar, 4) == 3;
        }
        // The step's own chance and the drum's Probability: one roll (as a map hit's).
        const float chance = probabilityAt(p, v, absoluteStep) * static_cast<float>(step.chance) / 100.0f;
        if (h.on && chance < 1.0f
            && rnd::unit(rnd::hash(p.seed, kProbabilityStream + static_cast<std::uint32_t>(v), absoluteStep)) >= chance)
        {
            h.on = false;
            h.dropped = true;
        }
        h.velocity = h.level;
        h.accent = h.on && step.velocity >= 110;
        h.nudgeSteps = static_cast<float>(step.nudge) / 24.0f;
        h.repeat = step.repeat;
    }
    return hits;
}

void PatternGenerator::applyLinear(StepHits& hits)
{
    auto silence = [&hits](int v) { hits[static_cast<size_t>(v)].on = hits[static_cast<size_t>(v)].accent = false; };

    if (hits[Snare].on)
    {
        for (int v : { Kick, HiHat1, HiHat2, Perc1, Perc2 })
            silence(v);
    }
    else if (hits[Kick].on)
    {
        for (int v : { HiHat1, HiHat2, Perc1, Perc2 })
            silence(v);
    }
    if (hits[HiHat2].on) silence(HiHat1);
    if (hits[Perc2].on) silence(Perc1);
}

} // namespace gristo
