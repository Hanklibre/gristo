#pragma once

// Space: every mixer channel makes room for the others, band by band.
//
// Each channel (every drum of the kit, the three arps, the chords, Rings, and the
// delay, Beads and reverb returns) has a
// dynamic EQ of sixteen bells, 40 Hz to 16 kHz. Each bell is pulled down by how loud the *other*
// channels are in its band, the way a track under Trackspacer yields to its
// sidechain. Here every channel is everyone else's sidechain at once: the bus a
// channel listens to is the sum of all the others, so a snare can give way to the
// kick inside the kit as well as a bass to the whole kit. How much each one yields is its
// own Space amount, so a bass can step out of the kick's way while the kick stands
// its ground. The returns only listen: they step aside for the dry channels (a
// ducked reverb, a delay that blooms in the gaps) but are left out of the bus the dry
// channels hear, so turning a return's Yield up never moves the parts.
//
// Zero latency: the bells are minimum-phase filters (state-variable bells, after
// Andrew Simper's "SvfLinearTrapOptimised2"), and the cuts lag the analysis by one
// sample, well inside the detectors' own attack. The analysis runs on each
// channel's own signal before its bells, so two channels ducking each other never
// feed back into a pump.

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "gristo/sound/Sound.h"

namespace gristo::sound {

// `Return0`: the first channel that only listens (none: `Channels`).
template <int Channels, int Return0>
class SpaceOf
{
public:
    static constexpr int kChannels = Channels;
    static constexpr int kBands = kSpaceBands;

    void prepare(float sampleRate)
    {
        sampleRate_ = sampleRate;
        const float nyquist = 0.45f * sampleRate;
        for (int b = 0; b < kBands; ++b)
        {
            const float hz = std::min(bandHz(b), nyquist);
            g_[b] = std::tan(3.14159265f * hz / sampleRate);
            // The detectors: as fast as the band allows (a 40 Hz band cannot be read in
            // less than a cycle or two without its level wobbling at twice its pitch).
            attackSeconds_[b] = std::max(0.004f, 1.5f / hz);
            const float g = g_[b];
            detectA1_[b] = 1.0f / (1.0f + g * (g + kDetectK));
            detectA2_[b] = g * detectA1_[b];
            detectA3_[b] = g * detectA2_[b];
        }
        setTime(time_);
        reset();
    }

    void reset()
    {
        for (auto& ch : ch_)
            ch = Channel {};
        for (auto& c : cut_)
            c.fill(0.0f);
        counter_ = 0;
        steadyAge_ = 0;
        for (auto& ch : ch_)
            setFlat(ch);
    }

    // How much each channel yields (0..1), the deepest cut (dB) and its Time: how
    // long the cuts hold (0 = 10 ms, they breathe with every hit; 0.9 = 3 s; 1 = no
    // envelope at all, see setTime).
    void setParams(const std::array<float, kChannels>& yield, float depthDb, float time)
    {
        yield_ = yield;
        depthDb_ = std::clamp(depthDb, 0.0f, 24.0f);
        if (time != time_)
            setTime(time);
    }

    // The release a Time setting gives, in seconds (for the knob's readout); infinity
    // at the top.
    static float releaseSeconds(float time)
    {
        time = std::clamp(time, 0.0f, 1.0f);
        if (time >= 1.0f)
            return std::numeric_limits<float>::infinity();
        return time <= kEnvelopeTop ? 0.01f * std::pow(300.0f, time / kEnvelopeTop)
                                    : 3.0f * std::pow(kSteadySeconds / 3.0f, (time - kEnvelopeTop) / (1.0f - kEnvelopeTop));
    }

    // Engaged at all: when nothing yields (and every cut has let go) the whole thing
    // costs nothing.
    bool active() const { return active_; }

    // Once per sample, before the channels: every few samples turns the analysis into
    // new cuts.
    void beginSample()
    {
        if (counter_-- > 0)
            return;
        counter_ = kUpdateEvery - 1;
        update();
    }

