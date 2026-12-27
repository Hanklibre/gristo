#pragma once

// Chord progressions by feeling and by style, to start from on the chord chart, all in
// minor: each chord in plain musical terms (how far its root is above the key's tonic,
// major or minor, how rich), placed on the harmony map of whatever key you are in. And
// which chords tend to follow which: the chart lights them up as you build a progression.

#include "gristo/Chords.h"

#include <vector>

namespace gristo {

struct StyleChord
{
    int degree = 0;     // semitones above the tonic, 0..11
    bool minor = false; // the quality of its column on the map
    int row = 0;        // the map's rows: 0 triad, 1 add9, 2 7th, 3 9th, 4 11th / 6-9 / sus, 5 tension
    int beats = 4;      // quarter notes
};

struct StyleProgression
{
    const char* name = "";
    const char* why = ""; // what makes it work on you, in a sentence (the feelings have one)
    std::vector<StyleChord> chords;
};

struct ChordStyle
{
    const char* name = "";
    const char* about = "";
    bool feeling = false; // a feeling (Longing, Grief...), else a musical style
    std::vector<StyleProgression> progressions;
};

const std::vector<ChordStyle>& chordStyles();

// A style chord on the map of `p` (its key and mode): the cell with that root and
// quality nearest home, at the chord's row; -1 if the map has no such chord.
int styleChordCell(const ChordParams& p, const StyleChord& chord);
// The cells (codes) of a progression on the map of `p`, with each one's beats.
// Chords the map can't place are left out.
std::vector<std::pair<int, int>> styleProgressionCells(const ChordParams& p, const StyleProgression& progression);
// Per cell code, how strongly a style moves to it from `fromCell` (0..1, 0 = never),
// from all of the style's progressions and, fainter, from where chords lead in minor
// whatever the style. In a major key the map is read as its relative minor.
std::vector<float> styleSuggestions(const ChordParams& p, int styleIndex, int fromCell);
// Bolder moves from `fromCell`: chords the style wouldn't usually take that still keep
// notes in common with it (so they connect), further away on the map or richer: the
// adventurous options shown next to the typical ones. At most `count`, best first.
std::vector<int> boldSuggestions(const ChordParams& p, int styleIndex, int fromCell, int count = 4);
// What a chord is in a minor key and what it feels like there (empty in a major key).
struct ChordRole
{
    const char* numeral = "";
    const char* feeling = "";
};
ChordRole chordRole(const ChordParams& p, int cell);
// "Fit the neighbours": the chord near `cell` (two columns either way, same row) that
// keeps the most notes in common with the chords before and after it (-1: none).
int fitBetween(const ChordParams& p, int cell, int before, int after);

} // namespace gristo
