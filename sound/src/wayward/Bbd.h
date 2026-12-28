// Wayward - bucket-brigade circuit model.
//
// The chip is simulated bucket by bucket: an array of cells that really is clocked at the BBD clock
// rate, asynchronously to the host sample rate. Pitch shifting, aliasing, clock whine and the way
// noise rises when the clock slows are therefore not effects that get added, they fall out of it.
//
// The Sallen-Key filters around the chip are solved in continuous time (partial fractions of the
// s-domain transfer function), so they can be evaluated at the exact instant of every clock edge.
// That idea is Holters & Parker (DAFx-18). Component values, compander law and distortion figures
// follow Raffel & Smith, "Practical Modeling of Bucket-Brigade Device Circuits" (DAFx-10).
// The topology is theirs (3rd-order in, 3rd + 2nd-order "corner correction" out, all R = 10k); the
// capacitors were re-picked from the E12 series, since the published typical set peaks by ~12 dB.
// Whole chain: flat to 1 kHz, +1.3 dB at 2-3 kHz, -20 dB at 4.4 kHz (at scale 1).
#pragma once
#include "Common.h"

namespace ww
{
using cplx = std::complex<double>;

// exp(p*t) for t in 0..1 host samples: coarse table plus a second-order Taylor step.
struct ExpTable
{
    static constexpr int R = 64;
    float re[R + 1] {}, im[R + 1] {};
    float pr = 0, pi = 0;
    void set (cplx p, double T)
    {
        const cplx pt = p * T; pr = (float) pt.real(); pi = (float) pt.imag();
        const cplx step = std::exp (pt / (double) R); cplx v = 1.0;
        for (int i = 0; i <= R; ++i) { re[i] = (float) v.real(); im[i] = (float) v.imag(); v *= step; }
    }
    void eval (float t, float& er, float& ei) const
    {
        const int k = (int) (t * R + 0.5f);
        const float d = t - (float) k * (1.0f / R);
        const float zr = pr * d, zi = pi * d;
        const float qr = 1.0f + zr + 0.5f * (zr * zr - zi * zi), qi = zi + zr * zi;
        er = re[k] * qr - im[k] * qi; ei = re[k] * qi + im[k] * qr;
    }
};

// Roots of a polynomial, highest power first (Durand-Kerner; at most 3rd order here).
inline std::vector<cplx> polyRoots (std::vector<double> a)
{
    const int n = (int) a.size() - 1;
    for (int i = n; i >= 0; --i) a[(size_t) i] /= a[0];
    const double scale = std::pow (std::abs (a[(size_t) n]), 1.0 / n);
    std::vector<cplx> r ((size_t) n);
    for (int i = 0; i < n; ++i) r[(size_t) i] = scale * std::pow (cplx (0.4, 0.9), i + 1);
    for (int it = 0; it < 200; ++it)
        for (int i = 0; i < n; ++i)
        {
            cplx v = 1.0, d = 1.0;
            for (int k = 1; k <= n; ++k) v = v * r[(size_t) i] + a[(size_t) k];
            for (int k = 0; k < n; ++k) if (k != i) d *= r[(size_t) i] - r[(size_t) k];
            r[(size_t) i] -= v / d;
        }
    return r;
}

// Third-order unity-gain Sallen-Key, equal resistors. Nodal analysis gives
// H = 1 / (R^3 C1 C2 C3 s^3 + 2 R^2 C3 (C1 + C2) s^2 + R (C1 + 3 C3) s + 1).
inline std::vector<double> sallenKey3 (double R, double c1, double c2, double c3)
{
    return { R * R * R * c1 * c2 * c3, 2 * R * R * c3 * (c1 + c2), R * (c1 + 3 * c3), 1.0 };
}
inline std::vector<double> sallenKey2 (double R, double cf, double cg) { return { R * R * cf * cg, 2 * R * cg, 1.0 }; }

// Partial-fraction form of an all-pole low-pass. Only poles with imag >= 0 are kept; pairs count twice.
struct PoleSet
{
    static constexpr int Max = 3;
    int n = 0; cplx p[Max], r[Max]; double w[Max] {};
    static PoleSet from (const std::vector<std::vector<double>>& sections)
    {
        std::vector<cplx> all; double lead = 1.0;
        for (auto& s : sections) { lead *= s[0]; for (auto z : polyRoots (s)) all.push_back (z); }
        PoleSet ps;
        for (size_t i = 0; i < all.size(); ++i)
        {
            const bool real = std::abs (all[i].imag()) < 1e-6 * std::abs (all[i]);
            if (! real && all[i].imag() < 0) continue;
            cplx d = lead; for (size_t j = 0; j < all.size(); ++j) if (j != i) d *= all[i] - all[j];
            if (ps.n < Max) { ps.p[ps.n] = all[i]; ps.r[ps.n] = 1.0 / d; ps.w[ps.n] = real ? 1.0 : 2.0; ++ps.n; }
        }
        return ps;
    }
};
inline const PoleSet& antiAliasPoles()
{
    static const PoleSet p = PoleSet::from ({ sallenKey3 (10e3, 10e-9, 47e-9, 0.68e-9) });
    return p;
}
inline const PoleSet& reconstructionPoles()
{
    static const PoleSet p = PoleSet::from ({ sallenKey3 (10e3, 8.2e-9, 4.7e-9, 0.18e-9), sallenKey2 (10e3, 56e-9, 0.39e-9) });
    return p;
}

// Input (anti-alias) filter. Fed at the host rate, read at any instant inside the sample.
struct BbdInputFilter
{
    int n = 0; ExpTable e[PoleSet::Max]; double T = 1.0 / 48000, scale = -1;
    float ip[PoleSet::Max] {}, iq[PoleSet::Max] {}; // r/p
    float jp[PoleSet::Max] {}, jq[PoleSet::Max] {}; // r/(p^2 T)
    float kC = 0; float w[PoleSet::Max] {};
    float xr[2][PoleSet::Max] {}, xi[2][PoleSet::Max] {}, ar[2][PoleSet::Max] {}, ai[2][PoleSet::Max] {};
    float B[2] {}, C[2] {}, u[2] {};

