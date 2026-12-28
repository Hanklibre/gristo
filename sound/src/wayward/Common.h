// Wayward - shared DSP building blocks. No JUCE in this folder: it all runs in the offline tests too.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ww
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kChunk = 16; // control-rate block, in host samples

inline float clampf (float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed (uint32_t v) { s = v * 2654435761u + 0x9E3779B9u; if (s == 0) s = 1; for (int i = 0; i < 4; ++i) next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }        // 0..1
    float bi() { return uni() * 2.0f - 1.0f; }                                  // -1..1
    float gauss() { return (uni() + uni() + uni() + uni() - 2.0f) * 1.7320508f; } // ~unit variance
};

// How hard something is played, 0..1, from its peak level: -45 dB is nothing, -9 dB is everything.
inline float touchOf (float peak) { return clampf ((20.0f * std::log10 (peak + 1e-6f) + 45.0f) / 36.0f, 0.0f, 1.0f); }

// One-pole smoother / RC low-pass.
struct OnePole
{
    float z = 0, a = 1;
    void setTau (double seconds, double rate) { a = seconds <= 0 ? 1.0f : (float) (1.0 - std::exp (-1.0 / (seconds * rate))); }
    void setHz (double hz, double rate) { a = (float) (1.0 - std::exp (-2.0 * kPi * std::min (hz, rate * 0.49) / rate)); }
    float lp (float x) { z += a * (x - z); return z; }
    float hp (float x) { return x - lp (x); }
};

