#include "gristo/Engine.h"

#include "gristo/Random.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gristo {

namespace {
constexpr std::uint32_t kStabChanceStream = 0x57AB5u;
constexpr std::uint32_t kCompStream = 0xC0A1Bu;

// The note a grace note slides up from: a semitone under `note`, or a whole tone if
// that is in the chord (a held note can't be struck twice); -1: none fits.
int gracePitch(const gristo::Chord& chord, int note)
{
    for (const int below : { 1, 2 })
    {
        const int pitch = note - below;
        if (pitch >= 0 && std::find(chord.notes.begin(), chord.notes.begin() + chord.count, pitch) == chord.notes.begin() + chord.count)
            return pitch;
    }
    return -1;
}
constexpr float kMinVelocity = 1.0f / 127.0f;
constexpr int kMaxStepsPerBlock = 4096;
constexpr double kSlideOverlapBeats = 0.02; // legato overlap for slides (~10 ms at 120 bpm)
constexpr double kSlideHoldBeats = 4.0;     // a slide note waits up to a bar for the next note
} // namespace

Engine::Engine(const DrumMapData& data) : map_(data), generator_(map_)
{
    pending_.reserve(256);
}

const char* partName(int part)
{
    static const char* const names[kNumArps + 1] = { "Arp 1", "Arp 2", "Arp 3", "Chords" };
    if (part < kNumVoices)
        return voiceName(part);
    return names[std::clamp(part - kNumVoices, 0, kNumArps)];
}

void Engine::reset()
{
    drumSuppressed_.fill(0);
    for (auto& n : noteSuppressed_)
        n.fill(0);
    pending_.clear();
    sounding_.fill(false);
    for (ArpState& st : arps_)
    {
        st.sounding.fill(false);
        st.needsResync = true;
        st.lastNote = -1;
        st.lastSlide = false;
    }
    chord_ = ChordState {};
    needsResync_ = true;
}

void Engine::setArpInput(int arp, const int* notes, int count)
{
    ArpState& st = arps_[static_cast<size_t>(arp)];
    st.heldCount = std::clamp(count, 0, kMaxHeldNotes);
    std::copy(notes, notes + st.heldCount, st.held.begin());
}

int Engine::resetSteps(const ArpParams& p)
{
    const int bars = p.resetBars >= 16 ? 16 : p.resetBars >= 8 ? 8 : p.resetBars >= 4 ? 4 : p.resetBars >= 2 ? 2 : 1;
    return bars * kStepsPerBar;
}

bool Engine::arpActive(int arp) const
{
    const ArpParams& ap = params_.arps[static_cast<size_t>(arp)];
    return ap.enabled && (ap.clock != ArpClock::Drums || std::any_of(ap.triggers.begin(), ap.triggers.end(), [](bool t) { return t; }));
}

bool Engine::arpClockTick(int arp, std::int64_t step, HitInfo& tick, double& earliest) const
{
    // The clock's ticks inside this 16th (none, one or two), counted from the reset bar so
    // a dotted value starts its phrase over with the arp.
    const ArpParams& ap = params_.arps[static_cast<size_t>(arp)];
    const int period = arpClockPeriod(ap.clock);
    const double straight = static_cast<double>(step) / kStepsPerBeat;
    const std::int64_t phase = floorMod(step, resetSteps(ap)) * kArpClockPerStep;
    const int first = static_cast<int>((period - phase % period) % period);
    // Triplets run even; the other values swing with the drums.
    const bool triplet = period % 3 != 0;
    const double start = triplet ? straight : gridAt(step);
    const double length = triplet ? 1.0 / kStepsPerBeat : gridAt(step + 1) - start;
    earliest = std::min(start, straight);
    if (first >= kArpClockPerStep)
        return false;
    tick = HitInfo {};
    tick.on = true;
    tick.gridBeats = tick.timeBeats = start + length * first / kArpClockPerStep;
    tick.rollCount = 1 + (kArpClockPerStep - 1 - first) / period;
    tick.rollSpacingBeats = length * period / kArpClockPerStep;
    // A light metre in the velocities, so a clocked line doesn't sound typed in.
    tick.accent = first == 0 && floorMod(step, kStepsPerBar) == 0;
    tick.velocityNorm = tick.accent ? 1.0f : first == 0 && floorMod(step, kStepsPerBeat) == 0 ? 0.8f : kNormalVelocity;
    return true;
}

bool Engine::arpTrigger(int arp, std::int64_t step, double bpm, HitInfo& best, double& earliest) const
{
    // Simultaneous trigger hits advance the arp once; the loudest hit wins.
    const ArpParams& ap = params_.arps[static_cast<size_t>(arp)];
    if (ap.clock != ArpClock::Drums)
        return arpClockTick(arp, step, best, earliest);
    bool found = false;
    earliest = std::numeric_limits<double>::infinity();
    for (int v = 0; v < kNumVoices; ++v)
    {
        if (!ap.triggers[static_cast<size_t>(v)] || (ap.triggersFollowMute && params_.partMute[static_cast<size_t>(v)]))
            continue;
        HitInfo h = describe(step, v, bpm, true);
        earliest = std::min(earliest, h.timeBeats);
        // The arp follows the drum pattern as written: hits the drums' Probability
        // skipped still step it (the arp's own Probability decides its notes).
        if (h.dropped)
        {
            h.on = true;
            h.velocityNorm = h.accent ? 1.0f : kNormalVelocity;
        }
        if (h.on && (!found || h.velocityNorm > best.velocityNorm))
        {
            best = h;
            found = true;
        }
    }
    // Every trigger muted (Post): the steps still pass, so unmuting doesn't play them all at once.
    if (!std::isfinite(earliest))
        earliest = static_cast<double>(step) / kStepsPerBeat;
    return found;
}

