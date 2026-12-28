#include "PluginProcessor.h"

#include <map>

#include "PluginEditor.h"

#include <tuple>

namespace p = gristo::params;

namespace {
constexpr int kAuditionId = 4096; // audition notes: ids apart from the MIDI notes the chords play
// Version 2 renumbered the parts, synths and modulation targets: older projects open
// with the default patch instead of a scrambled one.
constexpr int kStateVersion = 3; // 3: harmony map instead of chord slots, big knobs
} // namespace

// The Digitone edition can take audio in. The bus starts switched off, so the app opens
// without asking for the microphone and an input that fails can't stop the sequencer.
juce::AudioProcessor::BusesProperties GristoProcessor::inputsFor(gristo::params::Edition edition)
{
    BusesProperties buses;
    return edition == gristo::params::Edition::Digitone ? buses.withInput("Input", juce::AudioChannelSet::stereo(), false) : buses;
}

GristoProcessor::GristoProcessor(gristo::params::Edition editionToUse)
    // Main mix, then one optional stereo output per part (see Separate Outputs).
    : AudioProcessor(inputsFor(editionToUse)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Kit", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Arp 1", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Arp 2", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Arp 3", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Chords", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Reverb", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Beads", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Rings", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Delay", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Kick", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Snare", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Hihat 1", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Hihat 2", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Perc 1", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Perc 2", juce::AudioChannelSet::stereo(), false)),
      edition(editionToUse),
      state(*this, nullptr, "GRISTO", p::createLayout(editionToUse))
{
    sentCc_.fill(-1);
    for (auto& e : circleSteps)
        e.store(0);
    for (auto& e : playedSteps)
        e.store(0);
    for (auto& e : stepEdits)
        e.store(0);
    p::registerParameterTargets(*this);
    resetLanes();
    // A fresh instance starts in a random key; opening a song or a preset sets its own.
    setValue(p::chordKey, static_cast<float>(juce::Random::getSystemRandom().nextInt(12)));
    paramGeneration_.fetch_add(1);
    presets.markClean();
    for (auto* param : getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(param))
            state.addParameterListener(withId->paramID, this);
    lastSnapshot_ = presets.captureSnapshot();
    auditionNotes_.reserve(64);
    // Every id the audio thread reads is now in the cache: it stops growing (see freezeIdCache).
    refreshSettings();
    p::freezeIdCache();
    startTimerHz(100);
}

GristoProcessor::~GristoProcessor()
{
    stopTimer();
    for (auto* param : getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(param))
            state.removeParameterListener(withId->paramID, this);
}

void GristoProcessor::parameterChanged(const juce::String&, float) { paramGeneration_.fetch_add(1, std::memory_order_relaxed); }

void GristoProcessor::refreshSettings()
{
    // Reading ~400 parameters by id is the expensive part of a block, so it only
    // happens when one changed. The drawn lanes are plain atomics: compared every block.
    const auto generation = paramGeneration_.load(std::memory_order_relaxed);
    bool changed = generation != seenGeneration_;
    if (changed)
    {
        seenGeneration_ = generation;
        auto& c = settings_;
        readSettings();
        auto value = [this](const juce::String& id) { return state.getRawParameterValue(id)->load(std::memory_order_relaxed); };
        for (int v = 0; v < gristo::kNumVoices; ++v)
        {
            c.notes[v] = static_cast<int>(value(p::voiceId(p::note, v)));
            c.channels[v] = static_cast<int>(value(p::voiceId(p::voiceChannel, v)));
        }
        c.channels[gristo::kChordVoice] = static_cast<int>(value(p::chordChannel));
        c.shifts[gristo::kNumArps] = static_cast<int>(value(p::chordShift));
        for (int synth = 0; synth < gristo::sound::kNumSynths; ++synth)
            c.octaves[synth] = static_cast<int>(value(p::laneId(p::synthOctave, synth)));
        for (int a = 0; a < gristo::kNumArps; ++a)
        {
            c.channels[gristo::kArpVoiceBase + a] = static_cast<int>(value(p::laneId(p::arpChannel, a)));
            c.shifts[a] = static_cast<int>(value(p::laneId(p::arpShift, a)));
            c.latch[a] = value(p::laneId(p::arpLatch, a)) > 0.5f;
        }
        // The Digitone edition has no sound of its own: a preset from the full Gristo
        // that switches it on changes nothing.
        c.kitOn = value(p::kitOn) > 0.5f && !isDigitoneEdition();
        c.clockOut = value(p::clockOut) > 0.5f;
        for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        {
            c.laneCc[lane] = static_cast<int>(value(p::laneId(p::laneCc, lane)));
            c.laneCcChannel[lane] = juce::jlimit(1, 16, static_cast<int>(value(p::laneId(p::laneCcChannel, lane))));
        }
        c.separateOuts = value(p::separateOuts) > 0.5f;
        c.kitGain = value(p::kitGain);
        c.freeRun = value(p::freeRun) > 0.5f;
        c.freeTempo = value(p::freeTempo);
        c.padRecord = value(p::padRecord) > 0.5f;
        c.padRepeat = value(p::padRepeat) > 0.5f;
        c.padRateSteps = p::kPadRateSteps[juce::jlimit(0, 5, static_cast<int>(value(p::padRate)))];
        c.padChannel = static_cast<int>(value(p::padChannel));
        for (int v = 0; v < gristo::kNumVoices; ++v)
            c.padNotes[v] = static_cast<int>(value(p::voiceId(p::padNote, v)));
        c.soundModulated = false;
        c.lfoOnSound = false;
        for (const auto& lane : c.engine.modulation.lanes)
            for (const auto& slot : lane.slots)
            {
                const bool sound = slot.target >= gristo::mod::kSoundBase && slot.target < gristo::mod::kNumTargets && std::abs(slot.amount) > 0.0f;
                c.soundModulated = c.soundModulated || sound;
                c.lfoOnSound = c.lfoOnSound || (sound && lane.isLfo);
            }
        parameterTargetCount_ = 0;
        for (const auto& lane : c.engine.modulation.lanes)
            for (const auto& slot : lane.slots)
                if (slot.target >= gristo::mod::kNumTargets && std::abs(slot.amount) > 0.0f && !p::parameterTargetId(slot.target).isEmpty()
                    && std::find(parameterTargets_.begin(), parameterTargets_.begin() + parameterTargetCount_, slot.target)
                           == parameterTargets_.begin() + parameterTargetCount_)
                {
                    // A macro's own knob as the target: only the drawn lanes move it.
                    parameterTargetIsMacro_[static_cast<size_t>(parameterTargetCount_)] =
                        p::parameterTargetId(slot.target).startsWith(p::macroValue);
                    parameterTargets_[static_cast<size_t>(parameterTargetCount_++)] = slot.target;
                }
        parameterOffsetsStale_ = true;
    }
    else
    {
        for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        {
            auto& points = settings_.engine.modulation.lanes[static_cast<size_t>(lane)].points;
            for (int k = 0; k < gristo::kMaxModPoints; ++k)
            {
                const float v = p::lanePoint(modPoints, lane, k).load(std::memory_order_relaxed);
                if (!juce::exactlyEqual(v, points[static_cast<size_t>(k)]))
                {
                    points[static_cast<size_t>(k)] = v;
                    changed = true;
                }
            }
        }
    }
    if (changed)
        engine_.setParams(settings_.engine);
}

void GristoProcessor::readSettings()
{
    auto& c = settings_;
    c.engine = p::readEngineParams(state, modPoints, &stepEdits, &circleSteps, &playedSteps);
    for (int k = 0; k < gristo::kNumLfos; ++k) // a free LFO counts its seconds at the song's tempo
        c.engine.modulation.lanes[static_cast<size_t>(gristo::kLfoSourceBase + k)].lfo.bpm = lastBpm_;
    // A muted arp or chord part keeps playing inside (its pre-fader Beads send and Rings
    // still hear it); the mixer silences its sound and the MIDI out leaves its notes out.
    for (int arp = 0; arp <= gristo::kNumArps; ++arp)
    {
        auto& muted = c.engine.partMute[static_cast<size_t>(gristo::kNumVoices + arp)];
        c.midiMuted[static_cast<size_t>(arp)] = muted;
        muted = false;
    }
    c.mix = p::readMixParams(state);
    c.kit = p::readKitParams(state);
    for (int sIndex = 0; sIndex < gristo::sound::kNumSynths; ++sIndex)
        c.synths[sIndex] = p::readSynthParams(state, sIndex);
    c.fx = p::readFxParams(state);
    c.beads = p::readBeadsParams(state);
    c.rings = p::readRingsParams(state);
    c.character = p::readCharacterParams(state);
    float lateMs = 0.0f;
    c.loops = p::readLooperParams(state, lateMs, c.tuneFollow);
    c.loops.latencySamples = juce::roundToInt(lateMs * 0.001 * sampleRate_);
}

void GristoProcessor::applyParameterModulation(std::int64_t step, bool playing)
{
    if (parameterTargetCount_ == 0)
        return;
    const int sources = playing ? gristo::kAllSources : gristo::kMacroSources; // stopped: macros only
    p::ParamOffsets offsets;
    bool moved = parameterOffsetsStale_;
    for (int i = 0; i < parameterTargetCount_; ++i)
    {
        const int target = parameterTargets_[static_cast<size_t>(i)];
        const bool macro = parameterTargetIsMacro_[static_cast<size_t>(i)];
        const float offset = engine_.modulationAt(target, static_cast<double>(step), macro ? sources & ~gristo::kMacroSources : sources);
        moved = moved || std::abs(offset - parameterOffsets_[static_cast<size_t>(i)]) > 1.0e-4f;
        parameterOffsets_[static_cast<size_t>(i)] = offset;
        offsets.entries[static_cast<size_t>(i)] = { &p::parameterTargetId(target), offset };
    }
    if (!moved)
        return;
    offsets.count = parameterTargetCount_;
    parameterOffsetsStale_ = false;
    p::setActiveOffsets(&offsets);
    readSettings();
    p::setActiveOffsets(nullptr);
    engine_.setParams(settings_.engine);
}

void GristoProcessor::applySoundSettings(double step, bool playing)
{
    namespace mod = gristo::mod;
    const auto& c = settings_;
    // Stopped: the lanes and LFOs rest, the macros still act.
    const int sources = playing ? gristo::kAllSources : gristo::kMacroSources;
    auto lane = [&](int target) {
        return c.soundModulated ? engine_.modulationAt(target, step, sources) * mod::targetRange(target) : 0.0f;
    };
    auto unit = [](float v) { return juce::jlimit(0.0f, 1.0f, v); };

    auto kit = c.kit;
    kit.tune = juce::jlimit(-12.0f, 12.0f, kit.tune + lane(mod::kitTarget(mod::kKitTune)));
    kit.decay = unit(kit.decay + lane(mod::kitTarget(mod::kKitDecay)));
    kit.tone = unit(kit.tone + lane(mod::kitTarget(mod::kKitTone)));
    kit.drive = unit(kit.drive + lane(mod::kitTarget(mod::kKitDrive)));
    kit.reverbSend = unit(kit.reverbSend + lane(mod::kitTarget(mod::kKitReverb)));
    kit.delaySend = unit(kit.delaySend + lane(mod::kitTarget(mod::kKitDelay)));
    sound_.setKit(kit);

    for (int a = 0; a < gristo::sound::kNumSynths; ++a)
    {
        auto synth = c.synths[a];
        synth.cutoffMod = lane(mod::synthTarget(a, mod::kSynthCutoff));
        synth.resonance = unit(synth.resonance + lane(mod::synthTarget(a, mod::kSynthReso)));
        synth.envAmount = unit(synth.envAmount + lane(mod::synthTarget(a, mod::kSynthEnv)));
        synth.attack = unit(synth.attack + lane(mod::synthTarget(a, mod::kSynthAttack)));
        synth.release = unit(synth.release + lane(mod::synthTarget(a, mod::kSynthRelease)));
        synth.level = unit(synth.level + lane(mod::synthTarget(a, mod::kSynthLevel)));
        synth.reverbSend = unit(synth.reverbSend + lane(mod::synthTarget(a, mod::kSynthReverb)));
        synth.delaySend = unit(synth.delaySend + lane(mod::synthTarget(a, mod::kSynthDelay)));
        sound_.setSynth(a, synth);
    }
    auto fx = c.fx;
    fx.bpm = lastBpm_;
    fx.reverbSize = unit(fx.reverbSize + lane(mod::kFxSizeTarget));
    fx.delayFeedback = juce::jlimit(0.0f, 0.9f, fx.delayFeedback + lane(mod::kFxFeedbackTarget));
    sound_.setFx(fx);
    sound_.setBeads(c.beads);
    sound_.setRings(c.rings);
    sound_.setMix(c.mix);
    sound_.setCharacter(c.character);
}

void GristoProcessor::resetLanes()
{
    // Starting curves (one bar, repeated), so a lane does something as soon as it is routed.
    const gristo::ModShape defaults[gristo::kNumModLanes] = { gristo::ModShape::RampDown, gristo::ModShape::Sine,
                                                              gristo::ModShape::Square, gristo::ModShape::BeatSaw };
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        float bar[gristo::kModPointsPerBar] {};
        gristo::fillModShape(bar, gristo::kModPointsPerBar, defaults[lane]);
        for (int k = 0; k < gristo::kMaxModPoints; ++k)
            p::lanePoint(modPoints, lane, k).store(bar[k % gristo::kModPointsPerBar]);
    }
}

