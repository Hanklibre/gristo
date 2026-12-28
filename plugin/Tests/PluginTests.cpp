// Headless tests of the plugin: parameters, presets, state and the audio / MIDI it
// produces. Runs without a display.

#include "TestFramework.h"

#include <set>

#include "DigitoneMidi.h"
#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace p = gristo::params;

namespace {

void setParam(GristoProcessor& proc, const juce::String& id, float value)
{
    auto* param = proc.state.getParameter(id);
    if (param == nullptr)
    {
        CHECK_MSG(false, "no parameter " << id.toStdString());
        return;
    }
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

float getParam(GristoProcessor& proc, const juce::String& id) { return proc.state.getRawParameterValue(id)->load(); }

struct Run
{
    int nonFinite = 0;
    float peak = 0.0f;
    std::array<int, 17> noteOns {}; // by MIDI channel
    int unpaired = 0;
    std::map<std::pair<int, int>, int> sounding; // carried into the next run
};

// Plays `blocks` blocks from the internal clock and collects what comes out.
Run play(GristoProcessor& proc, int blocks, int blockSize = 256, const Run* previous = nullptr)
{
    Run run;
    juce::AudioBuffer<float> buffer(2, blockSize);
    auto& sounding = run.sounding;
    if (previous != nullptr)
        sounding = previous->sounding;
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer midi;
        proc.processBlock(buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
            {
                const float s = buffer.getSample(ch, i);
                run.nonFinite += std::isfinite(s) ? 0 : 1;
                run.peak = std::max(run.peak, std::abs(s));
            }
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            int& n = sounding[{ m.getChannel(), m.getNoteNumber() }];
            if (m.isNoteOn())
            {
                ++run.noteOns[static_cast<size_t>(m.getChannel())];
                run.unpaired += n > 0 ? 1 : 0;
                n = 1;
            }
            else if (m.isNoteOff())
            {
                run.unpaired += n == 0 ? 1 : 0;
                n = 0;
            }
        }
    }
    return run;
}

std::unique_ptr<GristoProcessor> makeProcessor()
{
    auto proc = std::make_unique<GristoProcessor>();
    proc->prepareToPlay(48000.0, 256);
    setParam(*proc, p::freeRun, 1.0f);
    return proc;
}

void randomise(GristoProcessor& proc, juce::Random& random)
{
    for (auto* param : proc.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param)) // a value the parameter can really hold
            ranged->setValueNotifyingHost(ranged->convertTo0to1(ranged->convertFrom0to1(random.nextFloat())));
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        for (int k = 0; k < gristo::kMaxModPoints; ++k)
            p::lanePoint(proc.modPoints, lane, k).store(random.nextFloat());
}

} // namespace

TEST("plugin: plays out of the box, finite audio and paired notes")
{
    auto proc = makeProcessor();
    Run run = play(*proc, 800);
    CHECK(run.nonFinite == 0);
    CHECK(run.peak > 0.05f && run.peak <= 1.0f);
    CHECK(run.noteOns[10] > 8); // drums on channel 10
    CHECK(run.unpaired == 0);
}

TEST("plugin: every factory preset loads cleanly and plays")
{
    const auto& list = PresetManager::factoryPresets();
    CHECK(list.size() >= 22);
    for (int i = 0; i < static_cast<int>(list.size()); ++i)
    {
        auto proc = makeProcessor();
        for (const auto& [id, value] : list[static_cast<size_t>(i)].values)
        {
            auto* param = proc->state.getParameter(id);
            CHECK_MSG(param != nullptr, list[static_cast<size_t>(i)].name.toStdString() << ": no parameter " << id.toStdString());
            if (param != nullptr)
            {
                const auto range = proc->state.getParameterRange(id);
                CHECK_MSG(value >= range.start && value <= range.end, id.toStdString() << " out of range");
                CHECK_MSG(id == p::freeTempo || !PresetManager::isRoutingParameter(id), id.toStdString() << " is a routing parameter");
            }
        }
        proc->presets.loadFactory(i);
        CHECK(!proc->presets.isDirty());
        setParam(*proc, p::freeRun, 1.0f);
        Run run = play(*proc, 400);
        CHECK_MSG(run.nonFinite == 0 && run.peak > 0.02f, list[static_cast<size_t>(i)].name.toStdString() << " peak " << run.peak);
        CHECK_MSG(run.unpaired == 0, list[static_cast<size_t>(i)].name.toStdString() << ": " << run.unpaired << " unpaired notes");
    }
}

TEST("plugin: a snapshot restores every musical setting and leaves routing alone")
{
    auto proc = makeProcessor();
    juce::Random random(42);
    randomise(*proc, random);
    const Snapshot before = proc->presets.captureSnapshot();
    const float channel = getParam(*proc, p::laneId(p::arpChannel, 1));
    proc->presets.loadInit();
    CHECK(proc->presets.captureSnapshot() != before);
    CHECK(std::abs(getParam(*proc, p::laneId(p::arpChannel, 1)) - channel) < 0.01f); // presets don't touch routing
    proc->presets.applySnapshot(before);
    const Snapshot after = proc->presets.captureSnapshot();
    CHECK(after.values.size() == before.values.size());
    int differ = 0;
    for (size_t i = 0; i < before.values.size(); ++i)
        differ += std::abs(before.values[i] - after.values[i]) > 1.0e-6f ? 1 : 0;
    CHECK_MSG(differ == 0, differ << " values differ");
    CHECK(after.lanePoints == before.lanePoints);
}

TEST("plugin: preset files and host state round-trip; older formats are refused")
{
    auto proc = makeProcessor();
    juce::Random random(7);
    randomise(*proc, random);
    const Snapshot saved = proc->presets.captureSnapshot();
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("gristo_test_preset.gristo");
    CHECK(proc->presets.saveFile(file, "Round trip"));
    proc->presets.loadInit();
    CHECK(proc->presets.loadFile(file));
    {
        const Snapshot loaded = proc->presets.captureSnapshot();
        int differ = 0;
        for (size_t i = 0; i < saved.values.size(); ++i)
            differ += std::abs(saved.values[i] - loaded.values[i]) > 1.0e-4f ? 1 : 0;
        CHECK_MSG(differ == 0, differ << " values differ after a preset round trip");
    }
    file.replaceWithText("<GristoPreset version=\"1\" name=\"Old\"><PARAM id=\"mapX\" value=\"0.1\"/></GristoPreset>");
    CHECK(!proc->presets.loadFile(file));
    file.deleteFile();

    juce::MemoryBlock state;
    proc->getStateInformation(state);
    GristoProcessor other;
    other.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    int differ = 0;
    for (int i = 0; i < proc->getParameters().size(); ++i)
        differ += std::abs(proc->getParameters()[i]->getValue() - other.getParameters()[i]->getValue()) > 1.0e-4f ? 1 : 0;
    CHECK_MSG(differ == 0, differ << " parameters differ after a state round trip");
}

TEST("plugin: mute and solo silence parts; changes are picked up while playing")
{
    auto proc = makeProcessor();
    setParam(*proc, p::laneId(p::arpOn, 0), 1.0f);
    setParam(*proc, p::laneId(p::arpMode, 0), 1.0f); // Generate
    Run open = play(*proc, 800);
    CHECK(open.noteOns[10] > 8 && open.noteOns[1] >= 3);

    for (int v = 0; v < gristo::kNumVoices; ++v)
        setParam(*proc, p::voiceId(p::partMute, v), 1.0f);
    const Run gap = play(*proc, 20, 256, &open); // notes already sounding end
    Run muted = play(*proc, 800, 256, &gap);
    CHECK(muted.noteOns[10] == 0);
    CHECK(muted.noteOns[1] >= 3); // the arp is still clocked by the muted kick
    CHECK(muted.unpaired == 0);

    for (int v = 0; v < gristo::kNumVoices; ++v)
        setParam(*proc, p::voiceId(p::partMute, v), 0.0f);
    setParam(*proc, p::voiceId(p::partSolo, gristo::Snare), 1.0f);
    const Run gap2 = play(*proc, 20, 256, &muted);
    Run solo = play(*proc, 800, 256, &gap2);
    CHECK(solo.unpaired == 0);
    CHECK(solo.noteOns[1] == 0);
    CHECK(solo.noteOns[10] > 0 && solo.noteOns[10] < open.noteOns[10]);
}

TEST("plugin: lanes on sound knobs stay finite at every block size")
{
    for (int blockSize : { 16, 256, 2048 })
    {
        auto proc = std::make_unique<GristoProcessor>();
        proc->prepareToPlay(48000.0, blockSize);
        setParam(*proc, p::freeRun, 1.0f);
        setParam(*proc, p::laneId(p::arpOn, 0), 1.0f);
        setParam(*proc, p::laneId(p::arpMode, 0), 1.0f);
        const int targets[] = { gristo::mod::synthTarget(0, gristo::mod::kSynthCutoff), gristo::mod::kitTarget(gristo::mod::kKitTune),
                                gristo::mod::kFxSizeTarget, gristo::mod::synthTarget(0, gristo::mod::kSynthLevel) };
        for (int slot = 0; slot < 4; ++slot)
        {
            setParam(*proc, p::slotId(p::modTarget, 0, slot), static_cast<float>(targets[slot]));
            setParam(*proc, p::slotId(p::modAmount, 0, slot), slot % 2 == 0 ? 1.0f : -1.0f);
        }
        Run run = play(*proc, 48000 * 4 / blockSize, blockSize);
        CHECK_MSG(run.nonFinite == 0 && run.peak > 0.02f && run.peak <= 1.0f, "block " << blockSize << " peak " << run.peak);
    }
}

TEST("plugin: MIDI export matches what plays live")
{
    auto proc = makeProcessor();
    setParam(*proc, p::laneId(p::arpOn, 0), 1.0f);
    setParam(*proc, p::laneId(p::arpMode, 0), 1.0f);
    setParam(*proc, p::chordOn, 1.0f);
    setParam(*proc, p::humanize, 0.5f);
    const double tempo = getParam(*proc, p::freeTempo);
    const int blocks = static_cast<int>(std::ceil(16.0 * 60.0 / tempo * 48000.0 / 256.0)); // four bars
    // Live: note-ons per channel and their times, from bar 1.
    std::vector<double> liveKick;
    std::array<int, 17> live {};
    {
        juce::AudioBuffer<float> buffer(2, 256);
        const int kickNote = static_cast<int>(getParam(*proc, p::voiceId(p::note, 0)));
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer midi;
            proc->processBlock(buffer, midi);
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();
                const double beats = (b * 256.0 + meta.samplePosition) * tempo / (60.0 * 48000.0);
                if (!m.isNoteOn() || beats >= 16.0)
                    continue;
                ++live[static_cast<size_t>(m.getChannel())];
                if (m.getChannel() == 10 && m.getNoteNumber() == kickNote)
                    liveKick.push_back(beats);
            }
        }
    }
    auto noteOns = [](const juce::MidiFile& file, int track, std::vector<double>* kickBeats = nullptr) {
        int n = 0;
        if (track < file.getNumTracks())
            for (const auto* e : *file.getTrack(track))
                if (e->message.isNoteOn())
                {
                    ++n;
                    if (kickBeats != nullptr && e->message.getNoteNumber() == 36)
                        kickBeats->push_back(e->message.getTimeStamp() / 960.0);
                }
        return n;
    };
    const auto all = proc->exportMidi(4, GristoProcessor::kAllParts);
    CHECK(all.getNumTracks() == 3); // drums, arp 1, chords: the parts that are on
    std::vector<double> fileKick;
    CHECK_MSG(noteOns(all, 0, &fileKick) == live[10], "drums " << noteOns(all, 0) << " vs live " << live[10]);
    CHECK_MSG(noteOns(all, 1) == live[1], "arp " << noteOns(all, 1) << " vs live " << live[1]);
    CHECK_MSG(noteOns(all, 2) == live[3], "chords " << noteOns(all, 2) << " vs live " << live[3]);
    CHECK(fileKick.size() == liveKick.size() && !fileKick.empty());
    for (size_t i = 0; i < std::min(fileKick.size(), liveKick.size()); ++i)
        CHECK_MSG(std::abs(fileKick[i] - liveKick[i]) < 0.01, "kick " << i << " at " << fileKick[i] << " vs " << liveKick[i]);

    // One part, every note closed inside the file, arps at their musical pitch.
    const auto arp = proc->exportMidi(4, gristo::kArpVoiceBase);
    CHECK(arp.getNumTracks() == 1);
    int open = 0, lowest = 127;
    for (const auto* e : *arp.getTrack(0))
    {
        open += e->message.isNoteOn() ? 1 : e->message.isNoteOff() ? -1 : 0;
        if (e->message.isNoteOn())
            lowest = std::min(lowest, e->message.getNoteNumber());
        CHECK(e->message.getTimeStamp() <= 16.0 * 960.0);
    }
    CHECK(open == 0);
    CHECK(lowest >= 36); // arp 1's root, no Out Shift
    const auto file = proc->exportMidiToTempFile(2, GristoProcessor::kAllDrums);
    CHECK(file.existsAsFile() && file.getSize() > 50);
    file.deleteFile();
}

TEST("plugin: a macro moves what it is routed to, also while stopped")
{
    auto kicks = [](float macro) {
        auto proc = makeProcessor();
        setParam(*proc, p::slotId(p::macroTarget, 0, 0), static_cast<float>(gristo::mod::kFill + gristo::Kick));
        setParam(*proc, p::slotId(p::macroAmount, 0, 0), -1.0f);
        setParam(*proc, p::laneId(p::macroValue, 0), macro);
        for (int v = 1; v < gristo::kNumVoices; ++v)
            setParam(*proc, p::voiceId(p::partMute, v), 1.0f);
        Run run = play(*proc, 1600);
        return run.noteOns[10];
    };
    CHECK(kicks(0.0f) > 4);
    CHECK(kicks(1.0f) == 0); // fill pulled all the way down
}

TEST("plugin: undo and redo step through finished edits")
{
    auto proc = makeProcessor();
    proc->pump(30);
    CHECK(!proc->canUndo());
    setParam(*proc, p::mapX, 0.2f);
    proc->pump(30);
    setParam(*proc, p::mapX, 0.9f);
    proc->pump(30);
    CHECK(proc->canUndo());
    proc->undo();
    CHECK(std::abs(getParam(*proc, p::mapX) - 0.2f) < 1.0e-4f);
    proc->pump(30); // undoing isn't itself a new step
    CHECK(proc->canRedo());
    proc->undo();
    CHECK(std::abs(getParam(*proc, p::mapX) - 0.5f) < 1.0e-4f);
    proc->redo();
    proc->redo();
    CHECK(std::abs(getParam(*proc, p::mapX) - 0.9f) < 1.0e-4f);
    CHECK(!proc->canRedo());
}