void Engine::resyncArp(int arp, std::int64_t firstStep, double bpm)
{
    // Recount the trigger hits since the last reset bar, exactly as continuous
    // playback would have counted them.
    ArpState& st = arps_[static_cast<size_t>(arp)];
    const int resetLen = resetSteps(params_.arps[static_cast<size_t>(arp)]);
    const std::int64_t cycleStart = floorDiv(firstStep, resetLen) * resetLen;
    st.triggers = 0;
    for (std::int64_t s = cycleStart; s < firstStep; ++s)
    {
        HitInfo h;
        double earliest = 0.0;
        if (arpTrigger(arp, s, bpm, h, earliest))
            st.triggers += h.rollCount;
    }
    const int divide = std::clamp(params_.arps[static_cast<size_t>(arp)].divide, 1, 16);
    st.count = (st.triggers + divide - 1) / divide;
    st.nextStep = firstStep;
    st.lastNote = -1;
    st.lastSlide = false;
    st.needsResync = false;
}

const ArpPattern& Engine::arpPattern(int arp, std::int64_t cycle)
{
    ArpState& st = arps_[static_cast<size_t>(arp)];
    const ArpParams& ap = params_.arps[static_cast<size_t>(arp)];
    if (st.patternCycle != cycle || st.patternSeed != ap.seed || st.patternMutate != ap.mutate)
    {
        st.pattern = Arp::pattern(ap.seed, ap.mutate, std::max<std::int64_t>(0, cycle));
        st.patternCycle = cycle;
        st.patternSeed = ap.seed;
        st.patternMutate = ap.mutate;
    }
    return st.pattern;
}

void Engine::playArp(int arp, std::int64_t step, std::int64_t k, std::int64_t cycle, double beats, float velocityNorm)
{
    ArpState& st = arps_[static_cast<size_t>(arp)];
    // Modulation lanes are read at the drum step that triggered the arp.
    const ArpParams ap = hasModulation_ ? effectiveParams(step).arps[static_cast<size_t>(arp)] : params_.arps[static_cast<size_t>(arp)];
    const int voice = kArpVoiceBase + arp;
    ArpPool pool;
    if (ap.followChords && chordsActive())
    {
        // The chord sequencer's current chord is this arp's "held" chord.
        const Chord chord = chordAt(step);
        pool = Arp::pool(ap, chord.notes.data(), chord.count);
    }
    else
    {
        pool = Arp::pool(ap, st.held.data(), st.heldCount);
    }
    static const ArpPattern kNoPattern {};
    const ArpPattern& pattern = ap.mode == ArpMode::Generate ? arpPattern(arp, cycle) : kNoPattern;
    ArpNote n = Arp::noteFor(ap, pool, pattern, k, cycle);
    if (n.play && (ap.probability < 1.0f || ap.probabilityRandom > 0.0f))
    {
        // Same idea as the drums' Probability: hashed per step, so re-renders match.
        const auto a = static_cast<std::uint32_t>(arp);
        float chance = ap.probability;
        if (ap.probabilityRandom > 0.0f)
            chance += rnd::bipolar(rnd::hash(params_.pattern.seed, 0xA9B0u + a, floorDiv(step, kStepsPerBar))) * 0.5f * ap.probabilityRandom;
        if (rnd::unit(rnd::hash(params_.pattern.seed, 0xA9C0u + a, step, k)) >= std::clamp(chance, 0.0f, 1.0f))
            n.play = false;
    }
    const int note = Arp::outputNote(n.note + ap.transpose, ap.shift);

    // End the previous note: slides overlap into a new pitch (legato), everything
    // else is cut at the new onset so the line stays monophonic.
    auto endPrevious = [&](bool slideInto) {
        if (st.lastNote < 0)
            return;
        // Only the last note's own note-off: an earlier one of the same pitch was
        // already cut at that note's onset and must stay before it.
        for (Pending& p : pending_)
            if (!p.noteOn && p.voice == voice && p.note == st.lastNote && p.beats > st.lastOnset)
                p.beats = slideInto ? beats + kSlideOverlapBeats : std::min(p.beats, beats);
    };

    if (!n.play)
    {
        if (st.lastSlide)
            endPrevious(false); // a rest after a slide: don't leave the note hanging
        st.lastSlide = false;
        return;
    }
    endPrevious(st.lastSlide && st.lastNote != note);

    const float lo = std::clamp(ap.velMin, 0.0f, 1.0f);
    const float hi = std::clamp(ap.velMax, lo, 1.0f);
    const float norm = n.accent ? 1.0f : std::clamp(velocityNorm + ap.velocityOffset, 0.0f, 1.0f);
    const float velocity = std::clamp(lo + (hi - lo) * norm, kMinVelocity, 1.0f);
    const double gate = std::max(0.02, static_cast<double>(ap.gateSteps * n.gateScale) / kStepsPerBeat);
    const double off = beats + (n.slide ? std::max(gate, kSlideHoldBeats) : gate);

    pending_.push_back({ beats, voice, velocity, true, note });
    pending_.push_back({ off, voice, 0.0f, false, note });
    st.lastNote = note;
    st.lastOnset = beats;
    st.lastSlide = n.slide;
}