// Zero-delay-feedback state-variable filter.
struct Svf
{
    float g = 0.1f, k = 1.0f, a1 = 0, a2 = 0, a3 = 0;
    float s1[2] {}, s2[2] {};
    void set (double hz, double q, double fs)
    {
        g = (float) std::tan (kPi * std::min (hz, fs * 0.47) / fs);
        k = (float) (1.0 / q);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void reset() { s1[0] = s1[1] = s2[0] = s2[1] = 0; }
    void tick (int c, float x, float& lp, float& bp, float& hp)
    {
        const float v3 = x - s2[c];
        const float v1 = a1 * s1[c] + a2 * v3;
        const float v2 = s2[c] + a2 * s1[c] + a3 * v3;
        s1[c] = 2.0f * v1 - s1[c];
        s2[c] = 2.0f * v2 - s2[c];
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    float lp (int c, float x) { float l, b, h; tick (c, x, l, b, h); return l; }
    float hp (int c, float x) { float l, b, h; tick (c, x, l, b, h); return h; }
};

// Slow, organic drift: a smoothed random walk that is pulled back to centre. Output is roughly -1..1.
struct Drift
{
    Rng rng; float target = 0, z1 = 0, z2 = 0, a = 0.01f; int count = 0, period = 100;
    void prepare (double rate, double hz, uint32_t seed)
    {
        rng.seed (seed);
        period = std::max (1, (int) (rate / hz));
        a = (float) (1.0 - std::exp (-2.0 * kPi * hz * 0.7 / rate));
        count = (int) (rng.uni() * (float) period);
    }
    float next()
    {
        if (--count <= 0) { target = rng.bi(); count = (int) ((0.4f + 1.2f * rng.uni()) * (float) period); }
        z1 += a * (target - z1); z2 += a * (z1 - z2);
        return z2 * 1.4f;
    }
};

// Polyphase IIR half-band, minimum phase like the analogue filters around it (no linear-phase pre-ringing).
struct HalfBand
{
    static constexpr int N = 8;
    float c[N] {}, x[2][N] {}, y[2][N] {};
    float delay[2] {};

    explicit HalfBand (double transition = 0.04)
    {
        double k = std::tan ((1.0 - transition * 2.0) * kPi / 4.0); k *= k;
        const double kk = std::pow (1.0 - k * k, 0.25);
        const double e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const int order = N * 2 + 1;
        for (int i = 0; i < N; ++i)
        {
            const int m = i + 1;
            double num = 0, den = 0, t; int sgn = 1, j = 0;
            do { t = std::pow (q, j * (j + 1)) * std::sin ((2 * j + 1) * m * kPi / order) * sgn; num += t; sgn = -sgn; ++j; } while (std::abs (t) > 1e-100 && j < 40);
            sgn = -1; j = 1;
            do { t = std::pow (q, j * j) * std::cos (2 * j * m * kPi / order) * sgn; den += t; sgn = -sgn; ++j; } while (std::abs (t) > 1e-100 && j < 40);
            const double w = num * std::pow (q, 0.25) / (den + 0.5), w2 = w * w;
            const double r = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
            c[i] = (float) ((1.0 - r) / (1.0 + r));
        }
    }
    void reset() { std::memset (x, 0, sizeof x); std::memset (y, 0, sizeof y); delay[0] = delay[1] = 0; }

    float path (int ch, int start, float in)
    {
        for (int i = start; i < N; i += 2)
        {
            const float o = (in - y[ch][i]) * c[i] + x[ch][i];
            x[ch][i] = in; y[ch][i] = o; in = o;
        }
        return in;
    }
    void up (int ch, float in, float& o0, float& o1) { o0 = path (ch, 0, in); o1 = path (ch, 1, in); }
    float down (int ch, float i0, float i1)
    {
        const float a = path (ch, 0, i1), b = path (ch, 1, i0);
        return 0.5f * (a + b);
    }
};

// 4x oversampling around a per-sample function f(channel, sample).
struct Over4
{
    HalfBand u1 { 0.04 }, u2 { 0.15 }, d2 { 0.15 }, d1 { 0.04 };
    void reset() { u1.reset(); u2.reset(); d1.reset(); d2.reset(); }
    template <typename F> float process (int ch, float x, F&& f)
    {
        float a, b, s[4];
        u1.up (ch, x, a, b);
        u2.up (ch, a, s[0], s[1]);
        u2.up (ch, b, s[2], s[3]);
        for (auto& v : s) v = f (ch, v);
        a = d2.down (ch, s[0], s[1]);
        b = d2.down (ch, s[2], s[3]);
        return d1.down (ch, a, b);
    }
};

// The noise a circuit makes by itself. It is always there. Playing leans on it slowly and opens its colour a
// little, instead of switching it on and off the way a noise-reduction chip does.
struct NoiseBed
{
    Rng rng; double fs = 48000; float e = 0, up = 0, dn = 0, z[2] {}, y[2] {}, h[2] {}, a = 0.3f, hp = 0.02f, gain = 0, gNow = 0;
    void prepare (double sr, uint32_t seed) { fs = sr; rng.seed (seed); up = (float) (1.0 - std::exp (-1.0 / (0.15 * fs))); dn = (float) (1.0 - std::exp (-1.0 / (1.8 * fs))); hp = (float) (1.0 - std::exp (-2 * kPi * 90 / fs)); reset(); }
    void reset() { e = gNow = 0; for (int c = 0; c < 2; ++c) z[c] = y[c] = h[c] = 0; }
    // rms: level when idle; hz: where the hiss rolls off; breath: 0 never moves, 1 follows the playing
    void set (float rms, float hz, float breath)
    {
        const float open = std::exp2 (breath * 2.2f * (e - 0.35f)); a = (float) (1.0 - std::exp (-2 * kPi * std::min ((double) (hz * open), fs * 0.45) / fs));
        gain = rms * lerp (1.0f, 0.12f + 1.5f * e, breath) * 1.5f / std::sqrt (std::max (0.02f, a));
    }
    void add (float level, float& l, float& r)
    {
        const float v = std::min (1.0f, level * 2.5f); e += (v > e ? up : dn) * (v - e); gNow += 0.0008f * (gain - gNow);
        if (gNow <= 1e-9f) return; const float m = rng.gauss() * 0.6f; float* o[2] { &l, &r };
        for (int c = 0; c < 2; ++c) { z[c] += a * (m + 0.8f * rng.gauss() - z[c]); y[c] += std::min (1.0f, a * 1.6f) * (z[c] - y[c]); h[c] += hp * (y[c] - h[c]); *o[c] += gNow * (y[c] - 0.8f * h[c]); }
    }
};

// Smooth op-amp style limiting: linear at low level, rails at +/- lim.
inline float railClip (float x, float lim)
{
    const float u = clampf (x / lim, -3.0f, 3.0f), u2 = u * u;
    return lim * u * (27.0f + u2) / (27.0f + 9.0f * u2);
}
} // namespace ww
