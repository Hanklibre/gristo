// Wayward - ECHO: a full analogue delay (two 4096-stage chips in series) with a sequenced clock.
// This is the Thermae behaviour as such: stepping the clock re-pitches whatever is already in the
// chips, new notes come out untouched, INT 2 stacks on INT 1, and the base step jumps back home.
#pragma once
#include "Bbd.h"

namespace ww
{
struct EchoParams
{
    float timeMs = 380, regen = 0.35f, lpf = 0.6f, glide = 0, wobble = 0.15f, noise = 1, breath = 0.25f;
    int int1 = 0, int2 = 0;             // semitones, 0 = step skipped
    int len[3] { 0, 0, 0 };             // 0 quarter, 1 dotted eighth, 2 eighth (of the echo time)
    bool hold = false;                  // runaway oscillation
};
struct Echo
{
    static constexpr int kCells = 4096;
    double fs = 48000, now = 0; BbdChip<kCells> chip; BbdInputFilter in; BbdOutputFilter out; Compander comp;
    Svf lpf, hp; float fb[2] {}, lf = 13, seqLog = 0, wob = 0; int chunk = 0; double stepLeft = 0; int step = 0;
    float regenNow = 0, master = 0, mNow = 0; int moves = 0; OnePole dc[2]; Drift slow, twitch; EchoParams p; Rng rng; double lfoPh = 0; NoiseBed bed; float heard = 0;

    void prepare (double sampleRate, uint32_t unit, float tol)
    {
        fs = sampleRate; in.prepare (fs); out.prepare (fs); comp.prepare (fs, 1.0); bed.prepare (fs, unit + 641u);
        Rng u; u.seed (unit * 3u + 77u); chip.ch.forStages (8192, u, tol); chip.rng.seed (unit + 1234u);
        slow.prepare (fs / kChunk, 0.7, unit + 3); twitch.prepare (fs / kChunk, 7.0, unit + 4); rng.seed (unit + 8);
        const float s = 1.0f + 0.06f * tol * u.bi(); in.setScale (s); out.setScale (s);
        for (auto& d : dc) d.setHz (20, fs);
        reset();
    }
    void reset()
    {
        in.reset(); out.reset(); comp.reset(); lpf.reset(); hp.reset(); fb[0] = fb[1] = 0; now = 0; chunk = 0; step = 0; seqLog = 0;
        stepLeft = p.timeMs * 0.001 * fs * (p.len[0] == 0 ? 1.0 : p.len[0] == 1 ? 0.75 : 0.5); // always starts on the base step
        lf = (float) std::log2 (kCells / (p.timeMs * 0.001)); chip.reset (lf); chip.gain = 1; dc[0].z = dc[1].z = 0;
        hp.set (60, 0.7, fs);
    }
    void control()
    {
        static const float lens[] { 1.0f, 0.75f, 0.5f };
        stepLeft = std::max (0.0, stepLeft - kChunk * std::exp2 ((double) mNow)); // the sequence runs on the same clock
        if (p.int1 == 0 && p.int2 == 0) step = 0;
        else if (stepLeft <= 0)
        {
            do step = (step + 1) % 3; while ((step == 1 && p.int1 == 0) || (step == 2 && p.int2 == 0)); ++moves;
            stepLeft += p.timeMs * 0.001 * fs * lens[p.len[step]];
            if (stepLeft < 0) stepLeft = 0;
        }
        seqLog = (step == 0 ? 0.0f : step == 1 ? (float) p.int1 : (float) (p.int1 + p.int2)) / 12.0f;
        lfoPh += 0.9 * kChunk / fs; lfoPh -= std::floor (lfoPh);
        const float w = p.wobble * p.wobble;
        wob = w * (0.035f * (float) std::sin (2 * kPi * lfoPh) + 0.03f * slow.next()) + w * p.wobble * 0.02f * twitch.next();
        chip.updateLosses (std::exp2 (lf + mNow), p.noise * 0.3f); const float slowness = std::sqrt (clampf ((float) (kCells / std::exp2 ((double) (lf + mNow))) / 0.38f, 0.1f, 14.0f)); bed.set (p.noise * 5.0e-4f * slowness, 4200.0f / std::pow (std::max (slowness, 0.6f), 0.4f), p.breath);
        lpf.set (std::min (180.0 * std::pow (55.0, (double) p.lpf), 9900.0), 0.75 + 0.9 * (1.0 - std::abs (2.0 * p.lpf - 1.0)), fs);
    }
    void process (const float* L, const float* R, float* oL, float* oR, int n) // wet only
    {
        const float gl = p.glide <= 0.001f ? 0.0015f : 0.0015f + p.glide * p.glide * 1.2f;
        const float k = (float) (1.0 - std::exp (-1.0 / (gl * fs))), kr = (float) (1.0 - std::exp (-1.0 / (0.02 * fs)));
        for (int i = 0; i < n; ++i)
        {
            if (chunk-- <= 0) { chunk = kChunk - 1; control(); }
            regenNow += kr * ((p.hold ? 1.18f : p.regen * 1.12f) - regenNow);
            float l = railClip (L[i] + fb[0] * regenNow, 1.8f), r = railClip (R[i] + fb[1] * regenNow, 1.8f);
            comp.compress (l, r);
            in.begin (0, l); in.begin (1, r); out.beginSample();
            const float target = clampf ((float) std::log2 (kCells / (p.timeMs * 0.001)) + seqLog, 6.6f, 18.6f);
            lf += (target - lf) * k;
            mNow += 0.02f * (master - mNow); const float f = clampf (lf + wob + mNow, 5.0f, 18.8f);
            chip.run (now, f, std::exp2 (f) / fs, in, out, true);
            float a = out.read (0), b = out.read (1);
            comp.expand (a, b); heard += 0.002f * (std::abs (a) - heard); bed.add (heard, a, b);
            a = lpf.lp (0, hp.hp (0, a)); b = lpf.lp (1, hp.hp (1, b));
            fb[0] = a; fb[1] = b; oL[i] = a; oR[i] = b; now += 1.0;
        }
    }
};
} // namespace ww
