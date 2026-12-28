// Wayward - FILTER: a low-pass gate that opens as you play. The circuit is Buchla's: a Sallen-Key pair with 4.7 nF in
// the feedback leg, 1 nF to ground, and one light-dependent resistor in both arms. A lamp shines on it. It lights up
// quickly and forgets slowly, slower still in the dark, and that is the whole charm.
#pragma once
#include "PitchBrain.h"

namespace ww
{
struct FilterParams { int mode = 0; float cutoff = 0.25f, ring = 0.3f, touch = 0.6f, fall = 0.4f, wander = 0.15f, mix = 1; bool inKey = false; int key = 0, scale = 0; float noise = 1, sag = 0; };
struct Filter
{
    enum Mode { Gate, LowPass, BandPass };
    static constexpr float kSpread = 2.16795f; // sqrt (4.7 nF / 1 nF)
    double fs = 48000; FilterParams p; HalfBand up { 0.04 }, dn[2] { HalfBand { 0.04 }, HalfBand { 0.04 } }; Drift drift; Rng rng;
    float env = 0, kUp = 0, kDn = 0, z = 0, t = 0.01f, tGoal = 0.01f, vca = 0, vcaGoal = 0, tol[2] { 1, 1 }, sy[2] {}, sw[2] {}, y[2] {}, wLow = 1, wBand = 0, wGate = 1, ringNow = 0.3f, mixNow = 1, rail = 1; int chunk = 0, note = -1; bool fresh = true;

    void prepare (double sr, uint32_t unit, float tolerance)
    {
        fs = sr; Rng u; u.seed (unit * 3u + 71u); for (auto& v : tol) v = 1.0f + 0.025f * tolerance * u.bi(); rng.seed (unit + 72u); drift.prepare (fs / kChunk, 1.1, unit + 73u);
        kUp = (float) (1.0 - std::exp (-1.0 / (0.0007 * fs))); kDn = (float) (1.0 - std::exp (-1.0 / (0.045 * fs))); reset();
    }
    void reset() { up.reset(); for (auto& d : dn) d.reset(); env = 0; chunk = 0; note = -1; fresh = true; for (int c = 0; c < 2; ++c) sy[c] = sw[c] = y[c] = 0; }

    // The original runs from 70 Hz to 7 kHz. This lamp is a little brighter, so the gate can open all the way.
    static float hzOf (float light) { return 65.0f * std::exp2 (7.8f * light); }
    static float lightOf (float hz) { return std::log2 (hz / 65.0f) / 7.8f; }

    void control()
    {
        const float dt = (float) (kChunk / fs), e = touchOf (env); float want = clampf (p.cutoff + p.touch * e + 0.32f * p.wander * drift.next() - 0.06f * p.sag, 0.0f, 1.0f);
        if (p.inKey)
        {
            // The ring lands on notes of DUET's key. It has to be well past halfway before it takes the next one.
            const float m = 69 + 12 * std::log2 (hzOf (want) / 440); const int n = KeyMap::nearest (m, p.key, p.scale);
            if (note < 0 || ! KeyMap::holds (note, p.key, p.scale) || std::abs (m - (float) note) > std::abs (m - (float) n) + 0.35f) note = n;
            want = lightOf (440 * std::exp2 (((float) note - 69) / 12));
        }
        else note = -1;
        const float tau = want > z ? 0.009f : (0.02f + 0.9f * p.fall * p.fall) * (1 + 1.6f * (1 - clampf (z, 0, 1)));
        if (fresh) z = want; else z += (want - z) * (1 - std::exp (-dt / tau)); if (std::abs (want - z) < 1e-5f) z = want;
        const float hz = std::min (hzOf (z), (float) (fs * 0.42)); tGoal = std::tan ((float) kPi * hz / (float) (2 * fs));
        // The same resistor against 10 kOhm turns the volume down with the tone.
        const float r = 4.6126e8f / (2 * (float) kPi * hz); vcaGoal = std::min (1.0f, 2 / (1 + 2 * r / 1.0e4f)); if (fresh) { t = tGoal; vca = vcaGoal; ringNow = p.ring; mixNow = p.mix; weights (1); fresh = false; }
    }
    void weights (float k) { wLow += k * ((p.mode != BandPass ? 1.0f : 0.0f) - wLow); wBand += k * ((p.mode == BandPass ? 1.7f : 0.0f) - wBand); wGate += k * ((p.mode == Gate ? 1.0f : 0.0f) - wGate); }

    float tick (int c, float in, float lim)
    {
        // Op-amp in the feedback leg: K below 1.4255 rings, above it sings, and its own rails keep it in hand.
        const float K = 0.8f + 0.66f * ringNow, k = std::abs (y[c]) > 1e-6f ? K * railClip (y[c], lim) / y[c] : K;
        const float g = std::min (t * tol[c], 3.0f), A = kSpread * g, B = g / kSpread;
        const float y1 = (sy[c] * (1 + 2 * B) + A * (sw[c] + B * in)) / (1 + 2 * B - A * (k - 1) + A * B), w1 = (sw[c] + B * (in - (2 * k - 1) * y1)) / (1 + 2 * B);
        sy[c] = 2 * y1 - sy[c]; sw[c] = 2 * w1 - sw[c]; y[c] = y1;
        return (wLow * y1 + wBand * (w1 + (k - 1) * y1)) * (1 + wGate * (vca - 1));
    }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float in = std::max (std::abs (L[i]), std::abs (R[i])); env += (in > env ? kUp : kDn) * (in - env);
            if (chunk-- <= 0) { chunk = kChunk - 1; control(); }
            t += 0.06f * (tGoal - t); vca += 0.06f * (vcaGoal - vca); ringNow += 0.004f * (p.ring - ringNow); mixNow += 0.004f * (p.mix - mixNow); weights (0.004f);
            const float lim = 0.95f * rail; float* ch[2] { L, R };
            for (int c = 0; c < 2; ++c) { float a, b; up.up (c, ch[c][i] + (1e-7f + 1.6e-5f * p.noise) * rng.gauss(), a, b); a = tick (c, a, lim); b = tick (c, b, lim); ch[c][i] += mixNow * (dn[0].down (c, a, b) - ch[c][i]); }
        }
    }
    float open() const { return clampf (z, 0, 1); }
};
} // namespace ww