    void prepare (double fs) { T = 1.0 / fs; scale = -1; reset(); }
    void reset() { std::memset (xr, 0, sizeof xr); std::memset (xi, 0, sizeof xi); u[0] = u[1] = 0; }
    // Scaling every capacitor by 1/s moves the whole filter up by s without changing its shape.
    void setScale (double s)
    {
        if (std::abs (s - scale) < 0.002 * s) return;
        scale = s; const auto& ps = antiAliasPoles(); n = ps.n; kC = 0;
        for (int m = 0; m < n; ++m)
        {
            const cplx p = ps.p[m] * s, r = ps.r[m] * s, a = r / p, b = a / (p * T);
            e[m].set (p, T); w[m] = (float) ps.w[m];
            ip[m] = (float) a.real(); iq[m] = (float) a.imag(); jp[m] = (float) b.real(); jq[m] = (float) b.imag();
            kC += w[m] * ip[m];
        }
    }
    // Input is a straight line from the previous sample to x: exact convolution, no image of the host rate.
    void begin (int c, float x)
    {
        const float d = x - u[c]; float b = 0;
        for (int m = 0; m < n; ++m)
        {
            const float qr = ip[m] * u[c] + jp[m] * d, qi = iq[m] * u[c] + jq[m] * d;
            ar[c][m] = xr[c][m] + qr; ai[c][m] = xi[c][m] + qi;
            b -= w[m] * qr;
            const float er = e[m].re[ExpTable::R], ei = e[m].im[ExpTable::R];
            xr[c][m] = er * ar[c][m] - ei * ai[c][m] - (ip[m] * x + jp[m] * d);
            xi[c][m] = er * ai[c][m] + ei * ar[c][m] - (iq[m] * x + jq[m] * d);
        }
        B[c] = b; C[c] = -kC * d; u[c] = x;
    }
    void at (float t, float& l, float& r) const
    {
        l = B[0] + C[0] * t; r = B[1] + C[1] * t;
        for (int m = 0; m < n; ++m)
        {
            float er, ei; e[m].eval (t, er, ei);
            l += w[m] * (er * ar[0][m] - ei * ai[0][m]);
            r += w[m] * (er * ar[1][m] - ei * ai[1][m]);
        }
    }
};

// Output (reconstruction) filter. Fed with voltage steps at any instant, read at the host rate.
struct BbdOutputFilter
{
    int n = 0; ExpTable e[PoleSet::Max]; double T = 1.0 / 48000, scale = -1;
    float ip[PoleSet::Max] {}, iq[PoleSet::Max] {}, w[PoleSet::Max] {};
    float xr[2][PoleSet::Max] {}, xi[2][PoleSet::Max] {}; double held[2] {}; float dc = 1;

