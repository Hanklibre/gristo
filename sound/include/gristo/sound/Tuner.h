#pragma once

#include <array>
#include <atomic>
#include <vector>

// Tunes a voice to the notes it is allowed (see core's tuneNotes), live. The pitch is found
// by comparing the voice with itself a period earlier (after de Cheveigne and Kawahara's
// YIN), and moved by reading a short delay faster or slower, skipping or repeating exactly
// one period when it runs out: the oldest way to do it, and the quickest, about 10 ms.
namespace gristo::sound {

struct TunerParams
{
    float amount = 0.0f;   // 0 = off, a little = nudged, 1 = right on the note
    float slowness = 0.3f; // 0 = at once (robotic) .. 1 = drifts there (0.4 s)
    int notes = 0xfff, strong = 0;
};

class Tuner
{
public:
    void prepare(double sampleRate);
    void reset();
    void setParams(const TunerParams& p) { params_ = p; }
    void process(float* mono, int n); // in place
    bool on() const { return params_.amount > 0.0f || wet_ > 0.0f; }
    int latency() const { return params_.amount > 0.0f ? kLow + kTypicalPeriod : 0; } // samples, typical
    // For the display: MIDI notes, 0 = nothing sung.
    float heard() const { return shownHeard_.load(std::memory_order_relaxed); }
    float target() const { return shownTarget_.load(std::memory_order_relaxed); }

private:
    static constexpr int kLine = 1 << 13, kSlow = 1 << 10; // lengths, powers of two
    static constexpr int kLow = 160, kTypicalPeriod = 240; // samples
    static constexpr int kWindow = 256;                     // at the slow rate
    static constexpr float kLowestHz = 70.0f, kHighestHz = 1000.0f;

    float at(int back) const { return line_[static_cast<size_t>((write_ - back) & (kLine - 1))]; }
    float read(double delay) const;
    void listen(); // a few hundred times a second: the pitch, and where it should go
    float findPeriod() const; // samples; 0 = no clear pitch

    TunerParams params_;
    float sampleRate_ = 48000.0f;
    std::vector<float> line_, slow_;
    int write_ = 0, slowWrite_ = 0, divide_ = 4, divideCount_ = 0, hopCount_ = 0;
    std::array<float, 4> smooth_ {};
    float trusted_ = 0.0f; // the last period that wasn't a stray
    int count_ = 0;
    float smoothCoef_ = 0.3f;
    float period_ = 240.0f, wanted_ = 0.0f, shift_ = 0.0f, wet_ = 0.0f;
    int landed_ = -1; // the note it is on
    int silentHops_ = 0;
    double delay_ = 400.0, oldDelay_ = 400.0, ratio_ = 1.0;
    int fade_ = 0, fadeLength_ = 1;
    std::atomic<float> shownHeard_ { 0.0f }, shownTarget_ { 0.0f };
};

} // namespace gristo::sound
