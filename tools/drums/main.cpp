// gristo_drums: render the built-in drums to WAV files, for voicing the kits by ear and
// against recordings of the drums they stand for.
//
//   gristo_drums --out dir                    every kit's six drums, dir/<kit>_<voice>.wav
//   gristo_drums --kit 1 --voice 0 --out f.wav one drum
//   gristo_drums --engine 8 --voice 2 --out f.wav one engine at its defaults
//   gristo_drums --spec E HZ TONE DECAY PUNCH SNAP DRIVE --out f.wav
//                                             one bare drum voice (no kit bus), for fitting
//
// Dry (no reverb or delay sends), "alive" off so every render is the same, 48 kHz mono.

#include <gristo/sound/Sound.h>

#include "Drums.h" // the drum voice itself, for --spec

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace gristo::sound;

namespace {

constexpr double kRate = 48000.0;

void writeWav(const std::string& path, const std::vector<float>& x)
{
    std::ofstream f(path, std::ios::binary);
    auto u32 = [&f](std::uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&f](std::uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    const auto bytes = static_cast<std::uint32_t>(x.size() * 4);
    f.write("RIFF", 4); u32(36 + bytes); f.write("WAVE", 4);
    f.write("fmt ", 4); u32(16); u16(3); u16(1); u32(static_cast<std::uint32_t>(kRate)); u32(static_cast<std::uint32_t>(kRate) * 4); u16(4); u16(32);
    f.write("data", 4); u32(bytes);
    f.write(reinterpret_cast<const char*>(x.data()), bytes);
}

std::vector<float> renderDrum(const KitParams& kit, int voice, float velocity, double seconds)
{
    SoundEngine engine;
    engine.prepare(kRate);
    CharacterParams character;
    character.alive = 0.0f;
    engine.setCharacter(character);
    KitParams k = kit;
    k.reverbSend = k.delaySend = 0.0f;
    engine.setKit(k);
    FxParams fx;
    engine.setFx(fx);
    const int n = static_cast<int>(seconds * kRate);
    std::vector<float> l(static_cast<size_t>(n)), r(static_cast<size_t>(n)), mono(static_cast<size_t>(n));
    engine.triggerDrum(voice, velocity);
    engine.render(l.data(), r.data(), n, 1.0f);
    for (int i = 0; i < n; ++i)
        mono[static_cast<size_t>(i)] = 0.5f * (l[static_cast<size_t>(i)] + r[static_cast<size_t>(i)]);
    return mono;
}

} // namespace

int main(int argc, char** argv)
{
    int kitIndex = -1, voice = -1, engineIndex = -1;
    float velocity = 0.8f;
    double seconds = 2.0;
    std::string out;
    bool bare = false;
    DrumSpec spec;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--kit") kitIndex = std::atoi(next());
        else if (a == "--voice") voice = std::atoi(next());
        else if (a == "--engine") engineIndex = std::atoi(next());
        else if (a == "--vel") velocity = static_cast<float>(std::atof(next()));
        else if (a == "--seconds") seconds = std::atof(next());
        else if (a == "--out") out = next();
        else if (a == "--spec")
        {
            bare = true;
            spec.engine = static_cast<DrumEngine>(std::atoi(next()));
            float* fields[] = { &spec.hz, &spec.tone, &spec.decay, &spec.punch, &spec.snap, &spec.drive };
            for (float* f : fields)
                *f = static_cast<float>(std::atof(next()));
        }
    }
    if (out.empty())
    {
        std::puts("usage: gristo_drums [--kit N --voice V | --engine E --voice V] [--vel F] [--seconds S] --out path");
        return 1;
    }
    if (bare)
    {
        DrumVoice drum;
        drum.prepare(static_cast<float>(kRate));
        drum.trigger(spec, velocity, 0.0f);
        std::vector<float> x(static_cast<size_t>(seconds * kRate));
        for (float& v : x)
            v = drum.tick();
        writeWav(out, x);
        return 0;
    }
    if (kitIndex < 0 && engineIndex < 0)
    {
        for (int k = 0; k < static_cast<int>(Kit::Count); ++k)
            for (int v = 0; v < kNumDrumVoices; ++v)
            {
                KitParams kit;
                kit.kit = static_cast<Kit>(k);
                char name[64];
                std::snprintf(name, sizeof name, "/k%02d_v%d.wav", k, v);
                writeWav(out + name, renderDrum(kit, v, velocity, seconds));
            }
        return 0;
    }
    KitParams kit;
    if (kitIndex >= 0)
        kit.kit = static_cast<Kit>(kitIndex);
    if (engineIndex >= 0)
        kit.voice[static_cast<size_t>(std::max(voice, 0))].engine = engineIndex;
    writeWav(out, renderDrum(kit, std::max(voice, 0), velocity, seconds));
    return 0;
}
