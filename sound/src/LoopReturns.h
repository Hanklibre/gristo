#pragma once

#include "BeadsReverb.h"
#include "Fx.h"
#include "gristo/sound/Looper.h"

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "wayward/Echo.h"
#include "wayward/Filter.h"
#include "wayward/Haze.h"
#include "wayward/Tape.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <cmath>
#include <vector>

// The effects of the loops' mixer: the reverb and the echo everything can be sent to, and
// the tape and the filter all loops run through together. Beads' reverb and the clean echo
// are Gristo's own; the others come from Wayward (see wayward/README.md).
namespace gristo::sound {

// One of two machines that can do the same job. The one that was left is not cut off: it
// gets nothing new and its tail has a moment to ring out under the other.
struct Shift
{
    float in = 0.0f, out = 0.0f;
    bool awake = false;

    // True when it has to start from silence.
    bool wake(bool chosen)
    {
        const bool fresh = chosen && !awake;
        if (fresh)
        {
            awake = true;
            in = out = 0.0f;
        }
        return fresh;
    }
    void next(bool chosen, float quick, float slow)
    {
        in += std::clamp((chosen ? 1.0f : 0.0f) - in, -quick, quick);
        out += std::clamp((chosen ? 1.0f : 0.0f) - out, -slow, quick);
        if (!chosen && out <= 0.0f)
            awake = false;
    }
};

struct LoopReturns
{
    // Heard side by side with the same send, the two reverbs and the two echoes should be
    // about equally loud: choosing one is a choice of sound (measured in LooperTests).
    static constexpr float kHazeGain = 0.84f, kChipGain = 1.1f;

    float rate = 48000.0f, quick = 0.0f, slow = 0.0f;
    BeadsReverb beads;
    Delay delay;
    ww::Haze haze;
    ww::Echo chips;
    Shift beadsShift, hazeShift, delayShift, chipShift;
    bool useHaze = false, useChips = false, resting = false;
    float level = 0.0f;       // what the returns give, for knowing when they rest
    std::int64_t idle = 0;    // samples since anything was sent

    void prepare(double sampleRate)
    {
        rate = static_cast<float>(sampleRate);
        quick = 1.0f / (0.01f * rate);
        slow = 1.0f / (1.5f * rate);
        beads.prepare(rate);
        delay.prepare(rate);
        ww::antiAliasPoles(); // worked out here, once, not at the first note
        ww::reconstructionPoles();
        haze.prepare(sampleRate, 1, 0.5f);
        chips.prepare(sampleRate, 2, 0.5f);
        idle = static_cast<std::int64_t>(30.0f * rate);
        for (auto* s : { &beadsShift, &hazeShift, &delayShift, &chipShift })
            *s = {};
    }

    // Per block. False: nothing is sent and the tails are gone, so they rest.
    bool set(const LooperParams& p, bool sending, double bpm, int n)
    {
        useHaze = p.reverbKind >= kBeadsKinds;
        useChips = p.echoKind == 1;
        const int mood = std::clamp(p.reverbKind - kBeadsKinds, 0, 3);
        // A frozen room, and a black one, have no end: they stay for as long as they sound.
        const bool endless = useHaze && (p.freeze || mood == 3) && level > 1.0e-4f;
        idle = sending || endless ? 0 : std::min<std::int64_t>(idle + n, static_cast<std::int64_t>(60.0f * rate));
        resting = idle > static_cast<std::int64_t>(18.0f * rate);
        if (resting && !beadsShift.awake && !hazeShift.awake && !delayShift.awake && !chipShift.awake)
        {
            level = 0.0f;
            return false;
        }

        const float size = std::clamp(p.reverbSize, 0.0f, 1.0f);
        const float echoSeconds = p.echoBeats * 60.0f / static_cast<float>(std::max(bpm, 30.0));
        if (beadsShift.wake(!useHaze && !resting))
            beads.reset();
        if (!useHaze)
        {
            const int quality = std::clamp(p.reverbKind, 0, 3);
            beads.setMix(1.0f); // as the main reverb: Beads' own curves for its Quality
            beads.setMedium(quality);
            beads.setTime(quality == 3 ? 0.45f + 0.5f * size : 0.3f + 0.6f * size);
            beads.setLowpass(quality == 3 ? 0.4f : 0.6f);
        }
        else
        {
            auto& h = haze.p;
            h.hold = p.freeze;
            h.mode = mood;
            h.medium = std::clamp(p.reverbMedium, 0, 3);
            h.size = std::clamp(p.reverbRoom, 0.0f, 1.0f);
            h.decay = size;
            h.smear = std::clamp(p.reverbSmear, 0.0f, 1.0f);
            h.modify = std::clamp(p.reverbCharacter, 0.0f, 1.0f);
            h.tone = std::clamp(p.reverbTone, 0.0f, 1.0f);
            h.noise = 0.5f;
            if (hazeShift.wake(!resting))
                haze.reset();
        }
        if (delayShift.wake(!useChips && !resting))
            delay.reset();
        const float feedback = std::clamp(p.echoFeedback, 0.0f, 0.95f);
        if (!useChips)
            delay.set(std::min(echoSeconds, 1.9f), feedback, Delay::Tape, 0.35f, true);
        else
        {
            auto& e = chips.p;
            e.timeMs = 1000.0f * echoSeconds;
            // Its filter rings, so from about half on Wayward's own knob it sings by itself.
            // Here that is kept for the last quarter: a loop's echo should not take over.
            e.regen = feedback < 0.75f ? 0.62f * feedback : 0.465f + 1.4f * (feedback - 0.75f);
            e.lpf = std::clamp(p.echoTone, 0.0f, 1.0f);
            e.wobble = std::clamp(p.echoWobble, 0.0f, 1.0f);
            e.int1 = p.echoStep2;
            e.int2 = p.echoStep3;
            e.noise = 0.5f;
            e.breath = 1.0f;
            if (chipShift.wake(!resting))
                chips.reset();
        }
        return true;
    }