TEST("plugin: scenes store, recall and survive a project reload")
{
    auto proc = makeProcessor();
    setParam(*proc, p::freeRun, 0.0f); // stopped: a recall is immediate
    setParam(*proc, p::mapX, 0.2f);
    proc->storeScene(0);
    setParam(*proc, p::mapX, 0.8f);
    proc->storeScene(3);
    CHECK(proc->sceneUsed(0) && proc->sceneUsed(3) && !proc->sceneUsed(1));
    proc->recallScene(0);
    proc->pump(3);
    CHECK(std::abs(getParam(*proc, p::mapX) - 0.2f) < 1.0e-4f);
    CHECK(proc->currentScene.load() == 0);
    proc->recallScene(1); // empty: nothing happens
    proc->pump(3);
    CHECK(proc->currentScene.load() == 0);

    juce::MemoryBlock state;
    proc->getStateInformation(state);
    GristoProcessor other;
    other.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(other.sceneUsed(0) && other.sceneUsed(3) && !other.sceneUsed(1));
    other.recallScene(3);
    other.pump(3);
    CHECK(std::abs(getParam(other, p::mapX) - 0.8f) < 1.0e-4f);

    // Playing: the recall waits for the bar line.
    setParam(*proc, p::freeRun, 1.0f);
    play(*proc, 40);
    proc->recallScene(3);
    proc->pump(2);
    CHECK(std::abs(getParam(*proc, p::mapX) - 0.2f) < 1.0e-4f); // not yet
    Run run;
    for (int i = 0; i < 2000 && proc->pendingScene.load() >= 0; ++i)
    {
        run = play(*proc, 2, 256, &run);
        proc->pump(1);
    }
    CHECK(std::abs(getParam(*proc, p::mapX) - 0.8f) < 1.0e-4f);
    CHECK(std::fmod(proc->displayPpq.load() + 0.2, 4.0) < 0.5); // right at a bar line
}

TEST("plugin: dice gives new, playable settings and respects locks")
{
    auto proc = makeProcessor();
    const Snapshot before = proc->presets.captureSnapshot();
    proc->diceLocks.store((1 << GristoProcessor::NumSections) - 1);
    proc->diceAll();
    CHECK(proc->presets.captureSnapshot() == before); // everything locked
    proc->diceLocks.store(0);
    Run run;
    for (int i = 0; i < 12; ++i)
    {
        proc->diceAll();
        setParam(*proc, p::laneId(p::arpOn, i % 3), 1.0f);
        setParam(*proc, p::chordOn, 1.0f);
        run = play(*proc, 200, 256, &run);
        CHECK_MSG(run.nonFinite == 0 && run.peak <= 1.0f, "dice round " << i);
    }
    CHECK(proc->presets.captureSnapshot() != before);
}

TEST("plugin: a drum sample loads, plays and comes back with the project")
{
    // A short 440 Hz one-shot as a WAV file.
    const auto wav = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("gristo_test_shot.wav");
    wav.deleteFile();
    {
        juce::AudioBuffer<float> buffer(1, 4410);
        for (int i = 0; i < 4410; ++i)
            buffer.setSample(0, i, 0.5f * std::sin(6.2831853f * 440.0f * static_cast<float>(i) / 44100.0f));
        juce::WavAudioFormat format;
        std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(new juce::FileOutputStream(wav), 44100.0, 1, 16, {}, 0));
        CHECK(writer != nullptr);
        if (writer != nullptr)
            writer->writeFromAudioSampleBuffer(buffer, 0, 4410);
    }
    auto proc = makeProcessor();
    CHECK(!proc->loadDrumSample(0, juce::URL(juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("gristo_no_such.wav"))));
    CHECK(proc->loadDrumSample(0, juce::URL(wav)));
    CHECK(proc->drumSampleName(0) == "gristo_test_shot.wav");
    CHECK(GristoProcessor::samplesFolder().getChildFile("gristo_test_shot.wav").existsAsFile()); // copied in
    Run run = play(*proc, 600);
    CHECK(run.nonFinite == 0 && run.peak > 0.05f);

    juce::MemoryBlock state;
    proc->getStateInformation(state);
    GristoProcessor other;
    other.prepareToPlay(48000.0, 256);
    other.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(other.drumSampleName(0) == "gristo_test_shot.wav");
    proc->clearDrumSample(0);
    CHECK(proc->drumSampleName(0).isEmpty());
    run = play(*proc, 200, 256, &run);
    CHECK(run.nonFinite == 0);
    GristoProcessor::samplesFolder().getChildFile("gristo_test_shot.wav").deleteFile();
    wav.deleteFile();
}

// With `part parts` it runs every parts-th test: the suite in parallel pieces.
int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    const int part = argc > 2 ? std::atoi(argv[1]) : 0, parts = argc > 2 ? std::max(1, std::atoi(argv[2])) : 1;
    int ran = 0, index = 0;
    for (const auto& test : gt::registry())
    {
        if (index++ % parts != part)
            continue;
        const int before = gt::failures();
        test.fn();
        std::cout << (gt::failures() == before ? "[ ok ] " : "[FAIL] ") << test.name << "\n";
        ++ran;
    }
    std::cout << "\n" << ran << " plugin tests, " << gt::failures() << " failures\n";
    return gt::failures() == 0 ? 0 : 1;
}

TEST("plugin: played by Keys, a white key from C1 plays its chord")
{
    auto proc = makeProcessor();
    setParam(*proc, p::chordOn, 1.0f);
    setParam(*proc, p::chordMode, 1.0f);
    setParam(*proc, p::chordStrum, 20.0f);
    setParam(*proc, p::chordVoicing, 2.0f);
    proc->pump(2);
    const int channel = static_cast<int>(getParam(*proc, p::chordChannel));
    juce::AudioBuffer<float> buffer(2, 256);
    auto run = [&](int note, bool on, int blocks) {
        int ons = 0, offs = 0;
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0 && note >= 0)
                midi.addEvent(on ? juce::MidiMessage::noteOn(1, note, 0.8f) : juce::MidiMessage::noteOff(1, note), 0);
            proc->processBlock(buffer, midi);
            for (const auto meta : midi)
                if (meta.getMessage().getChannel() == channel)
                {
                    ons += meta.getMessage().isNoteOn() ? 1 : 0;
                    offs += meta.getMessage().isNoteOff() ? 1 : 0;
                }
        }
        return std::make_pair(ons, offs);
    };
    CHECK(run(-1, false, 100) == std::make_pair(0, 0)); // nothing until a key goes down
    CHECK(run(38, true, 100) == std::make_pair(4, 0));  // D1: the second of the seven chords around home, triad + bass
    CHECK(run(40, true, 100) == std::make_pair(4, 4));  // E1 takes over
    CHECK(run(40, false, 100) == std::make_pair(4, 4)); // back to D1, still held
    CHECK(run(38, false, 100) == std::make_pair(0, 4));
    CHECK(run(37, true, 50) == std::make_pair(0, 0));   // black keys in the zone do nothing
}

TEST("plugin: the big knobs act on the sound and the pattern; Catch loops the harmony; Mutate nudges")
{
    // Busy all the way down: no drums. Dirt of every kind: finite and bounded.
    {
        auto proc = makeProcessor();
        setParam(*proc, p::busy, 0.0f);
        proc->pump(2);
        const Run quiet = play(*proc, 400);
        CHECK(quiet.noteOns[10] == 0);
        setParam(*proc, p::busy, 1.0f);
        proc->pump(2);
        const Run full = play(*proc, 400, 256, &quiet);
        CHECK(full.noteOns[10] > 60);
        CHECK(full.unpaired == 0);
    }
    for (int grit = 0; grit < 3; ++grit)
    {
        auto proc = makeProcessor();
        setParam(*proc, p::grit, static_cast<float>(grit));
        setParam(*proc, p::dirt, 1.0f);
        setParam(*proc, p::space, 1.0f);
        setParam(*proc, p::loose, 1.0f);
        setParam(*proc, p::wild, 1.0f);
        setParam(*proc, p::chordOn, 1.0f);
        setParam(*proc, p::chordWander, 1.0f);
        proc->pump(2);
        const Run run = play(*proc, 1500);
        CHECK(run.nonFinite == 0);
        CHECK(run.peak > 0.05f && run.peak <= 1.0f);
        CHECK(run.unpaired == 0);
    }
    // Catch freezes the phrase playing now; again lets it go.
    {
        auto proc = makeProcessor();
        setParam(*proc, p::chordOn, 1.0f);
        proc->pump(2);
        play(*proc, 3000); // well into the song
        CHECK(!proc->harmonyCaught());
        proc->catchHarmony();
        CHECK(proc->harmonyCaught());
        CHECK(getParam(*proc, p::chordLoop) >= 0.0f);
        proc->catchHarmony();
        CHECK(!proc->harmonyCaught());
    }
    // Mutate: small amounts stay close, Keep protects a section, Undo goes back.
    {
        auto proc = makeProcessor();
        proc->pump(60);
        const float x = getParam(*proc, p::mapX), cutoff = getParam(*proc, p::laneId(p::synthCutoff, 0));
        proc->diceLocks.store(1 << GristoProcessor::DiceSound1);
        bool moved = false;
        for (int i = 0; i < 8; ++i)
        {
            proc->mutate(0.2f);
            CHECK(std::abs(getParam(*proc, p::mapX) - x) <= 8 * 0.2f * 0.35f + 1e-4f);
            moved = moved || std::abs(getParam(*proc, p::mapX) - x) > 1e-4f;
        }
        CHECK(moved);
        CHECK(getParam(*proc, p::laneId(p::synthCutoff, 0)) == cutoff);
        proc->mutate(0.0f);
        const Run run = play(*proc, 300);
        CHECK(run.unpaired == 0 && run.nonFinite == 0);
    }
}

TEST("plugin: morphing blends knobs towards a scene and flips switches halfway")
{
    auto proc = makeProcessor();
    setParam(*proc, p::busy, 0.2f);
    setParam(*proc, p::grit, 0.0f);
    proc->pump(2);
    CHECK(!proc->beginMorph(0)); // nothing stored there
    setParam(*proc, p::busy, 0.8f);
    setParam(*proc, p::grit, 2.0f);
    proc->storeScene(0);
    setParam(*proc, p::busy, 0.2f);
    setParam(*proc, p::grit, 0.0f);
    CHECK(proc->beginMorph(0));
    proc->setMorph(0.25f);
    CHECK(std::abs(getParam(*proc, p::busy) - 0.35f) < 0.011f);
    CHECK(getParam(*proc, p::grit) == 0.0f);
    proc->setMorph(0.75f);
    CHECK(std::abs(getParam(*proc, p::busy) - 0.65f) < 0.011f);
    CHECK(getParam(*proc, p::grit) == 2.0f);
    proc->setMorph(0.0f);
    CHECK(std::abs(getParam(*proc, p::busy) - 0.2f) < 0.011f);
    proc->setMorph(1.0f);
    CHECK(std::abs(getParam(*proc, p::busy) - 0.8f) < 0.011f);
    CHECK(proc->currentScene.load() == 0);
    proc->endMorph();
    const Run run = play(*proc, 200);
    CHECK(run.unpaired == 0 && run.nonFinite == 0);
}

TEST("plugin: MIDI learn binds a controller; the controller layouts drive knobs, switches, scenes and the harmony grid")
{
    auto proc = makeProcessor();
    juce::AudioBuffer<float> buffer(2, 256);
    auto send = [&](const juce::MidiMessage& m) {
        juce::MidiBuffer midi;
        midi.addEvent(m, 0);
        proc->processBlock(buffer, midi);
        proc->pump(2);
    };
    // Learn: the next controller moved is bound, and from then on it sets the value.
    proc->controls.startLearn(ControlTarget::param(p::dirt));
    send(juce::MidiMessage::controllerEvent(3, 21, 10));
    CHECK(!proc->controls.learning());
    CHECK(proc->controls.keyFor(ControlTarget::param(p::dirt)) == ControlMap::key(3, false, 21));
    send(juce::MidiMessage::controllerEvent(3, 21, 127));
    CHECK(std::abs(getParam(*proc, p::dirt) - 1.0f) < 0.01f);
    send(juce::MidiMessage::controllerEvent(3, 21, 0));
    CHECK(getParam(*proc, p::dirt) < 0.01f);
    send(juce::MidiMessage::controllerEvent(4, 21, 127)); // another channel: not this binding
    CHECK(getParam(*proc, p::dirt) < 0.01f);

    // Launch Control XL, rhythm layout on channel 15.
    proc->loadControllerLayout(GristoProcessor::LaunchControlRhythm, 15);
    send(juce::MidiMessage::controllerEvent(15, 13, 127)); // first knob, top row: Kick Fill
    CHECK(getParam(*proc, p::voiceId(p::fill, 0)) > 0.99f);
    send(juce::MidiMessage::controllerEvent(15, 82, 0)); // sixth fader: Perc 2 level
    CHECK(getParam(*proc, p::voiceId(p::drumLevel, 5)) < 0.01f);
    send(juce::MidiMessage::noteOn(15, 42, 1.0f)); // second Track Focus button: Snare mute
    send(juce::MidiMessage::noteOff(15, 42));
    CHECK(getParam(*proc, p::voiceId(p::partMute, 1)) > 0.5f);
    send(juce::MidiMessage::noteOn(15, 42, 1.0f));
    CHECK(getParam(*proc, p::voiceId(p::partMute, 1)) < 0.5f);
    CHECK(!proc->sceneUsed(2));
    send(juce::MidiMessage::noteOn(15, 75, 1.0f)); // third Track Control button: scene 3 (empty: stores)
    CHECK(proc->sceneUsed(2));
    CHECK(std::abs(getParam(*proc, p::dirt)) < 0.01f); // the learned binding on channel 3 is untouched
    CHECK(proc->controls.keyFor(ControlTarget::param(p::dirt)) >= 0);

    // Melody layout on channel 14: Grit buttons pick the kind.
    proc->loadControllerLayout(GristoProcessor::LaunchControlMelody, 14);
    send(juce::MidiMessage::noteOn(14, 92, 1.0f));
    CHECK(getParam(*proc, p::grit) == 2.0f);
    send(juce::MidiMessage::controllerEvent(14, 34, 127));
    CHECK(getParam(*proc, p::fxShimmer) > 0.99f);

    // APC40: column 5 (its channel), top row = the tonic column, richest row.
    proc->loadControllerLayout(GristoProcessor::Apc40, 5);
    send(juce::MidiMessage::noteOn(9, 53, 1.0f));
    CHECK(std::abs(getParam(*proc, p::chordHomeX) - 0.5f) < 0.01f);
    CHECK(getParam(*proc, p::chordHomeY) > 0.99f);
    send(juce::MidiMessage::noteOn(5, 57, 1.0f)); // first column, bottom row: far left, plain triads
    CHECK(std::abs(getParam(*proc, p::chordHomeX) - 0.1f) < 0.01f);
    CHECK(getParam(*proc, p::chordHomeY) < 0.01f);

    // Bound notes never reach the arps; the map comes back with the project.
    juce::MemoryBlock saved;
    proc->getStateInformation(saved);
    auto other = makeProcessor();
    other->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    CHECK(other->controls.bindings().size() == proc->controls.bindings().size());
    // One controller per control: the layout loaded last (APC40, fourth track knob) holds Dirt now.
    CHECK(other->controls.keyFor(ControlTarget::param(p::dirt)) == ControlMap::key(5, false, 51));
    const Run run = play(*proc, 200);
    CHECK(run.nonFinite == 0);
}

