#include "TestFramework.h"

#include "gristo/sound/LiveInput.h"

#include <cmath>
#include <vector>

using namespace gristo::sound;

namespace {

// Runs a LiveInput whose output comes back into its input after `delay` samples, with
// music playing over it.
struct Loopback
{
    LiveInput input;
    std::vector<float> wire;
    size_t at = 0;
    float back = 0.5f, music = 0.0f;
    double phase = 0.0;
    float outPeak = 0.0f;

    explicit Loopback(int delay) : wire(static_cast<size_t>(delay), 0.0f) { input.prepare(48000.0, 256, true); }
    void run(int blocks, int size = 192)
    {
        std::vector<float> l(static_cast<size_t>(size)), r(static_cast<size_t>(size));
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < size; ++i)
            {
                phase += 0.031;
                const float tune = music * static_cast<float>(std::sin(phase) + 0.5 * std::sin(phase * 3.01));
                l[static_cast<size_t>(i)] = tune + back * wire[(at + static_cast<size_t>(i)) % wire.size()];
                r[static_cast<size_t>(i)] = tune;
            }
            input.capture(l.data(), r.data(), size);
            std::fill(l.begin(), l.end(), 0.0f);
            std::fill(r.begin(), r.end(), 0.0f);
            input.render(l.data(), r.data(), size);
            for (int i = 0; i < size; ++i)
            {
                outPeak = std::max(outPeak, std::abs(l[static_cast<size_t>(i)]));
                wire[at] = l[static_cast<size_t>(i)];
                at = (at + 1) % wire.size();
            }
        }
    }
};

} // namespace

TEST("live input: the round trip is measured to the sample, under music, and not made up")
{
    for (const int delay : { 640, 1537, 9001 })
        for (const float music : { 0.0f, 0.3f })
        {
            Loopback loop(delay);
            loop.music = music;
            loop.run(20);
            loop.input.start(LiveInput::Job::Echo);
            loop.run(300);
            CHECK(loop.input.echoReady());
            const auto echo = loop.input.readEcho();
            CHECK_MSG(echo.found && echo.samples == delay, "delay " << delay << " music " << music << ": " << echo.samples << ", match " << echo.match);
        }
    // Nothing comes back: says so, with music or in silence.
    for (const float music : { 0.0f, 0.3f })
    {
        Loopback loop(640);
        loop.back = 0.0f;
        loop.music = music;
        loop.input.start(LiveInput::Job::Echo);
        loop.run(300);
        CHECK(loop.input.echoReady());
        CHECK(!loop.input.readEcho().found);
    }
}

TEST("live input: silent unless asked; the monitor lets go when it howls; a take plays back")
{
    Loopback loop(640);
    loop.back = 0.0f;
    loop.music = 0.2f;
    loop.run(50);
    CHECK(loop.outPeak == 0.0f);
    CHECK(loop.input.takePeak(0) > 0.1f);
    loop.input.start(LiveInput::Job::Record);
    loop.run(1300);
    CHECK(loop.input.job() == LiveInput::Job::Idle && loop.input.hasTake());
    CHECK(loop.outPeak == 0.0f);
    loop.input.start(LiveInput::Job::Play);
    loop.run(1300);
    CHECK(loop.outPeak > 0.1f && loop.input.job() == LiveInput::Job::Idle);

    loop.music = 0.0f;
    loop.input.setMonitor(true);
    loop.music = 0.8f;
    loop.run(200);
    CHECK(!loop.input.monitor() && loop.input.takeGuarded());
}