    void process(float toReverb, float toEcho, float& rL, float& rR, float& eL, float& eR)
    {
        rL = rR = eL = eR = 0.0f;
        if (beadsShift.awake)
        {
            beadsShift.next(!useHaze && !resting, quick, slow);
            float l = toReverb * beadsShift.in, r = l;
            beads.process(l, r);
            rL += l * beadsShift.out;
            rR += r * beadsShift.out;
        }
        if (hazeShift.awake)
        {
            hazeShift.next(useHaze && !resting, quick, slow);
            const float x = toReverb * hazeShift.in;
            float l = 0.0f, r = 0.0f;
            haze.process(&x, &x, &l, &r, 1);
            rL += l * hazeShift.out * kHazeGain;
            rR += r * hazeShift.out * kHazeGain;
        }
        if (delayShift.awake)
        {
            delayShift.next(!useChips && !resting, quick, slow);
            float l = 0.0f, r = 0.0f;
            delay.process(toEcho * delayShift.in, l, r);
            eL += l * delayShift.out;
            eR += r * delayShift.out;
        }
        if (chipShift.awake)
        {
            chipShift.next(useChips && !resting, quick, slow);
            const float x = toEcho * chipShift.in;
            float l = 0.0f, r = 0.0f;
            chips.process(&x, &x, &l, &r, 1);
            eL += l * chipShift.out * kChipGain;
            eR += r * chipShift.out * kChipGain;
        }
        level += 0.0002f * (std::abs(rL) + std::abs(rR) - level);
    }
};

// All loops, with their reverb and echo, through one filter and one recorder. Not the voice
// that sings along: the tape runs late, and nobody can sing to themselves late.
struct LoopBus
{
    ww::Tape tape;
    ww::Filter filter;
    float rate = 48000.0f, tapeMix = 0.0f, filterMix = 0.0f, alive = 0.0f;
    std::vector<float> l, r;

    void prepare(double sampleRate, int block)
    {
        rate = static_cast<float>(sampleRate);
        resize(block);
        tape.prepare(sampleRate, 3, 0.5f);
        filter.prepare(sampleRate, 4, 0.5f);
        tapeMix = filterMix = alive = 0.0f;
    }
    void resize(int block)
    {
        l.assign(static_cast<size_t>(block), 0.0f);
        r.assign(static_cast<size_t>(block), 0.0f);
    }

    void process(const LooperParams& p, float* left, float* right, int n)
    {
        // Their hiss is there with the music and dies away after it; then both sleep.
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
            peak = std::max({ peak, std::abs(left[i]), std::abs(right[i]) });
        const bool slept = alive <= 0.0f;
        alive = peak > 1.0e-4f ? 1.0f : std::max(0.0f, alive - static_cast<float>(n) / (2.0f * rate));
        if (alive <= 0.0f)
        {
            filterMix = p.filter > 0 ? 1.0f : 0.0f;
            tapeMix = p.tape > 0 ? 1.0f : 0.0f;
            return;
        }

        if (starts(p.filter > 0, filterMix, slept))
            filter.reset();
        if (p.filter > 0 || filterMix > 0.0f)
        {
            auto& f = filter.p;
            if (p.filter > 0)
                f.mode = std::clamp(p.filter - 1, 0, 2);
            f.cutoff = std::clamp(p.filterCutoff, 0.0f, 1.0f);
            f.ring = 0.92f * std::clamp(p.filterRing, 0.0f, 1.0f); // just below where it would sing by itself
            f.touch = std::clamp(p.filterTouch, 0.0f, 1.0f);
            f.noise = alive;
            take(left, right, n);
            filter.process(l.data(), r.data(), n);
            blend(p.filter > 0, filterMix, left, right, n);
        }
        if (starts(p.tape > 0, tapeMix, slept))
            tape.reset();
        if (p.tape > 0 || tapeMix > 0.0f)
        {
            const float age = std::clamp(p.tapeAge, 0.0f, 1.0f);
            auto& t = tape.p;
            if (p.tape > 0)
                t.model = std::clamp(p.tape - 1, 0, ww::Tape::kModels - 1);
            t.wow = 0.7f * age;
            t.flutter = 0.6f * age;
            t.fail = 0.8f * std::max(0.0f, age - 0.35f); // the faults come late in its life
            t.hiss = 0.1f + 0.3f * age;
            t.sat = std::clamp(p.tapeDrive, 0.0f, 1.0f);
            t.noise = alive;
            take(left, right, n);
            tape.process(l.data(), r.data(), n);
            blend(p.tape > 0, tapeMix, left, right, n);
        }
    }

private:
    static bool starts(bool on, float mix, bool slept) { return on && (mix <= 0.0f || slept); }
    void take(const float* left, const float* right, int n)
    {
        std::copy_n(left, n, l.begin());
        std::copy_n(right, n, r.begin());
    }
    // Switched on and off over a moment.
    void blend(bool on, float& mix, float* left, float* right, int n)
    {
        const float step = (on ? 1.0f : -1.0f) / (0.02f * rate);
        for (int i = 0; i < n; ++i)
        {
            mix = std::clamp(mix + step, 0.0f, 1.0f);
            left[i] += mix * (l[static_cast<size_t>(i)] - left[i]);
            right[i] += mix * (r[static_cast<size_t>(i)] - right[i]);
        }
    }
};

} // namespace gristo::sound