TEST("plugin: a lane or macro can move any parameter; drum sound settings and trig conditions reach the engine")
{
    auto proc = makeProcessor();
    // Every knob-like parameter is a target and has a name.
    const int dirt = p::parameterTarget(p::dirt), bodyTune = p::parameterTarget(p::voiceId(p::drumBodyTune, 3));
    CHECK(dirt >= gristo::mod::kNumTargets && bodyTune > dirt - 2000 && bodyTune >= gristo::mod::kNumTargets);
    CHECK(p::targetDisplayName(dirt) == "Dirt");
    CHECK(p::parameterTarget(p::voiceId(p::note, 0)) < 0);   // MIDI routing stays put
    CHECK(p::parameterTarget(p::sourceTargetId(0, 0)) < 0);  // and so do the slots themselves
    CHECK(p::numParameterTargets() > 300);
    int unnamed = 0;
    for (int t = gristo::mod::kNumTargets; t < gristo::mod::kNumTargets + p::numParameterTargets(); ++t)
        unnamed += p::targetDisplayName(t).isEmpty() ? 1 : 0;
    CHECK(unnamed == 0);

    // Macro 1 routed to Busy at -100 %: turning the macro up empties the drums, without
    // touching the Busy knob itself.
    setParam(*proc, p::sourceTargetId(gristo::kNumModLanes, 0), static_cast<float>(p::parameterTarget(p::busy)));
    setParam(*proc, p::sourceAmountId(gristo::kNumModLanes, 0), -1.0f);
    proc->pump(2);
    const Run before = play(*proc, 400);
    CHECK(before.noteOns[10] > 8);
    setParam(*proc, p::laneId(p::macroValue, 0), 1.0f);
    proc->pump(2);
    const Run muted = play(*proc, 400, 256, &before);
    CHECK_MSG(muted.noteOns[10] <= 2, muted.noteOns[10] << " drum notes with Busy pulled down by the macro");
    CHECK(std::abs(getParam(*proc, p::busy) - 0.5f) < 1e-4f);
    CHECK(muted.unpaired == 0);
    setParam(*proc, p::laneId(p::macroValue, 0), 0.0f);
    proc->pump(2);
    const Run back = play(*proc, 400, 256, &muted);
    CHECK(back.noteOns[10] > 8);

    // A drawn lane on a drum's Body Tune: plays, finite, paired.
    setParam(*proc, p::sourceTargetId(0, 0), static_cast<float>(bodyTune));
    setParam(*proc, p::sourceAmountId(0, 0), 1.0f);
    setParam(*proc, p::voiceId(p::drumBody, 3), 1.0f);
    setParam(*proc, p::voiceId(p::drumBody, 0), 0.8f);
    setParam(*proc, p::voiceId(p::drumTune, 1), -7.0f);
    proc->pump(2);
    const Run lane = play(*proc, 800, 256, &back);
    CHECK(lane.nonFinite == 0 && lane.peak <= 1.0f && lane.unpaired == 0);

    // Trig condition: the kick only in the 4th of 4 bars.
    auto fresh = makeProcessor();
    setParam(*fresh, p::voiceId(p::voiceCondition, 0), 4.0f);
    for (int v = 1; v < gristo::kNumVoices; ++v)
        setParam(*fresh, p::voiceId(p::partMute, v), 1.0f);
    fresh->pump(2);
    const double blocksPerBar = 4.0 * 60.0 / 95.0 * 48000.0 / 256.0;
    const Run three = play(*fresh, static_cast<int>(blocksPerBar * 2.9));
    CHECK(three.noteOns[10] == 0);
    const Run fourth = play(*fresh, static_cast<int>(blocksPerBar * 1.1), 256, &three);
    CHECK(fourth.noteOns[10] > 0);
}

TEST("plugin: Beads is off until its level is up; then the hats gate grains of the synths")
{
    auto proc = makeProcessor();
    setParam(*proc, p::chordOn, 1.0f);
    proc->pump(2);
    const Run off = play(*proc, 600);
    CHECK(off.nonFinite == 0);
    setParam(*proc, p::beadsLevel, 1.0f);
    setParam(*proc, p::beadsDensity, 0.0f); // every hat hit
    setParam(*proc, p::beadsSize, 0.6f);
    setParam(*proc, p::beadsPitchRandom, 1.0f);
    setParam(*proc, p::beadsFeedback, 0.7f);
    setParam(*proc, p::beadsQuality, 3.0f);
    proc->pump(2);
    const Run on = play(*proc, 1500, 256, &off);
    CHECK(on.nonFinite == 0 && on.peak <= 1.0f && on.unpaired == 0);
    CHECK(p::parameterTarget(p::beadsDensity) >= gristo::mod::kNumTargets); // lanes reach it
}

TEST("plugin: a new instance picks a random key; an opened song keeps its own")
{
    std::set<int> keys;
    for (int i = 0; i < 12; ++i)
        keys.insert(static_cast<int>(getParam(*makeProcessor(), p::chordKey)));
    CHECK(keys.size() >= 3);
    auto song = makeProcessor();
    setParam(*song, p::chordKey, 7.0f);
    juce::MemoryBlock saved;
    song->getStateInformation(saved);
    for (int i = 0; i < 6; ++i)
    {
        auto opened = makeProcessor();
        opened->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
        CHECK(static_cast<int>(getParam(*opened, p::chordKey)) == 7);
    }
}

TEST("plugin: Octave moves a synth's sound, not its MIDI; every drum engine and filter plays")
{
    // Octave: the MIDI notes are the same with and without it.
    auto notes = [](int octave) {
        auto proc = makeProcessor();
        setParam(*proc, p::chordOn, 1.0f);
        setParam(*proc, p::chordKey, 2.0f); // a new instance picks its own key
        setParam(*proc, p::laneId(p::synthOctave, gristo::sound::kChordSynth), static_cast<float>(octave));
        proc->pump(2);
        juce::AudioBuffer<float> buffer(2, 256);
        std::vector<int> out;
        for (int b = 0; b < 300; ++b)
        {
            juce::MidiBuffer midi;
            proc->processBlock(buffer, midi);
            for (const auto meta : midi)
                if (meta.getMessage().isNoteOn() && meta.getMessage().getChannel() == static_cast<int>(getParam(*proc, p::chordChannel)))
                    out.push_back(meta.getMessage().getNoteNumber());
        }
        return out;
    };
    const auto plain = notes(0), up = notes(2);
    CHECK(!plain.empty());
    CHECK(plain == up);

    for (int engine = 1; engine <= static_cast<int>(gristo::sound::DrumEngine::Count); ++engine)
    {
        auto proc = makeProcessor();
        for (int v = 0; v < gristo::kNumVoices; ++v)
        {
            setParam(*proc, p::voiceId(p::drumEngine, v), static_cast<float>(engine));
            setParam(*proc, p::voiceId(p::drumFilter, v), static_cast<float>(engine % 4));
            setParam(*proc, p::voiceId(p::fill, v), 0.8f);
        }
        proc->pump(2);
        const Run run = play(*proc, 300);
        CHECK_MSG(run.nonFinite == 0 && run.peak > 0.01f && run.peak <= 1.0f, gristo::sound::drumEngineName(static_cast<gristo::sound::DrumEngine>(engine - 1)) << ": peak " << run.peak);
    }
}

TEST("plugin: Beads and Rings can have their own outputs")
{
    auto proc = std::make_unique<GristoProcessor>();
    auto layout = proc->getBusesLayout();
    CHECK(layout.outputBuses.size() == 16);
    for (int bus = 1; bus < layout.outputBuses.size(); ++bus)
        layout.outputBuses.getReference(bus) = juce::AudioChannelSet::stereo();
    CHECK(proc->setBusesLayout(layout));
    proc->prepareToPlay(48000.0, 256);
    setParam(*proc, p::freeRun, 1.0f);
    setParam(*proc, p::separateOuts, 1.0f);
    setParam(*proc, p::chordOn, 1.0f);
    setParam(*proc, p::beadsLevel, 1.0f);
    setParam(*proc, p::beadsDensity, 0.3f); // its own clock: grains whatever the drums do
    for (int v = 0; v < gristo::kNumVoices; ++v)
        setParam(*proc, p::voiceId(p::beadsTrigger, v), 0.0f);
    setParam(*proc, p::ringsOn, 1.0f);
    setParam(*proc, p::ringsSource, 3.0f);
    setParam(*proc, p::ringsLevel, 1.0f);
    proc->pump(2);
    juce::AudioBuffer<float> buffer(proc->getTotalNumOutputChannels(), 256);
    float beadsPeak = 0.0f, ringsPeak = 0.0f;
    for (int b = 0; b < 1200; ++b)
    {
        buffer.clear();
        juce::MidiBuffer midi;
        proc->processBlock(buffer, midi);
        beadsPeak = std::max(beadsPeak, proc->getBusBuffer(buffer, false, 7).getMagnitude(0, 0, 256));
        ringsPeak = std::max(ringsPeak, proc->getBusBuffer(buffer, false, 8).getMagnitude(0, 0, 256));
    }
    CHECK(beadsPeak > 1e-3f && beadsPeak <= 1.0f);
    CHECK(ringsPeak > 1e-3f && ringsPeak <= 1.0f);
}

TEST("plugin: each drum can have its own output, in blocks of any length")
{
    auto proc = std::make_unique<GristoProcessor>();
    auto layout = proc->getBusesLayout();
    for (int bus = 1; bus < layout.outputBuses.size(); ++bus)
        layout.outputBuses.getReference(bus) = juce::AudioChannelSet::stereo();
    CHECK(proc->setBusesLayout(layout));
    proc->prepareToPlay(48000.0, 256);
    setParam(*proc, p::freeRun, 1.0f);
    setParam(*proc, p::separateOuts, 1.0f);
    for (int v = 0; v < gristo::kNumVoices; ++v)
        setParam(*proc, p::voiceId(p::fill, v), 0.9f);
    setParam(*proc, p::voiceId(p::partMute, gristo::Snare), 1.0f);
    proc->pump(2);
    juce::AudioBuffer<float> buffer(proc->getTotalNumOutputChannels(), 256);
    float kit = 0.0f, drum[gristo::kNumVoices] {};
    for (int b = 0; b < 1200; ++b)
    {
        buffer.clear();
        juce::MidiBuffer midi;
        proc->processBlock(buffer, midi);
        kit = std::max(kit, proc->getBusBuffer(buffer, false, 1).getMagnitude(0, 0, 256));
        for (int v = 0; v < gristo::kNumVoices; ++v)
        {
            CHECK(proc->getBus(false, 10 + v)->getName() == juce::String(gristo::voiceName(v)));
            drum[v] = std::max(drum[v], proc->getBusBuffer(buffer, false, 10 + v).getMagnitude(0, 0, 256));
        }
    }
    CHECK(kit > 0.05f);
    for (int v = 0; v < gristo::kNumVoices; ++v)
        CHECK_MSG(v == gristo::Snare ? drum[v] == 0.0f : drum[v] > 1e-3f && drum[v] <= 1.0f, gristo::voiceName(v) << ": " << drum[v]);
}

TEST("plugin: the Beads pitch knob steps through octaves, fifths and fourths; the vast reverb plays")
{
    auto proc = makeProcessor();
    const float expected[] = { -24.0f, -19.0f, -17.0f, -12.0f, -7.0f, -5.0f, 0.0f, 5.0f, 7.0f, 12.0f, 17.0f, 19.0f, 24.0f };
    for (int i = 0; i < 13; ++i)
    {
        setParam(*proc, p::beadsPitch, static_cast<float>(i));
        CHECK(p::readBeadsParams(proc->state).pitch == expected[i]);
    }
    CHECK(p::readBeadsParams(proc->state).pitch == 24.0f);
    setParam(*proc, p::beadsPitch, 6.0f);
    CHECK(p::readBeadsParams(proc->state).pitch == 0.0f); // the default is unison
    setParam(*proc, p::beadsQuality, 2.0f);
    setParam(*proc, p::fxSize, 1.0f);
    setParam(*proc, p::kitReverb, 1.0f);
    setParam(*proc, p::beadsLevel, 1.0f);
    setParam(*proc, p::beadsReverb, 1.0f);
    setParam(*proc, p::chordOn, 1.0f);
    proc->pump(2);
    const Run run = play(*proc, 2000);
    CHECK(run.nonFinite == 0 && run.peak <= 1.0f && run.peak > 0.05f);
}