// ---------------------------------------------------------------------------------
// Chord sequencer

bool Engine::chordsActive() const
{
    return params_.chords.enabled;
}

ChordPosition Engine::chordPositionAt(std::int64_t step) const
{
    if (!chordsActive())
        return {};
    const ChordParams& cp = params_.chords;
    if (cp.mode == HarmonyMode::Keys)
    {
        ChordPosition pos;
        pos.serial = chordKeySerial_;
        pos.valid = chordKey_ >= 0;
        if (pos.valid)
            pos.cell = Chords::keyCell(cp, chordKey_);
        return pos;
    }
    return Chords::positionAt(cp, step);
}

Chord Engine::chordAt(std::int64_t step) const
{
    const ChordPosition pos = chordPositionAt(step);
    return pos.valid ? Chords::build(params_.chords, pos.cell) : Chord {};
}

void Engine::setChordKey(int key)
{
    if (key == chordKey_)
        return;
    chordKey_ = key;
    ++chordKeySerial_;
}

void Engine::releaseHeldChord(double beats)
{
    if (!chord_.haveChord)
        return;
    for (int i = 0; i < chord_.held.count; ++i)
    {
        // A strummed note that has not started yet is taken back instead of ended.
        const int note = chord_.held.notes[static_cast<size_t>(i)];
        const auto late = std::find_if(pending_.begin(), pending_.end(), [&](const Pending& p) {
            return p.noteOn && p.voice == kChordVoice && p.note == note && p.beats > beats;
        });
        if (late != pending_.end())
            pending_.erase(late);
        else
            pending_.push_back({ beats, kChordVoice, 0.0f, false, note });
    }
    chord_.haveChord = false;
}

// Stabs: strummed notes that have not started by `beats` are dropped with their offs.
void Engine::dropChordOnsAfter(double beats)
{
    for (size_t i = 0; i < pending_.size();)
    {
        const Pending on = pending_[i];
        if (!(on.noteOn && on.voice == kChordVoice && on.beats > beats))
        {
            ++i;
            continue;
        }
        pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(i));
        const auto off = std::find_if(pending_.begin(), pending_.end(), [&](const Pending& p) {
            return !p.noteOn && p.voice == kChordVoice && p.note == on.note && p.beats >= on.beats;
        });
        if (off != pending_.end())
        {
            if (static_cast<size_t>(off - pending_.begin()) < i)
                --i;
            pending_.erase(off);
        }
    }
}

// Note-ons of a chord, spread by the strum. offBeats < 0: no note-offs (held chord).
void Engine::startChordNotes(const Chord& chord, double beats, float velocity, double bpm, double offBeats, int graceIndex,
                             double graceBeats)
{
    const ChordParams& cp = params_.chords;
    const double gap = static_cast<double>(std::clamp(cp.strumMs, 0.0f, 200.0f)) / 1000.0 * bpm / 60.0;
    const bool down = cp.strumDirection == StrumDirection::Down
                      || (cp.strumDirection == StrumDirection::Alternate && (chord_.strums & 1) != 0);
    ++chord_.strums;
    for (int i = 0; i < chord.count; ++i)
    {
        double on = beats + gap * (down ? chord.count - 1 - i : i);
        const int note = chord.notes[static_cast<size_t>(i)];
        // A grace note: on the beat, a step below, sliding into the chord note.
        if (const int grace = i == graceIndex ? gracePitch(chord, note) : -1; grace >= 0)
        {
            pending_.push_back({ on, kChordVoice, velocity * 0.8f, true, grace });
            on += graceBeats;
            pending_.push_back({ on, kChordVoice, 0.0f, false, grace });
        }
        pending_.push_back({ on, kChordVoice, velocity, true, note });
        if (offBeats >= 0.0)
            pending_.push_back({ std::max(offBeats, on + 0.02), kChordVoice, 0.0f, false, note });
        else
            chord_.heldOn[static_cast<size_t>(i)] = on;
    }
}

// A grace note lasts a 32nd, or 70 ms at slow tempos: quick enough to be an ornament.
double Engine::graceBeats(double bpm) const { return std::min(0.125, 0.07 * bpm / 60.0); }