    // One channel's sample, in place: analysed, then cut. `heard` scales what the
    // analysis hears, for a channel cut before a gain stage (the drums, before the kit
    // bus): the others are weighed against it as it will finally sound.
    void process(int channel, float& left, float& right, float heard = 1.0f)
    {
        if (!active_)
            return;
        Channel& ch = ch_[static_cast<size_t>(channel)];
        ch.fed = true;
        // Analysis on the mid, before the bells.
        const float mid = 0.5f * (left + right) * heard;
        for (int b = 0; b < kBands; ++b)
        {
            const float band = ch.detect[b].bandPass(mid, detectA1_[b], detectA2_[b], detectA3_[b]) * kDetectK;
            const float power = band * band;
            float& env = ch.power[b];
            env += (power - env) * (steady_ ? steadyCoef_ : power > env ? attack_[b] : release_);
        }
        if (!ch.cutting)
            return;
        for (int b = 0; b < kBands; ++b)
        {
            const Bell& bell = ch.bell[b];
            if (bell.m1 == 0.0f && ch.quiet[b])
                continue;
            left = ch.left[b].bell(left, bell);
            right = ch.right[b].bell(right, bell);
        }
    }

    // The cut on a channel's band right now, in dB (0 = untouched), for meters.
    float cutDb(int channel, int band) const { return cut_[static_cast<size_t>(channel)][static_cast<size_t>(band)]; }
    static float bandHz(int band) { return 40.0f * std::pow(400.0f, static_cast<float>(band) / (kBands - 1)); }

private:
    static constexpr int kUpdateEvery = 16;
    // Time: up to kEnvelopeTop the cuts follow the music (fast attack, a release from
    // 10 ms to 3 s); above it attack and release both slow toward kSteadySeconds, until
    // at the top the cuts are a steady EQ drawn from the long-run balance of the mix,
    // with no envelope left to pump.
    static constexpr float kEnvelopeTop = 0.9f, kSteadySeconds = 8.0f;
    static constexpr float kBellQ = 2.2f;   // about 0.65 octave: neighbouring bells just meet
    static constexpr float kDetectQ = 2.2f;
    static constexpr float kDetectK = 1.0f / kDetectQ; // the band-pass at unity gain
    // A channel gives way where the others outweigh it: the cut starts when they are
    // kLeadDb under it in that band and is full when they are kOverDb over it. Two
    // channels equally loud in a band both give a little; the one that dominates a band
    // keeps it. Bands quieter than kFloorDb (power, dBFS) don't count, so a tail
    // fading out doesn't hollow anything.
    static constexpr float kLeadDb = 6.0f, kOverDb = 12.0f;
    static constexpr float kFloorDb = -60.0f, kFloorRangeDb = 20.0f;
    static float smooth(float t)
    {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    struct Bell
    {
        float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, m1 = 0.0f;
    };
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        float bandPass(float x, float a1, float a2, float a3)
        {
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return v1;
        }
        float bell(float x, const Bell& c)
        {
            const float v3 = x - ic2;
            const float v1 = c.a1 * ic1 + c.a2 * v3;
            const float v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return x + c.m1 * v1;
        }
    };
    struct Channel
    {
        std::array<Svf, kBands> detect {}, left {}, right {};
        std::array<Bell, kBands> bell {};
        std::array<float, kBands> power {};
        std::array<bool, kBands> quiet {};
        bool fed = false, cutting = false;
    };

    void setTime(float time)
    {
        time_ = std::clamp(time, 0.0f, 1.0f);
        const float steady = std::clamp((time_ - kEnvelopeTop) / (1.0f - kEnvelopeTop), 0.0f, 1.0f);
        const float release = time_ >= 1.0f ? kSteadySeconds : releaseSeconds(time_);
        // At the top: one long average, attack and release alike. It starts as a plain
        // mean of everything since (1/n), so the steady EQ forms within a bar or two
        // instead of slowly sliding in over kSteadySeconds.
        if (time_ >= 1.0f && !steady_)
            steadyAge_ = 0;
        steady_ = time_ >= 1.0f;
        release_ = 1.0f - std::exp(-1.0f / (release * sampleRate_));
        for (int b = 0; b < kBands; ++b)
        {
            const float attack = attackSeconds_[b] * std::pow(kSteadySeconds / attackSeconds_[b], steady);
            attack_[b] = 1.0f - std::exp(-1.0f / (attack * sampleRate_));
        }
    }

    void setFlat(Channel& ch)
    {
        for (int b = 0; b < kBands; ++b)
        {
            ch.bell[b] = Bell {};
            ch.quiet[b] = true;
        }
        ch.cutting = false;
    }