    void prepare (double fs) { T = 1.0 / fs; scale = -1; reset(); }
    void reset() { std::memset (xr, 0, sizeof xr); std::memset (xi, 0, sizeof xi); held[0] = held[1] = 0; }
    void setScale (double s)
    {
        if (std::abs (s - scale) < 0.002 * s) return;
        scale = s; const auto& ps = reconstructionPoles(); n = ps.n; dc = 0;
        for (int m = 0; m < n; ++m)
        {
            const cplx p = ps.p[m] * s, a = ps.r[m] * s / p;
            e[m].set (p, T); w[m] = (float) ps.w[m]; ip[m] = (float) a.real(); iq[m] = (float) a.imag();
            dc -= w[m] * ip[m];
        }
    }
    void beginSample()
    {
        for (int m = 0; m < n; ++m)
        {
            const float er = e[m].re[ExpTable::R], ei = e[m].im[ExpTable::R];
            for (int c = 0; c < 2; ++c)
            {
                const float r = xr[c][m]; xr[c][m] = er * r - ei * xi[c][m]; xi[c][m] = er * xi[c][m] + ei * r;
            }
        }
    }
    void step (float t, float dl, float dr)
    {
        held[0] += dl; held[1] += dr;
        for (int m = 0; m < n; ++m)
        {
            float er, ei; e[m].eval (1.0f - t, er, ei);
            const float gr = ip[m] * er - iq[m] * ei, gi = ip[m] * ei + iq[m] * er;
            xr[0][m] += gr * dl; xi[0][m] += gi * dl; xr[1][m] += gr * dr; xi[1][m] += gi * dr;
        }
    }
    float read (int c) const
    {
        float y = dc * (float) held[c];
        for (int m = 0; m < n; ++m) y += w[m] * xr[c][m];
        return y;
    }
};

// NE570-style 2:1 / 1:2 compander. The rectifier capacitor is what makes it breathe and overshoot.
struct Compander
{
    float cAvg = 0.03f, eAvg = 0, a = 0.002f; static constexpr float floorLevel = 0.012f;
    void prepare (double fs, double capMicroFarad = 0.82) { const double rc = 10e3 * capMicroFarad * 1e-6, T = 1.0 / fs; a = (float) (T / (rc + T)); reset(); }
    void reset() { cAvg = floorLevel; eAvg = 0; }
    void compress (float& l, float& r)
    {
        const float g = 1.0f / std::max (cAvg, floorLevel);
        l *= g; r *= g;
        cAvg += a * (std::min (std::max (std::abs (l), std::abs (r)), 4.0f) - cAvg);
    }
    void expand (float& l, float& r)
    {
        eAvg += a * (std::max (std::abs (l), std::abs (r)) - eAvg);
        const float g = std::max (eAvg, floorLevel); // same floor as the compressor, so the pair stays unity in silence
        l *= g; r *= g;
    }
};

// Everything that differs between one physical chip and the next.
struct ChipCharacter
{
    float h2 = 1.0f / 16.0f, h3 = 1.0f / 32.0f; // ~1 % THD per 1024 stages
    float bias = 0.0f;                          // operating-point error: asymmetric overload
    float noise = 1.1e-3f;                      // rms per bucket, ~-60 dB: a tired chip, not a datasheet one
    float whine = 4.0e-3f;                      // clock feedthrough from mismatched output taps
    void forStages (int stages, Rng& unit, float tolerance)
    {
        const float k = std::pow (1.01f, (float) stages / 1024.0f) - 1.0f; // Raffel & Smith eq. for THD
        h2 = 1.55f * k * (1.0f + 0.35f * tolerance * unit.bi());
        h3 = 0.78f * k * (1.0f + 0.35f * tolerance * unit.bi());
        bias = 0.12f * tolerance * unit.bi();
        noise = 1.1e-3f * (1.0f + 0.4f * tolerance * unit.bi());
        whine = 4.0e-3f * (1.0f + 0.7f * tolerance * unit.bi());
    }
};

// Cells = stages / 2: a BBD moves one sample along every two stages.
template <int Cells>
struct BbdChip
{
    float cell[2][Cells] {}; float logf[Cells] {}; double born[Cells] {};
    int idx = 0; double phase = 0; float held[2] {}, hist[2][3] {};
    float taps[4] { 1, 0, 0, 0 }; float leak = 1, dark = 0, whineAmp = 0, whineNow = 0;
    float gain = 1; // output switch
    float rail = 1.9f; // bucket capacity; drops when the supply sags
    ChipCharacter ch; Rng rng;