void Engine::compStep(std::int64_t s, double beats, double ppqStart, double bpm, float lo, float hi)
{
    const ChordParams& cp = params_.chords;
    ChordState& st = chord_;
    const float amount = std::clamp(cp.comp, 0.0f, 1.0f);
    const int count = st.held.count;
    if (amount <= 0.0f || !st.haveChord || count == 0)
        return;
    // Room to breathe: no two answers on neighbouring 16ths (until the very top).
    if (s - st.lastComp < (amount > 0.85f ? 1 : 2))
        return;
    // Not just before the next chord: the change itself is the next event.
    if (chordPositionAt(s + 1 + std::clamp(cp.heldPush, -8, 8)).serial != st.lastSerial)
        return;

    // A cue drum hit is answered often; otherwise, now and then, an offbeat of its own
    // (the "and" more than the "e" and "a"), never on the beat where the chord already is.
    HitInfo cue;
    double earliest = 0.0;
    const bool cued = stabHit(s, bpm, cue, earliest);
    const int inBeat = static_cast<int>(floorMod(s, kStepsPerBeat));
    const float chance = cued ? 0.15f + 0.7f * amount : inBeat == 0 ? 0.0f : (inBeat == 2 ? 0.25f : 0.1f) * amount * amount;
    if (rnd::unit(rnd::hash(cp.seed, kCompStream, s, 0)) >= chance)
        return;

    // Which notes: the upper two (with the bass holding), sometimes all but the bass.
    const bool wide = rnd::unit(rnd::hash(cp.seed, kCompStream, s, 1)) < 0.3f * amount;
    const int struck = count <= 2 ? count : (wide ? count - 1 : 2);
    const double t = cued ? std::max(cue.timeBeats, ppqStart) : beats;
    const float velocity = std::clamp(cued ? lo + (hi - lo) * (0.45f + 0.5f * cue.velocityNorm) : lo + (hi - lo) * 0.25f,
                                      kMinVelocity, 1.0f);
    // A hand never lands quite flat: a few ms between the notes, low to high.
    const double spread = (0.002 + 0.01 * rnd::unit(rnd::hash(cp.seed, kCompStream, s, 2))) * bpm / 60.0;
    const bool grace = rnd::unit(rnd::hash(cp.seed, kCompStream, s, 3)) < 0.35f * amount;
    for (int k = 0; k < struck; ++k)
    {
        const int i = count - struck + k;
        const int note = st.held.notes[static_cast<size_t>(i)];
        if (st.heldOn[static_cast<size_t>(i)] >= t) // still waiting for its strum: leave it
            continue;
        double on = t + spread * k;
        pending_.push_back({ t, kChordVoice, 0.0f, false, note });
        if (const int g = grace && i == count - 1 ? gracePitch(st.held, note) : -1; g >= 0)
        {
            pending_.push_back({ on, kChordVoice, velocity * 0.8f, true, g });
            on += graceBeats(bpm);
            pending_.push_back({ on, kChordVoice, 0.0f, false, g });
        }
        pending_.push_back({ on, kChordVoice, velocity, true, note });
        st.heldOn[static_cast<size_t>(i)] = on;
    }
    st.lastComp = s;
}

void Engine::processChords(double ppqStart, double ppqEnd, double bpm)
{
    const ChordParams& cp = params_.chords;
    ChordState& st = chord_;
    if (!chordsActive() || cp.play == ChordPlay::Off)
    {
        releaseHeldChord(ppqStart);
        st.needsResync = true;
        return;
    }
    if (st.needsResync)
    {
        st.nextStep = static_cast<std::int64_t>(std::ceil(ppqStart * kStepsPerBeat - 1e-9));
        st.haveChord = false;
        st.needsResync = false;
    }
    const float lo = std::clamp(cp.velMin, 0.0f, 1.0f);
    const float hi = std::clamp(cp.velMax, lo, 1.0f);
    auto outNotes = [&cp](const Chord& c) {
        // Shift can fold a low note up an octave onto another chord note: each MIDI
        // note is sent once.
        Chord out;
        for (int i = 0; i < c.count; ++i)
        {
            const int note = Arp::outputNote(c.notes[static_cast<size_t>(i)], cp.shift);
            if (std::find(out.notes.begin(), out.notes.begin() + out.count, note) == out.notes.begin() + out.count)
                out.notes[static_cast<size_t>(out.count++)] = note;
        }
        return out;
    };

    const bool byKeys = cp.mode == HarmonyMode::Keys && cp.play == ChordPlay::Held;
    for (int guard = 0; guard < kMaxStepsPerBlock; ++guard)
    {
        const std::int64_t s = st.nextStep;
        if (!byKeys && static_cast<double>(s) / kStepsPerBeat - kMaxEarlyBeats >= ppqEnd)
            break;

        if (cp.play == ChordPlay::Held)
        {
            // Played from keys, the chord answers at once instead of on the next 16th.
            const double beats = byKeys ? ppqStart : gridAt(s);
            if (beats >= ppqEnd && !byKeys)
                break;
            // Push: the harmony is read ahead (or behind), so the change lands off the one.
            const std::int64_t at = byKeys ? s : s + std::clamp(cp.heldPush, -8, 8);
            const ChordPosition pos = chordPositionAt(at);
            // Re-strike: the chord plays again every N 16ths (each strike its own Chance roll).
            const int restrike = byKeys ? 0 : std::clamp(cp.restrikeSteps, 0, 64);
            const std::int64_t strike = restrike > 0 ? floorDiv(at, restrike) : 0;
            const Chord chord = pos.valid ? outNotes(Chords::thin(cp, Chords::build(cp, pos.cell), pos.serial * 4099 + strike)) : Chord {};
            const bool edited = st.haveChord && (chord.count != st.held.count
                                                 || !std::equal(chord.notes.begin(), chord.notes.begin() + chord.count, st.held.notes.begin()));
            const bool restruck = restrike > 0 && st.haveChord && strike != st.lastStrike;
            if (!st.haveChord || pos.serial != st.lastSerial || edited || restruck)
            {
                releaseHeldChord(beats);
                // Stabs still sounding (Play switched from Stabs): end them here, so the
                // held chord doesn't double their notes and their offs don't cut it.
                dropChordOnsAfter(beats);
                for (Pending& p : pending_)
                    if (!p.noteOn && p.voice == kChordVoice && p.beats > beats)
                        p.beats = beats;
                const float velocity = std::clamp(lo + (hi - lo) * 0.7f, kMinVelocity, 1.0f);
                // Comp: sometimes the top note is slid into (not on a re-strike, which
                // repeats the chord as it is).
                const bool grace = !byKeys && !restruck && chord.count > 0
                                   && rnd::unit(rnd::hash(cp.seed, kCompStream, s, 4)) < 0.6f * std::clamp(cp.comp, 0.0f, 1.0f);
                startChordNotes(chord, beats, velocity, bpm, -1.0, grace ? chord.count - 1 : -1, graceBeats(bpm));
                st.lastComp = s;
                st.held = chord;
                st.haveChord = chord.count > 0;
                st.lastSerial = pos.serial;
                st.lastStrike = strike;
            }
            else if (!byKeys)
                compStep(s, beats, ppqStart, bpm, lo, hi);
            if (byKeys)
            {
                st.nextStep = static_cast<std::int64_t>(std::ceil(ppqEnd * kStepsPerBeat - 1e-9));
                break;
            }
        }
        else // Stabs: the chord plays on hits of the stab voices
        {
            releaseHeldChord(ppqStart);
            HitInfo best;
            double earliest = std::numeric_limits<double>::infinity();
            bool found = stabHit(s, bpm, best, earliest);
            if (earliest >= ppqEnd)
                break;
            // Every: only every Nth stab hit of the bar. Chance: each stab rolls.
            const int every = std::clamp(cp.stabEvery, 1, 16);
            if (found && every > 1)
                found = stabIndexInBar(s, bpm) % every == 0;
            if (found && cp.stabChance < 1.0f)
                found = rnd::unit(rnd::hash(cp.seed, kStabChanceStream, s)) < std::max(0.0f, cp.stabChance);
            if (found)
            {
                const Chord chord = outNotes(Chords::thin(cp, chordAt(s), s));
                // A new stab cuts the previous one.
                dropChordOnsAfter(best.timeBeats);
                for (Pending& p : pending_)
                    if (!p.noteOn && p.voice == kChordVoice)
                        p.beats = std::min(p.beats, best.timeBeats);
                const float velocity = std::clamp(lo + (hi - lo) * best.velocityNorm, kMinVelocity, 1.0f);
                const double off = best.timeBeats + std::max(0.02, static_cast<double>(cp.stabGateSteps) / kStepsPerBeat);
                const bool grace = chord.count > 0 && rnd::unit(rnd::hash(cp.seed, kCompStream, s, 4)) < 0.5f * std::clamp(cp.comp, 0.0f, 1.0f);
                startChordNotes(chord, best.timeBeats, velocity, bpm, off, grace ? chord.count - 1 : -1,
                                std::min(graceBeats(bpm), 0.5 * (off - best.timeBeats)));
            }
        }
        ++st.nextStep;
    }
}

