// Wayward - the "digital brain": listens for the played note and decides which interval keeps the
// duet voice inside the key. It only ever produces a clock ratio; it never touches the audio.
#pragma once
#include "Common.h"

namespace ww
{
struct KeyMap
{
    enum Scale { Major, Minor, HarmonicMinor, Dorian, Phrygian, Lydian, Mixolydian, Locrian, MajorPent, MinorPent, Parallel, NumScales };
    static constexpr int kNumIntervals = 13;
    static int steps (int interval) { static const int s[kNumIntervals] { -7, -6, -5, -4, -3, -2, 0, 2, 3, 4, 5, 6, 7 }; return s[interval]; }

    static const int* degrees (int scale)
    {
        static const int t[][7] {
            { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 3, 5, 7, 9, 10 },
            { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 1, 3, 5, 6, 8, 10 },
            { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 4, 5, 7, 9, 11 } };
        return t[scale];
    }
    static bool inPent (int scale, int pc)
    {
        if (scale == MajorPent) return pc == 0 || pc == 2 || pc == 4 || pc == 7 || pc == 9;
        return pc == 0 || pc == 3 || pc == 5 || pc == 7 || pc == 10;
    }
    // Semitone shift for a played MIDI note so that the harmony lands on a note of the key.
    static int shift (int note, int key, int scale, int interval)
    {
        const int st = steps (interval);
        if (scale == Parallel) { static const int semi[] { 0, 2, 4, 5, 7, 9, 11, 12 }; return st < 0 ? -semi[-st] : semi[st]; }
        if (st == 0) return 0;
        if (st == 7 || st == -7) return st > 0 ? 12 : -12;
        const int* d = degrees (scale);
        const int rel = ((note - key) % 12 + 12) % 12, base = note - rel;
        // Nearest scale degree; an out-of-key passing note borrows its neighbour on the side we move towards.
        int deg = 0, best = 99;
        for (int i = 0; i < 7; ++i)
        {
            const int dist = std::abs (d[i] - rel);
            if (dist < best || (dist == best && st > 0)) { best = dist; deg = i; }
        }
        const int t = deg + st, oct = t >= 0 ? t / 7 : -((6 - t) / 7);
        int target = base + 12 * oct + d[t - 7 * oct];
        if (scale == MajorPent || scale == MinorPent)
            for (int k = 0; k < 3; ++k)
            {
                const int a = target + k, b = target - k;
                if (inPent (scale, ((a - key) % 12 + 12) % 12) && a != note) { target = a; break; }
                if (inPent (scale, ((b - key) % 12 + 12) % 12) && b != note) { target = b; break; }
            }
        return clampi (target - note, -12, 12);
    }
    // Notes of the key, for anything that wants to land on one. Parallel has no key: every semitone will do.
    static bool holds (int note, int key, int scale)
    {
        const int pc = ((note - key) % 12 + 12) % 12; if (scale == Parallel) return true; if (scale == MajorPent || scale == MinorPent) return inPent (scale, pc);
        const int* d = degrees (scale); for (int i = 0; i < 7; ++i) if (d[i] == pc) return true; return false;
    }
    static int nearest (float midi, int key, int scale)
    {
        int best = (int) std::lround (midi); float far = 99; const int m = best; for (int n = m - 3; n <= m + 3; ++n) if (holds (n, key, scale) && std::abs ((float) n - midi) < far) { far = std::abs ((float) n - midi); best = n; } return best;
    }
    static int clampi (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
};

// YIN pitch detector on a ~12 kHz mono feed. Also keeps the recent input for the hand-over matcher.
struct PitchBrain
{
    static constexpr int kHist = 16384; // > 1.3 s at 12 kHz
    std::vector<float> h = std::vector<float> (kHist, 0.0f);
    int64_t w = 0;           // decimated samples written
    int dec = 4, decCount = 0; double rate = 12000; Svf aa1, aa2; float acc = 0;
    int hop = 48, hopCount = 0, maxLag = 220, win = 200;
    float midi = 0, conf = 0; int note = -1, cand = -1, candCount = 0;