    void reset (float lf)
    {
        std::memset (cell, 0, sizeof cell); std::memset (hist, 0, sizeof hist);
        for (auto& v : logf) v = lf;
        for (auto& b : born) b = -1e9;
        held[0] = held[1] = 0; idx = 0; phase = 0; whineNow = 0;
    }
    // Control rate: losses depend on how fast the charge is being moved and how long it sits there.
    void updateLosses (double clockHz, float noiseAmt)
    {
        const double dwell = Cells / clockHz;
        // Total charge left behind over the whole chain. Rises when transfers get rushed.
        const float hurry = (float) (clockHz / 160e3);
        const float lam = clampf (0.14f + 0.22f * hurry * hurry + 0.02f * (float) dwell, 0.0f, 1.4f);
        const float t1 = lam, t2 = lam * lam * 0.5f, t3 = t2 * lam / 3.0f, s = 1.0f / (1.0f + t1 + t2 + t3);
        taps[0] = s; taps[1] = t1 * s; taps[2] = t2 * s; taps[3] = t3 * s;
        leak = (float) std::exp (-dwell / 6.0);
        whineAmp = noiseAmt * ch.whine;
        dark = noiseAmt * ch.noise * std::sqrt (1.0f + (float) dwell * 6.0f);
    }
    float headLogF() const { return logf[idx]; }
    double headBorn() const { return born[idx]; }

    float charge (float x) const
    {
        // Charge packet vs. input voltage: mild even/odd curvature, then the bucket is simply full.
        const float v = x + ch.bias;
        const float y = v - ch.h2 * v * v - ch.h3 * v * v * v * 0.5f;
        return railClip (y, rail) - ch.bias;
    }

    // Advance one host sample. now = time in samples at the start of it.
    template <typename Out>
    void run (double now, float lf, double clockPerSample, const BbdInputFilter& in, Out& out, bool audible)
    {
        const bool whine = clockPerSample < 0.75 && audible && whineAmp > 0;
        double ph = phase, pos = 0; const double inv = 1.0 / clockPerSample;
        for (;;)
        {
            const double nextEdge = (whine && ph < 0.5) ? 0.5 : 1.0;
            const double dt = (nextEdge - ph) * inv;
            if (pos + dt > 1.0) { ph += (1.0 - pos) * clockPerSample; break; }
            pos += dt; ph = nextEdge;
            const float t = (float) std::min (pos, 1.0);
            if (nextEdge < 1.0)
            {
                const float f = (-whineAmp - whineNow) * gain; whineNow = -whineAmp;
                out.step (t, f, f); continue;
            }
            ph = 0;
            float l, r; in.at (t, l, r);
            float o[2] { cell[0][idx] * leak + dark * rng.gauss(), cell[1][idx] * leak + dark * rng.gauss() };
            cell[0][idx] = charge (l); cell[1][idx] = charge (r);
            logf[idx] = lf; born[idx] = now + pos;
            if (++idx == Cells) idx = 0;
            float d[2];
            for (int c = 0; c < 2; ++c)
            {
                const float y = taps[0] * o[c] + taps[1] * hist[c][0] + taps[2] * hist[c][1] + taps[3] * hist[c][2];
                hist[c][2] = hist[c][1]; hist[c][1] = hist[c][0]; hist[c][0] = o[c];
                d[c] = (y - held[c]) * gain; held[c] = y;
            }
            const float level = whine ? whineAmp : 0.0f;
            const float w = (level - whineNow) * gain; whineNow = level;
            if (audible) out.step (t, d[0] + w, d[1] + w);
        }
        phase = ph;
    }
    // Move the output switch. Done at the start of a sample.
    template <typename Out> void setGain (float g, Out& out)
    {
        const float d = g - gain;
        if (d == 0) return;
        out.step (0.0f, (held[0] + whineNow) * d, (held[1] + whineNow) * d); gain = g;
    }
};
} // namespace ww