bool Engine::stabHit(std::int64_t step, double bpm, HitInfo& best, double& earliest) const
{
    const ChordParams& cp = params_.chords;
    bool found = false;
    earliest = std::numeric_limits<double>::infinity();
    for (int v = 0; v < kNumVoices; ++v)
    {
        if (!cp.stabTriggers[static_cast<size_t>(v)] || (cp.stabsFollowMute && params_.partMute[static_cast<size_t>(v)]))
            continue;
        const HitInfo h = describe(step, v, bpm, true);
        earliest = std::min(earliest, h.timeBeats);
        if (h.on && (!found || h.velocityNorm > best.velocityNorm))
        {
            best = h;
            found = true;
        }
    }
    return found;
}

int Engine::stabIndexInBar(std::int64_t step, double bpm) const
{
    int index = 0;
    HitInfo h;
    double earliest = 0.0;
    for (std::int64_t t = floorDiv(step, kStepsPerBar) * kStepsPerBar; t < step; ++t)
        index += stabHit(t, bpm, h, earliest) ? 1 : 0;
    return index;
}

void Engine::processArp(int arp, double ppqStart, double ppqEnd, double bpm)
{
    ArpState& st = arps_[static_cast<size_t>(arp)];
    if (!arpActive(arp))
    {
        st.needsResync = true;
        return;
    }
    if (st.needsResync)
        resyncArp(arp, static_cast<std::int64_t>(std::ceil(ppqStart * kStepsPerBeat - 1e-9)), bpm);

    const int resetLen = resetSteps(params_.arps[static_cast<size_t>(arp)]);
    const int divide = std::clamp(params_.arps[static_cast<size_t>(arp)].divide, 1, 16);
    const bool clocked = params_.arps[static_cast<size_t>(arp)].clock != ArpClock::Drums;
    for (int guard = 0; guard < kMaxStepsPerBlock; ++guard)
    {
        const std::int64_t s = st.nextStep;
        if (static_cast<double>(s) / kStepsPerBeat - kMaxEarlyBeats >= ppqEnd)
            break;
        HitInfo hit;
        double earliest = 0.0;
        const bool found = arpTrigger(arp, s, bpm, hit, earliest);
        if (earliest >= ppqEnd)
            break;
        if (floorMod(s, resetLen) == 0)
            st.count = st.triggers = 0; // reset bar: the phrase starts over
        if (found)
        {
            const std::int64_t cycle = floorDiv(s, resetLen);
            for (int r = 0; r < hit.rollCount; ++r)
            {
                // A drum's roll crescendos; a clock's two ticks in a 16th are just even.
                const float ramp = clocked ? (r > 0 ? kNormalVelocity / hit.velocityNorm : 1.0f) : hit.rollCount > 1 ? 0.55f + 0.45f * static_cast<float>(r) / static_cast<float>(hit.rollCount - 1) : 1.0f;
                if (st.triggers++ % divide != 0)
                    continue;
                playArp(arp, s, st.count, cycle, hit.timeBeats + r * hit.rollSpacingBeats, hit.velocityNorm * ramp);
                ++st.count;
            }
        }
        ++st.nextStep;
    }
}

