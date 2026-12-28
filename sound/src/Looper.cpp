#include "gristo/sound/Looper.h"

#include "Dsp.h"
#include "Fx.h"
#include "LoopReturns.h"
#include "Space.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace gristo::sound {

namespace {

constexpr double kLoopSeconds = 48.0;  // the longest loop
constexpr double kLayerSeconds = 240.0; // the memory all loops and their layers share
constexpr int kChunk = 1 << 15;
constexpr int kMaxLayers = 10, kMergeAt = 7;
constexpr int kSeam = 256, kJump = 240; // samples of cross-fade
constexpr double kBar = 4.0;

std::uint32_t scatter(std::int64_t place, std::uint32_t stream)
{
    auto h = static_cast<std::uint32_t>(place) * 0x9e3779b9u ^ stream * 0x85ebca6bu;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}
float chance(std::uint32_t h) { return static_cast<float>(h >> 8) / 16777216.0f; }

// A knob side with five steps.
int fifth(float a) { return std::clamp(static_cast<int>(a * 5.0f), 0, 4); }

double wrapTo(double x, double length)
{
    x = std::fmod(x, length);
    return x < 0.0 ? x + length : x;
}

// Room for many rounds: straight up to full scale, then rounded off, so a loop that is
// printed over and over with a ringing changer grows but never runs away.
float roomFor(float x)
{
    const float a = std::abs(x);
    return a <= 1.0f ? x : std::copysign(1.0f + 0.5f * std::tanh((a - 1.0f) * 2.0f), x);
}

struct Frame
{
    float l = 0.0f, r = 0.0f;
};
Frame operator+(Frame a, Frame b) { return { a.l + b.l, a.r + b.r }; }
Frame operator*(Frame a, float g) { return { a.l * g, a.r * g }; }
Frame mix(Frame a, Frame b, float t) { return a * (1.0f - t) + b * t; }

// One knob, straight up is open: left takes the highs away, right the lows.
struct TurnFilter
{
    float sampleRate = 48000.0f, now = 0.5f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float s1[2] {}, s2[2] {};
    int count = 0;
    static constexpr float kDamp = 1.41421f; // no ring at the edge: printed many times over, it would build up

    void process(Frame& x, float knob)
    {
        if (count-- <= 0)
        {
            count = 15;
            now += (knob - now) * 0.03f;
            const float turn = std::abs(now - 0.5f) * 2.0f;
            const float hz = now < 0.5f ? 18000.0f * std::pow(120.0f / 18000.0f, turn) : 20.0f * std::pow(300.0f, turn);
            const float g = dsp::filterG(hz, sampleRate);
            a1 = 1.0f / (1.0f + g * (g + kDamp));
            a2 = g * a1;
            a3 = g * a2;
        }
        const float wet = std::min(1.0f, std::abs(now - 0.5f) * 20.0f);
        float* side[] = { &x.l, &x.r };
        for (int c = 0; c < 2; ++c)
        {
            const float in = *side[c], v3 = in - s2[c], v1 = a1 * s1[c] + a2 * v3, v2 = s2[c] + a2 * s1[c] + a3 * v3;
            s1[c] = 2.0f * v1 - s1[c];
            s2[c] = 2.0f * v2 - s2[c];
            *side[c] = in + ((now < 0.5f ? v2 : in - kDamp * v1 - v2) - in) * wet;
        }
    }
};

// An early digital delay's memory, from the Loop pedal of Wayward: a 12-bit converter with
// a square-root law, so quiet tails turn grainy instead of vanishing. To the left its clock
// gets slower and darker, to the right it runs out of bits.
struct OldMemory
{
    float sampleRate = 48000.0f, phase = 1.0f, hold[2] {}, before[2] {}, after[2] {};

    static float convert(float x, float steps)
    {
        x = std::clamp(x, -1.6f, 1.6f);
        const float q = std::floor(std::sqrt(std::abs(x)) * steps + 0.5f) / steps;
        return x < 0.0f ? -q * q : q * q;
    }
    void process(Frame& x, float turn)
    {
        const float clock = 32000.0f * std::pow(3000.0f / 32000.0f, std::max(0.0f, -turn));
        const float dull = 1.0f - std::exp(-dsp::kTwoPi * 0.4f * clock / sampleRate);
        const float steps = 1600.0f * std::pow(5.0f / 1600.0f, std::max(0.0f, turn));
        phase += clock / sampleRate;
        const bool tick = phase >= 1.0f;
        if (tick)
            phase -= std::floor(phase);
        float* side[] = { &x.l, &x.r };
        for (int c = 0; c < 2; ++c)
        {
            before[c] += (*side[c] - before[c]) * dull;
            if (tick)
                hold[c] = convert(before[c], steps);
            after[c] += (hold[c] - after[c]) * dull;
            *side[c] = after[c];
        }
    }
};

struct Changer
{
    LoopFx fx = LoopFx::Off;
    bool on = false;
    float knob = 0.5f, turn = 0.0f; // turn: -1 .. 1, 0 = at rest
    float set = -2.0f, setBpm = 0.0f, wet = 0.0f, gate = 1.0f;
    TurnFilter filter;
    OldMemory memory;
    Overdrive drive;
    Crusher crusher;
    Delay echo;

    void prepare(float sampleRate)
    {
        filter = {};
        memory = {};
        filter.sampleRate = memory.sampleRate = sampleRate;
        drive.prepare(sampleRate);
        crusher.prepare(sampleRate);
        echo.prepare(sampleRate);
        set = -2.0f;
        wet = 0.0f;
    }
    // The part of the knob's way past the rest at 12 o'clock.
    static float turnOf(float knob)
    {
        const float t = (knob - 0.5f) * 2.0f, a = std::max(0.0f, std::abs(t) - 0.04f) / 0.96f;
        return std::copysign(a, t);
    }
    bool moves() const { return on && turn != 0.0f; }
    void choose(LoopFx to, bool isOn, float to01, float bpm)
    {
        if (to != fx)
        {
            fx = to;
            set = -2.0f;
            wet = 0.0f; // comes in over a few ms
            filter.now = 0.5f;
            drive.reset();
            crusher.reset();
            echo.reset();
        }
        on = isOn;
        knob = to01;
        turn = turnOf(knob);
        if (std::abs(set - turn) < 1.0e-4f && std::abs(setBpm - bpm) < 1.0e-3f)
            return;
        set = turn;
        setBpm = bpm;
        const float a = std::abs(turn);
        if (fx == LoopFx::Grit)
        {
            drive.set(turn > 0.0f ? a : 0.0f);
            crusher.set(turn < 0.0f ? a : 0.0f);
        }
        else if (fx == LoopFx::Echo)
            echo.set(std::min((turn < 0.0f ? 0.75f : 1.0f) * 60.0f / std::max(bpm, 30.0f), 1.4f), 0.25f + 0.5f * a, Delay::Bbd, 0.4f, true);
    }
};

struct Layer
{
    std::array<int, 512> chunks {}; // -1 = silence, not stored
    bool covers = false;            // replaces what is under it, where it was recorded
    std::int64_t start = 0, count = 0; // where: from `start`, `count` samples on (round the loop)
    bool open = false;
    float gain = 1.0f, shown = 1.0f;
};

struct Track
{
    LoopState state = LoopState::Empty;
    std::array<Layer, kMaxLayers> layers;
    int count = 0, active = 0, clearedFrom = 0;
    double origin = 0.0, beats = 0.0, playFrom = 0.0; // song beats
    int frames = 0, copied = 0;
    std::int64_t ringStart = 0;
    // Recording and keeping, in song beats; below zero: not decided yet.
    double recStart = -1.0, recEnd = -1.0;
    int keepBars = 0;
    double keepEnd = 0.0;
    // Playing
    double pos = 0.0, read = 0.0, readStep = 1.0, oldRead = 0.0, oldStep = 1.0;
    int fade = 0;
    bool placed = false;
    std::int64_t rounds = 0;
    float speed = 1.0f;
    bool reverse = false;
    float level = 0.0f, dub = 0.0f, wearWet = 0.0f, wearSet = -1.0f;
    bool closing = false; // an overdub that fades out
    double roundLeft = -1.0; // samples of the loop left in an overdub of one round (-1: open end)
    Frame lastPrint, lastInput;
    double lastPrintAt = -1.0, lastInputAt = -1.0;
    int merged = -1; // the two oldest layers becoming one: how far (-1: not)
    float mergedGain = 1.0f;
    std::array<Changer, 2> changers;
    Tape tape;
    int bin = -1;
    float binPeak = 0.0f;
    // Display
    std::atomic<int> shownState { 0 }, shownBars { 0 }, shownLayers { 0 }, shownKept { 0 };
    std::atomic<bool> shownUndo { false }, shownRedo { false }, shownOnce { false };
    std::atomic<float> shownPosition { 0.0f };
    std::array<std::atomic<float>, kLoopWaveBins> wave {};
};

} // namespace

