// Wayward - TAPE: worn-out recorder. Jiles-Atherton hysteresis for the tape itself, a transport that
// slips and stalls, and faults that happen as events (drops, snags, crinkles) instead of as an LFO.
#pragma once
#include "Common.h"

namespace ww
{
struct TapeParams { int model = 1; float wow = 0.3f, flutter = 0.25f, fail = 0.15f, sat = 0.35f, hiss = 0.25f, noise = 1, breath = 0.25f; };
struct Tape
{
    struct Model { const char* name; float hp, lp, q, bump, bumpHz, grit, hum; };
    static constexpr int kModels = 6;
    static const Model& model (int i)
    {
        static const Model m[kModels] {
            { "Studio reel", 28, 17000, 0.7f, 1.5f, 70, 0.6f, 0.0f }, { "Cassette", 45, 10500, 0.8f, 2.5f, 95, 1.0f, 0.1f },
            { "VHS linear", 90, 7200, 1.1f, 1.0f, 180, 1.4f, 0.5f },  { "Dictaphone", 330, 3900, 1.7f, 4.0f, 900, 2.0f, 0.3f },
            { "Toy recorder", 520, 2900, 2.6f, 7.0f, 1500, 2.6f, 0.8f }, { "Dying walkman", 70, 5200, 0.9f, 3.0f, 120, 1.7f, 0.2f } };
        return m[i];
    }
    double fs = 48000; TapeParams p; Over4 os; Rng rng; Drift wowD, wowD2, flutD, flutD2, envD;
    std::vector<float> buf[2]; int mask = 0, w = 0, chunk = 0; double wowPh = 0, flPh = 0, humPh = 0;
    float M[2] {}, H1[2] {}, delay = 100, dTarget = 100, dStep = 0; Svf hp, lp, bump; float bumpG = 0; OnePole hissLp[2], dc[2];
    float level = 1, levelT = 1, dull = 0, dullT = 0, dz[2] {}, snag = 0, snagT = 0; int crinkle = 0, evLeft = 0; float fault = 0; float wowRate = 0.7f, heard = 0, rumble = 0; NoiseBed bed; float satNow = -1, drive = 0, make = 1, comp = 1;