TEST("plugin: hand step edits play, travel with snapshots and survive a project reload")
{
    auto proc = makeProcessor();
    using namespace gristo;
    proc->setStepEdit(Snare, 5, 1);
    proc->setStepEdit(Kick, 0, 2);
    CHECK(proc->stepEdit(Snare, 5) == 1 && proc->stepEdit(Kick, 0) == 2 && proc->stepEdit(Snare, 6) == 0);

    const Snapshot withEdits = proc->presets.captureSnapshot();
    proc->clearStepEdits(-1);
    CHECK(proc->stepEdit(Snare, 5) == 0 && proc->stepEdit(Kick, 0) == 0);
    proc->presets.applySnapshot(withEdits);
    CHECK(proc->stepEdit(Snare, 5) == 1 && proc->stepEdit(Kick, 0) == 2);

    juce::MemoryBlock state;
    proc->getStateInformation(state);
    GristoProcessor other;
    other.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(other.stepEdit(Snare, 5) == 1 && other.stepEdit(Kick, 0) == 2 && other.stepEdit(HiHat1, 3) == 0);

    // It still plays cleanly.
    const Run run = play(*proc, 200);
    CHECK(run.nonFinite == 0 && run.unpaired == 0 && run.peak > 0.0f);
}

TEST("plugin: Rings, played by the chords, sounds on its own and follows the song's key")
{
    auto proc = makeProcessor();
    setParam(*proc, p::chordOn, 1.0f);
    setParam(*proc, p::chordKey, 2.0f); // D
    for (int part = 0; part < gristo::kNumParts; ++part)
        if (part != gristo::kChordVoice)
            setParam(*proc, p::voiceId(p::partMute, part), 1.0f);
    setParam(*proc, p::laneId(p::synthLevel, gristo::sound::kChordSynth), 0.0f);
    setParam(*proc, p::kitReverb, 0.0f);
    setParam(*proc, p::ringsSource, 3.0f);
    setParam(*proc, p::ringsLevel, 1.0f);
    setParam(*proc, p::ringsReverb, 0.0f);
    proc->pump(2);
    const auto r = p::readRingsParams(proc->state);
    CHECK(r.source == 3 && r.tonic == 2.0f && r.polyphony == 2 && !r.on);
    const Run off = play(*proc, 400);
    setParam(*proc, p::ringsOn, 1.0f);
    proc->pump(2);
    const Run on = play(*proc, 400);
    CHECK(off.nonFinite == 0 && on.nonFinite == 0);
    CHECK(off.peak < 0.02f);
    CHECK_MSG(on.peak > 0.05f && on.peak <= 1.0f, "peak " << on.peak);
}

TEST("plugin: lane routings to parameters are saved by name, so updates can't re-point them")
{
    auto proc = makeProcessor();
    const juce::String slot = p::slotId(p::modTarget, 0, 0);
    const int target = p::parameterTarget(p::ringsDamping);
    CHECK(target >= gristo::mod::kNumTargets);
    setParam(*proc, slot, static_cast<float>(target));
    juce::MemoryBlock state;
    proc->getStateInformation(state);
    // As if the parameter list had changed since: the stored number is wrong now.
    auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    CHECK(xml != nullptr);
    for (auto* child : xml->getChildIterator())
        if (child->hasTagName("PARAM") && child->getStringAttribute("id") == slot)
            child->setAttribute("value", target - 3);
    juce::MemoryBlock edited;
    juce::AudioProcessor::copyXmlToBinary(*xml, edited);
    GristoProcessor other;
    other.setStateInformation(edited.getData(), static_cast<int>(edited.getSize()));
    CHECK(juce::roundToInt(getParam(other, slot)) == target);
    // The removed reverb type keeps its place: the parameters after it keep their numbers.
    CHECK(p::parameterTarget("fxRevType") == p::parameterTarget(p::fxShimmer) + 1);
    CHECK(p::parameterTarget(p::beadsLevel) == p::parameterTarget(p::fxShimmer) + 2);
}

TEST("plugin: a muted part sends no MIDI and is silent, but still feeds Beads pre-fader; Rings and Beads solo")
{
    auto proc = makeProcessor();
    setParam(*proc, p::chordOn, 1.0f);
    for (int v = 0; v < gristo::kNumVoices; ++v)
        setParam(*proc, p::voiceId(p::partMute, v), 1.0f);
    setParam(*proc, p::kitReverb, 0.0f);
    setParam(*proc, p::laneId(p::synthReverb, gristo::sound::kChordSynth), 0.0f);
    setParam(*proc, p::voiceId(p::partMute, gristo::kChordVoice), 1.0f);
    setParam(*proc, p::beadsLevel, 1.0f);
    setParam(*proc, p::beadsReverb, 0.0f);
    setParam(*proc, p::beadsDensity, 0.3f);
    for (int v = 0; v < gristo::kNumVoices; ++v)
        setParam(*proc, p::voiceId(p::beadsTrigger, v), 0.0f);
    proc->pump(2);
    const int chordChannel = static_cast<int>(getParam(*proc, p::chordChannel));
    const Run post = play(*proc, 600);
    CHECK(post.noteOns[static_cast<size_t>(chordChannel)] == 0); // muted: no MIDI
    CHECK(post.unpaired == 0);
    CHECK(post.peak < 0.01f); // and nothing heard: the post-fader send is muted too
    setParam(*proc, p::laneId(p::beadsPre, gristo::sound::kChordSynth), 1.0f);
    proc->pump(2);
    const Run pre = play(*proc, 600, 256, &post);
    CHECK(pre.noteOns[static_cast<size_t>(chordChannel)] == 0);
    CHECK_MSG(pre.peak > 0.01f, "pre-fader grains: peak " << pre.peak); // the grains of a part you don't hear

    // Solo Beads: the chords' own sound stays off even unmuted, the grains play on.
    setParam(*proc, p::voiceId(p::partMute, gristo::kChordVoice), 0.0f);
    setParam(*proc, p::beadsSolo, 1.0f);
    proc->pump(2);
    auto mix = p::readMixParams(proc->state);
    CHECK(mix.synthMute[gristo::sound::kChordSynth] && !mix.beadsMute && mix.ringsMute);
    CHECK(!p::readMixParams(proc->state).delayMute); // returns are solo-safe
    const Run solo = play(*proc, 400, 256, &pre);
    CHECK(solo.nonFinite == 0 && solo.peak > 0.01f);
    CHECK(solo.noteOns[static_cast<size_t>(chordChannel)] == 0); // soloed away: no MIDI either
}

TEST("plugin: clock dividers, stab Every / Chance, Push, Re-strike and the synths' Body reach the engine and play")
{
    auto proc = makeProcessor();
    setParam(*proc, p::voiceId(p::voiceDivide, gristo::HiHat1), 3.0f);
    setParam(*proc, p::chordStabEvery, 1.0f);
    setParam(*proc, p::chordStabChance, 0.5f);
    setParam(*proc, p::chordPush, 2.0f);
    setParam(*proc, p::chordRestrike, 3.0f);
    setParam(*proc, p::laneId(p::synthBodyType, 1), 5.0f);
    setParam(*proc, p::laneId(p::synthBodyTune, 1), 7.0f);
    setParam(*proc, p::laneId(p::synthBody, 1), 1.0f);
    setParam(*proc, p::voiceId(p::drumBodyType, gristo::Snare), 4.0f);
    const auto e = p::readEngineParams(proc->state, proc->modPoints);
    CHECK(e.pattern.divide[gristo::HiHat1] == 3 && e.pattern.divide[gristo::Kick] == 1);
    CHECK(e.chords.stabEvery == 2 && std::abs(e.chords.stabChance - 0.5f) < 1e-4f);
    CHECK(e.chords.heldPush == 2 && e.chords.restrikeSteps == 4);
    setParam(*proc, p::chordPush, 6.0f);
    CHECK(p::readEngineParams(proc->state, proc->modPoints).chords.heldPush == -4); // late 1/4
    const auto synth = p::readSynthParams(proc->state, 1);
    CHECK(synth.bodyType == 5 && std::abs(synth.bodyTune - 7.0f) < 1e-3f);
    CHECK(p::readKitParams(proc->state).voice[gristo::Snare].bodyType == 4);
    setParam(*proc, p::chordOn, 1.0f);
    proc->pump(2);
    const Run run = play(*proc, 600);
    CHECK(run.nonFinite == 0 && run.unpaired == 0 && run.peak > 0.01f && run.peak <= 1.0f);
}

TEST("plugin: a progression's slots reach the engine and play; a clicked chord can be heard while stopped")
{
    auto proc = makeProcessor();
    setParam(*proc, p::chordOn, 1.0f);
    setParam(*proc, p::chordMode, 2.0f);
    const int cells[3] = { gristo::cellCode(0, 0), gristo::cellCode(2, 2), gristo::cellCode(-1, 1) };
    for (int k = 0; k < 3; ++k)
        setParam(*proc, p::laneId(p::chordProgression, k), static_cast<float>(cells[k]));
    const auto c = p::readEngineParams(proc->state, proc->modPoints).chords;
    CHECK(c.mode == gristo::HarmonyMode::Progression && gristo::Chords::progressionLength(c) == 3);
    CHECK(c.progression[1] == cells[1] && c.progression[3] == -1);
    // Slots of their own lengths, and the slots past the first eight.
    setParam(*proc, p::laneId(p::chordProgBeats, 0), 1.0f);
    setParam(*proc, p::laneId(p::chordProgBeats, 1), 6.0f);
    for (int k = 3; k < gristo::kMaxProgression; ++k)
        setParam(*proc, p::laneId(p::chordProgression, k), static_cast<float>(cells[k % 3]));
    const auto c16 = p::readEngineParams(proc->state, proc->modPoints).chords;
    CHECK(gristo::Chords::progressionLength(c16) == gristo::kMaxProgression);
    CHECK(gristo::Chords::slotSteps(c16, 0) == 4 && gristo::Chords::slotSteps(c16, 1) == 24 && gristo::Chords::slotSteps(c16, 15) == c16.chordSteps);
    proc->pump(2);
    const Run run = play(*proc, 800);
    const int channel = static_cast<int>(getParam(*proc, p::chordChannel));
    CHECK(run.nonFinite == 0 && run.unpaired == 0 && run.noteOns[static_cast<size_t>(channel)] > 6);

    // Stopped, nothing playing: an audition still sounds, and stops by itself.
    auto quiet = makeProcessor();
    setParam(*quiet, p::freeRun, 0.0f);
    for (int part = 0; part < gristo::kNumParts; ++part)
        setParam(*quiet, p::voiceId(p::partMute, part), part == gristo::kChordVoice ? 0.0f : 1.0f);
    quiet->pump(2);
    quiet->auditionChord(gristo::cellCode(0, 2));
    const Run heard = play(*quiet, 60);
    CHECK(heard.peak > 0.01f && heard.noteOns[static_cast<size_t>(channel)] == 0); // sound only, no MIDI
    // Held: it keeps sounding (here ~3 s) until let go.
    play(*quiet, 500);
    const Run held = play(*quiet, 60);
    CHECK(held.peak > heard.peak * 0.3f);
    quiet->auditionRelease();
    play(*quiet, 400);
    const Run after = play(*quiet, 200);
    CHECK(after.peak < heard.peak * 0.5f);
    // A quick click (pressed and let go at once) still sounds for about a second.
    quiet->auditionChord(gristo::cellCode(1, 0));
    quiet->auditionRelease();
    const Run click = play(*quiet, 120);
    CHECK(click.peak > 0.01f);
    play(*quiet, 400);
    CHECK(play(*quiet, 200).peak < click.peak * 0.5f);
}

TEST("plugin: the synths' Tone knobs, filter and FM algorithm reach the engine and play")
{
    auto proc = makeProcessor();
    setParam(*proc, p::slotId(p::synthTone, 2, 0), 0.9f);
    setParam(*proc, p::slotId(p::synthTone, 2, 7), 0.1f);
    setParam(*proc, p::laneId(p::synthFilter, 2), 4.0f);
    setParam(*proc, p::laneId(p::synthAlgo, 2), 5.0f);
    const auto synth = p::readSynthParams(proc->state, 2);
    CHECK(std::abs(synth.tone[0] - 0.9f) < 1e-3f && std::abs(synth.tone[7] - 0.1f) < 1e-3f && std::abs(synth.tone[3] - 0.5f) < 1e-3f);
    CHECK(synth.filterChoice == 4 && synth.fmAlgorithm == 5);
    // The chords on an FM sound, every knob turned: it plays, finite and in range.
    setParam(*proc, p::chordOn, 1.0f);
    setParam(*proc, p::laneId(p::synthSound, gristo::sound::kChordSynth), static_cast<float>(gristo::sound::SynthSound::FmRhodes));
    for (int k = 0; k < gristo::sound::kSynthToneKnobs; ++k)
        setParam(*proc, p::slotId(p::synthTone, gristo::sound::kChordSynth, k), k % 2 ? 0.0f : 1.0f);
    setParam(*proc, p::laneId(p::synthAlgo, gristo::sound::kChordSynth), 8.0f);
    proc->pump(2);
    const Run run = play(*proc, 600);
    CHECK(run.nonFinite == 0 && run.unpaired == 0 && run.peak > 0.01f && run.peak <= 1.0f);
}

TEST("plugin: Circles mode plays the rings; they travel with snapshots and survive a project reload")
{
    auto proc = makeProcessor();
    using namespace gristo;
    // Only the kick on its own channel, four on the floor in a 16-step ring.
    for (int v = 0; v < kNumVoices; ++v)
    {
        setParam(*proc, p::voiceId(p::voiceChannel, v), static_cast<float>(10 + v));
        setParam(*proc, p::voiceId(p::voiceLength, v), 16.0f);
    }
    CircleStep step;
    step.on = true;
    step.velocity = 120;
    for (int k : { 0, 4, 8, 12 })
        proc->setCircleStep(Kick, k, encodeCircleStep(step));
    step.chance = 0; // a snare that never plays
    proc->setCircleStep(Snare, 4, encodeCircleStep(step));
    setParam(*proc, p::patternMode, 1.0f);
    const auto params = p::readEngineParams(proc->state, proc->modPoints, &proc->stepEdits, &proc->circleSteps);
    CHECK(params.pattern.mode == PatternMode::Circles && decodeCircleStep(params.pattern.circles[Kick][4]).on);
    proc->pump(2);
    // About eight seconds: the kick on every beat.
    const Run run = play(*proc, 1500);
    const double beats = 1500.0 * 256.0 / 48000.0 * getParam(*proc, p::freeTempo) / 60.0;
    CHECK(run.nonFinite == 0 && run.unpaired == 0);
    CHECK_MSG(std::abs(run.noteOns[10] - beats) <= 1.5, run.noteOns[10] << " kicks in " << beats << " beats");
    CHECK(run.noteOns[11] == 0);                         // the snare: chance 0
    for (int ch = 12; ch <= 15; ++ch)
        CHECK(run.noteOns[static_cast<size_t>(ch)] == 0); // nothing else is set

    const Snapshot withRings = proc->presets.captureSnapshot();
    for (int k = 0; k < kPatternSteps; ++k)
        proc->setCircleStep(Kick, k, 0);
    CHECK(!decodeCircleStep(proc->circleStep(Kick, 4)).on);
    proc->presets.applySnapshot(withRings);
    CHECK(decodeCircleStep(proc->circleStep(Kick, 4)).on && decodeCircleStep(proc->circleStep(Kick, 4)).velocity == 120);

    juce::MemoryBlock state;
    proc->getStateInformation(state);
    GristoProcessor other;
    other.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(decodeCircleStep(other.circleStep(Kick, 8)).on && decodeCircleStep(other.circleStep(Snare, 4)).chance == 0);
    CHECK(getParam(other, p::patternMode) > 0.5f);
}