const char* loopFxName(LoopFx fx)
{
    static const char* const names[] = { "Nothing", "Filter", "Speed", "Trim", "Stutter", "Drops", "Shuffle", "Grit", "Old memory", "Echo" };
    return names[std::clamp(static_cast<int>(fx), 0, static_cast<int>(LoopFx::Count) - 1)];
}
std::string loopFxText(LoopFx fx, float knob)
{
    const float turn = Changer::turnOf(knob);
    if (turn == 0.0f || fx == LoopFx::Off)
        return "-";
    const float a = std::abs(turn);
    const bool left = turn < 0.0f;
    static const char* const parts[] = { "1/2", "1/4", "1/8", "1/16", "1/32" };
    static const char* const notes[] = { "1/2", "1/4", "1/8", "1/16", "1/32" };
    static const char* const speeds[] = { "1/2", "2/3", "1", "1 1/2", "2" };
    const std::string percent = std::to_string(static_cast<int>(std::lround(a * 100.0f))) + "%";
    switch (fx)
    {
        case LoopFx::Filter: return (left ? "Low " : "High ") + percent;
        case LoopFx::Speed: return (left ? "Back " : "x ") + std::string(speeds[fifth(a)]);
        case LoopFx::Trim: return (left ? "First " : "Last ") + std::string(parts[fifth(a)]);
        case LoopFx::Stutter: return (left ? "Last " : "Bar ") + std::string(notes[fifth(a)]);
        case LoopFx::Drops: return (left ? "Random " : "Pattern ") + percent;
        case LoopFx::Shuffle: return (left ? "Random " : "Order ") + percent;
        case LoopFx::Grit: return (left ? "Crush " : "Drive ") + percent;
        case LoopFx::Memory: return (left ? "Slow " : "Few bits ") + percent;
        case LoopFx::Echo: return (left ? "1/8 dot " : "1/4 ") + percent;
        case LoopFx::Off:
        case LoopFx::Count: break;
    }
    return "-";
}
const char* overdubName(Overdub mode)
{
    static const char* const names[] = { "On top", "Into the loop", "Replace" };
    return names[std::clamp(static_cast<int>(mode), 0, static_cast<int>(Overdub::Count) - 1)];
}
const char* loopReverbName(int kind)
{
    static const char* const names[] = { "Digital", "Vintage digital", "Clean tape", "Dirty tape", "Haze", "Haze, worn", "Haze, shimmer", "Haze, black" };
    return names[std::clamp(kind, 0, kLoopReverbKinds - 1)];
}
const char* loopReverbMediumName(int medium)
{
    return ww::Haze::medium(std::clamp(medium, 0, 3)).name;
}
const char* loopReverbCharacterName(int kind)
{
    static const char* const names[] = { "Stir", "Worn", "Octave", "Linger" };
    return names[std::clamp(kind - kBeadsKinds, 0, 3)];
}
const char* loopTapeName(int tape)
{
    return tape <= 0 ? "No tape" : ww::Tape::model(std::min(tape, kLoopTapes - 1) - 1).name;
}
const char* loopFilterName(int filter)
{
    static const char* const names[] = { "No filter", "Low-pass gate", "Low-pass", "Band-pass" };
    return names[std::clamp(filter, 0, kLoopFilters - 1)];
}
const char* loopSourceName(LoopSource source)
{
    static const char* const names[] = { "The input", "Gristo", "Both" };
    return names[std::clamp(static_cast<int>(source), 0, static_cast<int>(LoopSource::Count) - 1)];
}

struct Looper::Impl
{
    float rate = 0.0f;
    LooperParams params;
    std::array<Track, kNumLoops> tracks;
    Tuner tuner;
    SpaceOf<kLoopSpaceChannels, kLoopSpaceReverb> space;
    LoopReturns fx;
    LoopBus bus;
    std::vector<float> busL, busR; // the loops with their reverb and echo
    float reverbSend[kNumLoops + 1] {}, echoSend[kNumLoops + 1] {}, reverbOut = 0.0f, echoOut = 0.0f;
    std::vector<float> pool, ring, band, live[2]; // interleaved stereo; the live input per block
    std::vector<int> freeChunks;
    int freeCount = 0, maxFrames = 0;
    std::int64_t ringSize = 0, bandSize = 0, now = 0; // samples heard since the start
    // The song's thread through the ring: at sample `markAt` the song was at `markBeats`, and
    // it ran without a jump or a tempo change since sample `since`.
    std::int64_t markAt = 0, since = 0;
    double markBeats = 0.0, markSpb = 24000.0;
    bool marked = false, wasPlaying = false;
    float liveGain = 0.0f;
    int howl = 0;
    bool liveOff = false;
    std::atomic<bool> full { false }, guarded { false };
    std::atomic<float> livePeak { 0.0f };

    struct Command
    {
        enum Kind { Press, Once, Keep, Undo, Redo, ToLayer, Clear } kind = Press;
        int loop = 0, bars = 0;
    };
    std::array<Command, 64> commands {};
    std::atomic<unsigned> commandsIn { 0 }, commandsOut { 0 };

    void send(Command c)
    {
        const unsigned in = commandsIn.load(std::memory_order_relaxed);
        if (in - commandsOut.load(std::memory_order_acquire) >= commands.size())
            return;
        commands[in % commands.size()] = c;
        commandsIn.store(in + 1, std::memory_order_release);
    }

    // ---- memory