    void update()
    {
        bool anyYield = false;
        for (float y : yield_)
            anyYield = anyYield || y > 0.0f;
        bool anyCut = false;
        for (const auto& c : cut_)
            for (float v : c)
                anyCut = anyCut || v < -0.01f;
        const bool wasActive = active_;
        active_ = anyYield || anyCut;
        if (!active_)
            return;
        if (!wasActive)
        {
            steadyAge_ = 0;
            for (auto& ch : ch_)
            {
                ch.power.fill(0.0f);
                for (auto& d : ch.detect)
                    d = Svf {};
            }
        }

        if (steady_)
        {
            steadyAge_ = std::min(steadyAge_ + kUpdateEvery, 1 << 30);
            steadyCoef_ = std::max(1.0f / static_cast<float>(steadyAge_), release_);
        }
        // A channel that played nothing for a whole update has gone quiet: its level
        // falls as if it had been fed silence, and its filters start clean next time.
        const float silentFall = std::pow(1.0f - (steady_ ? steadyCoef_ : release_), static_cast<float>(kUpdateEvery));
        std::array<float, kBands> total {}; // the dry channels: what everyone yields to
        for (int c = 0; c < kChannels; ++c)
        {
            Channel& ch = ch_[static_cast<size_t>(c)];
            if (!ch.fed)
            {
                for (int b = 0; b < kBands; ++b)
                    ch.power[b] *= silentFall;
                for (auto& d : ch.detect)
                    d = Svf {};
            }
            if (c < Return0)
                for (int b = 0; b < kBands; ++b)
                    total[b] += ch.power[b];
        }

        // Each channel's cuts, from the others' level band by band. The cut glides
        // toward its target at the same pace as the detectors, so nothing zips.
        constexpr float kGlide = 0.5f;
        for (int c = 0; c < kChannels; ++c)
        {
            Channel& ch = ch_[static_cast<size_t>(c)];
            const float amount = std::clamp(yield_[static_cast<size_t>(c)], 0.0f, 1.0f) * depthDb_;
            auto& cuts = cut_[static_cast<size_t>(c)];
            bool cutting = false;
            for (int b = 0; b < kBands; ++b)
            {
                const float others = c < Return0 ? std::max(total[b] - ch.power[b], 0.0f) : total[b];
                const float othersDb = 10.0f * std::log10(others + 1.0e-12f);
                const float ownDb = 10.0f * std::log10(ch.power[b] + 1.0e-12f);
                const float t = smooth((othersDb - ownDb + kLeadDb) / (kLeadDb + kOverDb))
                              * smooth((othersDb - kFloorDb) / kFloorRangeDb);
                const float target = -amount * t;
                cuts[b] += (target - cuts[b]) * kGlide;
                if (cuts[b] > -0.005f && target == 0.0f)
                    cuts[b] = 0.0f;
                const float gain = std::pow(10.0f, cuts[b] / 20.0f);
                Bell& bell = ch.bell[b];
                if (gain >= 0.9999f)
                {
                    bell.m1 = 0.0f;
                    // Its filters can rest once their own ringing has died away.
                    ch.quiet[b] = true;
                    continue;
                }
                if (ch.quiet[b])
                {
                    ch.left[b] = Svf {};
                    ch.right[b] = Svf {};
                    ch.quiet[b] = false;
                }
                // Simper's bell: A = sqrt(gain), k = 1 / (Q A), mix = k (A^2 - 1).
                const float a = std::sqrt(gain);
                const float k = 1.0f / (kBellQ * a);
                const float g = g_[b];
                bell.a1 = 1.0f / (1.0f + g * (g + k));
                bell.a2 = g * bell.a1;
                bell.a3 = g * bell.a2;
                bell.m1 = k * (gain - 1.0f);
                cutting = true;
            }
            ch.cutting = cutting;
            ch.fed = false;
        }
    }

    float sampleRate_ = 48000.0f;
    std::array<Channel, kChannels> ch_ {};
    std::array<std::array<float, kBands>, kChannels> cut_ {};
    std::array<float, kChannels> yield_ {};
    float depthDb_ = 9.0f, time_ = kSpaceDefaultTime, release_ = 0.001f;
    std::array<float, kBands> g_ {}, attack_ {}, attackSeconds_ {}, detectA1_ {}, detectA2_ {}, detectA3_ {};
    int counter_ = 0, steadyAge_ = 0;
    float steadyCoef_ = 1.0f;
    bool active_ = false, steady_ = false;
};

// The kit's mixer: the drums, the synths in order, Rings, the returns.
using Space = SpaceOf<kSpaceChannels, kSpaceReturn0>;

} // namespace gristo::sound