bool GristoProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    if (const auto in = layouts.getMainInputChannelSet(); !in.isDisabled() && in != juce::AudioChannelSet::stereo())
        return false;
    for (int bus = 1; bus < layouts.outputBuses.size(); ++bus)
        if (!layouts.outputBuses[bus].isDisabled() && layouts.outputBuses[bus] != juce::AudioChannelSet::stereo())
            return false;
    return true;
}

void GristoProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bufferSeconds_.store(samplesPerBlock / std::max(1.0, sampleRate));
    sampleRate_ = sampleRate;
    engine_.reset();
    sound_.prepare(sampleRate);
    liveInput.prepare(sampleRate, samplesPerBlock, getMainBusNumInputChannels() > 0);
    {
        const juce::ScopedLock lock(looperLock_);
        blockSize_ = std::max(1, samplesPerBlock);
        if (looperOwner_ != nullptr)
            looperOwner_->prepare(sampleRate, blockSize_); // the loops stay, unless the sample rate changed
    }
    events_.clear();
    events_.reserve(static_cast<size_t>(std::max(512, samplesPerBlock)));
    freePpq_ = 0.0;
    wasFreeRunning_ = false;
    paramGeneration_.fetch_add(1); // read everything afresh
}

void GristoProcessor::useLoops()
{
    const juce::ScopedLock lock(looperLock_);
    if (looperOwner_ != nullptr)
        return;
    auto made = std::make_unique<gristo::sound::Looper>();
    made->prepare(sampleRate_, blockSize_);
    looperOwner_ = std::move(made);
    looper_.store(looperOwner_.get(), std::memory_order_release);
}

void GristoProcessor::loopAction(int action, int arg)
{
    useLoops();
    auto& l = *looper();
    const int loop = juce::jlimit(0, gristo::sound::kNumLoops - 1, arg);
    switch (action)
    {
        case ControlTarget::LoopPress: l.press(loop); break;
        case ControlTarget::LoopOnce: l.once(loop); break;
        case ControlTarget::LoopUndo: l.undo(loop); break;
        case ControlTarget::LoopRedo: l.redo(loop); break;
        case ControlTarget::LoopClear: l.clear(loop); break;
        case ControlTarget::LoopKeep: l.keep(-1, arg); break;
        default: break;
    }
}

// The loops and the voice, on top of the mix (which they can hear, to make room for it).
void GristoProcessor::playLoops(const gristo::BlockInfo& block, bool hasInput, float* left, float* right)
{
    auto* loops = looper();
    if (loops == nullptr || right == nullptr)
        return;
    auto params = settings_.loops;
    params.source = hasInput || isDigitoneEdition() ? gristo::sound::LoopSource::Input : gristo::sound::LoopSource::Gristo;
    if (params.tune.amount > 0.0f)
    {
        const auto chord = engine_.chordPositionAt(static_cast<std::int64_t>(std::floor(block.ppqStart * gristo::kStepsPerBeat)));
        const auto to = gristo::tuneNotes(settings_.engine.chords, chord.cell, block.playing && chord.valid, settings_.tuneFollow);
        params.tune.notes = to.notes;
        params.tune.strong = to.strong;
    }
    loops->setParams(params);
    // A host may send more than it promised: then in pieces.
    for (int at = 0; at < block.numSamples; at += blockSize_)
    {
        const int n = std::min(blockSize_, block.numSamples - at);
        const bool heard = hasInput && at == 0; // the kept input is one block long
        loops->process({ block.playing, block.ppqStart + at * block.bpm / (60.0 * sampleRate_), block.bpm }, heard ? liveInput.left() : nullptr,
                       heard ? liveInput.right() : nullptr, left + at, right + at, n);
    }
}

gristo::BlockInfo GristoProcessor::transportFor(int numSamples)
{
    gristo::BlockInfo b;
    b.sampleRate = sampleRate_;
    b.numSamples = numSamples;

    if (auto* hostPlayHead = getPlayHead())
    {
        if (const auto pos = hostPlayHead->getPosition(); pos.hasValue() && pos->getIsPlaying())
        {
            if (const auto ppq = pos->getPpqPosition())
            {
                b.playing = true;
                b.ppqStart = *ppq;
                b.bpm = pos->getBpm().orFallback(120.0);
                wasFreeRunning_ = false;
                return b;
            }
        }
    }

    // No running host transport: optionally run from the internal clock.
    if (!settings_.freeRun)
    {
        wasFreeRunning_ = false;
        return b;
    }
    if (!wasFreeRunning_)
        freePpq_ = 0.0;
    wasFreeRunning_ = true;

    b.playing = true;
    b.bpm = settings_.freeTempo;
    b.ppqStart = freePpq_;
    freePpq_ += numSamples * b.bpm / (60.0 * sampleRate_);
    return b;
}

void GristoProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const bool hasInput = getMainBusNumInputChannels() == 2 && buffer.getNumChannels() >= 2;
    if (hasInput)
        liveInput.capture(buffer.getReadPointer(0), buffer.getReadPointer(1), numSamples);
    buffer.clear();
    keyboardState.processNextMidiBuffer(midi, 0, numSamples, true); // on-screen keys join MIDI in
    refreshSettings(); // first: what the MIDI in means (pads, chord keys) follows the settings now
    handleMidiInput(midi);
    midi.clear(); // MIDI in is consumed (it feeds the arps); the output is Gristo's own

    if (samplesChanged_.load(std::memory_order_relaxed))
    {
        // Picked up without waiting: if the message thread is busy swapping, next block.
        const juce::SpinLock::ScopedTryLockType lock(sampleLock_);
        if (lock.isLocked())
        {
            for (int v = 0; v < gristo::kNumVoices; ++v)
                sound_.setDrumSample(v, samples_[static_cast<size_t>(v)].get());
            samplesChanged_.store(false, std::memory_order_relaxed);
        }
    }
    engine_.setChordKey(chordKeyCount_ > 0 ? chordKeys_[static_cast<size_t>(chordKeyCount_ - 1)] : -1);
    for (int a = 0; a < gristo::kNumArps; ++a)
    {
        const bool latch = settings_.latch[a];
        const int* notes = latch ? latched_.data() : held_.data();
        const int count = latch ? latchedCount_ : heldCount_;
        engine_.setArpInput(a, notes, count);
        for (int i = 0; i < count; ++i)
            displayArpInput[static_cast<size_t>(a)][static_cast<size_t>(i)].store(notes[i]);
        displayArpInputCount[static_cast<size_t>(a)].store(count);
    }
    const gristo::BlockInfo block = transportFor(numSamples);

    events_.clear();
    engine_.process(block, events_);
    playPads(block, block.bpm / (60.0 * sampleRate_));

    writeHardwareMidi(block, midi);

    const int* notes = settings_.notes;
    const int* channels = settings_.channels;
    const int* shifts = settings_.shifts;

    const bool kitOn = settings_.kitOn;
    if (kitOn && !soundWasOn_)
        sound_.reset(); // nothing stale from while the sound was off
    soundWasOn_ = kitOn;
    // Audition: a chord clicked to try it sounds for a moment on the chords' synth.
    {
        // The Digitone edition has no synth of its own: the chord goes out on the chords' track.
        const bool toMidi = isDigitoneEdition();
        const bool audible = kitOn || toMidi;
        auto stopAudition = [this, toMidi, &midi] {
            for (const int n : auditionNotes_)
                if (toMidi)
                    midi.addEvent(juce::MidiMessage::noteOff(auditionChannel_, n), 0);
                else
                    sound_.noteOff(gristo::sound::kChordSynth, kAuditionId + n);
            auditionNotes_.clear();
        };
        auto startChord = [this, toMidi, &midi](int cell) {
            const auto chord = gristo::Chords::build(settings_.engine.chords, gristo::Chords::cellFromCode(cell));
            if (toMidi)
                auditionChannel_ = juce::jlimit(1, 16, settings_.channels[gristo::kChordVoice]);
            for (int k = 0; k < chord.count; ++k)
            {
                const int n = chord.notes[static_cast<size_t>(k)];
                if (toMidi)
                {
                    const int out = gristo::Arp::outputNote(n, settings_.shifts[gristo::kNumArps]);
                    midi.addEvent(juce::MidiMessage::noteOn(auditionChannel_, out, static_cast<juce::uint8>(89)), 0);
                    auditionNotes_.push_back(out);
                    continue;
                }
                sound_.noteOn(gristo::sound::kChordSynth, kAuditionId + n,
                              static_cast<float>(n + 12 * settings_.octaves[gristo::sound::kChordSynth]), 0.7f);
                auditionNotes_.push_back(n);
            }
        };
        // A progression: each chord for its beats at the tempo.
        auto beatsToSamples = [this](int beats) {
            const double bpm = std::max(30.0, static_cast<double>(state.getRawParameterValue(p::freeTempo)->load()));
            return static_cast<int>(sampleRate_ * 60.0 / bpm * beats);
        };
        if (const int request = auditionRequest_.load(); request != auditionHandled_ && sequenceCount_.load() > 0)
        {
            auditionHandled_ = request;
            stopAudition();
            sequenceLength_ = sequenceCount_.load();
            sequenceIndex_ = 0;
            if (audible)
            {
                startChord(sequenceCells_[0].load());
                auditionLeft_ = beatsToSamples(sequenceBeats_[0].load());
                auditionPlayed_ = 0;
                auditionReleased_ = true;
            }
        }
        else if (sequenceIndex_ >= 0 && !auditionNotes_.empty() && auditionLeft_ - numSamples <= 0 && sequenceIndex_ + 1 < sequenceLength_)
        {
            stopAudition(); // the next chord of the progression
            ++sequenceIndex_;
            startChord(sequenceCells_[static_cast<size_t>(sequenceIndex_)].load());
            auditionLeft_ = beatsToSamples(sequenceBeats_[static_cast<size_t>(sequenceIndex_)].load());
        }
        else if (const int single = auditionRequest_.load(); single != auditionHandled_)
        {
            auditionHandled_ = single;
            sequenceIndex_ = -1;
            stopAudition();
            if (audible)
            {
                startChord(auditionCell_.load());
                auditionLeft_ = static_cast<int>(sampleRate_ * 12.0); // held: until released (12 s at most)
                auditionPlayed_ = 0;
                auditionReleased_ = false;
            }
        }
        else if (!auditionNotes_.empty())
        {
            if (!auditionReleased_ && auditionReleasedFor_.load() == auditionHandled_)
            {
                // Let go: it still sounds for at least about a second in all.
                auditionReleased_ = true;
                auditionLeft_ = std::min(auditionLeft_, std::max(0, static_cast<int>(sampleRate_ * 1.1) - auditionPlayed_));
            }
            auditionPlayed_ += numSamples;
            if ((auditionLeft_ -= numSamples) <= 0)
                stopAudition();
        }
    }
    if (block.playing && block.bpm != lastBpm_)
    {
        lastBpm_ = block.bpm;
        bool free = false;
        for (int k = 0; k < gristo::kNumLfos; ++k)
        {
            auto& lfo = settings_.engine.modulation.lanes[static_cast<size_t>(gristo::kLfoSourceBase + k)].lfo;
            lfo.bpm = lastBpm_;
            free = free || !lfo.sync;
        }
        if (free)
            engine_.setParams(settings_.engine);
    }
    // Lanes on the sounds follow the 16th grid inside the block: the settings are
    // applied at the block start and again at every step boundary (the sound engine
    // glides levels, filters and sends in between).
    const double beatsPerSample = block.bpm / (60.0 * sampleRate_);
    auto nextStep = static_cast<std::int64_t>(std::floor(block.ppqStart * gristo::kStepsPerBeat));
    applyParameterModulation(nextStep, block.playing);
    if (kitOn)
        applySoundSettings(block.ppqStart * gristo::kStepsPerBeat, block.playing);
    ++nextStep;
    auto boundarySample = [&](std::int64_t step) {
        return static_cast<int>(std::ceil((static_cast<double>(step) / gristo::kStepsPerBeat - block.ppqStart) / beatsPerSample));
    };
    const bool stepwise = kitOn && block.playing && (settings_.soundModulated || parameterTargetCount_ > 0) && beatsPerSample > 0.0;
    const float kitGain = settings_.kitGain;
    auto mainOut = getBusBuffer(buffer, false, 0);
    float* left = mainOut.getWritePointer(0);
    float* right = mainOut.getNumChannels() > 1 ? mainOut.getWritePointer(1) : nullptr;

    // Separate Outputs: every part whose output bus the host has switched on goes
    // there instead of the main mix. Buses in order: Kit, Arp 1-3, Chords, Reverb, Beads, Rings, Delay,
    // then each drum (Kit still carries them all).
    gristo::sound::Stems stems;
    bool anyStem = false;
    if (settings_.separateOuts && right != nullptr)
        for (int bus = 1; bus < getBusCount(false); ++bus)
        {
            auto out = getBusBuffer(buffer, false, bus);
            if (out.getNumChannels() < 2)
                continue;
            float* const pair[2] = { out.getWritePointer(0), out.getWritePointer(1) };
            constexpr int kFirstDrumBus = 10;
            if (bus >= kFirstDrumBus + gristo::sound::kNumDrumVoices)
                continue;
            float** target = bus >= kFirstDrumBus ? stems.drum[bus - kFirstDrumBus]
                           : bus == 1 ? stems.kit : bus == 6 ? stems.fx : bus == 7 ? stems.beads : bus == 8 ? stems.rings
                           : bus == 9 ? stems.delay : stems.synth[bus - 2];
            target[0] = pair[0];
            target[1] = pair[1];
            anyStem = true;
        }

    int rendered = 0;
    auto renderKitTo = [&](int end) {
        if (!kitOn || end <= rendered)
            return;
        if (right != nullptr)
        {
            gristo::sound::Stems at = stems;
            for (float** pair : { at.kit, at.synth[0], at.synth[1], at.synth[2], at.synth[3], at.fx, at.beads, at.rings, at.delay })
                for (int ch = 0; ch < 2; ++ch)
                    if (pair[ch] != nullptr)
                        pair[ch] += rendered;
            for (auto& pair : at.drum)
                for (float*& out : pair)
                    if (out != nullptr)
                        out += rendered;
            sound_.render(left + rendered, right + rendered, end - rendered, kitGain, anyStem ? &at : nullptr);
        }
        else
        {
            // Mono output: both sides are summed into the one channel at half level.
            sound_.render(left + rendered, left + rendered, end - rendered, kitGain * 0.5f);
        }
        rendered = end;
    };

    // Arp / chord part (0..kNumArps, the chords last) -> its synth.
    auto synthOf = [](int part) { return part == gristo::kNumArps ? gristo::sound::kChordSynth : gristo::mod::synthOfArp(part); };
    // An LFO on a sound moves smoothly: between the steps the sound settings follow it
    // every kLfoTick samples (the sound engine glides in between).
    constexpr int kLfoTick = 128;
    const bool lfoTicks = stepwise && settings_.lfoOnSound;
    int nextTick = kLfoTick;
    auto renderWithSteps = [&](int end) {
        while (stepwise)
        {
            const int boundary = boundarySample(nextStep);
            const int at = lfoTicks ? std::min(boundary, nextTick) : boundary;
            if (at >= end)
                break;
            renderKitTo(std::max(rendered, at));
            if (at == boundary)
            {
                applyParameterModulation(nextStep, true);
                applySoundSettings(static_cast<double>(nextStep), true);
                ++nextStep;
            }
            else
            {
                applySoundSettings((block.ppqStart + at * beatsPerSample) * gristo::kStepsPerBeat, true);
                nextTick += kLfoTick;
            }
        }
        renderKitTo(end);
    };
    for (const auto& ev : events_)
    {
        const bool isArp = ev.voice >= gristo::kArpVoiceBase;
        int note = isArp ? ev.note : notes[ev.voice];
        int channel = channels[ev.voice];
        // A muted arp or chord part: sounding inside, no MIDI out (-1: this note wasn't sent).
        const bool midiMuted = isArp && settings_.midiMuted[static_cast<size_t>(juce::jlimit(0, gristo::kNumArps, ev.voice - gristo::kArpVoiceBase))];
        if (ev.noteOn)
        {
            if (isArp)
                sentChannel_[static_cast<size_t>(ev.voice)][static_cast<size_t>(note & 127)] = static_cast<juce::int8>(midiMuted ? -1 : channel);
            else
                drumSent_[static_cast<size_t>(ev.voice)] = { note, channel };
        }
        else if (isArp)
        {
            const int sent = sentChannel_[static_cast<size_t>(ev.voice)][static_cast<size_t>(note & 127)];
            channel = sent != 0 ? sent : channel;
        }
        else if (drumSent_[static_cast<size_t>(ev.voice)].second > 0)
            std::tie(note, channel) = drumSent_[static_cast<size_t>(ev.voice)];
        renderWithSteps(ev.sampleOffset);
        if (ev.noteOn)
        {
            displayActivity[static_cast<size_t>(ev.voice)].store(ev.velocity, std::memory_order_relaxed);
            const auto velocity = static_cast<juce::uint8>(juce::jlimit(1, 127, juce::roundToInt(ev.velocity * 127.0f)));
            if (!midiMuted)
                midi.addEvent(juce::MidiMessage::noteOn(channel, note, velocity), ev.sampleOffset);
            if (kitOn)
            {
                if (isArp)
                {
                    // The kit plays the unshifted pitch, as the synth behind a Pitch device would.
                    const int part = ev.voice - gristo::kArpVoiceBase;
                    sound_.noteOn(synthOf(part), note, static_cast<float>(note - shifts[part] + 12 * settings_.octaves[synthOf(part)]), ev.velocity);
                }
                else
                    sound_.triggerDrum(ev.voice, ev.velocity);
            }
        }
        else
        {
            if (channel > 0) // -1: its note-on was muted, so was never sent
                midi.addEvent(juce::MidiMessage::noteOff(channel, note), ev.sampleOffset);
            if (isArp)
                sound_.noteOff(synthOf(ev.voice - gristo::kArpVoiceBase), note);
        }
    }
    renderWithSteps(numSamples);
    playLoops(block, hasInput, left, right);
    if (hasInput)
        liveInput.render(buffer.getWritePointer(0), buffer.getWritePointer(1), numSamples);

    for (int c = 0; c < gristo::sound::kSpaceChannels; ++c)
        for (int b = 0; b < gristo::sound::kSpaceBands; ++b)
            displaySpaceCut[static_cast<size_t>(c * gristo::sound::kSpaceBands + b)].store(sound_.spaceCutDb(c, b), std::memory_order_relaxed);
    for (int a = 0; a < gristo::kNumArps; ++a)
        displayArpCount[static_cast<size_t>(a)].store(engine_.arpCount(a));
    displayPlaying.store(block.playing);
    {
        const auto pos = engine_.chordPositionAt(static_cast<std::int64_t>(std::floor(block.ppqStart * gristo::kStepsPerBeat)));
        displayChordCell.store(block.playing && pos.valid ? gristo::cellCode(pos.cell.column, pos.cell.row) : -1);
        displayProgressionSlot.store(block.playing && settings_.engine.chords.mode == gristo::HarmonyMode::Progression
                                         ? gristo::Chords::progressionSlotAt(settings_.engine.chords,
                                                                             static_cast<std::int64_t>(std::floor(block.ppqStart * gristo::kStepsPerBeat)))
                                         : -1);
    }
    if (block.playing)
    {
        displayPpq.store(block.ppqStart);
        displayBpm.store(block.bpm);
    }
}