    void freeLayer(Layer& layer)
    {
        for (auto& c : layer.chunks)
            if (c >= 0)
            {
                freeChunks[static_cast<size_t>(freeCount++)] = c;
                c = -1;
            }
    }
    void begin(Layer& layer, bool covers)
    {
        freeLayer(layer);
        layer.covers = covers;
        layer.start = layer.count = 0;
        layer.open = false;
        layer.gain = layer.shown = 1.0f;
    }
    // Trailing layers that were undone (or everything, for a new loop) give their memory back.
    void dropFrom(Track& t, int first)
    {
        for (int i = first; i < t.count; ++i)
            freeLayer(t.layers[static_cast<size_t>(i)]);
        t.count = std::min(t.count, first);
        t.active = std::min(t.active, t.count);
        if (first < 2)
            t.merged = -1;
    }
    void removeOldest(Track& t)
    {
        freeLayer(t.layers[0]);
        for (int i = 0; i + 1 < t.count; ++i)
            std::swap(t.layers[static_cast<size_t>(i)], t.layers[static_cast<size_t>(i + 1)]);
        --t.count;
        t.active = std::max(0, t.active - 1);
        t.clearedFrom = std::max(0, t.clearedFrom - 1);
    }
    float* cell(Layer& layer, int frame) // for writing; null when the memory is full
    {
        int& c = layer.chunks[static_cast<size_t>(frame / kChunk)];
        if (c < 0)
        {
            if (freeCount == 0)
            {
                full.store(true, std::memory_order_relaxed);
                return nullptr;
            }
            c = freeChunks[static_cast<size_t>(--freeCount)];
            std::fill_n(pool.begin() + static_cast<std::ptrdiff_t>(c) * kChunk * 2, kChunk * 2, 0.0f);
        }
        return &pool[(static_cast<size_t>(c) * kChunk + static_cast<size_t>(frame % kChunk)) * 2];
    }
    Frame stored(const Layer& layer, int frame) const
    {
        const int c = layer.chunks[static_cast<size_t>(frame / kChunk)];
        if (c < 0)
            return {};
        const float* p = &pool[(static_cast<size_t>(c) * kChunk + static_cast<size_t>(frame % kChunk)) * 2];
        return { p[0], p[1] };
    }
    Frame heardAt(std::int64_t sample) const
    {
        if (sample < 0 || sample >= now || sample < now - ringSize)
            return {};
        const auto i = static_cast<size_t>(sample % ringSize) * 2;
        return { ring[i], ring[i + 1] };
    }

    // ---- reading a loop: its layers, oldest first

    static float coverage(const Track& t, const Layer& layer, int frame)
    {
        std::int64_t in = frame - layer.start;
        if (in < 0)
            in += t.frames;
        if (in >= layer.count)
            return 0.0f;
        if (layer.count >= t.frames)
            return 1.0f;
        // Heard from its second round on: until then the loop is read as it was, whichever
        // way a changer turns it, and the print comes out whole.
        if (layer.open)
            return 0.0f;
        const auto edge = static_cast<float>(std::min(in + 1, layer.count - in));
        return std::min(1.0f, edge / kSeam);
    }
    Frame frameAt(const Track& t, int frame) const
    {
        Frame sum;
        int first = 0;
        const Layer& base = t.layers[0];
        const Frame b = frame < t.copied ? stored(base, frame) : heardAt(t.ringStart + frame);
        if (frame < t.merged)
        {
            sum = b * (t.mergedGain * base.shown);
            first = 2;
        }
        else
        {
            sum = b * (base.gain * base.shown);
            first = 1;
        }
        for (int i = first; i < t.count; ++i)
        {
            const Layer& layer = t.layers[static_cast<size_t>(i)];
            if (layer.shown <= 0.0f)
                continue;
            if (!layer.covers)
                sum = sum + stored(layer, frame) * (layer.gain * layer.shown);
            else if (const float w = coverage(t, layer, frame) * layer.shown; w > 0.0f)
                sum = sum * (1.0f - w) + stored(layer, frame) * (w * layer.gain);
        }
        return sum;
    }
    Frame readAt(const Track& t, double at) const
    {
        at = wrapTo(at, t.frames);
        int i = static_cast<int>(at);
        const auto f = static_cast<float>(at - i);
        i = std::min(i, t.frames - 1);
        if (f < 1.0e-4f)
            return frameAt(t, i);
        auto next = [&t](int k) { return k >= t.frames ? k - t.frames : k < 0 ? k + t.frames : k; };
        const Frame y0 = frameAt(t, next(i - 1)), y1 = frameAt(t, i), y2 = frameAt(t, next(i + 1)), y3 = frameAt(t, next(i + 2));
        auto curve = [f](float a, float b, float c, float d) {
            const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
            return ((c3 * f + c2) * f + c1) * f + b;
        };
        return { curve(y0.l, y1.l, y2.l, y3.l), curve(y0.r, y1.r, y2.r, y3.r) };
    }

    // ---- what the buttons do

    std::int64_t sampleOf(double beats) const { return markAt - static_cast<std::int64_t>(std::llround((markBeats - beats) * markSpb)); }
    int latency() const { return std::max(0, params.latencySamples) + (params.source == LoopSource::Gristo ? 0 : tuner.latency()); }

    void doCommand(const Command& c, bool playing)
    {
        if (c.kind == Command::Keep)
        {
            int to = c.loop;
            for (int i = 0; i < kNumLoops && to < 0; ++i)
                if (tracks[static_cast<size_t>(i)].state == LoopState::Empty && tracks[static_cast<size_t>(i)].keepBars == 0)
                    to = i;
            if (to >= 0 && to < kNumLoops && marked)
            {
                // The bar line just passed; a press in a bar's last beat means the one coming.
                const double line = std::floor(markBeats / kBar + 1.0e-6) * kBar;
                auto& t = tracks[static_cast<size_t>(to)];
                t.keepBars = std::max(1, c.bars);
                t.keepEnd = playing && markBeats - line > kBar - 1.0 ? line + kBar : line;
                closeDub(t, false);
            }
            return;
        }
        if (c.loop < 0 || c.loop >= kNumLoops)
            return;
        auto& t = tracks[static_cast<size_t>(c.loop)];
        switch (c.kind)
        {
            case Command::Press: press(t, playing); break;
            case Command::Once:
                if (t.state != LoopState::Playing || !playing)
                    break;
                press(t, playing);
                if (t.state == LoopState::Overdubbing)
                    t.roundLeft = t.frames;
                break;
            case Command::ToLayer:
                if (t.active > 0 && t.count > 0)
                {
                    closeDub(t, true);
                    t.active = std::clamp(c.bars, t.merged >= 0 ? std::min(3, t.count) : 1, t.count);
                }
                break;
            case Command::Undo:
                t.keepBars = 0;
                if (t.state == LoopState::Armed || t.state == LoopState::Recording)
                    t.state = LoopState::Empty;
                else if (t.active == 0 && t.clearedFrom > 0)
                {
                    t.active = std::min(t.clearedFrom, t.count);
                    t.clearedFrom = 0;
                    t.state = LoopState::Playing;
                }
                else if (t.active > 0 && (t.merged < 0 || t.active > 2))
                {
                    closeDub(t, true);
                    if (--t.active == 0)
                        t.state = LoopState::Empty;
                }
                break;
            case Command::Redo:
                if (t.clearedFrom == 0 && t.active < t.count && (t.state == LoopState::Empty || t.state == LoopState::Playing))
                {
                    ++t.active;
                    t.state = LoopState::Playing;
                }
                break;
            case Command::Clear:
                closeDub(t, true);
                t.keepBars = 0;
                if (t.active > 0)
                    t.clearedFrom = t.active;
                t.active = 0;
                t.state = LoopState::Empty;
                break;
            case Command::Keep: break;
        }
    }