    void prepare (double fs)
    {
        dec = std::max (1, (int) std::lround (fs / 12000.0)); rate = fs / dec;
        aa1.set (3600, 0.54, fs); aa2.set (3600, 1.31, fs);
        hop = (int) (rate * 0.004); maxLag = (int) (rate / 58.0); win = (int) (rate * 0.017);
        reset();
    }
    void reset()
    {
        std::fill (h.begin(), h.end(), 0.0f); w = kHist; decCount = hopCount = 0;
        aa1.reset(); aa2.reset(); note = cand = -1; conf = 0; candCount = 0;
    }
    float at (int64_t i) const { return h[(size_t) (i & (kHist - 1))]; }

    // Seconds between a note starting and the detector being sure about it.
    double latency() const { return (win * 0.5 + maxLag * 0.35) / rate + 0.008; }

    void push (float x)
    {
        x = aa2.lp (0, aa1.lp (0, x));
        if (++decCount < dec) return;
        decCount = 0; h[(size_t) (w++ & (kHist - 1))] = x;
        if (++hopCount >= hop) { hopCount = 0; analyse(); }
    }

    void analyse()
    {
        const int total = win + maxLag; const int64_t s = w - total;
        float buf[2048]; const int n = std::min (total, 2048);
        double e = 0;
        for (int i = 0; i < n; ++i) { buf[i] = at (s + i); e += buf[i] * buf[i]; }
        if (e / n < 1e-8) { conf = 0; cand = -1; candCount = 0; return; }

        float d[1024]; d[0] = 1; double run = 0;
        const int L = std::min (maxLag, 1023);
        for (int lag = 1; lag <= L; ++lag)
        {
            // Compare the newest window with an older one so fresh notes show up as soon as possible.
            float sum = 0; const float* a = buf + n - win; const float* b = a - lag;
            for (int i = 0; i < win; ++i) { const float q = a[i] - b[i]; sum += q * q; }
            run += sum; d[lag] = run > 0 ? (float) (sum * lag / run) : 1.0f;
        }
        const int minLag = std::max (4, (int) (rate / 1500.0));
        int best = -1;
        for (int lag = minLag; lag < L; ++lag)
            if (d[lag] < 0.16f) { while (lag + 1 < L && d[lag + 1] < d[lag]) ++lag; best = lag; break; }
        if (best < 0) { for (int lag = minLag; lag < L; ++lag) if (best < 0 || d[lag] < d[best]) best = lag; }
        conf = clampf (1.0f - d[best], 0.0f, 1.0f);
        if (conf < 0.70f) { cand = -1; candCount = 0; return; } // chords, noise: keep the last decision

        float per = (float) best;
        const float y0 = d[best - 1], y1 = d[best], y2 = d[best + 1], den = y0 - 2 * y1 + y2;
        if (den > 1e-9f) per += clampf (0.5f * (y0 - y2) / den, -0.5f, 0.5f);
        midi = 69.0f + 12.0f * std::log2 ((float) rate / per / 440.0f);
        if (note >= 0 && std::abs (midi - (float) note) < 0.62f) { cand = -1; candCount = 0; return; }
        const int c = (int) std::lround (midi);
        if (c == cand) ++candCount; else { cand = c; candCount = 1; }
        if (candCount >= 2 || note < 0) { note = c; cand = -1; candCount = 0; }
    }

    // How well the input at two past moments lines up (normalised correlation, ~12 ms window).
    float similarity (double secondsAgoA, double secondsAgoB) const
    {
        const int half = (int) (rate * 0.006);
        const double pb = (double) w - secondsAgoB * rate; const int64_t b = (int64_t) std::floor (pb);
        const double pa = (double) w - secondsAgoA * rate; const int64_t a = (int64_t) std::floor (pa);
        if (std::max (a, b) + half + 1 >= w || std::min (a, b) - half <= w - kHist) return 0;
        const float fa = (float) (pa - (double) a), fb = (float) (pb - (double) b);
        float xy = 0, xx = 1e-9f, yy = 1e-9f;
        for (int i = -half; i < half; ++i)
        {
            const float p = lerp (at (a + i), at (a + i + 1), fa), q = lerp (at (b + i), at (b + i + 1), fb);
            xy += p * q; xx += p * p; yy += q * q;
        }
        return xy / std::sqrt (xx * yy);
    }
};
} // namespace ww
