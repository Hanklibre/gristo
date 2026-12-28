// The Digitone edition's audio input: the Digitone over USB (its mix, or a mic through its
// inputs), for the loops. This panel switches it on and tests the connection.
//
// The same audio stream that carries the input also times the sequencer, and some Android
// devices can't run USB audio both ways at once. So the input is off whenever the app
// starts, and switches itself off again if the audio doesn't come up with it.

#include "EditorLayout.h"

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include <array>

namespace {

using gristo::sound::LiveInput;

class AudioInPanel : public juce::Component, private juce::Timer
{
public:
    AudioInPanel(GristoProcessor& processor, juce::AudioDeviceManager* manager, std::function<void()> onDevices)
        : processor_(processor), manager_(manager), onDevices_(std::move(onDevices))
    {
        for (auto* b : { &on_, &hear_, &record_, &play_, &measure_, &report_ })
            addAndMakeVisible(*b);
        for (auto* b : { &on_, &hear_ })
            b->setColour(juce::TextButton::buttonOnColourId, colours::accent);
        on_.onClick = [this] { on() ? switchOff({}) : askThenSwitchOn(); };
        hear_.onClick = [this] { hear(!heard()); }; // the Loops page's Live level, from here
        record_.onClick = [this] { say("Recording 5 seconds: play something."); input().start(LiveInput::Job::Record); };
        play_.onClick = [this] { say("Playing the take. Listen for clicks and gaps."); input().start(LiveInput::Job::Play); };
        measure_.onClick = [this] {
            echoes_.clear();
            measuring_ = true;
            hear(false); // it would send the burst round again
            say("Measuring: three short bursts of noise...");
            input().start(LiveInput::Job::Echo);
        };
        report_.onClick = [this] {
            juce::SystemClipboard::copyTextToClipboard(report());
            say("Copied. Paste it into the chat.");
        };
        for (auto* l : { &status_, &result_ })
        {
            l->setFont(juce::FontOptions(14.0f));
            l->setJustificationType(juce::Justification::topLeft);
            l->setMinimumHorizontalScale(0.8f);
            addAndMakeVisible(*l);
        }
        status_.setColour(juce::Label::textColourId, colours::dim);
        result_.setColour(juce::Label::textColourId, colours::text);
        steps_.setMultiLine(true);
        steps_.setReadOnly(true);
        steps_.setText(
            "Before you start, on the Digitone:\n"
            "SETTINGS > SYSTEM > USB CONFIG: USB AUDIO/MIDI.\n"
            "SETTINGS > AUDIO ROUTING: USB IN: MAIN. USB OUT: MAIN. INT TO MAIN: ON (on AUTO it goes quiet "
            "while USB audio runs).\n\n"
            "1. Switch Audio input on. Pick the Digitone as input and output on the left.\n"
            "2. Play a pattern. The meters should move, and the Digitone should keep time.\n"
            "3. Record 5 s, then Play take: it comes out of the Digitone. No clicks or gaps?\n"
            "4. Measure delay. \"Not found\" here is good news: it means the Digitone doesn't send Gristo's own "
            "sound back, so loops won't record themselves.\n"
            "5. If it wasn't found: a cable from OUTPUT L to INPUT L, USB OUT: EXT, INPUT level up, and Measure "
            "again. Turn the speakers down first.\n"
            "6. The mic, through a preamp into INPUT L, with USB OUT: EXT. Aim for peaks around -12 dB. "
            "Hear it plays it back through Gristo, delay and all.\n"
            "7. Copy report.",
            false);
        steps_.setColour(juce::TextEditor::backgroundColourId, colours::panel);
        steps_.setColour(juce::TextEditor::textColourId, colours::text);
        steps_.setColour(juce::TextEditor::outlineColourId, colours::outline);
        steps_.setFont(juce::FontOptions(14.0f));
        addAndMakeVisible(steps_);
        openedAt_ = juce::Time::getMillisecondCounter();
        timerCallback();
        startTimerHz(20);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto row = [&r](std::initializer_list<juce::Component*> parts) {
            auto line = r.removeFromTop(40);
            const int w = line.getWidth() / static_cast<int>(parts.size());
            for (auto* c : parts)
                c->setBounds(line.removeFromLeft(w).reduced(3, 2));
            r.removeFromTop(4);
        };
        row({ &on_, &hear_ });
        status_.setBounds(r.removeFromTop(60));
        meters_ = r.removeFromTop(48).reduced(3, 2);
        r.removeFromTop(4);
        row({ &record_, &play_, &measure_, &report_ });
        result_.setBounds(r.removeFromTop(44));
        steps_.setBounds(r.withTrimmedTop(4));
    }