    void press(Track& t, bool playing)
    {
        switch (t.state)
        {
            case LoopState::Empty:
                t.state = LoopState::Armed;
                t.recStart = t.recEnd = -1.0;
                if (playing)
                {
                    // A little late still means the bar that just began: it was heard anyway.
                    const double line = std::floor(markBeats / kBar) * kBar;
                    t.recStart = markBeats - line < 0.5 && sampleOf(line) >= since ? line : line + kBar;
                }
                break;
            case LoopState::Armed: t.state = LoopState::Empty; break;
            case LoopState::Recording:
            {
                const double done = markBeats - t.recStart, whole = std::floor(done / kBar) * kBar;
                t.recEnd = t.recStart + (whole >= kBar && done - whole < 1.0 ? whole : whole + kBar);
                break;
            }
            case LoopState::Playing:
                closeDub(t, true);
                startDub(t);
                break;
            case LoopState::Overdubbing: closeDub(t, false); break;
        }
    }
    void startDub(Track& t)
    {
        dropFrom(t, t.active);
        if (t.count >= kMaxLayers)
            return;
        auto& layer = t.layers[static_cast<size_t>(t.count++)];
        begin(layer, params.overdub != Overdub::OnTop);
        layer.open = true;
        layer.start = -1;
        t.active = t.count;
        t.lastPrintAt = t.lastInputAt = -1.0;
        t.dub = 0.0f;
        t.roundLeft = -1.0;
        t.state = LoopState::Overdubbing;
    }
    // Lifting the foot fades the overdub out over a few ms; `now`: at once, before the
    // layers change.
    static void closeDub(Track& t, bool atOnce)
    {
        if (t.state == LoopState::Overdubbing)
        {
            t.state = LoopState::Playing;
            t.closing = true;
        }
        if (!t.closing || !atOnce)
            return;
        t.closing = false;
        for (auto& layer : t.layers)
        {
            layer.open = false;
            layer.start = std::max<std::int64_t>(layer.start, 0);
        }
    }

    // From song beat `start`, `bars` long, becomes this loop. It is already in the ring but
    // for the last moments, which arrive before the loop gets there.
    bool take(Track& t, double start, int bars, double playFrom)
    {
        const double beats = bars * kBar;
        const int frames = static_cast<int>(std::llround(beats * markSpb));
        if (bars < 1 || frames > maxFrames)
            return false;
        closeDub(t, true);
        dropFrom(t, 0);
        begin(t.layers[0], false);
        t.count = t.active = 1;
        t.clearedFrom = 0;
        t.origin = start;
        t.beats = beats;
        t.frames = frames;
        t.copied = 0;
        t.ringStart = sampleOf(start) + latency();
        t.playFrom = playFrom;
        t.placed = false;
        t.state = LoopState::Playing;
        for (auto& w : t.wave)
            w.store(0.0f, std::memory_order_relaxed);
        return true;
    }

    void copyIn(Track& t, int n)
    {
        if (t.count == 0 || t.copied >= t.frames)
            return;
        const int until = static_cast<int>(std::min<std::int64_t>({ t.frames, now - t.ringStart, static_cast<std::int64_t>(t.copied) + 8 * n + 2048 }));
        const int seam = std::min(kSeam, t.frames / 4), seamAt = t.frames - seam;
        for (int k = t.copied; k < until; ++k)
        {
            Frame x = heardAt(t.ringStart + k);
            if (k >= seamAt) // the end melts into what came just before the start
                x = mix(x, heardAt(t.ringStart - seam + (k - seamAt)), static_cast<float>(k - seamAt + 1) / static_cast<float>(seam + 1));
            if (float* c = cell(t.layers[0], k))
            {
                c[0] = x.l;
                c[1] = x.r;
            }
            auto& w = t.wave[static_cast<size_t>(static_cast<std::int64_t>(k) * kLoopWaveBins / t.frames)];
            if (const float peak = std::max(std::abs(x.l), std::abs(x.r)); peak > w.load(std::memory_order_relaxed))
                w.store(peak, std::memory_order_relaxed);
        }
        t.copied = std::max(t.copied, until);
    }

    // Many layers: the two oldest melt together a little at a time, without a change in the
    // sound. They can no longer be undone, the rest can.
    void mergeSome(Track& t, int n)
    {
        if (t.merged < 0)
        {
            if (t.count < kMergeAt || t.active <= 3 || t.copied < t.frames || t.layers[1].open)
                return;
            t.merged = 0;
            t.mergedGain = 1.0f;
        }
        Layer &a = t.layers[0], &b = t.layers[1];
        const int until = std::min(t.frames, t.merged + 6 * n + 1024);
        const float back = 1.0f / std::max(t.mergedGain, 1.0e-4f);
        for (int k = t.merged; k < until; ++k)
        {
            const Frame x = stored(b, k) * b.gain, under = stored(a, k) * a.gain;
            const float w = b.covers ? coverage(t, b, k) : 0.0f;
            const Frame y = (b.covers ? under * (1.0f - w) + x * w : under + x) * back;
            if (y.l == 0.0f && y.r == 0.0f && a.chunks[static_cast<size_t>(k / kChunk)] < 0)
                continue;
            if (float* c = cell(a, k))
            {
                c[0] = y.l;
                c[1] = y.r;
            }
        }
        t.merged = until;
        if (until < t.frames)
            return;
        a.gain = t.mergedGain;
        std::swap(a, b); // the merged one takes the second place, then the first is removed
        t.merged = -1;
        removeOldest(t);
    }

    // ---- the block