void GristoProcessor::writeHardwareMidi(const gristo::BlockInfo& block, juce::MidiBuffer& midi)
{
    const auto& c = settings_;
    const bool started = block.playing && !hardwareWasPlaying_;
    const bool stopped = !block.playing && hardwareWasPlaying_;
    hardwareWasPlaying_ = block.playing;
    if (c.clockOut)
    {
        if (stopped)
            midi.addEvent(juce::MidiMessage::midiStop(), 0);
        if (started)
        {
            // From the top: Start. From elsewhere (a host's loop or locate): the song
            // position first (in 16ths), then Continue, so the hardware picks up in step.
            const auto sixteenths = static_cast<int>(std::floor(block.ppqStart * 4.0 + 1.0e-9));
            if (sixteenths <= 0)
                midi.addEvent(juce::MidiMessage::midiStart(), 0);
            else
            {
                midi.addEvent(juce::MidiMessage::songPositionPointer(sixteenths), 0);
                midi.addEvent(juce::MidiMessage::midiContinue(), 0);
            }
        }
    }
    if (!block.playing || block.bpm <= 0.0)
        return;
    const double beatsPerSample = block.bpm / (60.0 * block.sampleRate);
    const double ppqEnd = block.ppqStart + block.numSamples * beatsPerSample;
    auto sampleAt = [&](double ppq) { return juce::jlimit(0, block.numSamples - 1, static_cast<int>(std::ceil((ppq - block.ppqStart) / beatsPerSample - 1.0e-6))); };
    // A pulse or step that falls on a block boundary belongs to the block it starts;
    // counting on from the last one sent keeps rounding in the playhead from sending
    // it twice. A jump (a host's loop or locate) starts the count again.
    constexpr double kEps = 1.0e-6;
    auto firstFrom = [&](double perBeat) { return static_cast<std::int64_t>(std::ceil(block.ppqStart * perBeat - kEps)); };
    auto resync = [&](std::int64_t& next, std::int64_t first) {
        if (started || next < first - 1 || next > first + 1)
            next = first;
    };
    resync(nextClockTick_, firstFrom(24.0));
    // 24 pulses a quarter note, each on the sample it falls on.
    for (; static_cast<double>(nextClockTick_) / 24.0 < ppqEnd - kEps; ++nextClockTick_)
        if (c.clockOut)
            midi.addEvent(juce::MidiMessage::midiClock(), sampleAt(static_cast<double>(nextClockTick_) / 24.0));

    // The lanes as CCs: each step's value, sent when it changes (and again on Start, so
    // the hardware begins where the lane is).
    const double stepsPerBeat = static_cast<double>(gristo::kStepsPerBeat);
    const auto firstStep = firstFrom(stepsPerBeat);
    const bool jumped = !started && (nextCcStep_ < firstStep - 1 || nextCcStep_ > firstStep + 1);
    resync(nextCcStep_, firstStep);
    bool anyCc = false;
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        anyCc = anyCc || c.laneCc[lane] > 0;
    if (!anyCc)
    {
        for (; static_cast<double>(nextCcStep_) / stepsPerBeat < ppqEnd - kEps; ++nextCcStep_) {}
        return;
    }
    if (started || jumped)
        sentCc_.fill(-1);
    auto sendStep = [&](std::int64_t step, int at) {
        for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
        {
            if (c.laneCc[lane] <= 0)
                continue;
            const float v = c.engine.modulation.lanes[static_cast<size_t>(lane)].valueAt(step);
            const int value = juce::jlimit(0, 127, juce::roundToInt(v * 127.0f));
            if (value == sentCc_[static_cast<size_t>(lane)])
                continue;
            sentCc_[static_cast<size_t>(lane)] = value;
            midi.addEvent(juce::MidiMessage::controllerEvent(c.laneCcChannel[lane], c.laneCc[lane], value), at);
        }
    };
    if (started || jumped) // mid-step: the step it starts in, at once
        sendStep(static_cast<std::int64_t>(std::floor(block.ppqStart * stepsPerBeat + kEps)), 0);
    for (; static_cast<double>(nextCcStep_) / stepsPerBeat < ppqEnd - kEps; ++nextCcStep_)
        sendStep(nextCcStep_, sampleAt(static_cast<double>(nextCcStep_) / stepsPerBeat));
}

int GristoProcessor::chordKeyIndex(int note)
{
    // The white keys from C1 (36) up: one per chord slot.
    static const int white[12] = { 0, -2, 1, -2, 2, 3, -2, 4, -2, 5, -2, 6 };
    if (note < 36)
        return -1;
    const int index = white[(note - 36) % 12];
    if (index < 0)
        return note < 36 + 24 ? -2 : -1;
    const int slot = (note - 36) / 12 * 7 + index;
    return slot < gristo::kNumChordKeys ? slot : -1;
}

void GristoProcessor::handleMidiInput(const juce::MidiBuffer& midi)
{
    const bool chordKeys = settings_.engine.chords.enabled && settings_.engine.chords.mode == gristo::HarmonyMode::Keys;
    if (!chordKeys)
        chordKeyCount_ = 0;
    auto remove = [](std::array<int, gristo::kMaxHeldNotes>& list, int& count, int note) {
        for (int i = 0; i < count; ++i)
            if (list[static_cast<size_t>(i)] == note)
            {
                std::copy(list.begin() + i + 1, list.begin() + count, list.begin() + i);
                --count;
                return;
            }
    };
    auto add = [](std::array<int, gristo::kMaxHeldNotes>& list, int& count, int note) {
        for (int i = 0; i < count; ++i)
            if (list[static_cast<size_t>(i)] == note)
                return;
        if (count < gristo::kMaxHeldNotes)
            list[static_cast<size_t>(count++)] = note;
    };

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (controls.handle(m)) // a bound controller (or the one being learned)
            continue;
        if (m.isController())
            continue;
        if (m.getChannel() == 16 && (m.isNoteOn() || m.isNoteOff()))
        {
            // Channel 16, C1..G1: scene recall (not notes for the arps).
            if (m.isNoteOn() && m.getNoteNumber() >= 36 && m.getNoteNumber() < 36 + kNumScenes)
                pendingScene.store(m.getNoteNumber() - 36);
            continue;
        }
        if (settings_.padChannel > 0 && m.getChannel() == settings_.padChannel)
        {
            // The pads: their notes play the drums (and may be recorded), not the arps.
            if ((m.isNoteOn() || m.isNoteOff()) && padVoice(m.getNoteNumber()) >= 0)
            {
                if (padEventCount_ < static_cast<int>(padEvents_.size()))
                    padEvents_[static_cast<size_t>(padEventCount_++)] = { meta.samplePosition, padVoice(m.getNoteNumber()),
                                                                          m.isNoteOn() ? m.getFloatVelocity() : 0.0f };
                continue;
            }
            // Pressure on a held pad sets how hard its note repeat hits, as on an MPC.
            if (m.isAftertouch() && padVoice(m.getNoteNumber()) >= 0)
            {
                pads_[static_cast<size_t>(padVoice(m.getNoteNumber()))].velocity = juce::jmax(0.05f, m.getAfterTouchValue() / 127.0f);
                continue;
            }
            if (m.isChannelPressure())
            {
                for (auto& pad : pads_)
                    if (pad.held)
                        pad.velocity = juce::jmax(0.05f, m.getChannelPressureValue() / 127.0f);
                continue;
            }
        }
        if (chordKeys && (m.isNoteOn() || m.isNoteOff()) && chordKeyIndex(m.getNoteNumber()) != -1)
        {
            // These keys pick a chord; they are not notes for the arps.
            const int index = chordKeyIndex(m.getNoteNumber());
            if (index >= 0)
            {
                remove(chordKeys_, chordKeyCount_, index);
                if (m.isNoteOn())
                    add(chordKeys_, chordKeyCount_, index);
            }
            continue;
        }
        if (m.isNoteOn())
        {
            // A key pressed after all keys were released starts a new latched chord.
            if (heldCount_ == 0)
                latchedCount_ = 0;
            add(held_, heldCount_, m.getNoteNumber());
            add(latched_, latchedCount_, m.getNoteNumber());
        }
        else if (m.isNoteOff())
        {
            remove(held_, heldCount_, m.getNoteNumber());
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            heldCount_ = 0;
            chordKeyCount_ = 0;
        }
    }
}