void Engine::setParams(const EngineParams& p)
{
    params_ = p;
    hasModulation_ = false;
    shuffleModulated_ = false;
    for (const ModLane& lane : params_.modulation.lanes)
        for (const ModSlot& slot : lane.slots)
            if (slot.target > mod::kNone && slot.target < mod::kNumTargets && slot.amount != 0.0f)
            {
                hasModulation_ = true;
                shuffleModulated_ |= slot.target == mod::kShuffle;
            }
}

float Engine::modulationAt(int target, double step, int sources) const
{
    float sum = 0.0f;
    for (int source = 0; source < kNumModSources; ++source)
    {
        if ((sourceKind(source) & sources) == 0)
            continue;
        const ModLane& lane = params_.modulation.lanes[static_cast<size_t>(source)];
        for (const ModSlot& slot : lane.slots)
            if (slot.target == target && slot.amount != 0.0f)
                sum += slot.amount * lane.valueAtTime(step);
    }
    return sum;
}

EngineParams Engine::effectiveParams(std::int64_t step) const
{
    EngineParams e = params_;
    if (!hasModulation_)
        return e;

    std::array<float, mod::kNumTargets> acc {};
    const int cell = Groove::cellSteps(params_.groove.timing);
    const std::int64_t cellStart = floorDiv(step, cell) * cell;
    for (const ModLane& lane : params_.modulation.lanes)
        for (const ModSlot& slot : lane.slots)
        {
            if (slot.target <= mod::kNone || slot.target >= mod::kNumTargets || slot.amount == 0.0f)
                continue;
            const std::int64_t at = slot.target == mod::kShuffle ? cellStart : step;
            acc[static_cast<size_t>(slot.target)] += std::clamp(slot.amount, -1.0f, 1.0f) * lane.valueAt(at);
        }

    auto add = [&](float base, int target, float lo, float hi) {
        return std::clamp(base + acc[static_cast<size_t>(target)] * mod::targetRange(target), lo, hi);
    };
    for (int v = 0; v < kNumVoices; ++v)
    {
        const auto i = static_cast<size_t>(v);
        e.pattern.fill[i] = add(e.pattern.fill[i], mod::kFill + v, 0.0f, 1.0f);
        e.pattern.probability[i] = add(e.pattern.probability[i], mod::kProbability + v, 0.0f, 1.0f);
        e.dynamics.velocityOffset[i] = acc[static_cast<size_t>(mod::kVelocity + v)];
    }
    e.pattern.mapX = add(e.pattern.mapX, mod::kMapX, 0.0f, 1.0f);
    e.pattern.mapY = add(e.pattern.mapY, mod::kMapY, 0.0f, 1.0f);
    e.pattern.chaos = add(e.pattern.chaos, mod::kChaos, 0.0f, 1.0f);
    e.groove.shuffle = add(e.groove.shuffle, mod::kShuffle, 0.0f, static_cast<float>(kNumShuffleRows - 1));
    e.groove.feelMs = add(e.groove.feelMs, mod::kFlamMs, 0.0f, 30.0f);
    e.humanize.amount = add(e.humanize.amount, mod::kHumanize, 0.0f, 1.0f);
    for (int a = 0; a < kNumArps; ++a)
    {
        ArpParams& ap = e.arps[static_cast<size_t>(a)];
        auto t = [a](int which) { return mod::arpTarget(a, which); };
        auto addInt = [&](int base, int target, int lo, int hi) {
            return static_cast<int>(std::lround(add(static_cast<float>(base), target, static_cast<float>(lo), static_cast<float>(hi))));
        };
        ap.density = add(ap.density, t(mod::kArpDensity), 0.0f, 1.0f);
        ap.accent = add(ap.accent, t(mod::kArpAccent), 0.0f, 1.0f);
        ap.slide = add(ap.slide, t(mod::kArpSlide), 0.0f, 1.0f);
        ap.gateSteps = add(ap.gateSteps, t(mod::kArpGate), 0.25f, 8.0f);
        ap.octaves = addInt(ap.octaves, t(mod::kArpOctaves), 1, 4);
        ap.length = addInt(ap.length, t(mod::kArpLength), 1, kMaxArpSteps);
        ap.transpose = addInt(ap.transpose, t(mod::kArpTranspose), -12, 12);
        ap.velocityOffset = acc[static_cast<size_t>(t(mod::kArpVelocity))];
        ap.cutoffOffset = acc[static_cast<size_t>(mod::arpCutoffTarget(a))];
        ap.probability = add(ap.probability, mod::arpProbTarget(a), 0.0f, 1.0f);
    }
    return e;
}

double Engine::gridAt(std::int64_t step) const
{
    return Groove::gridPosition(shuffleModulated_ ? effectiveParams(step).groove : params_.groove, step);
}

float Engine::normalizedVelocity(const EngineParams& ep, const VoiceHit& hit, int voice)
{
    if (hit.accent)
        return 1.0f;
    // How far above the Fill threshold the level is, relative to the accent level:
    // barely-there notes become ghosts, solid notes reach kNormalVelocity.
    const auto& d = ep.dynamics;
    const float span = std::max(1e-3f, kAccentLevel - hit.threshold);
    const float t = std::clamp((hit.level - hit.threshold) / span, 0.0f, 1.0f);
    const float dynamics = std::clamp(d.dynamics * d.voiceDynamics[static_cast<size_t>(voice)], 0.0f, 1.0f);
    return kNormalVelocity * (1.0f - dynamics * 0.6f * (1.0f - t));
}