    void startBlock(const Clock& clock, int n)
    {
        const double spb = 60.0 * rate / std::max(clock.bpm, 10.0);
        if (clock.playing)
        {
            const double expected = markBeats + static_cast<double>(now - markAt) / markSpb;
            if (!marked || !wasPlaying || std::abs(expected - clock.beats) > 0.01 || std::abs(spb - markSpb) > 0.01)
                since = now;
            marked = true;
            markAt = now;
            markBeats = clock.beats;
            markSpb = spb;
        }
        else if (wasPlaying) // stopped: whole bars already recorded stay
        {
            markBeats += static_cast<double>(now - markAt) / markSpb;
            markAt = now;
            for (auto& t : tracks)
            {
                closeDub(t, true);
                if (t.state == LoopState::Recording && !take(t, t.recStart, static_cast<int>((markBeats - t.recStart) / kBar + 1.0e-6), 0.0))
                    t.state = LoopState::Empty;
            }
        }
        wasPlaying = clock.playing;

        for (unsigned out = commandsOut.load(std::memory_order_relaxed); out != commandsIn.load(std::memory_order_acquire); ++out)
        {
            doCommand(commands[out % commands.size()], clock.playing);
            commandsOut.store(out + 1, std::memory_order_release);
        }

        const double end = markBeats + (clock.playing ? n / markSpb : 0.0);
        for (auto& t : tracks)
        {
            if (clock.playing && t.state == LoopState::Armed)
            {
                if (t.recStart < 0.0)
                    t.recStart = std::ceil(markBeats / kBar - 1.0e-6) * kBar;
                if (end > t.recStart)
                    t.state = LoopState::Recording;
            }
            if (t.state == LoopState::Recording)
            {
                const int most = static_cast<int>(maxFrames / (kBar * markSpb));
                const int bars = params.bars > 0 ? std::min(params.bars, most) : most;
                const double last = t.recEnd >= 0.0 ? t.recEnd : t.recStart + bars * kBar;
                if (sampleOf(t.recStart) < since - 1 || markBeats < t.recStart - kBar) // the song jumped away
                    t.state = LoopState::Empty;
                else if (end > last)
                {
                    if (!take(t, t.recStart, static_cast<int>((last - t.recStart) / kBar + 0.5), last))
                        t.state = LoopState::Empty;
                    else if (params.straightOn)
                    {
                        startDub(t); // no gap for a tail or a held note: it was playing already
                        t.dub = 1.0f;
                    }
                }
            }
            if (t.keepBars > 0 && (end > t.keepEnd || !clock.playing))
            {
                int bars = std::min(t.keepBars, static_cast<int>(maxFrames / (kBar * markSpb)));
                while (bars > 0 && sampleOf(t.keepEnd - bars * kBar) < since - 1)
                    --bars; // not that much was played
                t.keepBars = 0;
                if (bars > 0)
                    take(t, t.keepEnd - bars * kBar, bars, t.keepEnd);
            }
        }
    }

    // Where the changers send the playhead.
    double wander(const Track& t, double at) const
    {
        const double beat = t.frames / t.beats;
        for (const auto& c : t.changers)
        {
            if (!c.moves())
                continue;
            const bool left = c.turn < 0.0f;
            const float amount = std::abs(c.turn);
            const int step = fifth(amount);
            if (c.fx == LoopFx::Speed)
            {
                // Counted from the song's start, so it is the same however it was switched on.
                static constexpr double kSpeeds[] = { 0.5, 2.0 / 3.0, 1.0, 1.5, 2.0 };
                const double run = (static_cast<double>(t.rounds % 6) * t.frames + at) * kSpeeds[step]; // six rounds: a whole number at every speed
                at = wrapTo(left ? t.frames - 1.0 - run : run, t.frames);
            }
            else if (c.fx == LoopFx::Trim)
            {
                const double part = t.frames / std::exp2(1.0 + step);
                at = std::fmod(at, part) + (left ? 0.0 : t.frames - part);
            }
            else if (c.fx == LoopFx::Stutter)
            {
                const double part = beat * 2.0 / std::exp2(step); // 1/2 .. 1/32
                const double whole = left ? std::min<double>(4.0 * part, t.frames) : kBar * beat; // of four, the first is heard four times
                const double from = std::floor(at / whole) * whole;
                at = from + std::fmod(at - from, part);
            }
            else if (c.fx == LoopFx::Shuffle)
            {
                const double slice = 0.5 * beat;
                const auto slices = static_cast<std::int64_t>(t.beats * 2.0 + 0.5), k = static_cast<std::int64_t>(at / slice);
                const std::int64_t place = left ? t.rounds * slices + k : k;
                if (chance(scatter(place, 11)) < amount)
                {
                    const double in = at - static_cast<double>(k) * slice;
                    const auto to = static_cast<std::int64_t>(scatter(place, 12) % static_cast<std::uint32_t>(slices));
                    const bool backwards = chance(scatter(place, 13)) < 0.25f;
                    at = static_cast<double>(to) * slice + (backwards ? slice - 1.0 - in : in);
                }
            }
        }
        return at;
    }

    void place(Track& t, double beats)
    {
        const double u = wrapTo((beats - t.origin) * t.speed, t.beats) * t.frames / t.beats;
        t.pos = wrapTo(t.reverse ? t.frames - 1.0 - u : u, t.frames);
        // At the speed it was recorded at, on the samples themselves: nothing is lost between them.
        if (t.speed >= 1.0f && std::abs(t.frames / t.beats / markSpb - 1.0) < 1.0e-4)
            t.pos = std::round(t.pos);
        t.rounds = static_cast<std::int64_t>(std::floor((beats - t.origin) * t.speed / t.beats));
        if (t.pos >= t.frames)
            t.pos = 0.0;
    }

    // Lays a sample at a place between two cells; faster than the loop, it fills the cells passed.
    void lay(Track& t, Layer& layer, double at, double& lastAt, Frame& last, Frame x, double step, bool over)
    {
        auto put = [&](int k, Frame v) {
            k = ((k % t.frames) + t.frames) % t.frames;
            if (float* c = cell(layer, k))
            {
                c[0] = over ? v.l : c[0] + v.l;
                c[1] = over ? v.r : c[1] + v.r;
            }
        };
        const double size = std::abs(step);
        const int k = static_cast<int>(std::floor(at + 1.0e-6));
        const auto f = static_cast<float>(std::max(0.0, at - k));
        if (size > 1.001 && lastAt >= 0.0)
        {
            const int passed = std::min(4, std::abs(k - static_cast<int>(std::floor(lastAt + 1.0e-6))));
            for (int i = 0; i < passed; ++i)
                put(k - (step > 0.0 ? i : -i), mix(x, last, static_cast<float>(i) / static_cast<float>(passed)));
        }
        else if (over || (f < 1.0e-4f && size > 0.999))
            put(k, x);
        else
        {
            put(k, x * ((1.0f - f) * static_cast<float>(size)));
            put(k + 1, x * (f * static_cast<float>(size)));
        }
        lastAt = at;
        last = x;
    }