TEST("plugin: a style progression plays through while stopped; the progression's reset reaches the engine")
{
    auto proc = makeProcessor();
    setParam(*proc, p::chordReset, 3.0f); // restart every 2 bars
    CHECK(p::readEngineParams(proc->state, proc->modPoints).chords.progressionReset == 2);
    setParam(*proc, p::chordReset, 1.0f);
    CHECK(p::readEngineParams(proc->state, proc->modPoints).chords.progressionReset == -1);

    setParam(*proc, p::freeRun, 0.0f);
    setParam(*proc, p::freeTempo, 120.0f);
    for (int part = 0; part < gristo::kNumParts; ++part)
        setParam(*proc, p::voiceId(p::partMute, part), part == gristo::kChordVoice ? 0.0f : 1.0f);
    proc->pump(2);
    // Two chords of a beat each at 120: half a second each (94 blocks of 256 at 48 kHz).
    proc->auditionSequence({ { gristo::cellCode(0, 2), 1 }, { gristo::cellCode(2, 2), 1 } });
    const Run first = play(*proc, 80);
    const Run second = play(*proc, 80);
    CHECK(first.peak > 0.01f && second.peak > 0.01f);
    play(*proc, 400); // both done, the tail gone
    CHECK(play(*proc, 200).peak < first.peak * 0.5f);
}

TEST("plugin: the audio thread's parameter reads never build an id (no allocation)")
{
    auto proc = makeProcessor();
    juce::Random random(7);
    randomise(*proc, random);
    setParam(*proc, p::freeRun, 1.0f);
    const int before = p::idCacheMissCount();
    for (int i = 0; i < 20; ++i) // every block sees changed parameters: all of them are read again
    {
        randomise(*proc, random);
        const int afterRandomise = p::idCacheMissCount();
        play(*proc, 4);
        CHECK_MSG(p::idCacheMissCount() == afterRandomise, p::idCacheMissCount() - afterRandomise << " ids built while playing");
    }
    juce::ignoreUnused(before);
}

TEST("plugin: A/B keeps two versions to compare; a drum's Lock reaches the engine")
{
    auto proc = makeProcessor();
    setParam(*proc, p::mapX, 0.2f);
    proc->switchAB(1); // B starts as a copy of A
    CHECK(proc->abSide() == 1 && std::abs(getParam(*proc, p::mapX) - 0.2f) < 1e-4f);
    setParam(*proc, p::mapX, 0.9f);
    proc->switchAB(0);
    CHECK(std::abs(getParam(*proc, p::mapX) - 0.2f) < 1e-4f);
    proc->switchAB(1);
    CHECK(std::abs(getParam(*proc, p::mapX) - 0.9f) < 1e-4f);

    setParam(*proc, p::voiceId(p::voiceLock, gristo::Snare), 1.0f);
    const auto e = p::readEngineParams(proc->state, proc->modPoints, &proc->stepEdits, &proc->circleSteps);
    CHECK(e.pattern.locked[gristo::Snare] && !e.pattern.locked[gristo::Kick]);
}

TEST("plugin: Dice offers four takes; Near stays close, Far goes far; Back restores, Use keeps")
{
    auto proc = makeProcessor();
    setParam(*proc, p::mapX, 0.5f);
    setParam(*proc, p::mapY, 0.5f);
    proc->startVariations(GristoProcessor::DicePattern, 1.0f);
    CHECK(proc->variationSection() == GristoProcessor::DicePattern && proc->variationPicked() == 0);
    std::set<int> xs;
    for (int k = 0; k < GristoProcessor::kNumVariations; ++k)
    {
        proc->pickVariation(k);
        xs.insert(juce::roundToInt(getParam(*proc, p::mapX) * 1000.0f));
    }
    CHECK(xs.size() == GristoProcessor::kNumVariations); // four different takes
    proc->cancelVariations();
    CHECK(std::abs(getParam(*proc, p::mapX) - 0.5f) < 1e-3f && proc->variationSection() < 0); // Back: as it was

    proc->startVariations(GristoProcessor::DicePattern, 0.05f); // Near
    float farthest = 0.0f;
    for (int k = 0; k < GristoProcessor::kNumVariations; ++k)
    {
        proc->pickVariation(k);
        farthest = std::max(farthest, std::abs(getParam(*proc, p::mapX) - 0.5f));
    }
    CHECK(farthest < 0.06f);
    proc->pickVariation(2);
    const float kept = getParam(*proc, p::mapX);
    proc->keepVariations();
    CHECK(std::abs(getParam(*proc, p::mapX) - kept) < 1e-6f && proc->variationSection() < 0); // Use: stays
}

TEST("plugin: a lane can move a macro and the big knobs; macros don't move each other")
{
    // Macro 1 pulls the kick's fill down; lane 1 (held at full) turns macro 1 up.
    auto kicks = [](int lanes, bool macroToMacro) {
        auto proc = makeProcessor();
        for (int v = 1; v < gristo::kNumVoices; ++v)
            setParam(*proc, p::voiceId(p::partMute, v), 1.0f);
        setParam(*proc, p::sourceTargetId(gristo::kNumModLanes, 0), static_cast<float>(gristo::mod::kFill + gristo::Kick));
        setParam(*proc, p::sourceAmountId(gristo::kNumModLanes, 0), -1.0f);
        for (int k = 0; k < gristo::kMaxModPoints; ++k)
            p::lanePoint(proc->modPoints, 0, k).store(1.0f);
        const int macroOne = p::parameterTarget(p::laneId(p::macroValue, 0));
        CHECK(macroOne >= gristo::mod::kNumTargets);
        if (lanes == 1)
        {
            setParam(*proc, p::sourceTargetId(0, 0), static_cast<float>(macroOne));
            setParam(*proc, p::sourceAmountId(0, 0), 1.0f);
        }
        if (lanes == 2) // the lane on Busy instead, pulling it down
        {
            setParam(*proc, p::sourceTargetId(0, 0), static_cast<float>(p::parameterTarget(p::busy)));
            setParam(*proc, p::sourceAmountId(0, 0), -1.0f);
            setParam(*proc, p::sourceAmountId(gristo::kNumModLanes, 0), 0.0f);
        }
        if (macroToMacro) // macro 2, at full, routed to macro 1: ignored
        {
            setParam(*proc, p::laneId(p::macroValue, 1), 1.0f);
            setParam(*proc, p::sourceTargetId(gristo::kNumModLanes + 1, 0), static_cast<float>(macroOne));
            setParam(*proc, p::sourceAmountId(gristo::kNumModLanes + 1, 0), 1.0f);
        }
        proc->pump(2);
        const Run run = play(*proc, 1600);
        CHECK(run.unpaired == 0);
        CHECK(std::abs(getParam(*proc, p::laneId(p::macroValue, 0))) < 1e-6f); // the knob itself stays
        return run.noteOns[10];
    };
    const int free = kicks(0, false);
    CHECK(free > 4);
    CHECK_MSG(kicks(1, false) <= 1, "the lane turned macro 1 up, so its fill pull empties the kick");
    CHECK_MSG(kicks(2, false) <= 1, "the lane pulled Busy down");
    CHECK_MSG(kicks(0, true) == free, "a macro routed to a macro does nothing");
}

TEST("plugin: an LFO moves a sound smoothly, between the steps")
{
    // LFO 1, free at 15 Hz, on the chords' level: the held chord trembles 15 times a
    // second. A 16th lasts 158 ms at 95 bpm, and big host blocks (43 ms) only 23 times
    // a second: updates only there would fold it down to about 8 Hz.
    auto swells = [](float amount) -> double {
        auto proc = makeProcessor();
        setParam(*proc, p::chordOn, 1.0f);
        setParam(*proc, p::chordWander, 0.0f); // one chord, held
        for (int v = 0; v < gristo::kNumParts - 1; ++v)
            setParam(*proc, p::voiceId(p::partMute, v), 1.0f);
        setParam(*proc, p::laneId(p::lfoSync, 0), 1.0f);
        setParam(*proc, p::laneId(p::lfoHz, 0), 15.0f);
        setParam(*proc, p::sourceTargetId(gristo::kLfoSourceBase, 0),
                 static_cast<float>(gristo::mod::synthTarget(gristo::sound::kChordSynth, gristo::mod::kSynthLevel)));
        setParam(*proc, p::sourceAmountId(gristo::kLfoSourceBase, 0), amount);
        proc->pump(2);
        // Big host blocks (2048 samples, 43 ms): the LFO must move inside them. The level
        // is measured every 256 samples.
        proc->prepareToPlay(48000.0, 2048);
        juce::AudioBuffer<float> buffer(2, 2048);
        std::vector<double> rms;
        for (int b = 0; b < 75; ++b)
        {
            juce::MidiBuffer midi;
            proc->processBlock(buffer, midi);
            if (b < 25)
                continue; // the chord has swelled in
            for (int f = 0; f < 8; ++f)
            {
                double sum = 0.0;
                for (int i = f * 256; i < (f + 1) * 256; ++i)
                    sum += buffer.getSample(0, i) * buffer.getSample(0, i);
                rms.push_back(std::sqrt(sum / 256.0));
            }
        }
        // How much of the level's movement is at 15 Hz, against its other wobbles
        // (where a folded-down tremble would land among them): the level is measured
        // 187.5 times a second.
        double mean = 0.0;
        for (double r : rms)
            mean += r / static_cast<double>(rms.size());
        auto at = [&](double hz) {
            double re = 0.0, im = 0.0;
            for (size_t i = 0; i < rms.size(); ++i)
            {
                const double ph = 2.0 * 3.14159265358979 * hz * static_cast<double>(i) * 256.0 / 48000.0;
                re += (rms[i] - mean) * std::cos(ph);
                im += (rms[i] - mean) * std::sin(ph);
            }
            return std::sqrt(re * re + im * im);
        };
        double others = 0.0;
        int count = 0;
        for (double hz : { 2.0, 4.0, 6.0, 8.4, 10.0, 12.0, 18.0, 21.0, 24.0 })
        {
            others += at(hz);
            ++count;
        }
        return at(15.0) / std::max(1e-12, others / count);
    };
    const double moving = swells(0.5f), still = swells(0.0f);
    CHECK_MSG(moving > 4.0, moving << " times the other wobbles");
    CHECK_MSG(still < moving / 3.0, still << " without the LFO");
}

TEST("plugin: lanes and LFOs reach a drum's own sound (its Tune)")
{
    // The kick alone; its zero crossings count how high it is tuned.
    auto crossings = [](int source) {
        auto proc = makeProcessor();
        for (int v = 1; v < gristo::kNumParts; ++v)
            setParam(*proc, p::voiceId(p::partMute, v), 1.0f);
        if (source >= 0)
        {
            const int tune = p::parameterTarget(p::voiceId(p::drumTune, 0));
            CHECK(tune >= gristo::mod::kNumTargets);
            setParam(*proc, p::sourceTargetId(source, 0), static_cast<float>(tune));
            setParam(*proc, p::sourceAmountId(source, 0), 0.5f); // up by half the knob: +24 semitones from the middle
            for (int k = 0; k < gristo::kMaxModPoints; ++k)
                p::lanePoint(proc->modPoints, 0, k).store(1.0f);
            setParam(*proc, p::laneId(p::lfoWave, 0), static_cast<float>(gristo::LfoWave::Square));
            setParam(*proc, p::laneId(p::lfoRate, 0), static_cast<float>(gristo::kNumLfoSyncRates - 1)); // 16 bars: up all the way here
        }
        proc->pump(2);
        juce::AudioBuffer<float> buffer(2, 256);
        int n = 0;
        float last = 0.0f;
        for (int b = 0; b < 800; ++b)
        {
            juce::MidiBuffer midi;
            proc->processBlock(buffer, midi);
            for (int i = 0; i < 256; ++i)
            {
                const float s = buffer.getSample(0, i);
                n += (last < 0.0f) != (s < 0.0f) ? 1 : 0;
                last = s;
            }
        }
        return n;
    };
    const int plain = crossings(-1), byLane = crossings(0), byLfo = crossings(gristo::kLfoSourceBase);
    CHECK_MSG(byLane > plain * 3 / 2, byLane << " vs " << plain);
    CHECK_MSG(byLfo > plain * 3 / 2, byLfo << " vs " << plain);
}

TEST("plugin: LFO routings to parameters are saved by name and come back")
{
    auto proc = makeProcessor();
    const int dirt = p::parameterTarget(p::dirt);
    setParam(*proc, p::sourceTargetId(gristo::kLfoSourceBase + 2, 3), static_cast<float>(dirt));
    setParam(*proc, p::sourceAmountId(gristo::kLfoSourceBase + 2, 3), -0.4f);
    setParam(*proc, p::laneId(p::lfoDejaVu, 2), 0.5f);
    juce::MemoryBlock state;
    proc->getStateInformation(state);
    auto other = makeProcessor();
    other->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(juce::roundToInt(getParam(*other, p::sourceTargetId(gristo::kLfoSourceBase + 2, 3))) == dirt);
    CHECK(std::abs(getParam(*other, p::sourceAmountId(gristo::kLfoSourceBase + 2, 3)) + 0.4f) < 1e-4f);
    CHECK(std::abs(getParam(*other, p::laneId(p::lfoDejaVu, 2)) - 0.5f) < 1e-4f);
    const Run run = play(*other, 400);
    CHECK(run.nonFinite == 0 && run.unpaired == 0);
}

