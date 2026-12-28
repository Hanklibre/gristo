#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

// What comes in from outside (the Digitone over USB, a mic): its level, a way to hear it,
// a short take to check it by ear, and the delay from Gristo's output back to its input.
// The looper will need that delay: a loop recorded against what you heard lands late by
// exactly as much, and has to be moved back.
namespace gristo::sound {

class LiveInput
{
public:
    static constexpr double kTakeSeconds = 5.0;
    static constexpr double kEchoSeconds = 1.0; // the longest round trip looked for
    static constexpr int kBurst = 2048;         // samples of the test burst

    enum class Job { Idle = 0, Echo, Record, Play };

    struct Echo
    {
        bool found = false;
        int samples = 0;
        float match = 0.0f; // 0..1, how much of what came back is the burst
    };

    // While the audio is stopped. Off: takes no memory and does nothing.
    void prepare(double sampleRate, int maxBlock, bool on)
    {
        sampleRate_ = sampleRate;
        on_ = on;
        job_.store(static_cast<int>(Job::Idle));
        asked_.store(static_cast<int>(Job::Idle));
        echoReady_.store(false);
        takeLength_.store(0);
        at_ = 0;
        gain_ = 0.0f;
        loudSamples_ = 0;
        takeL_.assign(on ? static_cast<size_t>(kTakeSeconds * sampleRate) : 0, 0.0f);
        takeR_ = takeL_;
        echoL_.assign(on ? static_cast<size_t>(kEchoSeconds * sampleRate) + kBurst : 0, 0.0f);
        echoR_ = echoL_;
        keptL_.assign(on ? static_cast<size_t>(maxBlock) : 0, 0.0f);
        keptR_ = keptL_;
        burst_.resize(on ? kBurst : 0);
        // Noise, the same every time: nothing in the music looks like it, so it is found
        // even under a playing pattern.
        std::uint32_t x = 0x9e3779b9u;
        for (size_t i = 0; i < burst_.size(); ++i)
        {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            const float edge = std::min(1.0f, static_cast<float>(std::min(i, burst_.size() - 1 - i)) / 64.0f);
            burst_[i] = (static_cast<float>(x) / 2147483648.0f - 1.0f) * 0.25f * edge;
        }
    }

    // --- Audio thread, once per block each: first what came in, then onto the output.
    void capture(const float* left, const float* right, int n)
    {
        if (!on_)
            return;
        blocks_.fetch_add(1, std::memory_order_relaxed);
        if (const auto asked = asked_.exchange(static_cast<int>(Job::Idle)); asked != static_cast<int>(Job::Idle))
        {
            at_ = 0;
            job_.store(asked);
        }
        float peakL = 0.0f, peakR = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            peakL = std::max(peakL, std::abs(left[i]));
            peakR = std::max(peakR, std::abs(right[i]));
        }
        raise(peakL_, peakL);
        raise(peakR_, peakR);
        // Feedback guard: hearing the input through speakers next to a mic can howl.
        loudSamples_ = std::max(peakL, peakR) > 0.7f ? loudSamples_ + n : 0;
        if (loudSamples_ > static_cast<int>(0.3 * sampleRate_) && monitor_.exchange(false))
            guarded_.store(true);

        const auto job = static_cast<Job>(job_.load(std::memory_order_relaxed));
        if (job == Job::Echo || job == Job::Record)
        {
            auto& toL = job == Job::Echo ? echoL_ : takeL_;
            auto& toR = job == Job::Echo ? echoR_ : takeR_;
            const int room = std::min(n, static_cast<int>(toL.size()) - at_);
            std::copy(left, left + room, toL.begin() + at_);
            std::copy(right, right + room, toR.begin() + at_);
        }
        // The host's buffer is cleared for the output next: keep what the monitor needs.
        const int kept = std::min(n, static_cast<int>(keptL_.size()));
        std::copy(left, left + kept, keptL_.begin());
        std::copy(right, right + kept, keptR_.begin());
    }