    void paint(juce::Graphics& g) override
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            auto line = meters_.withHeight(20).translated(0, ch * 24);
            const float db = juce::Decibels::gainToDecibels(shown_[static_cast<size_t>(ch)], -72.0f);
            const float held = juce::Decibels::gainToDecibels(held_[static_cast<size_t>(ch)], -72.0f);
            g.setColour(colours::dim);
            g.setFont(juce::FontOptions(13.0f));
            g.drawText(ch == 0 ? "L" : "R", line.removeFromLeft(18), juce::Justification::centredLeft);
            g.drawText(! on() ? "" : held <= -72.0f ? "silent" : juce::String(juce::roundToInt(held)) + " dB", line.removeFromRight(58), juce::Justification::centredRight);
            const auto bar = line.toFloat().reduced(2.0f, 3.0f);
            auto x = [&bar](float level) { return bar.getWidth() * juce::jlimit(0.0f, 1.0f, (level + 60.0f) / 60.0f); };
            g.setColour(colours::panel);
            g.fillRoundedRectangle(bar, 3.0f);
            g.setColour(db > -1.0f ? juce::Colours::red : colours::accent);
            g.fillRoundedRectangle(bar.withWidth(x(db)), 3.0f);
            g.setColour(colours::text);
            if (held > -60.0f)
                g.fillRect(bar.withX(bar.getX() + x(held) - 1.0f).withWidth(2.0f));
        }
    }

