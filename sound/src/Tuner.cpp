#include "gristo/sound/Tuner.h"

#include <algorithm>
#include <cmath>

namespace gristo::sound {

void Tuner::prepare(double sampleRate)
{
    sampleRate_ = static_cast<float>(sampleRate);
    line_.assign(kLine, 0.0f);
    slow_.assign(kSlow, 0.0f);
    divide_ = std::max(1, static_cast<int>(std::lround(sampleRate / 12000.0)));
    smoothCoef_ = 1.0f - std::exp(-6.2831853f * 2500.0f / sampleRate_);
    reset();
}

void Tuner::reset()
{
    std::fill(line_.begin(), line_.end(), 0.0f);
    std::fill(slow_.begin(), slow_.end(), 0.0f);
    smooth_.fill(0.0f);
    trusted_ = 0.0f;
    count_ = 0;
    write_ = slowWrite_ = divideCount_ = hopCount_ = silentHops_ = fade_ = 0;
    wanted_ = shift_ = wet_ = 0.0f;
    ratio_ = 1.0;
    period_ = kTypicalPeriod;
    delay_ = oldDelay_ = kLow + kTypicalPeriod;
    landed_ = -1;
}

float Tuner::read(double delay) const
{
    const int whole = static_cast<int>(delay);
    const float f = 1.0f - static_cast<float>(delay - whole); // from the older neighbour
    const float y0 = at(whole + 2), y1 = at(whole + 1), y2 = at(whole), y3 = at(whole - 1);
    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

float Tuner::findPeriod() const
{
    const float slowRate = sampleRate_ / static_cast<float>(divide_);
    const int shortest = std::max(2, static_cast<int>(slowRate / kHighestHz));
    const int longest = std::min(static_cast<int>(slowRate / kLowestHz), kSlow - kWindow - 2);
    auto x = [this](int back) { return slow_[static_cast<size_t>((slowWrite_ - 1 - back) & (kSlow - 1))]; };
    float energy = 0.0f;
    for (int i = 0; i < kWindow; ++i)
        energy += x(i) * x(i);
    if (energy < kWindow * 3.0e-6f) // about -55 dB
        return 0.0f;
    std::array<float, kSlow> normal; // the difference against its own average so far
    float sum = 0.0f;
    normal[0] = 1.0f;
    for (int lag = 1; lag <= longest + 1; ++lag)
    {
        float difference = 0.0f;
        for (int i = 0; i < kWindow; ++i)
        {
            const float d = x(i) - x(i + lag);
            difference += d * d;
        }
        sum += difference;
        normal[static_cast<size_t>(lag)] = sum > 0.0f ? difference * static_cast<float>(lag) / sum : 1.0f;
    }
    // The first clear dip, not the deepest: the deepest is often twice the period.
    int best = -1;
    for (int lag = shortest; lag <= longest; ++lag)
        if (normal[static_cast<size_t>(lag)] < 0.15f)
        {
            while (lag < longest && normal[static_cast<size_t>(lag + 1)] < normal[static_cast<size_t>(lag)])
                ++lag;
            best = lag;
            break;
        }
    if (best < 0)
        return 0.0f;
    // Then exactly, on the voice itself around that place.
    const int middle = best * divide_, reach = divide_ + 1;
    const int window = std::min(1024, kLine - middle - reach - 4);
    std::array<float, 40> d {};
    const int count = std::min(2 * reach + 1, static_cast<int>(d.size()));
    int least = 0;
    for (int k = 0; k < count; ++k)
    {
        const int lag = middle - reach + k;
        for (int i = 1; i <= window; ++i)
        {
            const float e = at(i) - at(i + lag);
            d[static_cast<size_t>(k)] += e * e;
        }
        if (d[static_cast<size_t>(k)] < d[static_cast<size_t>(least)])
            least = k;
    }
    float exact = static_cast<float>(middle - reach + least);
    if (least > 0 && least < count - 1)
    {
        const float a = d[static_cast<size_t>(least - 1)], b = d[static_cast<size_t>(least)], c = d[static_cast<size_t>(least + 1)];
        if (const float curve = a - 2.0f * b + c; curve > 0.0f)
            exact += 0.5f * (a - c) / curve;
    }
    return exact;
}

void Tuner::listen()
{
    const float found = findPeriod();
    if (found <= 0.0f)
    {
        // Breath and consonants pass as they are; the note is forgotten after a while.
        wanted_ = 0.0f;
        if (++silentHops_ > 40)
        {
            landed_ = -1;
            trusted_ = 0.0f;
            shownHeard_.store(0.0f, std::memory_order_relaxed);
            shownTarget_.store(0.0f, std::memory_order_relaxed);
        }
        return;
    }
    silentHops_ = 0;
    // A sudden leap must be heard twice: one stray octave changes nothing.
    const bool leap = trusted_ > 0.0f && (found > 1.25f * trusted_ || found < 0.8f * trusted_);
    trusted_ = found;
    if (leap)
        return;
    period_ = found;
    const float sung = 69.0f + 12.0f * std::log2(sampleRate_ / period_ / 440.0f);

    int to = -1;
    float nearest = 100.0f;
    const int around = static_cast<int>(std::lround(sung));
    for (int note = around - 6; note <= around + 6; ++note)
    {
        const int bit = 1 << (((note % 12) + 12) % 12);
        if ((params_.notes & bit) == 0)
            continue;
        // The chord's notes reach a little further, and the note it is on holds on, so a
        // voice between two notes doesn't flutter.
        const float distance = std::abs(sung - static_cast<float>(note)) - ((params_.strong & bit) != 0 ? 0.35f : 0.0f) - (note == landed_ ? 0.2f : 0.0f);
        if (distance < nearest)
        {
            nearest = distance;
            to = note;
        }
    }
    landed_ = to;
    wanted_ = to >= 0 ? std::clamp(static_cast<float>(to) - sung, -6.0f, 6.0f) * std::clamp(params_.amount, 0.0f, 1.0f) : 0.0f;
    shownHeard_.store(sung, std::memory_order_relaxed);
    shownTarget_.store(static_cast<float>(std::max(to, 0)), std::memory_order_relaxed);
}

void Tuner::process(float* mono, int n)
{
    if (line_.empty())
        return;
    const bool active = params_.amount > 0.0f;
    const float seconds = 0.001f + 0.4f * params_.slowness * params_.slowness;
    const float glide = 1.0f - std::exp(-1.0f / (seconds * sampleRate_));
    const float wetStep = 1.0f / (0.02f * sampleRate_);
    for (int i = 0; i < n; ++i)
    {
        const float in = mono[i];
        line_[static_cast<size_t>(write_)] = in;
        write_ = (write_ + 1) & (kLine - 1);
        if (!active && wet_ <= 0.0f)
            continue;
        float low = in;
        for (auto& s : smooth_)
            low = s += (low - s) * smoothCoef_;
        if (++divideCount_ >= divide_)
        {
            divideCount_ = 0;
            slow_[static_cast<size_t>(slowWrite_)] = low;
            slowWrite_ = (slowWrite_ + 1) & (kSlow - 1);
            if (++hopCount_ >= 32)
            {
                hopCount_ = 0;
                listen();
            }
        }
        shift_ += (wanted_ - shift_) * glide;
        if ((++count_ & 15) == 0)
            ratio_ = std::exp2(static_cast<double>(shift_) / 12.0);
        delay_ += 1.0 - ratio_;
        oldDelay_ += 1.0 - ratio_;
        if (fade_ <= 0)
        {
            // Out of room: over to the same place one period along.
            const double step = delay_ < kLow ? period_ : delay_ > kLow + 1.6 * period_ ? -period_ : 0.0;
            if (step != 0.0)
            {
                oldDelay_ = delay_;
                delay_ += step;
                fadeLength_ = fade_ = std::clamp(static_cast<int>(period_), 48, 240);
            }
        }
        float tuned = read(delay_);
        if (fade_ > 0)
        {
            const float old = static_cast<float>(fade_) / static_cast<float>(fadeLength_);
            tuned += (read(std::max(oldDelay_, 2.0)) - tuned) * old;
            --fade_;
        }
        wet_ = std::clamp(wet_ + (active ? wetStep : -wetStep), 0.0f, 1.0f);
        mono[i] = in + (tuned - in) * wet_;
    }
}

} // namespace gristo::sound
