// Wayward - HAZE: a reverb that can sit anywhere on the board.
//
// The tank and the four media are those of Mutable Instruments Beads (delay lengths, coefficients,
// modulation, sample rates and word lengths), re-implemented here from its open source:
//   beads/dsp/fx/reverb.h, beads/dsp/processor.cc, beads/dsp/fx/wow_and_flutter.h
//   Copyright 2014, 2017, 2018 Emilie Gillet, MIT licence (full text in LICENSES.md).
// On top of it: a smear control that un-diffuses the tank into separate taps (the idea is Mood MkII's),
// and three moods after Dark World's dark side: worn, shimmer and black. Those parts are mine.
//
// The tank runs on the master clock, asynchronously to the host. Slow the clock while it rings and the
// whole room sinks in pitch, grows and gets gritty.
#pragma once
#include "Bbd.h"

namespace ww
{
struct HazeParams
{
    bool hold = false; int mode = 0, medium = 0; // mode: 0 room, 1 worn, 2 shimmer, 3 black
    float size = 0.5f, decay = 0.6f, smear = 0.9f, modify = 0.4f, tone = 0.6f, lagMs = 10, noise = 1;
};
struct Haze
{
    // ---- one shared memory, every line a window that slides through it
    static constexpr int kMem = 1 << 15, kMask = kMem - 1, kPre = 1 << 16, kPreMask = kPre - 1, kSh = 1 << 13, kShMask = kSh - 1;
    struct Line { int at, len; };
    static constexpr Line ap1 { 0, 150 }, ap2 { 151, 214 }, ap3 { 366, 319 }, ap4 { 686, 527 }, dap1a { 1214, 2182 }, dap1b { 3397, 2690 }, del1 { 6088, 4501 }, dap2a { 10590, 2525 }, dap2b { 13116, 2197 }, del2 { 15314, 6312 };
    struct Medium { const char* name; double rate; float lp, lo, bandwidth; };
    static const Medium& medium (int i)
    {
        static const Medium m[4] { { "Bright digital", 48000, 0.60f, 0.10f, 5.0f }, { "Cold digital", 32000, 0.75f, 0.12f, 4.4f }, { "Sunny tape", 48000, 0.40f, 0.12f, 3.6f }, { "Scorched cassette", 24000, 0.40f, 0.12f, 3.1f } };
        return m[i];
    }
    double fs = 48000; std::vector<float> mem, pre, sh; int w = 0, pw = 0, sw = 0, chunk = 0; double phase = 0; BbdInputFilter in; BbdOutputFilter out; HazeParams p; Rng rng;
    float lp1 = 0, lp2 = 0, hz1 = 0, hz2 = 0, tl = 0, tr = 0, held[2] {}, master = 0, mNow = 0, lf = 15.55f, level = 0; double l1 = 0, l2 = 0.3, wowPh = 0, fluPh = 0, rndPh = 0, rndHz = 0.12, shPh = 0;
    float krt = 0.5f, k = 0.6f, klp = 0.6f, taps = 0, mod = 1, shim = 0, inG = 1, dip = 1, dipT = 1, hiss = 0, bend = 0, pd = 100, nomScale = -1, wear = 0; int dipLeft = 0, erase = 0, open = 0; float fast = 0, slow = 0; Drift dr; OnePole dc[2]; Svf tone; float rail = 1;

    void prepare (double sr, uint32_t unit, float tol)
    {
        fs = sr; mem.assign (kMem, 0.0f); pre.assign (kPre, 0.0f); sh.assign (kSh, 0.0f); in.prepare (fs); out.prepare (fs); rng.seed (unit + 4242u); dr.prepare (fs / kChunk, 1.3, unit + 77);
        Rng u; u.seed (unit + 4243u); off = 1.0f + 0.004f * tol * u.bi(); for (auto& d : dc) d.setHz (18, fs); reset();
    }
    float off = 1;
    void reset()
    {
        std::fill (mem.begin(), mem.end(), 0.0f); std::fill (pre.begin(), pre.end(), 0.0f); std::fill (sh.begin(), sh.end(), 0.0f); in.reset(); out.reset(); tone.reset();
        lp1 = lp2 = hz1 = hz2 = tl = tr = held[0] = held[1] = level = 0; phase = 0; chunk = 0; erase = open = dipLeft = 0; dip = dipT = 1; fast = slow = 0; pf2 = 1; dc[0].z = dc[1].z = 0; mNow = master; nomScale = -1; lf = wantLog();
    }
    float wantLog() const { return (float) std::log2 (medium (p.medium).rate) + (0.5f - p.size) * 2.0f; }