private:
    LiveInput& input() { return processor_.liveInput; }
    bool on() const { return processor_.getMainBusNumInputChannels() > 0; }
    void set(const juce::String& id, float value)
    {
        if (auto* param = processor_.state.getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(value));
    }
    bool heard() const { return processor_.state.getRawParameterValue(p::loopLiveLevel)->load() > 0.0f; }
    void hear(bool on) { set(p::loopLiveLevel, on ? 0.8f : 0.0f); }
    void say(const juce::String& text) { result_.setText(text, juce::dontSendNotification); }

    void askThenSwitchOn()
    {
        using Permissions = juce::RuntimePermissions;
        if (!Permissions::isRequired(Permissions::recordAudio) || Permissions::isGranted(Permissions::recordAudio))
            return switchOn();
        juce::Component::SafePointer<AudioInPanel> safe(this);
        Permissions::request(Permissions::recordAudio, [safe](bool granted) {
            if (safe == nullptr)
                return;
            if (granted)
                safe->switchOn();
            else
                safe->say("Android needs the microphone permission for any audio input, the Digitone's included. "
                          "Allow it in the tablet's settings for Gristo DN.");
        });
    }

    void switchOn()
    {
        const auto error = reopen(true);
        if (error.isNotEmpty())
            switchOff("The audio didn't open with the input on (" + error + "). It is off again; the sequencer goes on.");
        else
        {
            processor_.useLoops(); // they listen from now on
            // Until it is measured: what the device says it takes, out and back.
            if (auto* device = manager_->getCurrentAudioDevice(); device != nullptr && processor_.state.getRawParameterValue(p::loopLate)->load() <= 0.0f)
                set(p::loopLate, static_cast<float>(1000.0 * (device->getInputLatencyInSamples() + device->getOutputLatencyInSamples())
                                                    / std::max(1.0, device->getCurrentSampleRate())));
            say("On. Pick where it comes from on the left. The loops are on the Loops page.");
        }
    }

    void switchOff(const juce::String& why)
    {
        hear(false);
        measuring_ = false;
        const auto error = reopen(false);
        say(error.isNotEmpty() ? "The audio output didn't open: " + error : why);
    }

    // The player reads the processor's channels when it is given the processor, so it is
    // taken out while they change.
    juce::String reopen(bool withInput)
    {
        auto* holder = juce::StandalonePluginHolder::getInstance();
        if (holder == nullptr || manager_ == nullptr)
            return "no audio device here";
        holder->stopPlaying();
        auto layout = processor_.getBusesLayout();
        layout.inputBuses.getReference(0) = withInput ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
        processor_.setBusesLayout(layout);

        auto setup = manager_->getAudioDeviceSetup();
        setup.useDefaultInputChannels = true;
        if (!withInput)
            setup.inputDeviceName.clear();
        else if (auto* type = manager_->getCurrentDeviceTypeObject())
        {
            type->scanForDevices();
            const auto digitone = [](const juce::StringArray& names) {
                for (const auto& n : names)
                    if (n.containsIgnoreCase("digitone") || n.containsIgnoreCase("elektron"))
                        return n;
                return juce::String();
            };
            const auto from = digitone(type->getDeviceNames(true)), to = digitone(type->getDeviceNames(false));
            if (from.isNotEmpty())
            {
                setup.inputDeviceName = from;
                setup.sampleRate = 48000.0; // the only rate it runs at
            }
            if (to.isNotEmpty())
                setup.outputDeviceName = to;
        }
        const auto error = manager_->initialise(withInput ? 2 : 0, 2, nullptr, true, {}, &setup);
        // The app's own guard against feedback mutes every input: here nothing is heard
        // until Hear it is on.
        holder->getMuteInputValue().setValue(!withInput);
        holder->startPlaying();
        openedAt_ = juce::Time::getMillisecondCounter();
        lastBlocks_ = input().blocks();
        if (onDevices_)
            onDevices_();
        return error;
    }

    void timerCallback() override
    {
        const bool active = on();
        const auto now = juce::Time::getMillisecondCounter();
        for (int ch = 0; ch < 2; ++ch)
        {
            const float peak = input().takePeak(ch);
            auto& shown = shown_[static_cast<size_t>(ch)];
            auto& held = held_[static_cast<size_t>(ch)];
            shown = active ? std::max(peak, shown * 0.8f) : 0.0f;
            if (!active || peak >= held || now - heldAt_[static_cast<size_t>(ch)] > 2000)
            {
                held = active ? peak : 0.0f;
                heldAt_[static_cast<size_t>(ch)] = now;
            }
            loudest_ = std::max(loudest_, peak);
        }
        // Two seconds without audio while it should run: the input stopped the stream.
        if (active)
        {
            if (const auto blocks = input().blocks(); blocks != lastBlocks_)
            {
                lastBlocks_ = blocks;
                openedAt_ = now;
            }
            else if (now - openedAt_ > 2000)
                switchOff("The audio stopped with the input on, so it is off again and the sequencer goes on. This pair of devices may not "
                          "run both ways: try another input or output on the left.");
        }
        if (processor_.liveGuarded.exchange(false))
            say("Hear it switched itself off: the input was very loud, most likely feedback.");
        if (measuring_ && input().echoReady())
        {
            echoes_.push_back(input().readEcho());
            if (echoes_.size() < 3)
                input().start(LiveInput::Job::Echo);
            else
            {
                measuring_ = false;
                say(delayText() + keepDelay());
            }
        }
        const bool idle = active && !measuring_ && input().job() == LiveInput::Job::Idle;
        on_.setButtonText(active ? "Audio input: on" : "Audio input: off");
        on_.setToggleState(active, juce::dontSendNotification);
        hear_.setToggleState(active && heard(), juce::dontSendNotification);
        hear_.setEnabled(active);
        record_.setEnabled(idle);
        measure_.setEnabled(idle);
        play_.setEnabled(idle && input().hasTake());
        status_.setText(deviceText(), juce::dontSendNotification);
        repaint(meters_);
    }

    juce::String deviceText() const
    {
        auto* device = manager_ != nullptr ? manager_->getCurrentAudioDevice() : nullptr;
        if (device == nullptr)
            return "No audio device is open.";
        const auto setup = manager_->getAudioDeviceSetup();
        juce::String text;
        text << "In: " << (on() ? setup.inputDeviceName : juce::String("off")) << "\nOut: " << setup.outputDeviceName << "\n"
             << juce::String(device->getCurrentSampleRate() / 1000.0, 1) << " kHz, blocks of " << device->getCurrentBufferSizeSamples();
        if (const int gaps = device->getXRunCount(); gaps >= 0)
            text << ", " << gaps << " dropouts";
        return text;
    }

    // The loops are moved back by the delay, once two of the three bursts agree on it.
    juce::String keepDelay()
    {
        auto* device = manager_ != nullptr ? manager_->getCurrentAudioDevice() : nullptr;
        if (device == nullptr)
            return {};
        for (size_t a = 0; a < echoes_.size(); ++a)
            for (size_t b = a + 1; b < echoes_.size(); ++b)
                if (echoes_[a].found && echoes_[b].found && std::abs(echoes_[a].samples - echoes_[b].samples) <= 48)
                {
                    set(p::loopLate, static_cast<float>(1000.0 * echoes_[a].samples / device->getCurrentSampleRate()));
                    return ". The loops now make up for it.";
                }
        return {};
    }

    juce::String delayText() const
    {
        auto* device = manager_ != nullptr ? manager_->getCurrentAudioDevice() : nullptr;
        const double rate = device != nullptr ? device->getCurrentSampleRate() : 48000.0;
        if (echoes_.empty())
            return "Delay: not measured";
        juce::StringArray each;
        int lo = 1 << 30, hi = 0, found = 0;
        for (const auto& e : echoes_)
        {
            each.add(e.found ? juce::String(1000.0 * e.samples / rate, 1) + " ms" : juce::String("not found"));
            if (e.found)
            {
                ++found;
                lo = std::min(lo, e.samples);
                hi = std::max(hi, e.samples);
            }
        }
        if (found == 0)
            return "Delay: not found. Gristo's own sound doesn't come back this way (within a second).";
        return "Delay out and back: " + each.joinIntoString(", ")
               + (found < 3 ? "  (weak: turn it up)" : hi - lo <= 48 ? "  (steady)" : "  (it varies)");
    }

    juce::String report() const
    {
        auto* device = manager_ != nullptr ? manager_->getCurrentAudioDevice() : nullptr;
        juce::String text;
        text << "Gristo DN audio input report\n" << juce::SystemStats::getOperatingSystemName() << ", " << juce::SystemStats::getDeviceDescription() << "\n"
             << deviceText() << "\n";
        if (device != nullptr)
        {
            text << "Latency reported: in " << device->getInputLatencyInSamples() << ", out " << device->getOutputLatencyInSamples() << " samples\n";
            if (auto* type = manager_->getCurrentDeviceTypeObject())
                text << "Inputs: " << type->getDeviceNames(true).joinIntoString(" | ") << "\nOutputs: " << type->getDeviceNames(false).joinIntoString(" | ") << "\n";
        }
        text << "Loudest input: " << juce::String(juce::Decibels::gainToDecibels(loudest_, -100.0f), 1) << " dB\n" << delayText() << "\n";
        for (const auto& e : echoes_)
            text << "  " << e.samples << " samples, match " << juce::String(e.match, 2) << "\n";
        return text + "Last message: " + result_.getText() + "\n";
    }

    GristoProcessor& processor_;
    juce::AudioDeviceManager* manager_;
    std::function<void()> onDevices_;
    juce::TextButton on_, hear_ { "Hear it" }, record_ { "Record 5 s" }, play_ { "Play take" }, measure_ { "Measure delay" }, report_ { "Copy report" };
    juce::Label status_, result_;
    juce::TextEditor steps_;
    juce::Rectangle<int> meters_;
    std::array<float, 2> shown_ {}, held_ {};
    std::array<juce::uint32, 2> heldAt_ {};
    float loudest_ = 0.0f;
    std::vector<LiveInput::Echo> echoes_;
    bool measuring_ = false;
    juce::uint32 openedAt_ = 0;
    std::uint32_t lastBlocks_ = 0;
};

} // namespace

std::unique_ptr<juce::Component> makeAudioInPanel(GristoProcessor& processor, juce::AudioDeviceManager* manager, std::function<void()> onDevices)
{
    return std::make_unique<AudioInPanel>(processor, manager, std::move(onDevices));
}