TEST("plugin: a Vintage patch loads into a part's parameters and plays; the panel travels with the state")
{
    namespace snd = gristo::sound;
    const auto& patches = snd::vintagePatches();
    for (int i : { 0, 1, 9 })
    {
        auto proc = makeProcessor();
        proc->loadVintagePatch(0, i);
        const snd::SynthParams read = p::readSynthParams(proc->state, 0), want = snd::vintageSynthParams(patches[static_cast<size_t>(i)]);
        CHECK(read.sound == snd::SynthSound::Vintage);
        CHECK(read.filterChoice == want.filterChoice);
        for (auto [a, b] : { std::pair<float, float> { read.cutoff, want.cutoff }, { read.resonance, want.resonance }, { read.envAmount, want.envAmount },
                             { read.attack, want.attack }, { read.release, want.release }, { read.glide, want.glide } })
            CHECK_MSG(std::abs(a - b) < 1e-3f, patches[static_cast<size_t>(i)].name << ": " << a << " vs " << b);
        for (const auto& k : p::vintageKnobs())
            CHECK_MSG(std::abs(read.vintage.*k.field - want.vintage.*k.field) < 2e-3f * (k.max - k.min), patches[static_cast<size_t>(i)].name << " " << k.name);
        CHECK(read.vintage.unison == want.vintage.unison && read.vintage.mono == want.vintage.mono && read.vintage.chorus == want.vintage.chorus);
        setParam(*proc, p::laneId(p::arpOn, 0), 1.0f);
        proc->pump(2);
        const Run run = play(*proc, 600);
        CHECK(run.nonFinite == 0 && run.peak > 0.01f && run.peak <= 1.0f && run.unpaired == 0);
        // Saved and opened again: the same panel.
        juce::MemoryBlock state;
        proc->getStateInformation(state);
        auto other = makeProcessor();
        other->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        CHECK(p::readSynthParams(other->state, 0).vintage == read.vintage);
    }
}

TEST("plugin: editing the Vintage panel on another sound makes the part play it, carried over from that sound")
{
    namespace snd = gristo::sound;
    auto proc = makeProcessor();
    const int chords = snd::kChordSynth;
    setParam(*proc, p::laneId(p::synthSound, chords), static_cast<float>(snd::SynthSound::PolyStrings));
    proc->pump(2);
    CHECK(proc->adoptVintageVoice(chords) == 1);
    proc->pump(2);
    const snd::SynthParams read = p::readSynthParams(proc->state, chords);
    CHECK(read.sound == snd::SynthSound::Vintage);
    snd::SynthParams poly;
    poly.sound = snd::SynthSound::PolyStrings;
    snd::VintagePatch want;
    CHECK(snd::vintageFromSound(poly, want));
    CHECK(read.vintage.unison == want.panel.unison && read.vintage.chorus == want.panel.chorus);
    CHECK(std::abs(read.vintage.interval - want.panel.interval) < 0.01f);
    CHECK(read.filterChoice == want.filter);
    CHECK(proc->adoptVintageVoice(chords) == 0); // already playing it: nothing changes
    // A sound the panel can't express: switched, the panel as it was.
    setParam(*proc, p::laneId(p::synthSound, 0), static_cast<float>(snd::SynthSound::FmRhodes));
    proc->pump(2);
    CHECK(proc->adoptVintageVoice(0) == 2);
    CHECK(p::readSynthParams(proc->state, 0).sound == snd::SynthSound::Vintage);
}

TEST("plugin: Space's knobs reach the mixer, its cuts reach the display, and it all plays")
{
    namespace snd = gristo::sound;
    auto proc = makeProcessor();
    setParam(*proc, p::yieldKit, 0.2f);
    setParam(*proc, p::laneId(p::yieldSynth, snd::kChordSynth), 0.7f);
    setParam(*proc, p::yieldRings, 0.4f);
    setParam(*proc, p::yieldDepth, 18.0f);
    const snd::MixParams mix = p::readMixParams(proc->state);
    for (int v = 0; v < gristo::kNumVoices; ++v)
        CHECK(std::abs(mix.space[snd::kSpaceDrum0 + v] - 0.2f) < 1e-3f); // every drum yields as the kit
    CHECK(std::abs(mix.space[snd::kSpaceSynth0 + snd::kChordSynth] - 0.7f) < 1e-3f);
    CHECK(std::abs(mix.space[snd::kSpaceRings] - 0.4f) < 1e-3f);
    CHECK(mix.space[snd::kSpaceSynth0] == 0.0f);
    CHECK(std::abs(mix.spaceDepthDb - 18.0f) < 0.05f);
    // Every part yielding while the drums and arps play: it ducks somewhere, stays finite.
    for (int synth = 0; synth < snd::kNumSynths; ++synth)
        setParam(*proc, p::laneId(p::yieldSynth, synth), 1.0f);
    setParam(*proc, p::laneId(p::arpOn, 0), 1.0f);
    proc->pump(2);
    const Run run = play(*proc, 600);
    CHECK(run.nonFinite == 0 && run.peak > 0.01f && run.peak <= 1.0f);
    float deepest = 0.0f;
    for (const auto& cut : proc->displaySpaceCut)
        deepest = std::min(deepest, cut.load());
    CHECK(deepest < -0.5f);
}

TEST("plugin: each drum yields as the kit does give or take its own knob; Time reaches the mixer; an old Speed carries over")
{
    namespace snd = gristo::sound;
    auto proc = makeProcessor();
    setParam(*proc, p::yieldKit, 0.4f);
    setParam(*proc, p::voiceId(p::drumYield, 1), 1.0f); // the snare: as much again
    setParam(*proc, p::voiceId(p::drumYield, 0), 0.0f); // the kick: none
    setParam(*proc, p::yieldTime, 1.0f);
    const snd::MixParams mix = p::readMixParams(proc->state);
    CHECK(std::abs(mix.space[snd::kSpaceDrum0 + 1] - 1.0f) < 1e-3f);
    CHECK(mix.space[snd::kSpaceDrum0] == 0.0f);
    CHECK(std::abs(mix.space[snd::kSpaceDrum0 + 2] - 0.4f) < 1e-3f);
    CHECK(mix.space[snd::kSpaceSynth0] == 0.0f);
    CHECK(mix.spaceTime == 1.0f);
    CHECK(proc->state.getParameter(p::yieldTime)->getText(1.0f, 16) == juce::String(juce::CharPointer_UTF8("\xe2\x88\x9e")));

    // A project saved with Yield's Speed (and no Time): its release is kept.
    juce::MemoryBlock state;
    proc->getStateInformation(state);
    auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    CHECK(xml != nullptr);
    if (xml == nullptr)
        return;
    for (auto* child = xml->getFirstChildElement(); child != nullptr;)
    {
        auto* next = child->getNextElement();
        if (child->getStringAttribute("id") == p::yieldTime)
            xml->removeChildElement(child, true);
        else if (child->getStringAttribute("id") == p::yieldSpeed)
            child->setAttribute("value", 1.0); // 25 ms
        child = next;
    }
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary(*xml, old);
    GristoProcessor loaded;
    loaded.setStateInformation(old.getData(), static_cast<int>(old.getSize()));
    CHECK(std::abs(snd::spaceReleaseSeconds(p::readMixParams(loaded.state).spaceTime) - 0.025f) < 0.001f);
}

TEST("plugin: a drum's Shape and Layer reach the kit, and a layered, shaped kit plays")
{
    namespace snd = gristo::sound;
    auto proc = makeProcessor();
    setParam(*proc, p::voiceId(p::drumResonance, 1), 0.8f);
    setParam(*proc, p::voiceId(p::drumFilterEnv, 1), -0.5f);
    setParam(*proc, p::voiceId(p::drumAttack, 1), 0.3f);
    setParam(*proc, p::voiceId(p::drumVelocity, 1), 0.0f);
    setParam(*proc, p::voiceId(p::drumCrush, 1), 0.6f);
    setParam(*proc, p::voiceId(p::drumLayer, 1), 1.0f + static_cast<float>(snd::DrumEngine::Clap));
    setParam(*proc, p::voiceId(p::drumLayerLevel, 1), 0.7f);
    setParam(*proc, p::voiceId(p::drumLayerTune, 1), -5.0f);
    setParam(*proc, p::voiceId(p::drumFilter, 1), 1.0f);
    const snd::KitParams kit = p::readKitParams(proc->state);
    const auto& t = kit.voice[1];
    CHECK(std::abs(t.resonance - 0.8f) < 1e-3f && std::abs(t.filterEnv + 0.5f) < 1e-3f && std::abs(t.attack - 0.3f) < 1e-3f);
    CHECK(t.velocity == 0.0f && std::abs(t.crush - 0.6f) < 1e-3f);
    CHECK(t.layer == static_cast<int>(snd::DrumEngine::Clap));
    CHECK(std::abs(t.layerLevel - 0.7f) < 1e-3f && std::abs(t.layerTune + 5.0f) < 0.05f);
    CHECK(kit.voice[0].layer == -1);
    // Every drum on a new engine with a layer from the new ones: it plays, finite.
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        setParam(*proc, p::voiceId(p::drumEngine, v), 1.0f + static_cast<float>(static_cast<int>(snd::DrumEngine::FmDrum) + v));
        setParam(*proc, p::voiceId(p::drumLayer, v), 1.0f + static_cast<float>(static_cast<int>(snd::DrumEngine::Tabla) + v % 2));
    }
    proc->pump(2);
    const Run run = play(*proc, 600);
    CHECK(run.nonFinite == 0 && run.peak > 0.01f && run.peak <= 1.0f);
}

namespace {
struct HeardNote
{
    juce::int64 at;
    int channel, note;
};
// Plays blocks of 256 from `from` (in samples), feeding MIDI in at absolute sample
// times, and returns the note-ons that come out.
std::vector<HeardNote> playWithInput(GristoProcessor& proc, juce::int64 from, int blocks, const std::vector<std::pair<juce::int64, juce::MidiMessage>>& input,
                                     float* peak = nullptr)
{
    std::vector<HeardNote> heard;
    juce::AudioBuffer<float> buffer(2, 256);
    for (int b = 0; b < blocks; ++b)
    {
        const juce::int64 start = from + static_cast<juce::int64>(b) * 256;
        juce::MidiBuffer midi;
        for (const auto& [at, m] : input)
            if (at >= start && at < start + 256)
                midi.addEvent(m, static_cast<int>(at - start));
        proc.processBlock(buffer, midi);
        if (peak != nullptr)
            *peak = std::max(*peak, buffer.getMagnitude(0, 256));
        for (const auto meta : midi)
            if (meta.getMessage().isNoteOn())
                heard.push_back({ start + meta.samplePosition, meta.getMessage().getChannel(), meta.getMessage().getNoteNumber() });
    }
    return heard;
}

int countNote(const std::vector<HeardNote>& heard, int note, juce::int64 from = 0, juce::int64 to = std::numeric_limits<juce::int64>::max())
{
    return static_cast<int>(std::count_if(heard.begin(), heard.end(), [&](const HeardNote& h) { return h.note == note && h.at >= from && h.at < to; }));
}

// A processor where the map plays nothing, so every drum hit heard is a pad's.
std::unique_ptr<GristoProcessor> quietKit(bool running)
{
    auto proc = makeProcessor();
    setParam(*proc, p::freeRun, running ? 1.0f : 0.0f);
    setParam(*proc, p::freeTempo, 120.0f);
    for (int v = 0; v < gristo::kNumVoices; ++v)
        setParam(*proc, p::voiceId(p::fill, v), 0.0f);
    setParam(*proc, p::humanize, 0.0f);
    return proc;
}
} // namespace

TEST("plugin: pads play the drums from MIDI at once, on their channel only, and leave the arps alone")
{
    auto proc = quietKit(false);
    const int snareOut = static_cast<int>(getParam(*proc, p::voiceId(p::note, 1)));
    const int pad = static_cast<int>(getParam(*proc, p::voiceId(p::padNote, 1)));
    CHECK(pad == 37);
    float peak = 0.0f;
    auto heard = playWithInput(*proc, 0, 40, { { 1000, juce::MidiMessage::noteOn(10, pad, 0.8f) }, { 2000, juce::MidiMessage::noteOff(10, pad) } }, &peak);
    CHECK(countNote(heard, snareOut) == 1);
    CHECK(!heard.empty() && heard.front().at == 1000); // sample-accurate, stopped or not
    CHECK(peak > 0.01f);
    CHECK(proc->displayArpInputCount[0].load() == 0);
    // The same note on another channel is a note for the arps, not a drum.
    heard = playWithInput(*proc, 40 * 256, 8, { { 40 * 256 + 10, juce::MidiMessage::noteOn(1, pad, 0.8f) } });
    CHECK(countNote(heard, snareOut) == 0);
    CHECK(proc->displayArpInputCount[0].load() == 1);
    // Pads off: the note goes to the arps too.
    setParam(*proc, p::padChannel, 0.0f);
    heard = playWithInput(*proc, 48 * 256, 8, { { 48 * 256 + 10, juce::MidiMessage::noteOn(10, pad, 0.8f) } });
    CHECK(countNote(heard, snareOut) == 0);
}

