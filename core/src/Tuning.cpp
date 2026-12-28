#include "gristo/Tuning.h"

namespace gristo {

const char* tuneFollowName(TuneFollow follow)
{
    switch (follow)
    {
        case TuneFollow::KeyAndChord: return "Key + chord";
        case TuneFollow::Key: return "Key";
        case TuneFollow::Chord: return "Chord notes only";
        case TuneFollow::AllNotes: return "Every note";
        case TuneFollow::Count: break;
    }
    return "";
}

TuneNotes tuneNotes(const ChordParams& p, HarmonyCell sounding, bool valid, TuneFollow follow)
{
    if (follow == TuneFollow::AllNotes)
        return {};
    auto bit = [](int pitch) { return 1 << floorMod(pitch, 12); };
    static constexpr int kMajor[] = { 0, 2, 4, 5, 7, 9, 11 }, kMinor[] = { 0, 2, 3, 5, 7, 8, 10 };
    int key = 0;
    for (const int degree : p.minor ? kMinor : kMajor)
        key |= bit(p.key + degree);
    if (!valid || follow == TuneFollow::Key)
        return { key, 0 };

    ChordParams plain = p; // the chord itself, however it is voiced
    plain.voicing = ChordVoicing::SmoothBass;
    const Chord chord = Chords::build(plain, sounding);
    int own = 0;
    for (int i = 0; i < chord.count; ++i)
        own |= bit(chord.notes[static_cast<size_t>(i)]);
    if (follow == TuneFollow::Chord && own != 0)
        return { own, own };

    int notes = key | own;
    const int root = Chords::rootPitchClass(p, sounding.column);
    for (int pitch = 0; pitch < 12; ++pitch)
    {
        if ((own & bit(pitch)) == 0 || (key & bit(pitch)) != 0)
            continue;
        // A note from outside: a minor third, flat fifth or minor seventh is a lowered
        // note and replaces the one above it; any other is a raised one. The tonic stays.
        const int interval = floorMod(pitch - root, 12);
        const bool lowered = interval == 3 || interval == 6 || interval == 10;
        int replaced = pitch + (lowered ? 1 : -1);
        if (floorMod(replaced - p.key, 12) == 0)
            replaced = pitch + (lowered ? -1 : 1);
        if ((own & bit(replaced)) == 0)
            notes &= ~bit(replaced);
    }
    return { notes, own };
}

} // namespace gristo