    float rd (const Line& l, int o) const { return mem[(size_t) ((w + l.at + o) & kMask)]; }
    void wr (const Line& l, float x) { mem[(size_t) ((w + l.at) & kMask)] = x; }
    float rdSoft (const Line& l, float o) const // four-point: a frozen room must not go dull just from being stirred
    {
        const int i = (int) o; const float f = o - (float) i, a0 = rd (l, i - 1), a1 = rd (l, i), a2 = rd (l, i + 1), a3 = rd (l, i + 2);
        const float c1 = 0.5f * (a2 - a0), c2 = a0 - 2.5f * a1 + 2.0f * a2 - 0.5f * a3, c3 = 0.5f * (a3 - a0) + 1.5f * (a1 - a2); return ((c3 * f + c2) * f + c1) * f + a1;
    }
    float pass (const Line& l, float x, float g) { const float d = rd (l, l.len), v = x + g * d; wr (l, v); return d - g * v; } // all-pass

    static float muLaw (float x) // 8 bits, spent logarithmically
    {
        const float a = std::min (1.0f, std::abs (x)), y = std::log (1 + 255 * a) * (1.0f / 5.545177f), q = std::floor (y * 127 + 0.5f) * (1.0f / 127), v = (std::exp (q * 5.545177f) - 1) * (1.0f / 255); return x < 0 ? -v : v;
    }
    float record (float x) // what the medium does to the sound on its way in
    {
        switch (p.medium) { case 0: return clampf (x, -2, 2); case 1: return std::trunc (clampf (x, -2, 2) * 4096) * (1.0f / 4096); case 2: return railClip (x * 1.3f, 1.0f) * (1 / 1.3f); default: return muLaw (railClip (x * 1.75f, 1.0f)) * (1 / 1.75f); }
    }
    float limit (float x) const // and in the loop: brickwall for the digital ones, a soft knee for tape
    {
        const float m = std::abs (x), knee = (p.medium < 2 ? 1.2f : 0.7f) * rail; if (m <= knee) return x; const float r = p.medium < 2 ? 0.15f : 0.6f; return (x > 0 ? 1.0f : -1.0f) * (knee + r * std::tanh ((m - knee) / r));
    }