TEST("plugin: Pad Record overdubs what is played, once, and plays it back as played or on the grid")
{
    auto proc = quietKit(true);
    setParam(*proc, p::padRecord, 1.0f);
    setParam(*proc, p::padQuantize, 0.0f);
    proc->pump(30);
    const int snareOut = static_cast<int>(getParam(*proc, p::voiceId(p::note, 1)));
    // 120 bpm at 48 kHz: a 16th is 6000 samples, the 32-step pattern 192000.
    constexpr juce::int64 kStep = 6000, kPattern = 32 * kStep;
    const juce::int64 hitAt = 4 * kStep + kStep / 4 + 37; // a quarter of a step behind step 4
    auto heard = playWithInput(*proc, 0, 1000, { { hitAt, juce::MidiMessage::noteOn(10, 37, 0.5f) }, { hitAt + 900, juce::MidiMessage::noteOff(10, 37) } });
    // Heard once while played (the engine doesn't play the step again on its way past)...
    CHECK(countNote(heard, snareOut, 0, kPattern) == 1);
    const auto played = gristo::decodeCircleStep(proc->playedStep(1, 4));
    CHECK(played.on && std::abs(played.velocity - 64) <= 1);
    CHECK_MSG(played.nudge >= 5 && played.nudge <= 7, "nudge " << played.nudge);
    for (int k = 0; k < gristo::kPatternSteps; ++k)
        CHECK(k == 4 || !gristo::decodeCircleStep(proc->playedStep(1, k)).on);
    // ...and every pass after, where it was played.
    juce::int64 again = -1;
    for (const auto& h : heard)
        if (h.note == snareOut && h.at >= kPattern)
            again = h.at;
    CHECK_MSG(std::abs(again - (hitAt + kPattern)) < 60, "second pass at " << again - kPattern << " vs " << hitAt);
    // Quantize 100 %: on the step.
    setParam(*proc, p::padQuantize, 1.0f);
    setParam(*proc, p::padRecord, 0.0f);
    heard = playWithInput(*proc, 1000 * 256, 800, {});
    again = -1;
    for (const auto& h : heard)
        if (h.note == snareOut && again < 0)
            again = h.at % kPattern;
    CHECK_MSG(std::abs(again - 4 * kStep) < 60, "quantized at " << again);
    // The take is one undo step; undo takes it back.
    proc->pump(30);
    CHECK(proc->canUndo());
    proc->undo();
    CHECK(!gristo::decodeCircleStep(proc->playedStep(1, 4)).on);
    proc->redo();
    CHECK(gristo::decodeCircleStep(proc->playedStep(1, 4)).on);
    // Saved and opened again: still there. Cleared: gone.
    juce::MemoryBlock state;
    proc->getStateInformation(state);
    auto other = makeProcessor();
    other->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(other->playedStep(1, 4) == proc->playedStep(1, 4));
    proc->clearPlayed(-1);
    CHECK(proc->playedStep(1, 4) == 0);
}

TEST("plugin: note repeat rolls a held pad on the grid, records each hit, and fast rates as rolls")
{
    auto proc = quietKit(true);
    setParam(*proc, p::padRepeat, 1.0f);
    setParam(*proc, p::padRate, 2.0f); // 1/16
    setParam(*proc, p::padRecord, 1.0f);
    const int hatOut = static_cast<int>(getParam(*proc, p::voiceId(p::note, 2)));
    constexpr juce::int64 kStep = 6000;
    // Held from step 8 for two beats (8 steps): the press, then a hit on each 16th after it.
    auto heard = playWithInput(*proc, 0, 420, { { 8 * kStep, juce::MidiMessage::noteOn(10, 38, 0.9f) }, { 16 * kStep, juce::MidiMessage::noteOff(10, 38) } });
    CHECK_MSG(countNote(heard, hatOut, 0, 17 * kStep) == 8, countNote(heard, hatOut, 0, 17 * kStep) << " hat hits");
    for (int k = 8; k < 16; ++k)
        CHECK_MSG(gristo::decodeCircleStep(proc->playedStep(2, k)).on, "step " << k);
    CHECK(!gristo::decodeCircleStep(proc->playedStep(2, 16)).on);
    // 1/32: two hits a step, recorded as a roll of two.
    proc->clearPlayed(-1);
    setParam(*proc, p::padRate, 4.0f);
    constexpr juce::int64 from = 420 * 256;
    heard = playWithInput(*proc, from, 100, { { from + 100, juce::MidiMessage::noteOn(10, 38, 0.9f) },
                                              { from + 100 + 3 * kStep, juce::MidiMessage::noteOff(10, 38) } });
    CHECK(countNote(heard, hatOut, from, from + 3 * kStep + 200) >= 6);
    int rolls = 0;
    for (int k = 0; k < gristo::kPatternSteps; ++k)
        rolls += gristo::decodeCircleStep(proc->playedStep(2, k)).repeat == 2 ? 1 : 0;
    CHECK(rolls >= 2);
    // Stopped: it still rolls, from the press.
    auto stopped = quietKit(false);
    setParam(*stopped, p::padRepeat, 1.0f);
    heard = playWithInput(*stopped, 0, 100, { { 500, juce::MidiMessage::noteOn(10, 38, 0.9f) }, { 500 + 4 * kStep, juce::MidiMessage::noteOff(10, 38) } });
    CHECK_MSG(countNote(heard, hatOut) == 4, countNote(heard, hatOut) << " hits stopped");
}

TEST("plugin: the on-screen pads play like MIDI ones")
{
    auto proc = quietKit(false);
    const int kickOut = static_cast<int>(getParam(*proc, p::voiceId(p::note, 0)));
    proc->pressPad(0, 0.7f);
    auto heard = playWithInput(*proc, 0, 4, {});
    proc->releasePad(0);
    heard = playWithInput(*proc, 4 * 256, 4, {});
    CHECK(countNote(heard, kickOut) == 0);
    proc->pressPad(0, 0.7f);
    heard = playWithInput(*proc, 8 * 256, 4, {});
    CHECK(countNote(heard, kickOut) == 1);
}

namespace {

struct HardwareOut
{
    int clocks = 0, starts = 0, stops = 0, continues = 0, positions = 0;
    std::vector<juce::MidiMessage> ccs;
    std::set<int> noteChannels;
    std::vector<int> clockSamples; // absolute sample of each clock pulse
};

void collectHardware(GristoProcessor& proc, int blocks, HardwareOut& out, juce::int64& sample, int blockSize = 256)
{
    juce::AudioBuffer<float> buffer(2, blockSize);
    for (int b = 0; b < blocks; ++b, sample += blockSize)
    {
        juce::MidiBuffer midi;
        proc.processBlock(buffer, midi);
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            if (m.isMidiClock())
            {
                ++out.clocks;
                out.clockSamples.push_back(static_cast<int>(sample + meta.samplePosition));
            }
            out.starts += m.isMidiStart() ? 1 : 0;
            out.stops += m.isMidiStop() ? 1 : 0;
            out.continues += m.isMidiContinue() ? 1 : 0;
            out.positions += m.isSongPositionPointer() ? 1 : 0;
            if (m.isController())
                out.ccs.push_back(m);
            if (m.isNoteOn())
                out.noteChannels.insert(m.getChannel());
        }
    }
}

} // namespace

TEST("plugin: the Digitone edition sends MIDI only, on a channel per track, with defaults for it")
{
    GristoProcessor dn(p::Edition::Digitone);
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        CHECK(juce::roundToInt(getParam(dn, p::voiceId(p::voiceChannel, v))) == v + 1);
        CHECK(juce::roundToInt(getParam(dn, p::voiceId(p::note, v))) == 60);
    }
    for (int a = 0; a < gristo::kNumArps; ++a)
        CHECK(juce::roundToInt(getParam(dn, p::laneId(p::arpChannel, a))) == gristo::kNumVoices + 1 + a);
    CHECK(juce::roundToInt(getParam(dn, p::chordChannel)) == gristo::kNumVoices + gristo::kNumArps + 1);
    CHECK(getParam(dn, p::clockOut) > 0.5f);
    CHECK(getParam(dn, p::kitOn) < 0.5f);
    // The same parameter ids as the full edition: presets and projects travel between them.
    GristoProcessor full;
    CHECK(full.getParameters().size() == dn.getParameters().size());
    CHECK(getParam(full, p::clockOut) < 0.5f);

    // Even switched on, the kit stays silent: the Digitone makes the sound.
    dn.prepareToPlay(48000.0, 256);
    setParam(dn, p::kitOn, 1.0f);
    setParam(dn, p::freeRun, 1.0f);
    setParam(dn, p::laneId(p::arpOn, 0), 1.0f);
    setParam(dn, p::laneId(p::arpMode, 0), 1.0f);
    const auto run = play(dn, 400);
    CHECK_MSG(run.peak < 1.0e-4f, "peak " << run.peak);
    int drumNotes = 0;
    for (int ch = 1; ch <= gristo::kNumVoices; ++ch)
        drumNotes += run.noteOns[static_cast<size_t>(ch)];
    CHECK(drumNotes > 10);
    CHECK(run.noteOns[gristo::kNumVoices + 1] > 0); // Arp 1 on track 7
    CHECK(run.unpaired == 0);
}

TEST("plugin: the Digitone edition's audio input is off to begin with, and on, changes nothing it sends")
{
    GristoProcessor full;
    CHECK(full.getBusCount(true) == 0);
    std::array<std::vector<std::pair<int, std::vector<juce::uint8>>>, 2> sent;
    for (const bool on : { false, true })
    {
        GristoProcessor dn(p::Edition::Digitone);
        CHECK(dn.getMainBusNumInputChannels() == 0);
        if (on)
        {
            auto layout = dn.getBusesLayout();
            layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
            CHECK(dn.setBusesLayout(layout));
        }
        setParam(dn, p::chordKey, 0.0f);
        setParam(dn, p::freeRun, 1.0f);
        dn.prepareToPlay(48000.0, 256);
        juce::AudioBuffer<float> buffer(2, 256);
        float out = 0.0f;
        for (int b = 0; b < 600; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i)
                    buffer.setSample(ch, i, 0.4f * std::sin(0.05f * static_cast<float>(b * 256 + i)));
            juce::MidiBuffer midi;
            dn.processBlock(buffer, midi);
            out = std::max(out, buffer.getMagnitude(0, 256));
            for (const auto m : midi)
                sent[on ? 1 : 0].push_back({ b * 256 + m.samplePosition, { m.data, m.data + m.numBytes } });
        }
        CHECK_MSG(out < 1.0e-4f, "the input leaked out: " << out);
        CHECK((dn.liveInput.takePeak(0) > 0.3f) == on);
        dn.useLoops();
        setParam(dn, p::loopLiveLevel, on ? 0.8f : 0.0f);
        juce::MidiBuffer midi;
        buffer.clear();
        buffer.setSample(0, 200, 0.5f);
        for (int b = 0; b < 8; ++b)
        {
            buffer.clear();
            buffer.setSample(0, 200, 0.5f);
            dn.processBlock(buffer, midi);
        }
        CHECK((buffer.getSample(0, 200) > 0.4f) == on); // the live channel: the input, in its place
    }
    CHECK(sent[0].size() > 100 && sent[0] == sent[1]);
}

TEST("plugin: loops: the input kept in time however late it comes; presets, scenes and undo leave them alone")
{
    GristoProcessor dn(p::Edition::Digitone);
    auto layout = dn.getBusesLayout();
    layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    CHECK(dn.setBusesLayout(layout));
    dn.prepareToPlay(48000.0, 256);
    setParam(dn, p::freeTempo, 120.0f);
    setParam(dn, p::loopLate, 20.0f); // ms: 960 samples
    setParam(dn, p::loopLength, 1.0f); // one bar
    CHECK(dn.looper() == nullptr); // takes no memory before it is used
    dn.loopAction(ControlTarget::LoopPress, 0);
    CHECK(dn.looper() != nullptr);
    setParam(dn, p::freeRun, 1.0f);
    juce::AudioBuffer<float> buffer(2, 256);
    std::vector<float> out;
    int song = 0;
    auto run = [&](double bars, bool tick) {
        for (int n = static_cast<int>(bars * 96000.0); n > 0; n -= 256)
        {
            juce::MidiBuffer midi;
            buffer.clear();
            for (int i = 0; i < 256 && tick; ++i)
                if (const int in = (song + i) % 96000; in >= 24960 && in < 24960 + 400) // played on beat 2, heard 960 later
                    buffer.setSample(0, i, 0.5f * std::sin(0.1f * static_cast<float>(in - 24960)));
            dn.processBlock(buffer, midi);
            for (int i = 0; i < 256; ++i)
                out.push_back(buffer.getSample(0, i));
            song += 256;
        }
    };
    run(1.5, true);
    CHECK(dn.looper()->state(0) == gristo::sound::LoopState::Playing);
    run(1.5, false);
    int first = -1; // where in the bar the loop sounds
    for (int i = 2 * 96000; i < 3 * 96000 && first < 0; ++i)
        if (std::abs(out[static_cast<size_t>(i)]) > 0.02f)
            first = i % 96000;
    CHECK_MSG(std::abs(first - 24000) < 8, "the loop's hit is at " << first);

    // A preset or a scene never touches what is looping.
    setParam(dn, p::laneId(p::loopLevel, 0), 0.4f);
    const auto before = dn.presets.captureSnapshot();
    setParam(dn, p::laneId(p::loopLevel, 0), 0.6f);
    setParam(dn, p::loopTune, 0.7f);
    dn.presets.applySnapshot(before);
    CHECK(std::abs(dn.state.getRawParameterValue(p::laneId(p::loopLevel, 0))->load() - 0.6f) < 1.0e-4f);
    CHECK(std::abs(dn.state.getRawParameterValue(p::loopTune)->load() - 0.7f) < 1.0e-4f);
    // A project that used the loops listens again as soon as it opens.
    juce::MemoryBlock saved;
    dn.getStateInformation(saved);
    GristoProcessor again(p::Edition::Digitone);
    CHECK(again.looper() == nullptr);
    again.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    CHECK(again.looper() != nullptr);
    dn.loopAction(ControlTarget::LoopClear, 0);
    run(0.1, false);
    CHECK(dn.looper()->state(0) == gristo::sound::LoopState::Empty);
}

TEST("plugin: the full Gristo loops its own sound")
{
    GristoProcessor full;
    full.prepareToPlay(48000.0, 256);
    full.useLoops();
    setParam(full, p::freeTempo, 120.0f);
    setParam(full, p::freeRun, 1.0f);
    setParam(full, p::loopLength, 1.0f);
    juce::AudioBuffer<float> buffer(2, 256);
    auto run = [&](double bars) {
        float peak = 0.0f;
        for (int n = static_cast<int>(bars * 96000.0); n > 0; n -= 256)
        {
            juce::MidiBuffer midi;
            full.processBlock(buffer, midi);
            peak = std::max(peak, buffer.getMagnitude(0, 256));
        }
        return peak;
    };
    CHECK(run(1.2) > 0.05f);
    full.loopAction(ControlTarget::LoopKeep, 1); // the bar just played, without having planned it
    run(0.1);
    CHECK(full.looper()->state(0) == gristo::sound::LoopState::Playing);
    setParam(full, p::kitOn, 0.0f);
    run(0.5);
    CHECK(run(1.0) > 0.05f); // it goes on without the band
}