    void playTrack(Track& t, const LoopTrackParams& p, const Clock& clock, float* left, float* right, int n)
    {
        const double perSample = 1.0 / markSpb;
        const float quick = 1.0f / (0.008f * rate);
        const bool stopping = !clock.playing && t.placed && t.level > 0.0f; // no click at a stop
        if (t.count == 0 || (!clock.playing && !stopping))
        {
            t.level = 0.0f;
            t.placed = false;
            for (int i = 0; i < t.count; ++i) // undone while stopped
                t.layers[static_cast<size_t>(i)].shown = i < t.active ? 1.0f : 0.0f;
            return;
        }
        for (size_t slot = 0; slot < 2; ++slot)
            t.changers[slot].choose(p.fx[slot], p.on[slot], p.knob[slot], static_cast<float>(clock.bpm));
        if (std::abs(t.wearSet - p.wear) > 1.0e-4f)
            t.tape.set(t.wearSet = p.wear);
        const double home = (t.frames / t.beats) / markSpb; // 1 unless the tempo changed since
        const double ratio = std::abs(home - 1.0) < 1.0e-4 ? 1.0 : home;
        if (p.speed != t.speed || p.reverse != t.reverse || !t.placed)
        {
            t.speed = p.speed;
            t.reverse = p.reverse;
            place(t, markBeats);
        }
        else if (!stopping)
        {
            const double u = wrapTo((markBeats - t.origin) * t.speed, t.beats) * t.frames / t.beats;
            double off = std::abs((t.reverse ? t.frames - 1.0 - u : u) - t.pos);
            off = std::min(off, t.frames - off);
            if (off > 64.0)
                place(t, markBeats);
        }
        const double step = ratio * t.speed * (t.reverse ? -1.0 : 1.0);
        const int late = latency();
        const float perRound = p.repeats >= 0.999f || t.state != LoopState::Overdubbing ? 1.0f : std::pow(10.0f, -24.0f * (1.0f - p.repeats) / 20.0f);
        const float fadeStep = perRound >= 1.0f ? 1.0f : std::pow(perRound, static_cast<float>(16.0 * std::abs(step) / t.frames));
        const float wearLag = 0.003f * rate; // the tape's own delay, read ahead by as much
        Layer* open = t.state == LoopState::Overdubbing || t.closing ? &t.layers[static_cast<size_t>(t.active - 1)] : nullptr;

        for (int i = 0; i < n; ++i)
        {
            const double beats = markBeats + i * perSample;
            if ((i & 15) == 0)
                for (int k = 0; k < t.count; ++k)
                {
                    auto& layer = t.layers[static_cast<size_t>(k)];
                    layer.shown = std::clamp(layer.shown + (k < t.active ? 16.0f : -16.0f) * quick, 0.0f, 1.0f);
                    if (!layer.open && k < t.active)
                        layer.gain *= fadeStep;
                    if (k == 0)
                        t.mergedGain *= fadeStep;
                }
            if (beats < t.playFrom)
                continue;
            if (!t.placed)
            {
                place(t, beats);
                t.read = t.pos;
                t.fade = 0;
            }

            // Where it reads, and a cross-fade whenever that jumps.
            const bool worn = p.wear > 0.0f;
            double at = wander(t, t.pos);
            if (worn)
                at = wrapTo(at + wearLag * step, t.frames);
            if (t.placed)
            {
                double d = at - t.read;
                if (d > 0.5 * t.frames)
                    d -= t.frames;
                else if (d < -0.5 * t.frames)
                    d += t.frames;
                if (std::abs(d - t.readStep) > 1.5)
                {
                    t.oldRead = t.read + t.readStep;
                    t.oldStep = t.readStep;
                    t.fade = kJump;
                    const double next = wander(t, wrapTo(t.pos + step, t.frames)) - wander(t, t.pos);
                    t.readStep = std::abs(next) < 4.5 * std::abs(step) ? next : step; // a slice may run backwards
                }
                else
                    t.readStep = d;
            }
            t.placed = true;
            t.read = at;
            Frame x = readAt(t, at);
            if (t.fade > 0)
            {
                const float left01 = static_cast<float>(t.fade) / kJump;
                x = mix(x, readAt(t, t.oldRead), left01 * left01 * (3.0f - 2.0f * left01));
                t.oldRead += t.oldStep;
                --t.fade;
            }

            for (auto& c : t.changers)
            {
                c.wet = std::clamp(c.wet + (c.on ? quick : -quick), 0.0f, 1.0f);
                if (c.wet <= 0.0f || c.fx == LoopFx::Off || (c.turn == 0.0f && c.fx != LoopFx::Filter))
                    continue;
                Frame y = x;
                switch (c.fx)
                {
                    case LoopFx::Filter: c.filter.process(y, c.turn * 0.5f + 0.5f); break;
                    case LoopFx::Drops:
                    {
                        const auto counted = static_cast<std::int64_t>(std::floor(beats * 4.0));
                        const std::int64_t sixteenth = c.turn < 0.0f ? counted : counted & 15; // the pattern: one bar
                        const float gone = std::abs(c.turn) * (sixteenth % 4 == 0 ? 0.45f : 0.9f); // the beat holds out longest
                        const float target = chance(scatter(sixteenth, 21)) < gone ? 0.0f : 1.0f;
                        c.gate += std::clamp(target - c.gate, -2.0f * quick, 2.0f * quick);
                        y = y * c.gate;
                        break;
                    }
                    case LoopFx::Grit:
                        if (c.turn > 0.0f)
                            c.drive.process(y.l, y.r);
                        else
                            c.crusher.process(y.l, y.r);
                        break;
                    case LoopFx::Memory: c.memory.process(y, c.turn); break;
                    case LoopFx::Echo:
                    {
                        float eL = 0.0f, eR = 0.0f;
                        c.echo.process(0.5f * (y.l + y.r), eL, eR);
                        y = y + Frame { eL, eR } * (0.8f * std::abs(c.turn));
                        break;
                    }
                    case LoopFx::Off:
                    case LoopFx::Speed:
                    case LoopFx::Trim:
                    case LoopFx::Stutter:
                    case LoopFx::Shuffle:
                    case LoopFx::Count: continue; // they moved the playhead
                }
                x = mix(x, y, c.wet);
            }
            if (worn || t.wearWet > 0.0f)
            {
                Frame y = x;
                t.tape.process(y.l, y.r);
                t.wearWet = std::clamp(t.wearWet + (worn ? quick : -quick), 0.0f, 1.0f);
                x = mix(x, y, t.wearWet);
            }

            // Overdubbing: what is heard is printed where the head is, what is played goes to
            // where the head was when it was meant.
            if (open != nullptr)
            {
                t.dub = std::clamp(t.dub + (t.closing ? -quick : quick), 0.0f, 1.0f);
                const Frame played = heardAt(now - n + i) * t.dub;
                if (open->covers)
                {
                    const int k = static_cast<int>(t.pos);
                    if (open->start < 0)
                    {
                        open->start = k;
                        open->count = 0;
                    }
                    // Backwards the stretch grows from its start downwards.
                    const std::int64_t gone = step > 0.0 ? k - open->start : open->start + open->count - 1 - k;
                    const std::int64_t reach = (gone % t.frames + t.frames) % t.frames + 1;
                    if (open->count < t.frames)
                    {
                        if (step < 0.0 && open->count > 0)
                            open->start = k;
                        open->count = std::min<std::int64_t>(t.frames, std::max(open->count, reach));
                    }
                    const Frame print = params.overdub == Overdub::IntoLoop ? Frame { roomFor(x.l), roomFor(x.r) } : Frame {};
                    lay(t, *open, t.pos, t.lastPrintAt, t.lastPrint, print, step, true);
                }
                lay(t, *open, wrapTo(t.pos - step * late, t.frames), t.lastInputAt, t.lastInput, played, step, false);
                if (t.roundLeft >= 0.0 && !t.closing && (t.roundLeft -= std::abs(step)) <= 0.0)
                    closeDub(t, false);
                if (t.closing && t.dub <= 0.0f)
                {
                    closeDub(t, true);
                    open = nullptr;
                }
            }

            const float target = p.mute || stopping ? 0.0f : p.level * p.level * 1.5625f; // 0.8 = as it was
            t.level += std::clamp(target - t.level, -quick, quick);
            const int bin = std::min(kLoopWaveBins - 1, static_cast<int>(t.pos * kLoopWaveBins / t.frames));
            if (bin != t.bin)
            {
                if (t.bin >= 0)
                    t.wave[static_cast<size_t>(t.bin)].store(t.binPeak, std::memory_order_relaxed);
                t.bin = bin;
                t.binPeak = 0.0f;
            }
            t.binPeak = std::max(t.binPeak, std::max(std::abs(x.l), std::abs(x.r)));
            left[i] = x.l * t.level;
            right[i] = x.r * t.level;

            t.pos += step;
            if (t.pos >= t.frames || t.pos < 0.0)
                place(t, beats + perSample); // a new round: exactly on the song again
        }
        while (t.count > 0 && t.merged < 0 && t.copied >= t.frames && t.layers[0].gain < 1.0e-4f && !t.layers[0].open)
        {
            removeOldest(t); // faded away
            if (t.active == 0 && t.state == LoopState::Playing)
                t.state = LoopState::Empty;
        }
    }