juce::AudioProcessorEditor* GristoProcessor::createEditor()
{
    return new GristoEditor(*this);
}

int GristoProcessor::playedStep(int voice, int step) const
{
    if (voice < 0 || voice >= gristo::kNumVoices)
        return 0;
    return playedSteps[static_cast<size_t>(voice * gristo::kPatternSteps + gristo::floorMod(step, gristo::kPatternSteps))].load();
}

void GristoProcessor::clearPlayed(int voice)
{
    for (int v = 0; v < gristo::kNumVoices; ++v)
        if (voice < 0 || v == voice)
            for (int k = 0; k < gristo::kPatternSteps; ++k)
                playedSteps[static_cast<size_t>(v * gristo::kPatternSteps + k)].store(0);
    paramGeneration_.fetch_add(1);
}

void GristoProcessor::pressPad(int voice, float velocity)
{
    if (voice >= 0 && voice < gristo::kNumVoices)
        uiPadPress_[static_cast<size_t>(voice)].store(juce::jlimit(0.01f, 1.0f, velocity));
}

void GristoProcessor::releasePad(int voice)
{
    if (voice >= 0 && voice < gristo::kNumVoices)
        uiPadRelease_[static_cast<size_t>(voice)].store(true);
}

int GristoProcessor::padVoice(int note) const
{
    for (int v = 0; v < gristo::kNumVoices; ++v)
        if (settings_.padNotes[v] == note)
            return v;
    return -1;
}

void GristoProcessor::addLiveEvent(const gristo::OutputEvent& event)
{
    // In time order, after the engine's own events at the same sample; never grows the
    // buffer on the audio thread (a hit that doesn't fit is dropped).
    if (events_.size() >= events_.capacity())
        return;
    auto at = std::upper_bound(events_.begin(), events_.end(), event.sampleOffset,
                               [](int offset, const gristo::OutputEvent& e) { return offset < e.sampleOffset; });
    events_.insert(at, event);
}

void GristoProcessor::recordPadHit(int voice, double beats, float velocity, int repeat, double bpm)
{
    // Measured against where the drum's nearest tick sounds (its swing and feel), so a hit
    // played exactly with the groove has no nudge of its own.
    const auto& pattern = settings_.engine.pattern;
    const auto v = static_cast<size_t>(voice);
    const int divide = juce::jlimit(1, gristo::kMaxClockDivide, pattern.divide[v]);
    const double played = beats * gristo::kStepsPerBeat;
    auto step = static_cast<std::int64_t>(std::llround(played / divide)) * divide;
    double nudge = played - engine_.feltBeats(voice, step, bpm) * gristo::kStepsPerBeat;
    if (std::abs(nudge) > 0.5 * divide)
    {
        step += nudge > 0.0 ? divide : -divide;
        nudge = played - engine_.feltBeats(voice, step, bpm) * gristo::kStepsPerBeat;
    }
    const int loopStep = gristo::voiceLoopStep(step, pattern.length[v], divide);
    if (loopStep < 0)
        return;
    gristo::CircleStep hit;
    hit.on = true;
    hit.velocity = juce::jlimit(1, 127, juce::roundToInt(velocity * 127.0f));
    hit.nudge = juce::jlimit(-gristo::kMaxNudge, gristo::kMaxNudge, static_cast<int>(std::lround(nudge * 2 * gristo::kMaxNudge)));
    hit.repeat = juce::jlimit(1, gristo::kMaxRepeat, repeat);
    playedSteps[v * gristo::kPatternSteps + static_cast<size_t>(loopStep)].store(gristo::encodeCircleStep(hit));
    // The engine would play this step again on its way past: it was just heard live.
    pads_[v].suppressFrom = beats - 1.0e-9;
    pads_[v].suppressUntil = (static_cast<double>(step) + 0.75 * divide) / gristo::kStepsPerBeat;
    paramGeneration_.fetch_add(1);
}

void GristoProcessor::playPads(const gristo::BlockInfo& block, double beatsPerSample)
{
    const auto& c = settings_;
    const int n = block.numSamples;
    const bool playing = block.playing && beatsPerSample > 0.0;
    const bool recording = playing && c.padRecord;
    recordingTake_.store(recording);
    // A jump (a loop, a locate) or a stop: no engine hit is left to skip.
    if (!playing || std::abs(block.ppqStart - lastPpqEnd_) > 1.0e-6)
        for (auto& pad : pads_)
            pad.suppressUntil = -1.0;
    const double start = playing ? block.ppqStart : padClock_;
    const double end = start + n * beatsPerSample;
    lastPpqEnd_ = playing ? end : -1.0;
    padClock_ = playing ? 0.0 : end;
    auto beatsAt = [&](int offset) { return start + offset * beatsPerSample; };

    // The engine's own hit of a step that was just played in is skipped.
    {
        auto keep = events_.begin();
        for (auto& ev : events_)
        {
            if (ev.noteOn && ev.voice < gristo::kNumVoices)
            {
                auto& pad = pads_[static_cast<size_t>(ev.voice)];
                const double at = beatsAt(ev.sampleOffset);
                if (pad.suppressUntil >= 0.0 && at >= pad.suppressFrom && at <= pad.suppressUntil)
                {
                    pad.suppressUntil = -1.0;
                    continue;
                }
            }
            *keep++ = ev;
        }
        events_.erase(keep, events_.end());
    }
    for (auto& pad : pads_)
        if (pad.suppressUntil >= 0.0 && end > pad.suppressUntil)
            pad.suppressUntil = -1.0;

    // The on-screen pads join at the block's start.
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        if (const float velocity = uiPadPress_[static_cast<size_t>(v)].exchange(0.0f); velocity > 0.0f && padEventCount_ < static_cast<int>(padEvents_.size()))
            padEvents_[static_cast<size_t>(padEventCount_++)] = { 0, v, velocity };
        if (uiPadRelease_[static_cast<size_t>(v)].exchange(false) && padEventCount_ < static_cast<int>(padEvents_.size()))
            padEvents_[static_cast<size_t>(padEventCount_++)] = { 0, v, 0.0f };
    }

    // Live hits: heard at once (and sent as MIDI), with a short note.
    const int gate = juce::jmax(1, static_cast<int>(c.engine.noteLengthBeats / juce::jmax(beatsPerSample, 1.0e-9)));
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        auto& pad = pads_[static_cast<size_t>(v)];
        if (pad.offIn >= 0 && pad.offIn < n)
        {
            addLiveEvent({ pad.offIn, v, 0.0f, false, -1 });
            pad.offIn = -1;
        }
        else if (pad.offIn >= 0)
            pad.offIn -= n;
    }
    auto hit = [&](int voice, int offset, float velocity) {
        if (c.engine.partMute[static_cast<size_t>(voice)])
            return;
        auto& pad = pads_[static_cast<size_t>(voice)];
        if (pad.offIn >= 0) // the last one's note ends as the next begins
            addLiveEvent({ offset, voice, 0.0f, false, -1 });
        addLiveEvent({ offset, voice, velocity, true, -1 });
        pad.offIn = offset + gate;
        if (pad.offIn < n)
        {
            addLiveEvent({ pad.offIn, voice, 0.0f, false, -1 });
            pad.offIn = -1;
        }
        else
            pad.offIn -= n;
    };
    const double rate = c.padRateSteps / gristo::kStepsPerBeat; // beats between repeats
    for (int i = 0; i < padEventCount_; ++i)
    {
        const auto& e = padEvents_[static_cast<size_t>(i)];
        auto& pad = pads_[static_cast<size_t>(e.voice)];
        const int offset = juce::jlimit(0, juce::jmax(0, n - 1), e.offset);
        if (e.velocity <= 0.0f)
        {
            if (pad.held)
                pad.releasedAt = beatsAt(offset);
            pad.held = false;
            continue;
        }
        pad.held = true;
        pad.velocity = e.velocity;
        pad.rolledStep = -1;
        hit(e.voice, offset, e.velocity);
        const double at = beatsAt(offset);
        if (recording)
            recordPadHit(e.voice, at, e.velocity, 1, block.bpm);
        // Note repeat: on the grid while the song plays (a press just before a grid line
        // doesn't flam with it), from the press while stopped.
        double next = playing ? std::ceil(at / rate - 1.0e-9) * rate : at + rate;
        if (playing && next - at < 0.3 * rate)
            next += rate;
        pad.nextRepeat = next;
    }
    padEventCount_ = 0;

    const bool rolls = c.padRateSteps < 1.0; // faster than 16ths: recorded as a roll on the step
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        auto& pad = pads_[static_cast<size_t>(v)];
        const double until = pad.held ? end : pad.releasedAt;
        pad.releasedAt = -1.0;
        if (!c.padRepeat || until < start)
            continue;
        if (pad.nextRepeat < start || pad.nextRepeat > end + 4.0 * rate) // repeat just switched on, or the song jumped
            pad.nextRepeat = playing ? std::ceil(start / rate - 1.0e-9) * rate : start;
        while (pad.nextRepeat < until - 1.0e-9)
        {
            const int offset = juce::jlimit(0, juce::jmax(0, n - 1), static_cast<int>((pad.nextRepeat - start) / beatsPerSample));
            hit(v, offset, pad.velocity);
            if (recording)
            {
                if (!rolls)
                    recordPadHit(v, pad.nextRepeat, pad.velocity, 1, block.bpm);
                else if (const auto step = static_cast<std::int64_t>(std::floor(pad.nextRepeat * gristo::kStepsPerBeat + 1.0e-6)); step != pad.rolledStep)
                {
                    pad.rolledStep = step;
                    recordPadHit(v, static_cast<double>(step) / gristo::kStepsPerBeat, pad.velocity,
                                 static_cast<int>(std::lround(1.0 / c.padRateSteps)), block.bpm);
                }
            }
            pad.nextRepeat += rate;
        }
    }
}

int GristoProcessor::stepEdit(int voice, int step) const
{
    if (voice < 0 || voice >= gristo::kNumVoices)
        return 0;
    return stepEdits[static_cast<size_t>(voice * gristo::kPatternSteps + gristo::floorMod(step, gristo::kPatternSteps))].load();
}

void GristoProcessor::setStepEdit(int voice, int step, int edit)
{
    if (voice < 0 || voice >= gristo::kNumVoices)
        return;
    stepEdits[static_cast<size_t>(voice * gristo::kPatternSteps + gristo::floorMod(step, gristo::kPatternSteps))].store(juce::jlimit(0, 2, edit));
    paramGeneration_.fetch_add(1);
}

int GristoProcessor::circleStep(int voice, int step) const
{
    if (voice < 0 || voice >= gristo::kNumVoices)
        return 0;
    return circleSteps[static_cast<size_t>(voice * gristo::kPatternSteps + gristo::floorMod(step, gristo::kPatternSteps))].load();
}

void GristoProcessor::setCircleStep(int voice, int step, int code)
{
    if (voice < 0 || voice >= gristo::kNumVoices)
        return;
    circleSteps[static_cast<size_t>(voice * gristo::kPatternSteps + gristo::floorMod(step, gristo::kPatternSteps))].store(
        gristo::encodeCircleStep(gristo::decodeCircleStep(code)));
    paramGeneration_.fetch_add(1);
}

void GristoProcessor::clearStepEdits(int voice)
{
    for (int v = 0; v < gristo::kNumVoices; ++v)
        if (voice < 0 || v == voice)
            for (int k = 0; k < gristo::kPatternSteps; ++k)
                stepEdits[static_cast<size_t>(v * gristo::kPatternSteps + k)].store(0);
    paramGeneration_.fetch_add(1);
}

void GristoProcessor::writeLanes(juce::ValueTree& lanes) const
{
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        juce::StringArray values;
        for (int k = 0; k < gristo::kMaxModPoints; ++k)
            values.add(juce::String(p::lanePoint(modPoints, lane, k).load(), 3));
        lanes.setProperty("lane" + juce::String(lane), values.joinIntoString(","), nullptr);
    }
    juce::String steps; // one digit per drum step
    for (const auto& e : stepEdits)
        steps << juce::String(e.load());
    lanes.setProperty("steps", steps, nullptr);
    juce::StringArray circles; // Circles mode's rings
    for (const auto& c : circleSteps)
        circles.add(juce::String(c.load()));
    lanes.setProperty("circles", circles.joinIntoString(","), nullptr);
    juce::StringArray played; // hits played in on the pads
    for (const auto& c : playedSteps)
        played.add(juce::String(c.load()));
    lanes.setProperty("played", played.joinIntoString(","), nullptr);
}

void GristoProcessor::readLanes(const juce::ValueTree& lanes)
{
    for (int lane = 0; lane < gristo::kNumModLanes; ++lane)
    {
        juce::StringArray values;
        values.addTokens(lanes.getProperty("lane" + juce::String(lane)).toString(), ",", {});
        for (int k = 0; k < gristo::kMaxModPoints && k < values.size(); ++k)
        {
            const float v = values[k].getFloatValue();
            p::lanePoint(modPoints, lane, k).store(std::isfinite(v) ? juce::jlimit(0.0f, 1.0f, v) : 0.0f);
        }
    }
    const auto steps = lanes.getProperty("steps").toString();
    for (int i = 0; i < static_cast<int>(stepEdits.size()); ++i)
        stepEdits[static_cast<size_t>(i)].store(i < steps.length() ? juce::jlimit(0, 2, static_cast<int>(steps[i]) - '0') : 0);
    juce::StringArray circles;
    circles.addTokens(lanes.getProperty("circles").toString(), ",", {});
    for (int i = 0; i < static_cast<int>(circleSteps.size()); ++i)
        circleSteps[static_cast<size_t>(i)].store(i < circles.size() ? gristo::encodeCircleStep(gristo::decodeCircleStep(circles[i].getIntValue())) : 0);
    juce::StringArray played; // missing in older states: nothing played in
    played.addTokens(lanes.getProperty("played").toString(), ",", {});
    for (int i = 0; i < static_cast<int>(playedSteps.size()); ++i)
        playedSteps[static_cast<size_t>(i)].store(i < played.size() ? gristo::encodeCircleStep(gristo::decodeCircleStep(played[i].getIntValue())) : 0);
    paramGeneration_.fetch_add(1);
}

void GristoProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    // Drawn lanes, UI size and the preset name are not parameters: store them alongside.
    auto lanes = tree.getOrCreateChildWithName("MODLANES", nullptr);
    writeLanes(lanes);
    tree.setProperty("stateVersion", kStateVersion, nullptr);
    tree.setProperty("uiScale", uiScale.load(), nullptr);
    tree.setProperty("showKeys", showKeys.load(), nullptr);
    presets.writeTo(tree);
    tree.removeChild(tree.getChildWithName("SCENES"), nullptr);
    writeScenes(tree);
    writeSamples(tree);
    tree.removeChild(tree.getChildWithName("ROUTES"), nullptr);
    writeRoutes(tree);
    tree.removeChild(tree.getChildWithName("MIDIMAP"), nullptr);
    tree.appendChild(controls.toTree(), nullptr);
    tree.setProperty("diceLocks", diceLocks.load(), nullptr);
    tree.setProperty("loops", looper() != nullptr, nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary(*xml, destData);
}

namespace {
// Yield had a Speed (its cuts let go in 400 ms .. 25 ms) before its Time: a project
// saved then keeps the release it was mixed with.
void carryOverYieldSpeed(juce::ValueTree& tree)
{
    juce::ValueTree speed;
    for (auto child : tree)
        if (child.hasType("PARAM"))
        {
            if (child["id"].toString() == p::yieldTime)
                return;
            if (child["id"].toString() == p::yieldSpeed)
                speed = child;
        }
    if (!speed.isValid())
        return;
    const float seconds = 0.4f * std::pow(0.0625f, juce::jlimit(0.0f, 1.0f, static_cast<float>(speed["value"])));
    juce::ValueTree time("PARAM");
    time.setProperty("id", p::yieldTime, nullptr);
    time.setProperty("value", 0.9f * std::log(seconds / 0.01f) / std::log(300.0f), nullptr);
    tree.appendChild(time, nullptr);
}
} // namespace

void GristoProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(state.state.getType()) && xml->getIntAttribute("stateVersion", 1) == kStateVersion)
        {
            auto tree = juce::ValueTree::fromXml(*xml);
            // A damaged or hand-edited state must not feed NaN into the engine.
            for (auto child : tree)
                if (child.hasType("PARAM") && !std::isfinite(static_cast<float>(child["value"])))
                {
                    if (auto* param = state.getParameter(child["id"].toString()))
                        child.setProperty("value", param->convertFrom0to1(param->getDefaultValue()), nullptr);
                    else
                        child.removeProperty("value", nullptr);
                }
            carryOverYieldSpeed(tree);
            const auto lanes = tree.getChildWithName("MODLANES");
            if (lanes.isValid())
                readLanes(lanes);
            if (tree.hasProperty("uiScale"))
                uiScale.store(static_cast<float>(tree.getProperty("uiScale")));
            if (tree.hasProperty("showKeys"))
                showKeys.store(static_cast<bool>(tree.getProperty("showKeys")));
            state.replaceState(tree);
            readRoutes(tree);
            paramGeneration_.fetch_add(1);
            presets.readFrom(tree);
            readScenes(tree);
            readSamples(tree);
            controls.fromTree(tree.getChildWithName("MIDIMAP"));
            diceLocks.store(static_cast<int>(tree.getProperty("diceLocks", 0)));
            if (static_cast<bool>(tree.getProperty("loops", false)))
                useLoops(); // listening from the start, as when it was saved
            lastSnapshot_ = presets.captureSnapshot(); // opening a project isn't an undo step
            undo_.clear();
            redo_.clear();
        }
}

std::vector<GristoProcessor::NoteSpan> GristoProcessor::renderSpans(double startBeats, double endBeats) const
{
    constexpr int kBlock = 512;
    constexpr double kRate = 48000.0;
    gristo::EngineParams params = p::readEngineParams(state, modPoints, &stepEdits, &circleSteps, &playedSteps);
    params.partMute.fill(false);
    gristo::Engine engine;
    engine.setParams(params);
    for (int a = 0; a < gristo::kNumArps; ++a)
    {
        int notes[gristo::kMaxHeldNotes] {};
        const int count = juce::jlimit(0, static_cast<int>(gristo::kMaxHeldNotes), displayArpInputCount[static_cast<size_t>(a)].load());
        for (int i = 0; i < count; ++i)
            notes[i] = displayArpInput[static_cast<size_t>(a)][static_cast<size_t>(i)].load();
        engine.setArpInput(a, notes, count);
    }
    const double tempo = juce::jlimit(20.0, 400.0, displayBpm.load());
    const double beatsPerBlock = kBlock * tempo / (60.0 * kRate);
    std::vector<NoteSpan> spans;
    std::vector<gristo::OutputEvent> events;
    auto close = [&spans](int part, int pitch, double beats) {
        for (auto it = spans.rbegin(); it != spans.rend(); ++it)
            if (it->part == part && it->pitch == pitch && it->end < 0.0)
            {
                it->end = beats;
                return;
            }
    };
    for (double ppq = startBeats; ppq < endBeats; ppq += beatsPerBlock)
    {
        events.clear();
        engine.process({ true, ppq, tempo, kRate, kBlock }, events);
        for (const auto& ev : events)
        {
            const double beats = ppq + ev.sampleOffset * tempo / (60.0 * kRate);
            if (!ev.noteOn)
                close(ev.voice, ev.note, beats);
            else if (beats < endBeats)
                spans.push_back({ ev.voice, beats, -1.0, ev.velocity, ev.note });
        }
    }
    for (auto& span : spans)
        if (span.end < 0.0)
            span.end = endBeats;
    return spans;
}

juce::MidiFile GristoProcessor::exportMidi(int bars, int part) const
{
    constexpr int kTicksPerBeat = 960, kBlock = 512;
    constexpr double kRate = 48000.0;
    auto value = [this](const juce::String& id) { return state.getRawParameterValue(id)->load(); };

    gristo::EngineParams params = p::readEngineParams(state, modPoints, &stepEdits, &circleSteps, &playedSteps);
    const auto wasMuted = params.partMute;
    params.partMute.fill(false); // the engine plays everything; muted parts are left out below
    gristo::Engine engine;
    engine.setParams(params);
    for (int a = 0; a < gristo::kNumArps; ++a)
    {
        int notes[gristo::kMaxHeldNotes] {};
        const int count = juce::jlimit(0, static_cast<int>(gristo::kMaxHeldNotes), displayArpInputCount[static_cast<size_t>(a)].load());
        for (int i = 0; i < count; ++i)
            notes[i] = displayArpInput[static_cast<size_t>(a)][static_cast<size_t>(i)].load();
        engine.setArpInput(a, notes, count);
    }
    const double bpm = displayPlaying.load() ? displayBpm.load() : (value(p::freeRun) > 0.5f ? static_cast<double>(value(p::freeTempo)) : displayBpm.load());
    const double tempo = juce::jlimit(20.0, 400.0, bpm);
    const double endBeats = std::max(1, bars) * 4.0, beatsPerBlock = kBlock * tempo / (60.0 * kRate);

    // What each part is exported as.
    auto included = [&](int voice) {
        if (part == kAllParts)
            return !wasMuted[static_cast<size_t>(voice)];
        if (part == kAllDrums)
            return voice < gristo::kNumVoices;
        return voice == part;
    };
    auto trackOf = [&](int voice) { return part == kAllParts ? (voice < gristo::kNumVoices ? 0 : voice - gristo::kNumVoices + 1) : 0; };
    auto pitchOf = [&](const gristo::OutputEvent& ev) {
        if (ev.voice >= gristo::kNumVoices)
            return ev.voice == gristo::kChordVoice ? ev.note - params.chords.shift
                                                    : ev.note - params.arps[static_cast<size_t>(ev.voice - gristo::kArpVoiceBase)].shift;
        const int note = static_cast<int>(value(p::voiceId(p::note, ev.voice)));
        return note < 24 ? note + 36 : note; // out of the split range, back to GM
    };

    const int numTracks = part == kAllParts ? gristo::kNumArps + 2 : 1;
    std::vector<juce::MidiMessageSequence> tracks(static_cast<size_t>(numTracks));
    std::vector<gristo::OutputEvent> events;
    std::vector<std::array<int, 128>> open(static_cast<size_t>(numTracks), std::array<int, 128> {});
    auto add = [&](const gristo::OutputEvent& ev, double beats) {
        if (!included(ev.voice))
            return;
        const int pitch = juce::jlimit(0, 127, pitchOf(ev));
        const double tick = std::round(juce::jlimit(0.0, endBeats, beats) * kTicksPerBeat);
        const auto velocity = static_cast<juce::uint8>(juce::jlimit(1, 127, juce::roundToInt(ev.velocity * 127.0f)));
        // Only close notes this file opened (one that would start after the end is left out).
        int& sounding = open[static_cast<size_t>(trackOf(ev.voice))][static_cast<size_t>(pitch)];
        if (!ev.noteOn && sounding == 0)
            return;
        sounding += ev.noteOn ? 1 : -1;
        tracks[static_cast<size_t>(trackOf(ev.voice))].addEvent(
            ev.noteOn ? juce::MidiMessage::noteOn(1, pitch, velocity) : juce::MidiMessage::noteOff(1, pitch), tick);
    };
    double ppq = 0.0;
    while (ppq < endBeats)
    {
        events.clear();
        engine.process({ true, ppq, tempo, kRate, kBlock }, events);
        for (const auto& ev : events)
        {
            const double beats = ppq + ev.sampleOffset * tempo / (60.0 * kRate);
            if (beats < endBeats || !ev.noteOn) // notes starting after the end belong to the next loop
                add(ev, beats);
        }
        ppq += beatsPerBlock;
    }
    events.clear();
    engine.process({ false, ppq, tempo, kRate, kBlock }, events); // stopping ends what still sounds
    for (const auto& ev : events)
        if (!ev.noteOn)
            add(ev, endBeats);

    juce::MidiFile file;
    file.setTicksPerQuarterNote(kTicksPerBeat);
    const char* const names[] = { "Drums", "Arp 1", "Arp 2", "Arp 3", "Chords" };
    for (int t = 0; t < numTracks; ++t)
    {
        auto& track = tracks[static_cast<size_t>(t)];
        if (part == kAllParts && track.getNumEvents() == 0)
            continue; // parts that are off
        const juce::String name = part == kAllParts ? juce::String(names[t]) : part == kAllDrums ? juce::String("Drums") : juce::String(gristo::partName(part));
        track.addEvent(juce::MidiMessage::textMetaEvent(3, "Gristo " + name), 0.0);
        if (file.getNumTracks() == 0)
        {
            track.addEvent(juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / tempo)), 0.0);
            track.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0.0);
        }
        track.addEvent(juce::MidiMessage::endOfTrack(), endBeats * kTicksPerBeat);
        track.sort();
        track.updateMatchedPairs();
        file.addTrack(track);
    }
    return file;
}

juce::File GristoProcessor::exportMidiToTempFile(int bars, int part) const
{
    const auto midi = exportMidi(bars, part);
    if (midi.getNumTracks() == 0)
        return {};
    const juce::String name = part == kAllParts ? juce::String("All") : part == kAllDrums ? juce::String("Drums") : juce::String(gristo::partName(part));
    auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("GristoMidi");
    folder.createDirectory();
    const auto file = folder.getChildFile("Gristo " + name + " " + juce::String(bars) + " bars.mid");
    file.deleteFile();
    juce::FileOutputStream out(file);
    if (!out.openedOk() || !midi.writeTo(out, part == kAllParts ? 1 : 0))
        return {};
    out.flush();
    return file;
}

// ---------------------------------------------------------------------------------
// Drum samples (message thread)

juce::File GristoProcessor::samplesFolder()
{
    auto folder = PresetManager::userFolder().getSiblingFile("Samples");
    folder.createDirectory();
    return folder;
}

bool GristoProcessor::setDrumSampleFile(int voice, const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return false;
    // One-shots: anything longer than 20 s is cut there.
    const auto length = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, static_cast<juce::int64>(reader->sampleRate * 20.0)));
    juce::AudioBuffer<float> buffer(2, length);
    reader->read(&buffer, 0, length, 0, true, true);
    auto data = std::make_shared<gristo::sound::SampleData>();
    data->sampleRate = reader->sampleRate;
    const float* l = buffer.getReadPointer(0);
    const float* r = buffer.getReadPointer(reader->numChannels > 1 ? 1 : 0);
    data->left.resize(static_cast<size_t>(length) + 1, 0.0f); // one extra sample, so it ends at zero
    data->right.resize(static_cast<size_t>(length) + 1, 0.0f);
    for (int i = 0; i < length; ++i)
    {
        data->left[static_cast<size_t>(i)] = std::isfinite(l[i]) ? juce::jlimit(-4.0f, 4.0f, l[i]) : 0.0f;
        data->right[static_cast<size_t>(i)] = std::isfinite(r[i]) ? juce::jlimit(-4.0f, 4.0f, r[i]) : 0.0f;
    }
    {
        const juce::SpinLock::ScopedLockType lock(sampleLock_);
        if (samples_[static_cast<size_t>(voice)] != nullptr)
            retiredSamples_.push_back(samples_[static_cast<size_t>(voice)]);
        if (retiredSamples_.size() > 12)
            retiredSamples_.erase(retiredSamples_.begin());
        samples_[static_cast<size_t>(voice)] = std::move(data);
        sampleNames_[static_cast<size_t>(voice)] = file.getFileName();
    }
    samplesChanged_.store(true);
    return true;
}