    void render(float* left, float* right, int n) // adds to the output
    {
        if (!on_)
            return;
        const float target = monitor_.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        const float step = 1.0f / static_cast<float>(0.01 * sampleRate_);
        for (int i = 0; i < std::min(n, static_cast<int>(keptL_.size())); ++i)
        {
            gain_ += std::clamp(target - gain_, -step, step);
            left[i] += keptL_[static_cast<size_t>(i)] * gain_;
            right[i] += keptR_[static_cast<size_t>(i)] * gain_;
        }
        switch (static_cast<Job>(job_.load(std::memory_order_relaxed)))
        {
            case Job::Idle: break;
            case Job::Echo:
                for (int i = 0; i < n && at_ + i < kBurst; ++i)
                {
                    left[i] += burst_[static_cast<size_t>(at_ + i)];
                    right[i] += burst_[static_cast<size_t>(at_ + i)];
                }
                if ((at_ += n) >= static_cast<int>(echoL_.size()))
                {
                    job_.store(static_cast<int>(Job::Idle));
                    echoReady_.store(true, std::memory_order_release);
                }
                break;
            case Job::Record:
                at_ = std::min(at_ + n, static_cast<int>(takeL_.size()));
                takeLength_.store(at_);
                if (at_ >= static_cast<int>(takeL_.size()))
                    job_.store(static_cast<int>(Job::Idle));
                break;
            case Job::Play:
            {
                const int room = std::min(n, takeLength_.load(std::memory_order_relaxed) - at_);
                for (int i = 0; i < room; ++i)
                {
                    left[i] += takeL_[static_cast<size_t>(at_ + i)];
                    right[i] += takeR_[static_cast<size_t>(at_ + i)];
                }
                if ((at_ += n) >= takeLength_.load(std::memory_order_relaxed))
                    job_.store(static_cast<int>(Job::Idle));
                break;
            }
        }
    }

    // --- Any thread.
    void start(Job job)
    {
        if (job == Job::Echo)
            echoReady_.store(false);
        asked_.store(static_cast<int>(job));
    }
    Job job() const
    {
        const int asked = asked_.load();
        return static_cast<Job>(asked != 0 ? asked : job_.load());
    }
    void setMonitor(bool on) { monitor_.store(on); }
    bool monitor() const { return monitor_.load(); }
    bool takeGuarded() { return guarded_.exchange(false); } // the guard switched the monitor off
    bool hasTake() const { return takeLength_.load() > 0; }
    std::uint32_t blocks() const { return blocks_.load(std::memory_order_relaxed); }
    float takePeak(int channel) { return (channel == 0 ? peakL_ : peakR_).exchange(0.0f); }

    // Message thread, once a burst has gone out and its second has passed: where in the
    // second it came back, on whichever side it is clearer.
    bool echoReady() const { return echoReady_.load(std::memory_order_acquire); }
    Echo readEcho()
    {
        echoReady_.store(false);
        const Echo l = find(echoL_), r = find(echoR_);
        return l.match >= r.match ? l : r;
    }

private:
    static void raise(std::atomic<float>& peak, float to)
    {
        if (to > peak.load(std::memory_order_relaxed))
            peak.store(to, std::memory_order_relaxed);
    }

    Echo find(const std::vector<float>& heard) const
    {
        Echo best;
        if (heard.size() <= burst_.size() || burst_.empty())
            return best;
        double burstEnergy = 0.0, energy = 0.0;
        for (size_t i = 0; i < burst_.size(); ++i)
        {
            burstEnergy += static_cast<double>(burst_[i]) * burst_[i];
            energy += static_cast<double>(heard[i]) * heard[i];
        }
        for (size_t lag = 0; lag + burst_.size() < heard.size(); ++lag)
        {
            float dot = 0.0f;
            for (size_t i = 0; i < burst_.size(); ++i)
                dot += burst_[i] * heard[lag + i];
            const double match = energy > 1.0e-9 ? std::abs(dot) / std::sqrt(burstEnergy * energy) : 0.0;
            if (match > best.match)
            {
                best.match = static_cast<float>(match);
                best.samples = static_cast<int>(lag);
            }
            energy += static_cast<double>(heard[lag + burst_.size()]) * heard[lag + burst_.size()] - static_cast<double>(heard[lag]) * heard[lag];
        }
        best.found = best.match > 0.2f; // chance reaches about 0.1 over a second
        return best;
    }

    double sampleRate_ = 48000.0;
    bool on_ = false;
    std::vector<float> takeL_, takeR_, echoL_, echoR_, keptL_, keptR_, burst_;
    std::atomic<int> job_ { 0 }, asked_ { 0 }, takeLength_ { 0 };
    std::atomic<bool> echoReady_ { false }, monitor_ { false }, guarded_ { false };
    std::atomic<float> peakL_ { 0.0f }, peakR_ { 0.0f };
    std::atomic<std::uint32_t> blocks_ { 0 };
    int at_ = 0, loudSamples_ = 0;
    float gain_ = 0.0f;
};

} // namespace gristo::sound