TEST("plugin: the loops' effects: every control arrives, and the lanes can move the knobs")
{
    GristoProcessor full;
    setParam(full, p::loopReverbKind, 6.0f);
    setParam(full, p::loopReverbMedium, 3.0f);
    setParam(full, p::loopFreeze, 1.0f);
    setParam(full, p::laneId(p::loopEchoStep, 0), 7.0f);
    setParam(full, p::laneId(p::loopEchoStep, 1), 0.0f);
    setParam(full, p::loopTape, 5.0f);
    setParam(full, p::loopFilter, 3.0f);
    const juce::String knobs[] = { p::loopReverbRoom, p::loopReverbSmear, p::loopReverbCharacter, p::loopReverbTone, p::loopEchoTone, p::loopEchoWobble,
                                   p::loopTapeAge, p::loopTapeDrive, p::loopFilterCutoff, p::loopFilterRing, p::loopFilterTouch };
    float v = 0.11f;
    for (const auto& id : knobs)
        setParam(full, id, v += 0.05f);
    float late = 0.0f;
    gristo::TuneFollow follow {};
    const auto l = p::readLooperParams(full.state, late, follow);
    CHECK(l.reverbKind == 6 && l.reverbMedium == 3 && l.freeze && l.echoKind == 1);
    CHECK(l.echoStep2 == 12 && l.echoStep3 == -24 && l.tape == 5 && l.filter == 3);
    v = 0.11f;
    for (const float got : { l.reverbRoom, l.reverbSmear, l.reverbCharacter, l.reverbTone, l.echoTone, l.echoWobble, l.tapeAge, l.tapeDrive, l.filterCutoff, l.filterRing,
                             l.filterTouch })
        CHECK_MSG(std::abs(got - (v += 0.05f)) < 0.002f, got << " not " << v);
    for (const auto& id : knobs)
        CHECK_MSG(p::parameterTarget(id) >= 0, id.toStdString() << " can't be moved");
}

TEST("plugin: MIDI clock: Start, 24 pulses a beat on their samples, once each, then Stop")
{
    auto proc = std::make_unique<GristoProcessor>(p::Edition::Digitone);
    proc->prepareToPlay(48000.0, 256);
    setParam(*proc, p::freeTempo, 120.0f);
    HardwareOut out;
    juce::int64 sample = 0;
    collectHardware(*proc, 10, out, sample); // stopped: nothing
    CHECK(out.clocks == 0 && out.starts == 0 && out.stops == 0);
    setParam(*proc, p::freeRun, 1.0f);
    const juce::int64 from = sample;
    collectHardware(*proc, 750, out, sample); // 4 s at 120 bpm: 8 beats
    CHECK(out.starts == 1 && out.continues == 0);
    CHECK_MSG(std::abs(out.clocks - 8 * 24) <= 1, out.clocks << " clocks");
    // Evenly spaced: 48000 * 0.5 / 24 = 1000 samples apart, to the sample.
    int worst = 0;
    for (size_t i = 1; i < out.clockSamples.size(); ++i)
        worst = std::max(worst, std::abs(out.clockSamples[i] - out.clockSamples[i - 1] - 1000));
    CHECK_MSG(worst <= 1, "clock jitter " << worst << " samples");
    CHECK(out.clockSamples.front() - from < 2);
    setParam(*proc, p::freeRun, 0.0f);
    collectHardware(*proc, 4, out, sample);
    CHECK(out.stops == 1);
    const int clocksAtStop = out.clocks;
    collectHardware(*proc, 20, out, sample);
    CHECK(out.clocks == clocksAtStop);

    // Switched off: no clock, no transport.
    setParam(*proc, p::clockOut, 0.0f);
    setParam(*proc, p::freeRun, 1.0f);
    HardwareOut off;
    collectHardware(*proc, 100, off, sample);
    CHECK(off.clocks == 0 && off.starts == 0 && off.positions == 0);
}

TEST("plugin: a lane with a CC number sends its curve on its channel, only when it changes")
{
    auto proc = std::make_unique<GristoProcessor>(p::Edition::Digitone);
    proc->prepareToPlay(48000.0, 256);
    setParam(*proc, p::freeTempo, 120.0f);
    // Lane 1: a ramp over a bar, 16 steps; lane 2: flat; lane 3 has no CC.
    for (int k = 0; k < gristo::kMaxModPoints; ++k)
    {
        p::lanePoint(proc->modPoints, 0, k).store(static_cast<float>(k % 16) / 15.0f);
        p::lanePoint(proc->modPoints, 1, k).store(0.5f);
        p::lanePoint(proc->modPoints, 2, k).store(static_cast<float>(k % 2));
    }
    setParam(*proc, p::laneId(p::laneCc, 0), 74.0f);
    setParam(*proc, p::laneId(p::laneCcChannel, 0), 3.0f);
    setParam(*proc, p::laneId(p::laneCc, 1), 20.0f);
    setParam(*proc, p::freeRun, 1.0f);
    HardwareOut out;
    juce::int64 sample = 0;
    collectHardware(*proc, 375, out, sample); // one bar at 120 bpm
    int ramp = 0, flat = 0, other = 0, lastValue = -1;
    bool rising = true;
    for (const auto& m : out.ccs)
    {
        if (m.getControllerNumber() == 74 && m.getChannel() == 3)
        {
            ++ramp;
            rising = rising && m.getControllerValue() > lastValue;
            lastValue = m.getControllerValue();
        }
        else if (m.getControllerNumber() == 20 && m.getChannel() == 1)
            ++flat;
        else
            ++other;
    }
    CHECK_MSG(ramp >= 15 && ramp <= 16, ramp << " ramp CCs");
    CHECK(rising);
    CHECK(lastValue == 127);
    CHECK_MSG(flat == 1, flat << " flat CCs"); // sent once, at the start
    CHECK(other == 0);
}

TEST("plugin: the Digitone lane targets are valid CCs, each found again by its CC and channel")
{
    std::set<std::pair<int, bool>> seen;
    for (const auto& t : digitone::kCcTargets)
    {
        CHECK(t.cc >= 1 && t.cc <= 127);
        CHECK_MSG(seen.insert({ t.cc, t.fx }).second, t.name << " shares CC " << t.cc);
        const auto* found = digitone::findTarget(t.cc, t.fx ? digitone::kFxChannel : 1);
        CHECK(found == &t);
    }
    // Gristo's ten tracks stay clear of the FX channel.
    GristoProcessor dn(p::Edition::Digitone);
    for (int part = 0; part < gristo::kNumVoices; ++part)
        CHECK(juce::roundToInt(getParam(dn, p::voiceId(p::voiceChannel, part))) != digitone::kFxChannel);
    CHECK(juce::roundToInt(getParam(dn, p::chordChannel)) != digitone::kFxChannel);
}

TEST("plugin: played by Keys, the chords sound while stopped too, and nothing else does")
{
    auto proc = std::make_unique<GristoProcessor>();
    proc->prepareToPlay(48000.0, 256);
    setParam(*proc, p::freeRun, 0.0f);
    setParam(*proc, p::chordOn, 1.0f);
    setParam(*proc, p::chordMode, 1.0f); // Keys
    setParam(*proc, p::laneId(p::arpOn, 0), 1.0f);
    setParam(*proc, p::laneId(p::arpMode, 0), 1.0f);
    proc->pump(2);
    const int chordChannel = static_cast<int>(getParam(*proc, p::chordChannel));
    int ons = 0, offs = 0, others = 0;
    auto run = [&](int blocks, std::function<void()> before) {
        juce::AudioBuffer<float> buffer(2, 256);
        float peak = 0.0f;
        for (int b = 0; b < blocks; ++b)
        {
            if (b == 0 && before)
                before();
            juce::MidiBuffer midi;
            proc->processBlock(buffer, midi);
            peak = std::max(peak, buffer.getMagnitude(0, 256));
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();
                if (m.getChannel() == chordChannel)
                {
                    ons += m.isNoteOn() ? 1 : 0;
                    offs += m.isNoteOff() ? 1 : 0;
                }
                else if (m.isNoteOn())
                    ++others;
            }
        }
        return peak;
    };
    // The on-screen keys (they join MIDI in): D1 down, the chord at once and audible.
    const float heard = run(40, [&] { proc->keyboardState.noteOn(1, 38, 0.8f); });
    CHECK_MSG(ons == 4 && offs == 0, ons << " ons " << offs << " offs");
    CHECK(heard > 0.01f);
    CHECK(others == 0); // the drums and arps wait for Play
    run(40, [&] { proc->keyboardState.noteOff(1, 38, 0.0f); });
    CHECK(offs == 4);
    // Held into Play: the chord carries on, nothing hangs, and the rest starts.
    ons = offs = 0;
    run(10, [&] { proc->keyboardState.noteOn(1, 40, 0.8f); });
    run(200, [&] { setParam(*proc, p::freeRun, 1.0f); });
    run(10, [&] { proc->keyboardState.noteOff(1, 40, 0.0f); });
    CHECK_MSG(ons == offs && ons > 0, ons << " ons " << offs << " offs");
    CHECK(others > 0);
}

TEST("plugin: an arp's clock reaches the engine, and a project from before it steps on the drums")
{
    auto proc = makeProcessor();
    setParam(*proc, p::laneId(p::arpClock, 1), static_cast<float>(gristo::ArpClock::Eighth));
    auto params = p::readEngineParams(proc->state, proc->modPoints);
    CHECK(params.arps[1].clock == gristo::ArpClock::Eighth);
    CHECK(params.arps[0].clock == gristo::ArpClock::Drums);

    juce::MemoryBlock state;
    proc->getStateInformation(state);
    auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    CHECK(xml != nullptr);
    if (xml == nullptr)
        return;
    for (auto* child = xml->getFirstChildElement(); child != nullptr;)
    {
        auto* next = child->getNextElement();
        if (child->getStringAttribute("id") == p::laneId(p::arpClock, 1))
            xml->removeChildElement(child, true);
        child = next;
    }
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary(*xml, old);
    GristoProcessor loaded;
    loaded.setStateInformation(old.getData(), static_cast<int>(old.getSize()));
    CHECK(p::readEngineParams(loaded.state, loaded.modPoints).arps[1].clock == gristo::ArpClock::Drums);
}

TEST("plugin: amounts read and are typed in percent, with the same values and defaults behind them")
{
    auto proc = makeProcessor();
    for (const auto& id : { p::voiceId(p::fill, 0), juce::String(p::chaos), juce::String(p::humanize), juce::String(p::dynamics), juce::String(p::kitGain) })
    {
        auto* param = proc->state.getParameter(id);
        CHECK(param != nullptr && param->getText(param->convertTo0to1(0.4f), 32).containsChar('%'));
        CHECK(param != nullptr && std::abs(param->convertFrom0to1(param->getValueForText("40%")) - 0.4f) < 0.001f);
    }
    CHECK(std::abs(getParam(*proc, p::dynamics) - 0.6f) < 0.001f && std::abs(getParam(*proc, p::kitGain) - 0.7f) < 0.001f);
}

TEST("plugin: the Digitone edition starts on a progression, and trying a chord sends it to the chords' track")
{
    GristoProcessor dn(p::Edition::Digitone);
    CHECK(juce::roundToInt(getParam(dn, p::chordMode)) == static_cast<int>(gristo::HarmonyMode::Progression));
    CHECK(gristo::Chords::progressionLength(p::readEngineParams(dn.state, dn.modPoints).chords) == 4);
    CHECK(getParam(dn, p::laneId(p::arpMode, 0)) > 0.5f); // Generate
    GristoProcessor full;
    CHECK(gristo::Chords::progressionLength(p::readEngineParams(full.state, full.modPoints).chords) == 0);

    dn.prepareToPlay(48000.0, 256);
    juce::AudioBuffer<float> buffer(2, 256);
    std::vector<int> held;
    int ons = 0, wrongChannel = 0, sounded = 0;
    auto run = [&](int blocks) {
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer midi;
            dn.processBlock(buffer, midi);
            sounded += buffer.getMagnitude(0, 256) > 1.0e-4f ? 1 : 0;
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();
                if (!m.isNoteOnOrOff())
                    continue;
                wrongChannel += m.getChannel() == 10 ? 0 : 1;
                if (m.isNoteOn())
                {
                    ++ons;
                    held.push_back(m.getNoteNumber());
                }
                else
                    held.erase(std::remove(held.begin(), held.end(), m.getNoteNumber()), held.end());
            }
        }
    };
    dn.auditionChord(gristo::cellCode(0, 0));
    run(4);
    CHECK_MSG(ons >= 3 && !held.empty(), ons << " notes");
    dn.auditionRelease();
    run(400);
    CHECK(held.empty());
    // A progression tried while stopped: both chords, one after the other, all let go.
    ons = 0;
    dn.auditionSequence({ { gristo::cellCode(0, 0), 1 }, { gristo::cellCode(1, 0), 1 } });
    run(500);
    CHECK_MSG(ons >= 6, ons << " notes");
    CHECK(held.empty());
    CHECK(wrongChannel == 0);
    CHECK(sounded == 0);
}

TEST("plugin: Gristo's factory presets keep their chords in the Digitone edition, written out as a progression")
{
    GristoProcessor dn(p::Edition::Digitone), full;
    int withChords = 0;
    for (int i = 0; i < static_cast<int>(PresetManager::factoryPresets().size()); ++i)
    {
        dn.presets.loadFactory(i);
        full.presets.loadFactory(i);
        const auto a = p::readEngineParams(dn.state, dn.modPoints), b = p::readEngineParams(full.state, full.modPoints);
        for (size_t arp = 0; arp < a.arps.size(); ++arp)
            CHECK(a.arps[arp].mode == b.arps[arp].mode);
        if (!b.chords.enabled || b.chords.mode != gristo::HarmonyMode::Wander)
            continue;
        ++withChords;
        CHECK(a.chords.mode == gristo::HarmonyMode::Progression);
        // The first phrase is the same, chord by chord.
        for (int step = 0; step < gristo::Chords::phraseSteps(b.chords); ++step)
        {
            const auto x = gristo::Chords::positionAt(a.chords, step).cell, y = gristo::Chords::positionAt(b.chords, step).cell;
            CHECK_MSG(x.column == y.column && x.row == y.row, "preset " << i << " step " << step);
        }
        CHECK(!dn.presets.isDirty());
    }
    CHECK(withChords > 0);
}