    void control (float peakIn)
    {
        const Medium& m = medium (p.medium); const double dt = kChunk / fs; const float a = 0.10f * (float) std::min (1.0, dt * 3000); // knobs settle within a few ms
        const float md = p.modify, x = (md - 0.5f) * 2; const bool black = p.mode == 3 && ! p.hold; wear = p.mode == 1 ? md : 0;
        lf += (wantLog() - lf) * (float) (1.0 - std::exp (-dt / 0.05));
        // Beads' transport: one slow random sine leans on the speed of another.
        const double r0 = std::fmod (rndPh, 1.0); rndPh += rndHz * dt; if (r0 < 0.25 && rndPh >= 0.25) rndHz = 0.05 + 0.2 * rng.uni(); if (rndPh >= 1) rndPh -= 1;
        const float rm = (float) std::sin (2 * kPi * rndPh); wowPh += 0.23 * (0.5 + 1.5 * rm * rm) * dt; wowPh -= std::floor (wowPh); fluPh += 1.99 * dt; fluPh -= std::floor (fluPh);
        const float wow = (float) std::sin (2 * kPi * wowPh), flu = (float) std::sin (2 * kPi * fluPh), am = 1 - 0.4f * rm; const float w2 = wear * wear;
        bend = (p.medium == 3 ? (0.010f * wow + 0.012f * flu) * am : p.medium == 2 ? 0.0025f * wow : 0.0f) + w2 * ((0.060f * wow + 0.030f * flu) * am + 0.05f * dr.next());
        // Worn: now and then the picture tears.
        if (dipLeft > 0) { if (--dipLeft == 0) dipT = 1; } else if (wear > 0.02f && rng.uni() < (0.1f + 4.0f * w2) * dt) { dipT = 1 - wear * (0.3f + 0.65f * rng.uni()); dipLeft = (int) ((0.02 + 0.14 * rng.uni()) / dt); }
        hiss = p.noise * (w2 * 0.0011f + (p.medium == 3 ? 1.6e-4f : p.medium == 2 ? 6e-5f : 1e-6f));
        // Black: whatever is loud enough wipes the room and is then held.
        fast = std::max (fast * (float) std::exp (-dt / 0.05), peakIn); const float thr = p.decay > 0.985f ? 1e9f : 0.006f * std::pow (80.0f, p.decay);
        if (black && fast > thr && fast > slow * 1.5f && erase <= 0) { erase = 9400; open = 14000; } slow += (fast - slow) * (float) (1.0 - std::exp (-dt / (fast > slow ? 0.12 : 0.25)));
        const float room = m.lo + (0.985f - m.lo) * std::pow (p.decay, 1.35f), hush = p.mode == 1 ? 1 - 0.4f * wear : 1.0f;
        float tk = room, tlp = clampf (m.lp * std::exp2 ((p.tone - 0.6f) * 4.0f) * hush, 0.03f, 1.0f), ti = 1;
        if (black) { tk = erase > 0 ? 0.85f * md : 1.0f; ti = open > 0 ? 1.0f : 0.0f; tlp = open > 0 ? 0.9f : 1.0f; }
        if (p.hold) { tk = 1; ti = 0; tlp = 1; }
        const float fastA = black || p.hold ? 0.5f : 1.0f; krt += std::min (1.0f, a * 1.5f) * fastA * (tk - krt); if ((p.hold || black) && krt > 0.999f && tk == 1) krt = 1; makeUp += a * ((p.mode == 3 ? 0.62f : 1.2f) - makeUp); klp += a * (tlp - klp); inG += a * (ti - inG);
        k += a * (0.66f * std::pow (p.smear, 1.15f) - k); taps += a * ((1 - p.smear) * (1 - p.smear) - taps);
        mod += a * ((p.mode == 0 ? 0.1f + 5.0f * md * md : 1.0f) - mod); shim += a * ((p.mode == 2 && ! p.hold ? x : 0.0f) - shim); { // The pre-delay slides like a tape head, as long as it can keep up. A real jump is a fade to the new place instead.
            const float want = (float) (p.lagMs * 0.001 * m.rate) + 1; if (pf2 >= 1) { if (std::abs (want - pd) > 900) { pd2 = pd; pd = want; pf2 = 0; } else pd += 0.02f * (want - pd); } }
        // Bandwidth goes with the nominal rate, but lags behind it: big rooms keep some aliasing.
        const float ns = clampf (m.bandwidth * (float) std::pow (std::exp2 ((0.5 - p.size) * 2.0 + std::round (master * 12) / 12.0), 0.55), 0.9f, 5.2f); if (std::abs (ns - nomScale) > 0.01f * ns) { nomScale = ns; in.setScale (ns); out.setScale (ns); }
        tone.set (std::min (700.0 * std::exp2 (5.2 * (double) p.tone), 19000.0), 0.8, fs);
    }