bool GristoProcessor::loadDrumSample(int voice, const juce::URL& source)
{
    if (voice < 0 || voice >= gristo::kNumVoices)
        return false;
    // Keep a copy in the samples folder, so the patch finds it again.
    juce::File file = source.isLocalFile() ? source.getLocalFile() : juce::File();
    if (!file.existsAsFile() || !file.isAChildOf(samplesFolder()))
    {
        const auto name = juce::File::createLegalFileName(source.isLocalFile() ? file.getFileName() : source.getFileName());
        const auto target = samplesFolder().getChildFile(name.isNotEmpty() ? name : juce::String("sample.wav"));
        if (file.existsAsFile())
        {
            if (file.getSize() > 64 * 1024 * 1024 || (!target.existsAsFile() && !file.copyFileTo(target)))
                return false;
        }
        else
        {
            std::unique_ptr<juce::InputStream> in(source.createInputStream(juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)));
            if (in == nullptr || in->getTotalLength() > 64 * 1024 * 1024)
                return false;
            juce::MemoryBlock data;
            in->readIntoMemoryBlock(data, 64 * 1024 * 1024 + 1);
            if (data.getSize() == 0 || data.getSize() > 64 * 1024 * 1024 || !target.replaceWithData(data.getData(), data.getSize()))
                return false;
        }
        file = target;
    }
    return setDrumSampleFile(voice, file);
}

void GristoProcessor::clearDrumSample(int voice)
{
    if (voice < 0 || voice >= gristo::kNumVoices)
        return;
    {
        const juce::SpinLock::ScopedLockType lock(sampleLock_);
        if (samples_[static_cast<size_t>(voice)] != nullptr)
            retiredSamples_.push_back(samples_[static_cast<size_t>(voice)]);
        samples_[static_cast<size_t>(voice)].reset();
        sampleNames_[static_cast<size_t>(voice)].clear();
    }
    samplesChanged_.store(true);
}

juce::String GristoProcessor::drumSampleName(int voice) const
{
    const juce::SpinLock::ScopedLockType lock(sampleLock_);
    return voice >= 0 && voice < gristo::kNumVoices ? sampleNames_[static_cast<size_t>(voice)] : juce::String();
}

void GristoProcessor::writeSamples(juce::ValueTree& parent) const
{
    parent.removeChild(parent.getChildWithName("SAMPLES"), nullptr);
    juce::ValueTree samples("SAMPLES");
    for (int v = 0; v < gristo::kNumVoices; ++v)
        samples.setProperty("voice" + juce::String(v), drumSampleName(v), nullptr);
    parent.appendChild(samples, nullptr);
}

void GristoProcessor::readSamples(const juce::ValueTree& parent)
{
    const auto samples = parent.getChildWithName("SAMPLES");
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        // Names only, looked up in the samples folder: a missing file means the kit's own sound.
        const auto name = juce::File::createLegalFileName(samples.getProperty("voice" + juce::String(v), "").toString());
        if (name == drumSampleName(v))
            continue;
        const auto file = samplesFolder().getChildFile(name);
        if (name.isEmpty() || !file.existsAsFile() || !setDrumSampleFile(v, file))
            clearDrumSample(v);
    }
}

// ---------------------------------------------------------------------------------
// Undo, scenes, dice (message thread)

void GristoProcessor::setValue(const juce::String& id, float value)
{
    if (diceSink_ != nullptr) // collecting a variation
    {
        diceSink_->emplace_back(id, value);
        return;
    }
    if (auto* param = state.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(value));
}

void GristoProcessor::applyControl(const ControlTarget& t, float value, bool fromNote)
{
    const bool press = value > 0.0f;
    auto normalised = [this](const juce::String& id, float v) {
        if (auto* param = state.getParameter(id))
            if (std::abs(param->getValue() - v) > 1.0e-6f)
                param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v));
    };
    switch (t.kind)
    {
        case ControlTarget::Param:
            // A fader or knob sets the value; a button is 1 while held (a switch stays on).
            if (auto* param = state.getParameter(t.paramA))
            {
                const bool isSwitch = dynamic_cast<juce::AudioParameterBool*>(param) != nullptr;
                if (fromNote && isSwitch)
                {
                    if (press)
                        normalised(t.paramA, param->getValue() > 0.5f ? 0.0f : 1.0f);
                }
                else
                    normalised(t.paramA, isSwitch ? (value >= 0.5f ? 1.0f : 0.0f) : value);
            }
            break;
        case ControlTarget::Toggle:
            if (press || !fromNote)
                if (auto* param = state.getParameter(t.paramA))
                    if (fromNote || value >= 0.5f)
                        normalised(t.paramA, param->getValue() > 0.5f ? 0.0f : 1.0f);
            break;
        case ControlTarget::Set:
        case ControlTarget::SetXY:
            if (press)
            {
                setValue(t.paramA, t.valueA);
                if (t.kind == ControlTarget::SetXY)
                    setValue(t.paramB, t.valueB);
            }
            break;
        case ControlTarget::Action:
            if (!press)
                break;
            if (t.action == ControlTarget::Scene)
            {
                if (sceneUsed(t.arg))
                    recallScene(t.arg);
                else
                    storeScene(t.arg);
            }
            else if (t.action == ControlTarget::Mutate)
                mutate(mutateAmount.load());
            else if (t.action == ControlTarget::Catch)
                catchHarmony();
            else if (t.action == ControlTarget::Undo)
                undo();
            else if (t.action == ControlTarget::Redo)
                redo();
            else
                loopAction(t.action, t.arg);
            break;
        default: break;
    }
}

void GristoProcessor::loadControllerLayout(int layout, int channel)
{
    using T = ControlTarget;
    channel = juce::jlimit(1, 16, channel);
    auto cc = [&](int ch, int number, const T& target) { controls.bind(ControlMap::key(ch, false, number), target); };
    auto note = [&](int ch, int number, const T& target) { controls.bind(ControlMap::key(ch, true, number), target); };
    auto level = [](int part) {
        return part < gristo::kNumVoices ? p::voiceId(p::drumLevel, part) : p::laneId(p::synthLevel, part - gristo::kNumVoices);
    };

    if (layout == LaunchControlRhythm || layout == LaunchControlMelody)
    {
        // Launch Control XL, factory user template numbers: three knob rows on CC 13-20,
        // 29-36 and 49-56, faders on CC 77-84, the two button rows on notes 41-44 / 57-60
        // and 73-76 / 89-92.
        controls.clearChannel(channel);
        const int focus[8] = { 41, 42, 43, 44, 57, 58, 59, 60 }, control[8] = { 73, 74, 75, 76, 89, 90, 91, 92 };
        if (layout == LaunchControlRhythm)
        {
            for (int v = 0; v < gristo::kNumVoices; ++v) // a column per drum
            {
                cc(channel, 13 + v, T::param(p::voiceId(p::fill, v)));
                cc(channel, 29 + v, T::param(p::voiceId(p::probability, v)));
                cc(channel, 49 + v, T::param(p::voiceId(p::voiceRatchet, v)));
                cc(channel, 77 + v, T::param(level(v)));
                note(channel, focus[v], T::toggle(p::voiceId(p::partMute, v)));
            }
            cc(channel, 19, T::param(p::mapX));
            cc(channel, 20, T::param(p::mapY));
            cc(channel, 35, T::param(p::busy));
            cc(channel, 36, T::param(p::loose));
            cc(channel, 55, T::param(p::wild));
            cc(channel, 56, T::param(p::kitDecay));
            cc(channel, 83, T::param(p::kitTone));
            cc(channel, 84, T::param(p::kitGain));
            note(channel, focus[6], T::toggle(p::linear));
            note(channel, focus[7], T::toggle(p::freeRun));
            for (int i = 0; i < 8; ++i)
                note(channel, control[i], T::act(T::Scene, i));
        }
        else
        {
            for (int s = 0; s < gristo::sound::kNumSynths; ++s) // a column per arp, then the chords
            {
                if (s < gristo::kNumArps)
                    cc(channel, 13 + s, T::param(p::laneId(p::arpDensity, s)));
                cc(channel, 29 + s, T::param(p::laneId(p::synthCutoff, s)));
                cc(channel, 49 + s, T::param(p::laneId(p::synthResonance, s)));
                cc(channel, 77 + s, T::param(level(gristo::kNumVoices + s)));
                cc(channel, 81 + s, T::param(p::laneId(p::synthReverb, s)));
                note(channel, focus[s], T::toggle(p::voiceId(p::partMute, gristo::kNumVoices + s)));
                note(channel, control[s], T::toggle(s < gristo::kNumArps ? p::laneId(p::arpOn, s) : p::chordOn));
            }
            cc(channel, 16, T::param(p::chordWander));
            cc(channel, 17, T::param(p::chordHomeX));
            cc(channel, 18, T::param(p::chordHomeY));
            cc(channel, 19, T::param(p::dirt));
            cc(channel, 20, T::param(p::space));
            cc(channel, 33, T::param(p::fxSize));
            cc(channel, 34, T::param(p::fxShimmer));
            cc(channel, 35, T::param(p::alive));
            cc(channel, 36, T::param(p::chordStrum));
            for (int m = 0; m < 4; ++m)
                cc(channel, 53 + m, T::param(p::laneId(p::macroValue, m)));
            note(channel, focus[4], T::act(T::Catch));
            note(channel, focus[5], T::act(T::Mutate));
            note(channel, focus[6], T::act(T::Undo));
            note(channel, focus[7], T::act(T::Redo));
            note(channel, control[4], T::toggle(p::chordMode));
            for (int g = 0; g < 3; ++g)
                note(channel, control[5 + g], T::set(p::grit, static_cast<float>(g)));
        }
        return;
    }

    // APC40 (original) in its generic mode: a track's controls arrive on that track's
    // MIDI channel. Clip grid notes 53-57 (top to bottom), clip stop 52, activator 50,
    // solo 49, track fader CC 7; scene launch notes 82-86, track knobs CC 48-55, device
    // knobs CC 16-23, master CC 14, crossfader CC 15 on the first channel.
    const int first = juce::jlimit(1, 9, channel);
    for (int column = 0; column < 8; ++column)
        controls.clearChannel(first + column);
    const int parts[8] = { 0, 1, 2, 3, 6, 7, 8, 9 }; // Kick, Snare, Hat 1, Hat 2, Arp 1-3, Chords
    for (int column = 0; column < 8; ++column)
    {
        const int ch = first + column;
        for (int row = 0; row < 5; ++row) // the harmony map: eight columns around the tonic, richest on top
            note(ch, 53 + row, T::setXY(p::chordHomeX, gristo::Chords::columnToX(column - 4), p::chordHomeY, gristo::Chords::rowToY(4 - row)));
        note(ch, 52, T::act(T::Scene, column));
        note(ch, 50, T::toggle(p::voiceId(p::partMute, parts[column])));
        note(ch, 49, T::toggle(p::voiceId(p::partSolo, parts[column])));
        cc(ch, 7, T::param(level(parts[column])));
    }
    const juce::String big[8] = { p::busy, p::loose, p::wild, p::dirt, p::space, p::alive, p::chordWander, p::fxShimmer };
    for (int k = 0; k < 8; ++k)
    {
        cc(first, 48 + k, T::param(big[k]));
        cc(first, 16 + k, T::param(p::laneId(p::macroValue, k)));
    }
    cc(first, 14, T::param(p::kitGain));
    cc(first, 15, T::param(p::mapX));
    note(first, 82, T::act(T::Mutate));
    note(first, 83, T::act(T::Catch));
    note(first, 84, T::act(T::Undo));
    note(first, 85, T::act(T::Redo));
    note(first, 86, T::toggle(p::chordOn));
    note(first, 91, T::toggle(p::freeRun));
}

void GristoProcessor::timerCallback()
{
    controls.drain([this](const ControlTarget& target, float value, bool fromNote) { applyControl(target, value, fromNote); });
    if (auto* loops = looper(); loops != nullptr && loops->takeGuarded())
    {
        setValue(p::loopLiveLevel, 0.0f);
        liveGuarded.store(true);
    }

    // Scenes: recall at once when stopped, else just before the next bar line.
    const bool playing = displayPlaying.load();
    const double ppq = displayPpq.load(), bpm = std::max(20.0, displayBpm.load());
    const auto bar = static_cast<std::int64_t>(std::floor(ppq / 4.0));
    if (chainScenes.load() && playing && pendingScene.load() < 0)
    {
        const int span = std::max(1, chainBars.load());
        if ((bar + 1) % span == 0 && chainQueuedBar_ != bar)
        {
            chainQueuedBar_ = bar;
            const int current = currentScene.load();
            for (int step = 1; step <= kNumScenes; ++step)
                if (const int next = ((current < 0 ? -1 : current) + step) % kNumScenes; sceneUsed(next))
                {
                    pendingScene.store(next);
                    break;
                }
        }
    }
    const int pending = pendingScene.load();
    if (pending != lastPending_)
    {
        lastPending_ = pending;
        sceneRequestBar_ = bar;
    }
    if (pending >= 0)
    {
        const double secondsToBar = (4.0 - std::fmod(ppq, 4.0)) * 60.0 / bpm;
        if (!sceneUsed(pending))
            pendingScene.compare_exchange_strong(lastPending_, -1);
        else if (!playing || secondsToBar <= 0.025 || bar != sceneRequestBar_)
        {
            presets.applySnapshot(scenes_[static_cast<size_t>(pending)]);
            currentScene.store(pending);
            int expected = pending;
            pendingScene.compare_exchange_strong(expected, -1);
        }
    }

    // Undo history: a few times a second, once the mouse is up, a changed state
    // becomes a step.
    if (++historyTick_ >= 25)
    {
        historyTick_ = 0;
        // A take being recorded becomes one step once it ends.
        if (!juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() && !recordingTake_.load())
        {
            auto now = presets.captureSnapshot();
            if (now != lastSnapshot_)
            {
                undo_.push_back(std::move(lastSnapshot_));
                if (undo_.size() > 64)
                    undo_.erase(undo_.begin());
                redo_.clear();
                lastSnapshot_ = std::move(now);
            }
        }
    }
}