    void show()
    {
        auto put = [](auto& shown, auto v) { shown.store(v, std::memory_order_relaxed); };
        for (auto& t : tracks)
        {
            put(t.shownState, static_cast<int>(t.state));
            put(t.shownLayers, t.active);
            put(t.shownKept, t.count);
            put(t.shownOnce, t.state == LoopState::Overdubbing && t.roundLeft >= 0.0);
            put(t.shownUndo, t.active > 0 || t.clearedFrom > 0 || t.state == LoopState::Armed || t.state == LoopState::Recording);
            put(t.shownRedo, t.clearedFrom == 0 && t.active < t.count && t.state != LoopState::Armed && t.state != LoopState::Recording);
            const bool taking = t.state == LoopState::Recording;
            const double aim = t.recEnd >= 0.0 ? t.recEnd - t.recStart : params.bars * kBar;
            put(t.shownBars, taking ? static_cast<int>((markBeats - t.recStart) / kBar) + 1 : static_cast<int>(t.beats / kBar + 0.5));
            put(t.shownPosition, taking ? (aim > 0.0 ? static_cast<float>(std::clamp((markBeats - t.recStart) / aim, 0.0, 1.0)) : 0.0f)
                                        : t.frames > 0 ? static_cast<float>(t.pos / t.frames) : 0.0f);
        }
    }

    void process(const Clock& clock, const float* inL, const float* inR, float* left, float* right, int n)
    {
        startBlock(clock, n);

        // The live input: one voice, or both sides; tuned; then into the ring with Gristo's
        // own sound, which is held back so that both lie where they were heard.
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float l = inL != nullptr ? inL[i] : 0.0f, r = inR != nullptr ? inR[i] : 0.0f;
            live[0][static_cast<size_t>(i)] = params.inputChannel == 2 ? r : l;
            live[1][static_cast<size_t>(i)] = params.inputChannel == 1 ? l : r;
            peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
        }
        if (peak > livePeak.load(std::memory_order_relaxed))
            livePeak.store(peak, std::memory_order_relaxed);
        if (inL != nullptr && tuner.on())
        {
            for (int i = 0; i < n; ++i)
                live[0][static_cast<size_t>(i)] = 0.5f * (live[0][static_cast<size_t>(i)] + live[1][static_cast<size_t>(i)]);
            tuner.process(live[0].data(), n);
            std::copy_n(live[0].begin(), n, live[1].begin());
        }
        // Heard through speakers next to its mic, the input can howl: it goes off until its
        // level is taken down.
        howl = params.liveLevel > 0.0f && peak > 0.95f ? howl + n : 0;
        if (howl > static_cast<int>(0.4f * rate) && !liveOff)
        {
            liveOff = true;
            guarded.store(true, std::memory_order_relaxed);
        }
        if (params.liveLevel <= 0.0f)
            liveOff = false;

        const bool fromInput = params.source != LoopSource::Gristo, fromBand = params.source != LoopSource::Input;
        const std::int64_t back = std::min<std::int64_t>(latency(), bandSize - 1);
        for (int i = 0; i < n; ++i)
        {
            const std::int64_t at = now + i;
            const auto b = static_cast<size_t>(at % bandSize) * 2, e = static_cast<size_t>((at - back + bandSize) % bandSize) * 2;
            band[b] = left[i];
            band[b + 1] = right[i];
            const auto o = static_cast<size_t>(at % ringSize) * 2;
            ring[o] = (fromInput ? live[0][static_cast<size_t>(i)] : 0.0f) + (fromBand ? band[e] : 0.0f);
            ring[o + 1] = (fromInput ? live[1][static_cast<size_t>(i)] : 0.0f) + (fromBand ? band[e + 1] : 0.0f);
        }
        now += n;
        for (auto& t : tracks)
        {
            copyIn(t, n);
            mergeSome(t, n);
        }

        std::array<float, kLoopSpaceChannels> yields {};
        for (int k = 0; k < kNumLoops; ++k)
            yields[static_cast<size_t>(k)] = params.loops[static_cast<size_t>(k)].yield;
        yields[kLoopSpaceLive] = params.liveYield;
        yields[kLoopSpaceReverb] = params.reverbYield;
        yields[kLoopSpaceEcho] = params.echoYield;
        space.setParams(yields, params.yieldDepthDb, params.yieldTime);

        for (int k = 0; k < kNumLoops; ++k)
        {
            auto& l = loopOut[static_cast<size_t>(k)][0];
            auto& r = loopOut[static_cast<size_t>(k)][1];
            std::fill_n(l.begin(), n, 0.0f);
            std::fill_n(r.begin(), n, 0.0f);
            playTrack(tracks[static_cast<size_t>(k)], params.loops[static_cast<size_t>(k)], clock, l.data(), r.data(), n);
        }
        const float quick = 1.0f / (0.01f * rate), liveTarget = liveOff ? 0.0f : params.liveLevel * params.liveLevel * 1.5625f;
        // The returns run while something is sent to them and until their tails are gone.
        bool sending = false;
        for (const auto& l : params.loops)
            sending = sending || l.reverb > 0.0f || l.echo > 0.0f;
        sending = sending || params.liveReverb > 0.0f || params.liveEcho > 0.0f;
        const bool returns = fx.set(params, sending, clock.bpm, n);
        for (int i = 0; i < n; ++i)
        {
            const auto s = static_cast<size_t>(i);
            space.beginSample();
            float bandL = left[i], bandR = right[i];
            space.process(kLoopSpaceBand, bandL, bandR); // only listened to
            float toReverb = 0.0f, toEcho = 0.0f, bL = 0.0f, bR = 0.0f;
            auto send = [&](int from, float l, float r, float reverbTo, float echoTo) {
                float &a = reverbSend[from], &b = echoSend[from];
                a += std::clamp(reverbTo - a, -quick, quick);
                b += std::clamp(echoTo - b, -quick, quick);
                toReverb += 0.5f * (l + r) * a;
                toEcho += 0.5f * (l + r) * b;
            };
            for (int k = 0; k < kNumLoops; ++k)
            {
                auto& out = loopOut[static_cast<size_t>(k)];
                space.process(k, out[0][s], out[1][s]);
                if (returns)
                    send(k, out[0][s], out[1][s], params.loops[static_cast<size_t>(k)].reverb, params.loops[static_cast<size_t>(k)].echo);
                bL += out[0][s];
                bR += out[1][s];
            }
            busL[s] = bL;
            busR[s] = bR;
            // The loops make room for the voice whether Gristo plays it or the mixer beside it does.
            float vL = live[0][s], vR = live[1][s];
            space.process(kLoopSpaceLive, vL, vR);
            liveGain += std::clamp(liveTarget - liveGain, -quick, quick);
            left[i] += vL * liveGain;
            right[i] += vR * liveGain;
            if (!returns)
                continue;
            // The voice's sends don't wait for its level: beside a mixer that already plays the
            // dry voice, only its reverb is wanted from here.
            send(kNumLoops, vL, vR, liveOff ? 0.0f : params.liveReverb, liveOff ? 0.0f : params.liveEcho);
            float rL, rR, eL, eR;
            fx.process(toReverb, toEcho, rL, rR, eL, eR);
            reverbOut += std::clamp(params.reverbLevel - reverbOut, -quick, quick);
            echoOut += std::clamp(params.echoLevel - echoOut, -quick, quick);
            rL *= reverbOut;
            rR *= reverbOut;
            eL *= echoOut;
            eR *= echoOut;
            space.process(kLoopSpaceReverb, rL, rR);
            space.process(kLoopSpaceEcho, eL, eR);
            busL[s] += rL + eL;
            busR[s] += rR + eR;
        }
        bus.process(params, busL.data(), busR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            left[i] += busL[static_cast<size_t>(i)];
            right[i] += busR[static_cast<size_t>(i)];
        }
        show();
    }

    std::array<std::array<std::vector<float>, 2>, kNumLoops> loopOut;
};