float Engine::mapVelocity(int voice, float normalized) const
{
    const auto i = static_cast<size_t>(voice);
    const float lo = std::clamp(params_.dynamics.velMin[i], 0.0f, 1.0f);
    const float hi = std::clamp(params_.dynamics.velMax[i], lo, 1.0f);
    return std::clamp(lo + (hi - lo) * std::clamp(normalized, 0.0f, 1.0f), kMinVelocity, 1.0f);
}

double Engine::feltBeats(int voice, std::int64_t step, double bpm) const
{
    const auto g = effectiveParams(step).groove;
    return Groove::voicePosition(g, voice, step) + Groove::feelOffset(g, voice, step, bpm);
}

HitInfo Engine::describe(std::int64_t step, int voice, double bpm, bool withHumanize) const
{
    const EngineParams ep = effectiveParams(step);
    const StepHits hits = generator_.evaluate(ep.pattern, step);
    const auto& g = ep.groove;
    const VoiceHit& vh = hits[static_cast<size_t>(voice)];

    HitInfo h;
    h.on = vh.on;
    h.accent = vh.accent;
    h.dropped = vh.dropped;
    h.level = vh.level;
    h.gridBeats = Groove::voicePosition(g, voice, step);
    h.timeBeats = h.gridBeats + Groove::feelOffset(g, voice, step, bpm);
    if (!h.on)
        return h;

    // Circles: the step's own velocity and nudge (the groove and the humanizer still apply).
    float norm = vh.velocity >= 0.0f ? vh.velocity : normalizedVelocity(ep, vh, voice);
    h.timeBeats += static_cast<double>(vh.nudgeSteps) / kStepsPerBeat;
    // The next step for this voice (its Swing amount scales the shuffle).
    const double nextStraight = static_cast<double>(step + 1) / kStepsPerBeat;
    const double nextGrid = nextStraight + (gridAt(step + 1) - nextStraight) * std::clamp(g.swing[static_cast<size_t>(voice)], 0.0f, 1.0f);
    h.rollCount = vh.repeat > 1 ? vh.repeat : Groove::rollCount(g, voice, step);
    h.rollSpacingBeats = (nextGrid - h.gridBeats) / h.rollCount;

    if (withHumanize && ep.humanize.amount > 0.0f)
    {
        HumanizeInput in;
        in.voice = voice;
        in.step = step;
        in.level = vh.level;
        in.accent = vh.accent;
        in.gridBeats = h.gridBeats;
        in.nominalBeats = static_cast<double>(step) / kStepsPerBeat;
        in.prevGapBeats = h.gridBeats - gridAt(step - 1);
        in.nextGapBeats = nextGrid - h.gridBeats;
        in.bpm = bpm;
        const HumanizeResult r = Humanizer::apply(ep.humanize, in);
        h.timeBeats += r.offsetBeats;
        norm *= r.velocityScale;
    }
    norm += ep.dynamics.velocityOffset[static_cast<size_t>(voice)];
    h.velocityNorm = std::clamp(norm, 0.0f, 1.0f);
    h.velocity = mapVelocity(voice, h.velocityNorm);
    return h;
}

void Engine::schedule(const HitInfo& hit, int voice)
{
    const double length = std::max(1e-4, static_cast<double>(params_.noteLengthBeats));
    for (int k = 0; k < hit.rollCount; ++k)
    {
        const double on = hit.timeBeats + k * hit.rollSpacingBeats;
        double off = on + length;
        float velocity = hit.velocity;
        if (hit.rollCount > 1)
        {
            off = on + std::min(length, 0.9 * hit.rollSpacingBeats);
            // Crescendo into the last hit of the roll, inside the voice's range.
            const float ramp = 0.55f + 0.45f * static_cast<float>(k) / static_cast<float>(hit.rollCount - 1);
            velocity = mapVelocity(voice, hit.velocityNorm * ramp);
        }

        // A new note-on cuts the previous note of the same voice.
        for (Pending& p : pending_)
            if (!p.noteOn && p.voice == voice && p.beats > on)
                p.beats = on;

        pending_.push_back({ on, voice, velocity, true });
        pending_.push_back({ off, voice, 0.0f, false });
    }
}

void Engine::flushNoteOffs(std::vector<OutputEvent>& out)
{
    for (int v = 0; v < kNumVoices; ++v)
    {
        if (sounding_[static_cast<size_t>(v)])
            out.push_back({ 0, v, 0.0f, false });
    }
    sounding_.fill(false);
    for (int a = 0; a < kNumArps; ++a)
    {
        ArpState& st = arps_[static_cast<size_t>(a)];
        for (int n = 0; n < 128; ++n)
            if (st.sounding[static_cast<size_t>(n)])
                out.push_back({ 0, kArpVoiceBase + a, 0.0f, false, n });
        st.sounding.fill(false);
        st.lastNote = -1;
        st.lastSlide = false;
        st.needsResync = true;
    }
    for (int n = 0; n < 128; ++n)
        if (chord_.sounding[static_cast<size_t>(n)])
            out.push_back({ 0, kChordVoice, 0.0f, false, n });
    chord_.sounding.fill(false);
    chord_.haveChord = false;
    chord_.needsResync = true;
    pending_.clear();
}