void GristoProcessor::undo()
{
    if (undo_.empty())
        return;
    redo_.push_back(presets.captureSnapshot());
    lastSnapshot_ = std::move(undo_.back());
    undo_.pop_back();
    presets.applySnapshot(lastSnapshot_);
    lastSnapshot_ = presets.captureSnapshot(); // exactly what the parameters hold now
}

void GristoProcessor::switchAB(int side)
{
    side = juce::jlimit(0, 1, side);
    if (side == abSide_)
        return;
    ab_[abSide_] = presets.captureSnapshot();
    if (ab_[side].values.empty())
        ab_[side] = ab_[abSide_];
    abSide_ = side;
    presets.applySnapshot(ab_[side]);
}

void GristoProcessor::redo()
{
    if (redo_.empty())
        return;
    undo_.push_back(presets.captureSnapshot());
    lastSnapshot_ = std::move(redo_.back());
    redo_.pop_back();
    presets.applySnapshot(lastSnapshot_);
    lastSnapshot_ = presets.captureSnapshot();
}

bool GristoProcessor::beginMorph(int scene)
{
    if (!sceneUsed(scene))
        return false;
    morphFrom_ = presets.captureSnapshot();
    morphScene_ = scene;
    return true;
}

void GristoProcessor::setMorph(float amount)
{
    if (!sceneUsed(morphScene_))
        return;
    const Snapshot& to = scenes_[static_cast<size_t>(morphScene_)];
    if (to.values.size() != morphFrom_.values.size() || to.lanePoints.size() != morphFrom_.lanePoints.size())
        return;
    amount = juce::jlimit(0.0f, 1.0f, amount);
    Snapshot mix = morphFrom_;
    size_t i = 0;
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param))
            if (!PresetManager::isRoutingParameter(ranged->getParameterID()) && i < mix.values.size())
            {
                const bool switches = dynamic_cast<juce::AudioParameterChoice*>(param) != nullptr || dynamic_cast<juce::AudioParameterBool*>(param) != nullptr;
                const float a = morphFrom_.values[i], b = to.values[i];
                mix.values[i] = switches ? (amount < 0.5f ? a : b) : a + (b - a) * amount;
                ++i;
            }
    const size_t points = static_cast<size_t>(gristo::kNumModLanes * gristo::kMaxModPoints);
    for (size_t k = 0; k < mix.lanePoints.size(); ++k) // lane curves glide; drum step edits switch halfway
        mix.lanePoints[k] = k < points ? morphFrom_.lanePoints[k] + (to.lanePoints[k] - morphFrom_.lanePoints[k]) * amount
                                       : (amount < 0.5f ? morphFrom_.lanePoints[k] : to.lanePoints[k]);
    presets.applySnapshot(mix);
    currentScene.store(amount >= 1.0f ? morphScene_ : -1);
}

void GristoProcessor::storeScene(int scene)
{
    if (scene < 0 || scene >= kNumScenes)
        return;
    scenes_[static_cast<size_t>(scene)] = presets.captureSnapshot();
    currentScene.store(scene);
}

void GristoProcessor::clearScene(int scene)
{
    if (scene < 0 || scene >= kNumScenes)
        return;
    scenes_[static_cast<size_t>(scene)] = {};
    int expected = scene;
    currentScene.compare_exchange_strong(expected, -1);
}

namespace {
bool isRouteParameter(const juce::String& id) { return id.startsWith(p::modTarget) || id.startsWith(p::macroTarget) || id.startsWith(p::lfoTarget); }
} // namespace

void GristoProcessor::loadVintagePatch(int synth, int patch)
{
    const auto& patches = gristo::sound::vintagePatches();
    if (synth < 0 || synth >= gristo::sound::kNumSynths || patch < 0 || patch >= static_cast<int>(patches.size()))
        return;
    applyVintagePatch(synth, patches[static_cast<size_t>(patch)]);
}

int GristoProcessor::adoptVintageVoice(int synth)
{
    if (synth < 0 || synth >= gristo::sound::kNumSynths)
        return 0;
    const auto params = p::readSynthParams(state, synth);
    if (params.sound == gristo::sound::SynthSound::Vintage)
        return 0;
    gristo::sound::VintagePatch from;
    if (gristo::sound::vintageFromSound(params, from))
    {
        applyVintagePatch(synth, from);
        return 1;
    }
    // A sound the panel can't express: the voice as its panel was left.
    if (auto* param = state.getParameter(p::laneId(p::synthSound, synth)))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(gristo::sound::SynthSound::Vintage)));
        param->endChangeGesture();
    }
    return 2;
}

void GristoProcessor::applyVintagePatch(int synth, const gristo::sound::VintagePatch& v)
{
    auto set = [this](const juce::String& id, float value) {
        if (auto* param = state.getParameter(id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost(param->convertTo0to1(value));
            param->endChangeGesture();
        }
    };
    set(p::laneId(p::synthSound, synth), static_cast<float>(gristo::sound::SynthSound::Vintage));
    set(p::laneId(p::synthCutoff, synth), v.cutoff);
    set(p::laneId(p::synthResonance, synth), v.resonance);
    set(p::laneId(p::synthEnv, synth), v.env);
    set(p::laneId(p::synthAttack, synth), v.attack);
    set(p::laneId(p::synthRelease, synth), v.release);
    set(p::laneId(p::synthGlide, synth), v.glide);
    set(p::laneId(p::synthFilter, synth), static_cast<float>(v.filter));
    for (const auto& k : p::vintageKnobs())
        set(p::laneId(k.id, synth), v.panel.*k.field);
    set(p::laneId(p::vintageUnison, synth), static_cast<float>(v.panel.unison));
    set(p::laneId(p::vintageSync, synth), v.panel.sync ? 1.0f : 0.0f);
    set(p::laneId(p::vintageSubSquare, synth), v.panel.subSquare ? 1.0f : 0.0f);
    set(p::laneId(p::vintageMono, synth), v.panel.mono ? 1.0f : 0.0f);
    set(p::laneId(p::vintageChorus, synth), static_cast<float>(v.panel.chorus));
}

void GristoProcessor::auditionChord(int cellCode)
{
    sequenceCount_.store(0);
    auditionCell_.store(cellCode);
    auditionRequest_.fetch_add(1);
}

void GristoProcessor::auditionRelease() { auditionReleasedFor_.store(auditionRequest_.load()); }

void GristoProcessor::auditionSequence(const std::vector<std::pair<int, int>>& chords)
{
    const int n = std::min(static_cast<int>(chords.size()), gristo::kMaxProgression);
    if (n == 0)
        return;
    for (int k = 0; k < n; ++k)
    {
        sequenceCells_[static_cast<size_t>(k)].store(chords[static_cast<size_t>(k)].first);
        sequenceBeats_[static_cast<size_t>(k)].store(std::max(1, chords[static_cast<size_t>(k)].second));
    }
    sequenceCount_.store(n);
    auditionCell_.store(chords.front().first);
    auditionRequest_.fetch_add(1);
}

void GristoProcessor::writeRoutes(juce::ValueTree& parent) const
{
    juce::ValueTree routes("ROUTES");
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param); ranged != nullptr && isRouteParameter(ranged->getParameterID()))
        {
            const int target = juce::roundToInt(ranged->convertFrom0to1(ranged->getValue()));
            if (target < gristo::mod::kNumTargets || p::parameterTargetId(target).isEmpty())
                continue; // the built-in targets (and numbers past the list) keep their numbers
            juce::ValueTree route("ROUTE");
            route.setProperty("slot", ranged->getParameterID(), nullptr);
            route.setProperty("param", p::parameterTargetId(target), nullptr);
            routes.appendChild(route, nullptr);
        }
    parent.appendChild(routes, nullptr);
}

void GristoProcessor::readRoutes(const juce::ValueTree& parent)
{
    const auto routes = parent.getChildWithName("ROUTES");
    if (!routes.isValid())
        return; // saved before routes were named: the numbers stand
    for (const auto& route : routes)
        if (auto* param = state.getParameter(route["slot"].toString()))
        {
            const int target = p::parameterTarget(route["param"].toString());
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(std::max(0, target))));
        }
}

void GristoProcessor::writeScenes(juce::ValueTree& parent) const
{
    juce::ValueTree scenes("SCENES");
    auto encode = [](const std::vector<float>& v) { return juce::MemoryBlock(v.data(), v.size() * sizeof(float)).toBase64Encoding(); };
    for (int i = 0; i < kNumScenes; ++i)
        if (sceneUsed(i))
        {
            juce::ValueTree scene("SCENE");
            scene.setProperty("index", i, nullptr);
            scene.setProperty("values", encode(scenes_[static_cast<size_t>(i)].values), nullptr);
            scene.setProperty("lanes", encode(scenes_[static_cast<size_t>(i)].lanePoints), nullptr);
            // Also by parameter name and plain value, so a scene still loads after an
            // update adds parameters or choices.
            const auto& values = scenes_[static_cast<size_t>(i)].values;
            size_t k = 0;
            for (auto* param : getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param))
                    if (!PresetManager::isRoutingParameter(ranged->getParameterID()) && k < values.size())
                    {
                        juce::ValueTree child("PARAM");
                        child.setProperty("id", ranged->getParameterID(), nullptr);
                        child.setProperty("value", ranged->convertFrom0to1(values[k++]), nullptr);
                        scene.appendChild(child, nullptr);
                    }
            scenes.appendChild(scene, nullptr);
        }
    scenes.setProperty("chain", chainScenes.load(), nullptr);
    scenes.setProperty("chainBars", chainBars.load(), nullptr);
    parent.appendChild(scenes, nullptr);
}

void GristoProcessor::readScenes(const juce::ValueTree& parent)
{
    for (auto& scene : scenes_)
        scene = {};
    currentScene.store(-1);
    pendingScene.store(-1);
    const auto scenes = parent.getChildWithName("SCENES");
    chainScenes.store(static_cast<bool>(scenes.getProperty("chain", false)));
    chainBars.store(juce::jlimit(1, 16, static_cast<int>(scenes.getProperty("chainBars", 4))));
    const size_t expected = presets.captureSnapshot().values.size();
    auto decode = [](const juce::String& text) {
        juce::MemoryBlock block;
        block.fromBase64Encoding(text);
        std::vector<float> v(block.getSize() / sizeof(float));
        if (!v.empty())
            std::memcpy(v.data(), block.getData(), v.size() * sizeof(float));
        for (float& x : v)
            x = std::isfinite(x) ? juce::jlimit(0.0f, 1.0f, x) : 0.0f;
        return v;
    };
    for (const auto& scene : scenes)
    {
        const int i = static_cast<int>(scene.getProperty("index", -1));
        Snapshot snapshot { decode(scene["values"].toString()), decode(scene["lanes"].toString()) };
        if (scene.getChildWithName("PARAM").isValid())
        {
            // Saved by name: parameters it doesn't know get their defaults.
            std::map<juce::String, float> plain;
            for (const auto& child : scene)
                if (child.hasType("PARAM"))
                    if (const auto v = static_cast<float>(child["value"]); std::isfinite(v))
                        plain[child["id"].toString()] = v;
            snapshot.values.clear();
            for (auto* param : getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param))
                    if (!PresetManager::isRoutingParameter(ranged->getParameterID()))
                    {
                        const auto it = plain.find(ranged->getParameterID());
                        snapshot.values.push_back(it != plain.end() ? juce::jlimit(0.0f, 1.0f, ranged->convertTo0to1(it->second))
                                                                    : ranged->getDefaultValue());
                    }
        }
        // Only scenes saved with this exact set of parameters fit.
        if (i >= 0 && i < kNumScenes && snapshot.values.size() == expected
            && (snapshot.lanePoints.size() == static_cast<size_t>(gristo::kNumModLanes * gristo::kMaxModPoints)
                || snapshot.lanePoints.size() == static_cast<size_t>(gristo::kNumModLanes * gristo::kMaxModPoints) + stepEdits.size()
                || snapshot.lanePoints.size() == static_cast<size_t>(gristo::kNumModLanes * gristo::kMaxModPoints) + stepEdits.size() + circleSteps.size()
                || snapshot.lanePoints.size()
                       == static_cast<size_t>(gristo::kNumModLanes * gristo::kMaxModPoints) + stepEdits.size() + circleSteps.size() + playedSteps.size()))
            scenes_[static_cast<size_t>(i)] = std::move(snapshot);
    }
}

void GristoProcessor::diceAll()
{
    const int locks = diceLocks.load();
    for (int section = 0; section < NumSections; ++section)
        if ((locks & (1 << section)) == 0)
            dice(section);
}