Looper::Looper() : m_(std::make_unique<Impl>()) {}
Looper::~Looper() = default;

void Looper::prepare(double sampleRate, int maxBlock)
{
    auto& m = *m_;
    const auto block = static_cast<size_t>(std::max(maxBlock, 16));
    for (auto& v : m.live)
        v.assign(block, 0.0f);
    for (auto& out : m.loopOut)
        for (auto& v : out)
            v.assign(block, 0.0f);
    m.busL.assign(block, 0.0f);
    m.busR.assign(block, 0.0f);
    m.bus.resize(static_cast<int>(block));
    m.wasPlaying = false;
    m.marked = false;
    if (static_cast<float>(sampleRate) == m.rate)
        return;
    m.rate = static_cast<float>(sampleRate);
    m.maxFrames = static_cast<int>(kLoopSeconds * sampleRate);
    static_assert(static_cast<int>(kLoopSeconds) * 192000 / kChunk < 512, "a layer's table holds the longest loop");
    m.ringSize = static_cast<std::int64_t>((kLoopSeconds + 4.0) * sampleRate);
    m.bandSize = static_cast<std::int64_t>(sampleRate);
    m.ring.assign(static_cast<size_t>(m.ringSize) * 2, 0.0f);
    m.band.assign(static_cast<size_t>(m.bandSize) * 2, 0.0f);
    const int chunks = static_cast<int>(kLayerSeconds * sampleRate / kChunk);
    m.pool.assign(static_cast<size_t>(chunks) * kChunk * 2, 0.0f);
    m.freeChunks.resize(static_cast<size_t>(chunks));
    for (int c = 0; c < chunks; ++c)
        m.freeChunks[static_cast<size_t>(c)] = c;
    m.freeCount = chunks;
    m.now = m.since = m.markAt = 0;
    m.tuner.prepare(sampleRate);
    m.space.prepare(m.rate);
    m.fx.prepare(sampleRate);
    m.bus.prepare(sampleRate, static_cast<int>(block));
    for (auto& t : m.tracks)
    {
        t.state = LoopState::Empty;
        t.count = t.active = t.clearedFrom = t.frames = t.copied = t.keepBars = 0;
        t.merged = -1;
        for (auto& layer : t.layers)
            layer.chunks.fill(-1);
        for (auto& c : t.changers)
            c.prepare(m.rate);
        t.tape.prepare(m.rate);
        for (auto& w : t.wave)
            w.store(0.0f);
    }
    m.show();
}

double Looper::maxSeconds() const { return kLoopSeconds; }

void Looper::setParams(const LooperParams& p)
{
    m_->params = p;
    m_->tuner.setParams(p.tune);
}

void Looper::process(const Clock& clock, const float* inL, const float* inR, float* left, float* right, int n)
{
    auto& m = *m_;
    const int most = static_cast<int>(m.live[0].size());
    if (m.rate <= 0.0f || most == 0)
        return;
    // A host may hand over more than it promised: in parts, then.
    Clock c = clock;
    for (int done = 0; done < n;)
    {
        const int part = std::min(most, n - done);
        m.process(c, inL != nullptr ? inL + done : nullptr, inR != nullptr ? inR + done : nullptr, left + done, right + done, part);
        c.beats += part * c.bpm / (60.0 * m.rate);
        done += part;
    }
}

void Looper::press(int loop) { m_->send({ Impl::Command::Press, loop, 0 }); }
void Looper::once(int loop) { m_->send({ Impl::Command::Once, loop, 0 }); }
void Looper::toLayer(int loop, int layers) { m_->send({ Impl::Command::ToLayer, loop, layers }); }
void Looper::keep(int loop, int bars) { m_->send({ Impl::Command::Keep, loop, bars }); }
void Looper::undo(int loop) { m_->send({ Impl::Command::Undo, loop, 0 }); }
void Looper::redo(int loop) { m_->send({ Impl::Command::Redo, loop, 0 }); }
void Looper::clear(int loop) { m_->send({ Impl::Command::Clear, loop, 0 }); }

LoopState Looper::state(int loop) const { return static_cast<LoopState>(m_->tracks[static_cast<size_t>(loop)].shownState.load()); }
float Looper::position(int loop) const { return m_->tracks[static_cast<size_t>(loop)].shownPosition.load(); }
int Looper::bars(int loop) const { return m_->tracks[static_cast<size_t>(loop)].shownBars.load(); }
int Looper::layers(int loop) const { return m_->tracks[static_cast<size_t>(loop)].shownLayers.load(); }
int Looper::layersKept(int loop) const { return m_->tracks[static_cast<size_t>(loop)].shownKept.load(); }
bool Looper::lastRound(int loop) const { return m_->tracks[static_cast<size_t>(loop)].shownOnce.load(); }
bool Looper::canUndo(int loop) const { return m_->tracks[static_cast<size_t>(loop)].shownUndo.load(); }
bool Looper::canRedo(int loop) const { return m_->tracks[static_cast<size_t>(loop)].shownRedo.load(); }
float Looper::wave(int loop, int bin) const { return m_->tracks[static_cast<size_t>(loop)].wave[static_cast<size_t>(bin)].load(std::memory_order_relaxed); }
bool Looper::takeMemoryFull() { return m_->full.exchange(false); }
bool Looper::takeGuarded() { return m_->guarded.exchange(false); }
float Looper::cutDb(int channel, int band) const { return m_->space.cutDb(channel, band); }
float Looper::liveLevel() { return m_->livePeak.exchange(0.0f); }
const Tuner& Looper::tuner() const { return m_->tuner; }

} // namespace gristo::sound