    void prepare (double sr, uint32_t unit, float tol)
    {
        fs = sr; int size = 1; while (size < fs * 0.12) size <<= 1; mask = size - 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        const double cr = fs / kChunk; Rng u; u.seed (unit + 1300u); wowRate = 0.62f * (1.0f + 0.4f * tol * u.bi());
        wowD.prepare (cr, 0.35, unit + 61); wowD2.prepare (cr, 1.1, unit + 62); flutD.prepare (cr, 14, unit + 63); flutD2.prepare (cr, 38, unit + 64); envD.prepare (cr, 0.25, unit + 65);
        rng.seed (unit + 71u); bed.prepare (fs, unit + 642u); for (auto& h : hissLp) h.setHz (6500, fs); for (auto& d : dc) d.setHz (16, fs); reset();
    }
    void reset()
    {
        os.reset(); for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); w = 0; chunk = 0; delay = dTarget = 100; dStep = 0;
        for (int c = 0; c < 2; ++c) M[c] = H1[c] = dz[c] = hissLp[c].z = dc[c].z = 0;
        hp.reset(); lp.reset(); bump.reset(); level = levelT = 1; dull = dullT = snag = snagT = 0; crinkle = evLeft = 0; satNow = -1;
    }
    // Record level into the tape; make-up keeps small signals at unity.
    void record (float sat) { satNow = sat; drive = 0.035f * std::exp2 (sat * 5.0f); make = 0.417f / drive; comp = 1.0f / (1.0f + 1.9f * sat * sat) * (1.0f + 1.2f * sat * sat); }
    // Jiles-Atherton, integrated over the field step dH (rate independent), midpoint rule. M normalised by Ms.
    static float slope (float m, float h, float sgn)
    {
        constexpr float a = 0.063f, alpha = 0.0016f * 6.0f, k = 0.055f, c = 0.42f; // c high = well biased tape
        const float q = (h + alpha * m) / a, aq = std::abs (q);
        float man, dman;
        if (aq < 0.02f) { man = q / 3.0f; dman = (1.0f / 3.0f) / a; }
        else if (aq > 20.0f) { man = (q > 0 ? 1.0f : -1.0f) - 1.0f / q; dman = 1.0f / (q * q) / a; }
        else { const float ct = 1.0f / std::tanh (q); man = ct - 1.0f / q; dman = (1.0f / (q * q) - ct * ct + 1.0f) / a; }
        const float diff = man - m; float irr = 0;
        if (diff * sgn > 0) irr = (1 - c) * diff / ((1 - c) * sgn * k - alpha * diff);
        return clampf (((irr * sgn > 0 ? irr * sgn : 0.0f) + c * dman) / (1.0f - c * alpha * dman), 0.0f, 12.0f);
    }
    float hyst (int c, float h)
    {
        const float dH = h - H1[c], sgn = dH >= 0 ? 1.0f : -1.0f;
        const float k1 = slope (M[c], H1[c], sgn), k2 = slope (M[c] + 0.5f * dH * k1, H1[c] + 0.5f * dH, sgn);
        M[c] = clampf (M[c] + dH * k2, -1.0f, 1.0f); H1[c] = h; return M[c];
    }
    void control()
    {
        const Model& m = model (p.model); const double dt = kChunk / fs;
        wowPh += wowRate * (1.0 + 0.25 * wowD.z2) * dt; wowPh -= std::floor (wowPh);
        flPh += 8.3 * (1.0 + 0.2 * flutD.z2) * dt; flPh -= std::floor (flPh);
        // Faults arrive at random, more often and harder as FAIL goes up.
        const float f = p.fail;
        if (evLeft > 0) { if (--evLeft == 0) { levelT = 1; dullT = 0; snagT = 0; crinkle = 0; } }
        else if (f > 0.01f && rng.uni() < (0.06f + 3.4f * f * f) * dt)
        {
            const float kind = rng.uni(), hard = f * (0.4f + 0.6f * rng.uni());
            if (kind < 0.45f)      { levelT = 1.0f - 0.97f * hard; dullT = hard; evLeft = (int) ((0.03 + 0.16 * rng.uni()) / dt); }      // oxide drop
            else if (kind < 0.75f) { snagT = hard; evLeft = (int) ((0.05 + 0.18 * rng.uni()) / dt); }                                    // capstan snag
            else                   { crinkle = 1; dullT = 0.6f * hard; evLeft = (int) ((0.12 + 0.35 * rng.uni()) / dt); }                // creased tape
        }
        if (crinkle && rng.uni() < 45.0f * dt) levelT = 1.0f - f * 0.9f * rng.uni();
        fault = std::max (1.0f - level, std::max (dull, snag));
        const float wv = p.wow * p.wow, fv = p.flutter * p.flutter;
        const float wowMs = wv * (3.2f * (1.0f + (float) std::sin (2 * kPi * wowPh)) + 3.6f * (1.0f + wowD.next()) + 0.8f * (1.0f + wowD2.next()));
        const float flMs = fv * (0.14f * (1.0f + (float) std::sin (2 * kPi * flPh)) + 0.16f * (1.0f + flutD.next()) + 0.05f * (1.0f + flutD2.next()));
        snag += (snagT - snag) * (snagT > snag ? 0.02f : 0.007f) * (float) (dt * 3000.0);
        const float ms = 0.15f + std::max (0.0f, wowMs) + std::max (0.0f, flMs) + snag * 9.0f;
        dTarget = clampf ((float) (ms * 0.001 * fs), 3.0f, (float) mask - 8.0f); dStep = (dTarget - delay) / kChunk;
        const float age = 1.0f + 0.05f * envD.next();
        hp.set (m.hp, 0.75, fs); lp.set (m.lp * age, m.q, fs); bump.set (m.bumpHz, 1.1, fs); bumpG = dbToGain (m.bump) - 1.0f;
        bed.set (p.hiss * p.hiss * 0.0075f * m.grit * p.noise, m.lp * 0.8f, p.breath);
    }
    void process (float* L, float* R, int n)
    {
        const Model* m = &model (p.model);
        // The level control has some weight to it: what is left on the tape must follow, or a quick turn thumps.
        const float ks = (float) (1.0 - std::exp (-1.0 / (0.020 * fs))); if (satNow < 0) record (p.sat);
        const float kl = (float) (1.0 - std::exp (-1.0 / (0.004 * fs)));
        const float hissAmp = p.hiss * p.hiss * 0.02f * m->grit * p.noise;
        for (int i = 0; i < n; ++i)
        {
            if (chunk-- <= 0) { chunk = kChunk - 1; control(); }
            if (satNow != p.sat) record (std::abs (p.sat - satNow) < 2e-4f ? p.sat : satNow + ks * (p.sat - satNow));
            delay += dStep; level += kl * (levelT - level); dull += kl * (dullT - dull);
            const float dk = std::exp2 (-6.0f * dull);
            humPh += 50.0 / fs; if (humPh >= 1) humPh -= 1;
            // The machine itself: mains hum plus the motor, turning over at capstan speed.
            rumble += 0.012f * (rng.gauss() - rumble); const float hum = hissAmp * (m->hum * 0.8f * ((float) std::sin (2 * kPi * humPh) + 0.6f * (float) std::sin (6 * kPi * humPh)) + rumble * 1.6f * (1 + 0.7f * (float) std::sin (2 * kPi * flPh)));
            float* ch[2] { L, R };
            for (int c = 0; c < 2; ++c)
            {
                float x = os.process (c, ch[c][i], [&] (int cc, float v) { return hyst (cc, v * drive); }) * make * comp;
                x = dc[c].hp (x);
                auto& b = buf[c]; b[(size_t) w] = x;
                const int di = (int) delay; const float fr = delay - (float) di; const int r = w - di;
                const float a0 = b[(size_t) ((r + 1) & mask)], a1 = b[(size_t) (r & mask)], a2 = b[(size_t) ((r - 1) & mask)], a3 = b[(size_t) ((r - 2) & mask)];
                const float c1 = 0.5f * (a2 - a0), c2 = a0 - 2.5f * a1 + 2.0f * a2 - 0.5f * a3, c3 = 0.5f * (a3 - a0) + 1.5f * (a1 - a2);
                x = ((c3 * fr + c2) * fr + c1) * fr + a1;
                float l, bp, h; bump.tick (c, x, l, bp, h); x += bumpG * bp / 1.1f;
                x = lp.lp (c, hp.hp (c, x));
                dz[c] += dk * (x - dz[c]);
                ch[c][i] = dz[c] * level + hum;
            }
            // Hiss comes off the tape and the head amplifier whether or not there is a signal: a drop-out leaves it standing.
            heard += 0.002f * (std::abs (L[i]) - heard); bed.add (heard, L[i], R[i]);
            w = (w + 1) & mask;
        }
    }
};
} // namespace ww