void GristoProcessor::applySettings(const ParamValues& settings)
{
    for (const auto& [id, value] : settings)
        if (auto* param = state.getParameter(id))
        {
            const float normalised = juce::jlimit(0.0f, 1.0f, param->convertTo0to1(value));
            if (std::abs(param->getValue() - normalised) > 1.0e-6f)
                param->setValueNotifyingHost(normalised);
        }
}

void GristoProcessor::startVariations(int section, float distance)
{
    if (variationSection_ >= 0 && variationSection_ != section)
        keepVariations(); // another section: the last one stays as it is
    if (variationSection_ != section)
    {
        // What the section's settings are now: the starting point, and what Back restores.
        ParamValues ids;
        juce::Random any(1);
        diceRandom_ = &any;
        diceSink_ = &ids;
        dice(section);
        diceSink_ = nullptr;
        diceRandom_ = nullptr;
        variationOriginal_.clear();
        for (const auto& [id, value] : ids)
            if (auto* param = state.getParameter(id))
                variationOriginal_.emplace_back(id, param->convertFrom0to1(param->getValue()));
        variationSection_ = section;
    }
    variationSeed_ = juce::Random::getSystemRandom().nextInt64();
    regenerateVariations(distance);
}

void GristoProcessor::regenerateVariations(float distance)
{
    if (variationSection_ < 0)
        return;
    distance = juce::jlimit(0.0f, 1.0f, distance);
    for (int k = 0; k < kNumVariations; ++k)
    {
        // A take: the section diced with its own seed, then drawn back towards where it
        // was by (1 - distance). Switches and choices change only with a chance of `distance`.
        ParamValues diced;
        juce::Random r(variationSeed_ + k * 7919);
        diceRandom_ = &r;
        diceSink_ = &diced;
        dice(variationSection_);
        diceSink_ = nullptr;
        diceRandom_ = nullptr;
        auto& take = variations_[static_cast<size_t>(k)];
        take.clear();
        for (const auto& [id, value] : diced)
        {
            auto* param = state.getParameter(id);
            if (param == nullptr)
                continue;
            float from = value;
            for (const auto& [oid, ovalue] : variationOriginal_)
                if (oid == id)
                    from = ovalue;
            const bool stepped = dynamic_cast<juce::AudioParameterChoice*>(param) != nullptr || dynamic_cast<juce::AudioParameterBool*>(param) != nullptr
                                 || dynamic_cast<juce::AudioParameterInt*>(param) != nullptr || param->getNumSteps() < 64;
            float to = value;
            if (stepped)
                to = r.nextFloat() < distance ? value : from;
            else
            {
                const float a = param->convertTo0to1(from), b = param->convertTo0to1(value);
                to = param->convertFrom0to1(a + (b - a) * distance);
            }
            take.emplace_back(id, to);
        }
    }
    pickVariation(0);
}

void GristoProcessor::pickVariation(int index)
{
    if (variationSection_ < 0 || index < 0 || index >= kNumVariations)
        return;
    variationPicked_ = index;
    applySettings(variations_[static_cast<size_t>(index)]);
}

void GristoProcessor::keepVariations()
{
    variationSection_ = variationPicked_ = -1;
    variationOriginal_.clear();
}

void GristoProcessor::cancelVariations()
{
    if (variationSection_ >= 0)
        applySettings(variationOriginal_);
    keepVariations();
}

void GristoProcessor::dice(int section)
{
    auto& r = diceRandom_ != nullptr ? *diceRandom_ : juce::Random::getSystemRandom();
    auto range = [&r](float lo, float hi) { return lo + (hi - lo) * r.nextFloat(); };
    auto pick = [&r](std::initializer_list<float> options) { return *(options.begin() + r.nextInt(static_cast<int>(options.size()))); };
    auto choices = [this](const juce::String& id) {
        const auto* param = state.getParameter(id);
        return param != nullptr ? param->getNumSteps() : 1;
    };
    if (section == DicePattern)
    {
        setValue(p::mapX, r.nextFloat());
        setValue(p::mapY, r.nextFloat());
        setValue(p::chaos, r.nextFloat() < 0.7f ? 0.0f : range(0.05f, 0.35f));
        setValue(p::variation, static_cast<float>(r.nextInt(100)));
        const float centres[gristo::kNumVoices] = { 0.58f, 0.52f, 0.6f, 0.35f, 0.4f, 0.35f };
        for (int v = 0; v < gristo::kNumVoices; ++v)
            setValue(p::voiceId(p::fill, v), juce::jlimit(0.0f, 1.0f, centres[v] + range(-0.2f, 0.2f)));
    }
    else if (section == DiceGroove)
    {
        setValue(p::timing, static_cast<float>(r.nextInt(choices(p::timing))));
        setValue(p::loose, r.nextFloat() < 0.25f ? 0.0f : range(0.15f, 0.9f));
        setValue(p::feeling, r.nextFloat() < 0.5f ? 0.0f : static_cast<float>(r.nextInt(choices(p::feeling))));
        setValue(p::feelMs, range(5.0f, 20.0f));
    }
    else if (section == DiceKit)
    {
        setValue(p::kitType, static_cast<float>(r.nextInt(choices(p::kitType))));
        setValue(p::kitTune, static_cast<float>(juce::roundToInt(range(-3.0f, 3.0f))));
        setValue(p::kitDecay, range(0.35f, 0.65f));
        setValue(p::kitTone, range(0.35f, 0.65f));
        setValue(p::kitDrive, r.nextFloat() < 0.5f ? 0.0f : range(0.05f, 0.4f));
    }
    else if (section >= DiceArp1 && section <= DiceArp3)
    {
        const int a = section - DiceArp1;
        setValue(p::laneId(p::arpMode, a), 1.0f); // Generate
        setValue(p::laneId(p::arpSeed, a), static_cast<float>(r.nextInt({ 1, 10000 })));
        setValue(p::laneId(p::arpLength, a), pick({ 4.0f, 6.0f, 8.0f, 8.0f, 12.0f, 16.0f }));
        setValue(p::laneId(p::arpDensity, a), range(0.5f, 0.95f));
        setValue(p::laneId(p::arpAccent, a), range(0.1f, 0.4f));
        setValue(p::laneId(p::arpSlide, a), r.nextFloat() < 0.4f ? 0.0f : range(0.05f, 0.35f));
        setValue(p::laneId(p::arpOctaves, a), pick({ 1.0f, 1.0f, 2.0f }));
        setValue(p::laneId(p::arpGate, a), pick({ 1.0f, 2.0f, 2.0f, 3.0f, 4.0f }));
        const int first = r.nextInt(gristo::kNumVoices), second = r.nextFloat() < 0.4f ? r.nextInt(gristo::kNumVoices) : first;
        for (int v = 0; v < gristo::kNumVoices; ++v)
            setValue(p::slotId(p::arpTrigger, a, v), v == first || v == second ? 1.0f : 0.0f);
        setValue(p::laneId(p::arpGateVar, a), r.nextFloat() < 0.4f ? 0.0f : range(0.3f, 1.0f));
    }
    else if (section == DiceChords)
    {
        // A new home near the tonic, a new way of walking, nothing caught.
        setValue(p::chordHomeX, gristo::Chords::columnToX(r.nextInt({ -3, 4 })));
        setValue(p::chordHomeY, gristo::Chords::rowToY(r.nextInt(gristo::kHarmonyRows)));
        setValue(p::chordWander, range(0.2f, 0.75f));
        setValue(p::chordSeed, static_cast<float>(r.nextInt({ 1, 10000 })));
        setValue(p::chordFrozen, 0.0f);
    }
    else if (section >= DiceSound1 && section <= DiceSound4)
    {
        const int synth = section - DiceSound1;
        // Arp 1 stays a bass; the others get any sound of the same family or a neighbour.
        const int count = static_cast<int>(gristo::sound::SynthSound::Count);
        int sound = r.nextInt(count);
        for (int tries = 0; tries < 40; ++tries, sound = r.nextInt(count))
        {
            const juce::String category = gristo::sound::synthCategoryName(static_cast<gristo::sound::SynthSound>(sound));
            if (synth == 0 ? category == "Bass" : synth == gristo::sound::kChordSynth ? (category == "Pads" || category == "Keys" || category == "Acoustic") : category != "Bass")
                break;
        }
        setValue(p::laneId(p::synthSound, synth), static_cast<float>(sound));
        setValue(p::laneId(p::synthCutoff, synth), range(0.35f, 0.75f));
        setValue(p::laneId(p::synthResonance, synth), range(0.3f, 0.7f));
        setValue(p::laneId(p::synthEnv, synth), range(0.3f, 0.7f));
        setValue(p::laneId(p::synthAttack, synth), range(0.4f, 0.6f));
        setValue(p::laneId(p::synthRelease, synth), range(0.4f, 0.65f));
        setValue(p::laneId(p::synthReverb, synth), synth == 0 ? range(0.0f, 0.15f) : range(0.1f, 0.45f));
        setValue(p::laneId(p::synthDelay, synth), r.nextFloat() < 0.5f ? 0.0f : range(0.1f, 0.35f));
        for (int k = 0; k < gristo::sound::kSynthToneKnobs; ++k) // a variation on the design, not a wreck of it
            setValue(p::slotId(p::synthTone, synth, k), range(0.35f, 0.65f));
        setValue(p::laneId(p::synthFilter, synth), 0.0f);
        setValue(p::laneId(p::synthAlgo, synth), 0.0f);
    }
}

void GristoProcessor::mutate(float amount)
{
    amount = juce::jlimit(0.0f, 1.0f, amount);
    if (amount >= 0.97f)
    {
        diceAll();
        return;
    }
    if (amount <= 0.0f)
        return;
    auto& r = juce::Random::getSystemRandom();
    const int locks = diceLocks.load();
    auto open = [locks](int section) { return (locks & (1 << section)) == 0; };
    auto value = [this](const juce::String& id) { return state.getRawParameterValue(id)->load(); };
    // Moves a parameter by up to `span` (in its own units) times the amount, inside its range.
    auto nudge = [&](const juce::String& id, float span) {
        if (auto* param = state.getParameter(id))
        {
            const auto range = param->getNormalisableRange();
            setValue(id, juce::jlimit(range.start, range.end, value(id) + (r.nextFloat() * 2.0f - 1.0f) * span * amount));
        }
    };
    auto chance = [&](float scale = 1.0f) { return r.nextFloat() < amount * scale; };

    if (open(DicePattern))
    {
        nudge(p::mapX, 0.35f);
        nudge(p::mapY, 0.35f);
        for (int v = 0; v < gristo::kNumVoices; ++v)
            nudge(p::voiceId(p::fill, v), 0.2f);
        if (chance())
            setValue(p::variation, static_cast<float>(r.nextInt(100)));
    }
    if (open(DiceGroove))
        nudge(p::loose, 0.25f);
    if (open(DiceKit))
    {
        nudge(p::kitDecay, 0.2f);
        nudge(p::kitTone, 0.2f);
        if (chance(0.3f))
            dice(DiceKit);
    }
    for (int a = 0; a < gristo::kNumArps; ++a)
        if (open(DiceArp1 + a))
        {
            if (chance())
                setValue(p::laneId(p::arpSeed, a), static_cast<float>(r.nextInt({ 1, 10000 })));
            nudge(p::laneId(p::arpDensity, a), 0.25f);
            nudge(p::laneId(p::arpAccent, a), 0.2f);
        }
    if (open(DiceChords))
    {
        // Home moves a step along the map (still related to where it was).
        if (chance())
            setValue(p::chordHomeX, juce::jlimit(0.0f, 1.0f, value(p::chordHomeX) + (r.nextBool() ? 0.1f : -0.1f)));
        if (chance(0.5f))
            setValue(p::chordHomeY, juce::jlimit(0.0f, 1.0f, value(p::chordHomeY) + (r.nextBool() ? 0.25f : -0.25f)));
        if (chance() && value(p::chordFrozen) < 0.5f)
            setValue(p::chordSeed, static_cast<float>(r.nextInt({ 1, 10000 })));
    }
    for (int synth = 0; synth < gristo::sound::kNumSynths; ++synth)
        if (open(DiceSound1 + synth))
        {
            nudge(p::laneId(p::synthCutoff, synth), 0.25f);
            nudge(p::laneId(p::synthResonance, synth), 0.2f);
            nudge(p::laneId(p::synthEnv, synth), 0.2f);
            if (chance(0.25f))
                dice(DiceSound1 + synth);
        }
}

bool GristoProcessor::harmonyCaught() const
{
    return state.getRawParameterValue(p::chordFrozen)->load() > 0.5f;
}

void GristoProcessor::catchHarmony()
{
    if (harmonyCaught())
    {
        setValue(p::chordFrozen, 0.0f);
        return;
    }
    const auto chords = p::readEngineParams(state, modPoints, &stepEdits, &circleSteps, &playedSteps).chords;
    const auto step = static_cast<std::int64_t>(std::floor(heardPpq() * gristo::kStepsPerBeat)); // catch what you hear
    auto phrase = gristo::Chords::phraseAt(chords, step);
    // Early in a phrase, what you just heard and liked is the one before.
    const int length = gristo::Chords::phraseSteps(chords);
    if (phrase > 0 && static_cast<int>(step - phrase * length) < length / 4)
        --phrase;
    setValue(p::chordLoop, static_cast<float>(phrase % 1000000));
    setValue(p::chordFrozen, 1.0f);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
#if GRISTO_DIGITONE
    return new GristoProcessor(gristo::params::Edition::Digitone);
#else
    return new GristoProcessor();
#endif
}
