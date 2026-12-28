#pragma once

#include "gristo/Chords.h"

namespace gristo {

// Which notes a voice may land on, for the tuning: pitch classes as bits (bit 0 = C).
enum class TuneFollow { KeyAndChord = 0, Key, Chord, AllNotes, Count };
const char* tuneFollowName(TuneFollow follow);

struct TuneNotes
{
    int notes = 0xfff; // where it may land
    int strong = 0;    // the chord's own notes: they pull from further away
};

// `sounding`: the chord playing now (ignored when `valid` is false: then only the key
// counts). A chord from outside the key brings its own notes and takes away the ones they
// replace: over G7 in C minor the B is a note to land on and the Bb is not.
TuneNotes tuneNotes(const ChordParams& p, HarmonyCell sounding, bool valid, TuneFollow follow);

} // namespace gristo