void Engine::resync(double ppqStart)
{
    const auto first = static_cast<std::int64_t>(std::ceil(ppqStart * kStepsPerBeat - 1e-9));
    nextStep_.fill(first);
    needsResync_ = false;
}

void Engine::process(const BlockInfo& block, std::vector<OutputEvent>& out)
{
    if (!block.playing && block.numSamples > 0 && block.sampleRate > 0.0 && chordsActive()
        && params_.chords.mode == HarmonyMode::Keys && params_.chords.play == ChordPlay::Held)
    {
        // Chords played from keys are an instrument: they sound while stopped too, on a
        // clock of their own (the drums and arps wait for Play).
        if (!idleKeys_)
        {
            flushNoteOffs(out);
            needsResync_ = true;
            idleKeys_ = true;
            idlePpq_ = 0.0;
        }
        const double bpm = block.bpm > 0.0 ? block.bpm : 120.0;
        const double beatsPerSample = bpm / (60.0 * block.sampleRate);
        const double ppqStart = idlePpq_;
        const double ppqEnd = ppqStart + block.numSamples * beatsPerSample;
        idlePpq_ = ppqEnd;
        processChords(ppqStart, ppqEnd, bpm);
        emitPending(ppqStart, ppqEnd, beatsPerSample, block.numSamples, out);
        return;
    }
    if (!block.playing || block.numSamples <= 0 || block.bpm <= 0.0 || block.sampleRate <= 0.0)
    {
        if (!block.playing)
        {
            flushNoteOffs(out);
            needsResync_ = true;
            idleKeys_ = false;
        }
        return;
    }

    const double beatsPerSample = block.bpm / (60.0 * block.sampleRate);
    const double ppqStart = block.ppqStart;
    const double ppqEnd = ppqStart + block.numSamples * beatsPerSample;

    if (needsResync_ || std::abs(ppqStart - expectedPpq_) > kJumpToleranceBeats)
    {
        flushNoteOffs(out);
        resync(ppqStart);
    }
    idleKeys_ = false;
    expectedPpq_ = ppqEnd;

    // Walk each voice forward until its next step starts after this block.
    for (int v = 0; v < kNumVoices; ++v)
    {
        auto& next = nextStep_[static_cast<size_t>(v)];
        for (int guard = 0; guard < kMaxStepsPerBlock; ++guard)
        {
            if (static_cast<double>(next) / kStepsPerBeat - kMaxEarlyBeats >= ppqEnd)
                break;
            const HitInfo hit = describe(next, v, block.bpm, true);
            if (hit.timeBeats >= ppqEnd)
                break;
            if (hit.on)
                schedule(hit, v);
            ++next;
        }
    }

    processChords(ppqStart, ppqEnd, block.bpm);
    for (int a = 0; a < kNumArps; ++a)
        processArp(a, ppqStart, ppqEnd, block.bpm);
    emitPending(ppqStart, ppqEnd, beatsPerSample, block.numSamples, out);
}

void Engine::emitPending(double ppqStart, double ppqEnd, double beatsPerSample, int numSamples, std::vector<OutputEvent>& out)
{
    // Emit everything due before the end of the block, note-offs first on ties.
    std::stable_sort(pending_.begin(), pending_.end(), [](const Pending& a, const Pending& b) {
        if (a.beats != b.beats) return a.beats < b.beats;
        return !a.noteOn && b.noteOn;
    });

    size_t emitted = 0;
    for (; emitted < pending_.size() && pending_[emitted].beats < ppqEnd; ++emitted)
    {
        const Pending& p = pending_[emitted];
        // The small epsilon keeps onsets that land exactly on a sample boundary from
        // rounding down to the previous sample.
        const double offset = std::floor((p.beats - ppqStart) / beatsPerSample + 1e-6);
        const int sample = static_cast<int>(std::clamp(offset, 0.0, static_cast<double>(numSamples - 1)));
        // Muted parts: hold back the note-on and, later, its note-off.
        {
            const bool drum = p.voice < kNumVoices;
            const bool pitched = !drum && p.note >= 0 && p.note < 128;
            int dummy = 0;
            std::uint8_t dummy8 = 0;
            int& held = drum ? drumSuppressed_[static_cast<size_t>(p.voice)] : dummy;
            std::uint8_t& heldNote = pitched ? noteSuppressed_[static_cast<size_t>(p.voice - kArpVoiceBase)][static_cast<size_t>(p.note)] : dummy8;
            if (p.noteOn && params_.partMute[static_cast<size_t>(std::clamp(p.voice, 0, kNumParts - 1))])
            {
                if (drum) ++held;
                else if (pitched && heldNote < 255) ++heldNote;
                continue;
            }
            if (!p.noteOn && (drum ? held > 0 : heldNote > 0))
            {
                if (drum) --held;
                else --heldNote;
                continue;
            }
        }
        out.push_back({ sample, p.voice, p.velocity, p.noteOn, p.note });
        if (p.voice < kNumVoices)
            sounding_[static_cast<size_t>(p.voice)] = p.noteOn;
        else if (p.note >= 0 && p.note < 128 && p.voice < kChordVoice)
            arps_[static_cast<size_t>(p.voice - kArpVoiceBase)].sounding[static_cast<size_t>(p.note)] = p.noteOn;
        else if (p.note >= 0 && p.note < 128)
            chord_.sounding[static_cast<size_t>(p.note)] = p.noteOn;
    }
    pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(emitted));
}

} // namespace gristo