    // Wet only.
    void process (const float* L, const float* R, float* oL, float* oR, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (chunk-- <= 0) { chunk = kChunk - 1; control (peak); peak = 0; }
            const float x = 0.5f * (L[i] + R[i]); peak = std::max (peak, std::abs (x)); mNow += 0.02f * (master - mNow);
            in.begin (0, x); in.begin (1, 0); out.beginSample(); const double per = std::exp2 ((double) clampf (lf + mNow + bend, 10.5f, 17.0f)) * off / fs; double ph = phase, at = 0;
            for (;;)
            {
                const double dt = (1.0 - ph) / per; if (at + dt > 1.0) { ph += (1.0 - at) * per; break; }
                at += dt; ph = 0; const float t = (float) std::min (at, 1.0); float v, z; in.at (t, v, z); tick (record (v));
                const float a = tl * dip, b = tr * dip, d0 = a - held[0], d1 = b - held[1]; held[0] = a; held[1] = b; out.step (t, d0, d1);
            }
            phase = ph; oL[i] = tone.lp (0, dc[0].hp (out.read (0))); oR[i] = tone.lp (1, dc[1].hp (out.read (1))); level += 0.001f * (std::abs (oL[i]) + std::abs (oR[i]) - level);
        }
    }
    float peak = 0, pd2 = 100, pf2 = 1;
    float before (float d) const { const int i = (int) d; return lerp (pre[(size_t) ((pw - i) & kPreMask)], pre[(size_t) ((pw - i - 1) & kPreMask)], d - (float) i); }
    void tick (float x)
    {
        w = (w - 1) & kMask; pw = (pw + 1) & kPreMask; pre[(size_t) pw] = x; if (erase > 0) --erase; if (open > 0) --open; dip += 0.004f * (dipT - dip);
        x = before (pd); if (pf2 < 1) { pf2 = std::min (1.0f, pf2 + 0.0014f); x = lerp (before (pd2), x, pf2 * pf2 * (3 - 2 * pf2)); } x *= inG;
        l1 += 0.5 / 48000; if (l1 >= 1) l1 -= 1; l2 += 0.3 / 48000; if (l2 >= 1) l2 -= 1; if ((w & 31) == 0) { s1 = (float) std::cos (2 * kPi * l1); s2 = (float) std::cos (2 * kPi * l2); } o1 += 0.03f * (s1 - o1); o2 += 0.03f * (s2 - o2);
        x += hiss * rng.gauss(); if (std::abs (shim) > 0.02f) x += shifted();
        // Beads' stir: a wandering tap is written back into the middle of the first diffuser.
        mem[(size_t) ((w + ap1.at + 100) & kMask)] = lerp (rd (ap1, 100), rdSoft (ap1, 50 + 40 * o1), std::min (1.0f, k * 1.5f));
        float a = pass (ap1, x, k); a = pass (ap2, a, k); a = pass (ap3, a, k); a = pass (ap4, a, k);
        const float m1 = std::min (mod, 4.0f);
        float l = a + krt * rdSoft (del2, 6100 + 50 * m1 * o2); lp1 += klp * (l - lp1); l = guard (hz1, lp1); l = pass (dap1a, l, -k); l = limit (pass (dap1b, l, k));
        float r = a + krt * rdSoft (del1, 4290 + 40 * m1 * o1); lp2 += klp * (r - lp2); r = guard (hz2, lp2); r = pass (dap2a, r, k); r = limit (pass (dap2b, r, -k));
        wr (del1, l); wr (del2, r);
        // Without smear the lines are plain delays. More places to listen turn them into a cluster of echoes.
        tl = l + taps * (0.8f * rd (dap1a, 733) + 0.6f * rd (dap2b, 1021) + 0.7f * rd (del1, 1187) + 0.5f * rd (del1, 3313)); tr = r + taps * (0.8f * rd (dap2a, 1601) + 0.6f * rd (dap1b, 1433) + 0.7f * rd (del2, 1571) + 0.5f * rd (del2, 4019));
        tl *= makeUp; tr *= makeUp; sw = (sw + 1) & kShMask; sh[(size_t) sw] = 0.5f * (l + r);
    }
    float makeUp = 1.2f, s1 = 1, s2 = 1, o1 = 0, o2 = 0, shHp = 0, shLp = 0;
    float guard (float& z, float x) { if (p.hold || p.mode == 3) return x; z += 0.0026f * (x - z); return x - z; } // ~20 Hz: keeps the low shimmer from piling up
    // An octave up or down made the old way: two heads gliding over a short tape loop.
    float shifted()
    {
        const bool up = shim > 0; const float len = up ? 3000.0f : 4200.0f; shPh += (up ? 1.0 : 0.5) / len; if (shPh >= 1) shPh -= 1; float y = 0;
        for (int h = 0; h < 2; ++h) { double q = shPh + 0.5 * h; if (q >= 1) q -= 1; const float d = 2 + len * (float) (up ? 1 - q : q), g = 0.5f - 0.5f * (float) std::cos (2 * kPi * q); const int i = (int) d; const float f = d - (float) i; y += g * lerp (sh[(size_t) ((sw - i) & kShMask)], sh[(size_t) ((sw - i - 1) & kShMask)], f); }
        shLp += 0.35f * (y - shLp); shHp += 0.012f * (shLp - shHp); return std::min (1.0f, std::abs (shim)) * (up ? 1.25f : 0.75f) * krt * (shLp - shHp);
    }
};
} // namespace ww
