// The Vintage voice's ready-made patches: the classic subtractive sounds, each set the
// way the instruments they recall were played (Gristo's own settings, no samples or
// code of any instrument). Loaded into the plugin's parameters, so every one of them is
// a starting point to turn knobs on.
#include "gristo/sound/Sound.h"

namespace gristo::sound {

namespace {

// The panel, field by field, for readable tables below.
struct Panel
{
    VintageParams v;
    Panel& osc1(float wave, float pw = 0.5f, float level = 1.0f) { v.wave1 = wave; v.pw = pw; v.level1 = level; return *this; }
    Panel& osc2(float wave, float level, float interval, float detune, bool sync = false)
    {
        v.wave2 = wave; v.level2 = level; v.interval = interval; v.detune = detune; v.sync = sync;
        return *this;
    }
    Panel& sub(float level, bool square = false) { v.sub = level; v.subSquare = square; return *this; }
    Panel& noise(float level) { v.noise = level; return *this; }
    Panel& unison(int n, float spread) { v.unison = n; v.spread = spread; return *this; }
    Panel& filter(float keyTrack, float drive, float hpf = 0.0f, float velocity = 0.5f)
    {
        v.keyTrack = keyTrack; v.drive = drive; v.hpf = hpf; v.velocity = velocity;
        return *this;
    }
    Panel& fenv(float a, float d, float s, float r) { v.filterAttack = a; v.filterDecay = d; v.filterSustain = s; v.filterRelease = r; return *this; }
    Panel& amp(float d, float s) { v.ampDecay = d; v.ampSustain = s; return *this; }
    Panel& vibrato(float depth, float hz = 5.5f) { v.vibrato = depth; v.vibratoHz = hz; return *this; }
    Panel& pwm(float depth, float hz) { v.pwm = depth; v.pwmHz = hz; return *this; }
    Panel& character(float vintage, int chorus = 0, bool mono = false) { v.vintage = vintage; v.chorus = chorus; v.mono = mono; return *this; }
    Panel& volume(float level) { v.volume = level; return *this; }
    Panel() { v.volume = 0.35f; }
};

// Filter choices (SynthParams::filterChoice).
constexpr int kLadder = 1, kOta = 2, kSemLp = 3, kSemBp = 4, kDiode = 6, kK35Lp = 7;

} // namespace

const std::vector<VintagePatch>& vintagePatches()
{
    //                   name           kind     panel                                                cut   res   env   att   rel   glide filter
    static const std::vector<VintagePatch> patches = {
        // Basses
        { "Ladder Bass", "Bass", Panel().osc1(0.5f).osc2(0.5f, 0.7f, -12.0f, 6.0f).filter(0.35f, 0.45f).fenv(0.002f, 0.28f, 0.15f, 0.2f)
                                     .amp(0.5f, 0.85f).character(0.5f, 0, true).volume(0.700f).v,
          0.32f, 0.25f, 0.48f, 0.3f, 0.35f, 0.12f, kLadder },
        { "Acid Line", "Bass", Panel().osc1(0.5f).filter(0.2f, 0.35f, 0.0f, 0.9f).fenv(0.001f, 0.22f, 0.0f, 0.1f).amp(0.35f, 0.4f)
                                   .character(0.3f, 0, true).volume(0.686f).v,
          0.28f, 0.8f, 0.62f, 0.25f, 0.3f, 0.22f, kDiode },
        { "Rubber Bass", "Bass", Panel().osc1(1.0f, 0.42f).sub(0.7f, true).filter(0.4f, 0.25f).fenv(0.002f, 0.2f, 0.05f, 0.15f)
                                     .amp(0.4f, 0.8f).character(0.4f, 0, true).volume(0.476f).v,
          0.3f, 0.3f, 0.45f, 0.3f, 0.3f, 0.1f, kOta },
        { "Pulse Sub", "Bass", Panel().osc1(1.0f, 0.3f).sub(0.5f).pwm(0.35f, 0.4f).filter(0.3f, 0.2f).fenv(0.003f, 0.4f, 0.3f, 0.3f)
                                   .amp(0.8f, 1.0f).character(0.4f, 1).volume(0.389f).v,
          0.38f, 0.15f, 0.3f, 0.3f, 0.4f, 0.0f, kOta },
        { "Growl Bass", "Bass", Panel().osc1(0.5f).osc2(1.0f, 0.6f, 0.0f, 9.0f).filter(0.4f, 0.75f).fenv(0.002f, 0.3f, 0.3f, 0.2f)
                                    .amp(0.6f, 0.9f).character(0.45f, 0, true).volume(0.290f).v,
          0.35f, 0.65f, 0.55f, 0.3f, 0.35f, 0.08f, kK35Lp },
        { "Deep Saws", "Bass", Panel().osc1(0.5f).unison(3, 14.0f).sub(0.5f).filter(0.3f, 0.3f).fenv(0.003f, 0.5f, 0.4f, 0.3f)
                                   .amp(0.7f, 0.95f).character(0.5f, 0, true).volume(0.486f).v,
          0.3f, 0.15f, 0.35f, 0.3f, 0.4f, 0.1f, kLadder },
        // Leads
        { "Mono Lead", "Lead", Panel().osc1(0.5f).osc2(1.0f, 0.8f, 0.0f, 8.0f).vibrato(0.25f, 5.4f).filter(0.5f, 0.4f)
                                   .fenv(0.005f, 0.5f, 0.5f, 0.3f).amp(0.6f, 0.9f).character(0.5f, 0, true).volume(0.245f).v,
          0.5f, 0.3f, 0.35f, 0.35f, 0.4f, 0.25f, kLadder },
        { "Sync Lead", "Lead", Panel().osc1(0.0f, 0.5f, 0.4f).osc2(0.5f, 1.0f, 19.0f, 0.0f, true).filter(0.6f, 0.3f)
                                   .fenv(0.003f, 0.6f, 0.6f, 0.3f).amp(0.6f, 0.9f).vibrato(0.12f).character(0.4f, 0, true).volume(0.350f).v,
          0.6f, 0.2f, 0.25f, 0.3f, 0.4f, 0.15f, kLadder },
        { "Scream Lead", "Lead", Panel().osc1(0.5f).osc2(0.5f, 0.5f, 0.0f, 12.0f).filter(0.5f, 0.8f).fenv(0.005f, 0.6f, 0.5f, 0.3f)
                                     .amp(0.6f, 0.9f).vibrato(0.15f).character(0.5f, 0, true).volume(0.164f).v,
          0.45f, 0.85f, 0.4f, 0.35f, 0.4f, 0.2f, kK35Lp },
        // Pads
        { "Poly Pad", "Pad", Panel().osc1(0.5f).osc2(0.5f, 1.0f, 0.0f, 9.0f).filter(0.4f, 0.15f).fenv(0.8f, 2.0f, 0.5f, 1.5f)
                                 .amp(1.0f, 1.0f).character(0.7f).volume(0.374f).v,
          0.45f, 0.2f, 0.3f, 0.78f, 0.72f, 0.0f, kOta },
        { "Chorus Pad", "Pad", Panel().osc1(1.0f, 0.5f).sub(0.3f).pwm(0.55f, 0.5f).filter(0.4f, 0.1f).fenv(0.5f, 1.5f, 0.6f, 1.2f)
                                   .amp(1.0f, 1.0f).character(0.5f, 2).volume(0.224f).v,
          0.48f, 0.15f, 0.25f, 0.72f, 0.7f, 0.0f, kOta },
        { "String Machine", "Pad", Panel().osc1(0.5f).unison(3, 14.0f).osc2(0.5f, 0.4f, 12.0f, 5.0f).filter(0.3f, 0.05f, 0.3f)
                                       .fenv(0.3f, 1.0f, 0.8f, 1.0f).amp(1.0f, 1.0f).character(0.5f, 3).volume(0.311f).v,
          0.62f, 0.05f, 0.05f, 0.7f, 0.7f, 0.0f, kSemLp },
        { "Sweep Pad", "Pad", Panel().osc1(0.5f).osc2(0.5f, 0.8f, 0.0f, 11.0f).filter(0.3f, 0.15f).fenv(3.0f, 4.0f, 0.3f, 3.0f)
                                  .amp(1.0f, 1.0f).character(0.6f, 1).volume(0.546f).v,
          0.35f, 0.55f, 0.55f, 0.8f, 0.78f, 0.0f, kSemBp },
        // Brass
        { "Poly Brass", "Brass", Panel().osc1(0.5f).unison(2, 9.0f).filter(0.5f, 0.3f).fenv(0.07f, 0.7f, 0.45f, 0.3f).amp(1.0f, 0.9f)
                                     .character(0.5f).volume(0.332f).v,
          0.36f, 0.15f, 0.45f, 0.55f, 0.45f, 0.0f, kOta },
        // Keys and plucks
        { "Poly Pluck", "Keys", Panel().osc1(0.5f).osc2(1.0f, 0.5f, 0.0f, 6.0f).filter(0.5f, 0.2f).fenv(0.001f, 0.25f, 0.0f, 0.25f)
                                    .amp(0.6f, 0.0f).character(0.4f, 1).volume(0.556f).v,
          0.42f, 0.25f, 0.45f, 0.3f, 0.45f, 0.0f, kLadder },
        { "Pulse Clav", "Keys", Panel().osc1(1.0f, 0.18f).filter(0.7f, 0.2f, 0.45f, 0.8f).fenv(0.001f, 0.15f, 0.1f, 0.15f)
                                    .amp(0.35f, 0.2f).character(0.3f).volume(0.353f).v,
          0.55f, 0.35f, 0.35f, 0.2f, 0.3f, 0.0f, kSemLp },
        { "Square Keys", "Keys", Panel().osc1(1.0f, 0.5f).sub(0.3f).filter(0.5f, 0.1f).fenv(0.002f, 0.6f, 0.3f, 0.4f).amp(0.9f, 0.5f)
                                     .character(0.4f, 2).volume(0.217f).v,
          0.5f, 0.1f, 0.2f, 0.3f, 0.55f, 0.0f, kSemLp },
        // Noise
        { "Wind", "FX", Panel().osc1(0.5f, 0.5f, 0.0f).noise(1.0f).filter(0.0f, 0.1f).fenv(2.0f, 3.0f, 0.5f, 2.0f).amp(1.0f, 1.0f)
                            .character(0.6f).volume(0.837f).v,
          0.55f, 0.85f, 0.25f, 0.85f, 0.8f, 0.0f, kSemBp },
    };
    return patches;
}

SynthParams vintageSynthParams(const VintagePatch& patch)
{
    SynthParams p;
    p.sound = SynthSound::Vintage;
    p.vintage = patch.panel;
    p.cutoff = patch.cutoff;
    p.resonance = patch.resonance;
    p.envAmount = patch.env;
    p.attack = patch.attack;
    p.release = patch.release;
    p.glide = patch.glide;
    p.filterChoice = patch.filter;
    return p;
}

} // namespace gristo::sound
