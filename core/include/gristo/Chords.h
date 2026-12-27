#pragma once

#include "gristo/Types.h"

#include <array>
#include <cstdint>
#include <string>

namespace gristo {

// Harmony map: chords laid out so that any move sounds related.
//
// Columns are a chain of thirds through the key: every chord shares two notes with its
// neighbours (... Dm F Am [C] Em G Bm ... in C major). The tonic sits in the middle,
// the flat side (darker, borrowed chords) to the left, the sharp side (brighter) to the
// right. Rows add colour: triad, add9, 7th, 9th and 11th-type chords from bottom to top.
//
// Above them, for progressions only, the tension row: the same roots with the chord that
// doesn't rest. Minor chords become the dominant seventh that pulls a fifth down (Gm ->
// G7: the V7 a minor key borrows to get home), except the one on the scale's second note
// (its seventh in major), half-diminished as the key has it; major chords turn minor.
//
// The pad sets a home cell. Wander lets the harmony walk to neighbouring cells by
// itself, one chord at a time, and returns home at the start of every phrase. Every
// phrase walks a different way, until one is frozen ("caught") and loops.

constexpr int kHarmonyColumns = 11;
constexpr int kHarmonyRows = 5; // the colours: where home, Wander and the keys live
constexpr int kTensionRow = kHarmonyRows;
constexpr int kMapRows = kHarmonyRows + 1;
constexpr int kMaxChordNotes = 6;
constexpr int kNumChordKeys = 14; // Keys mode: two octaves of white keys

enum class ChordPlay : int { Off = 0, Held, Stabs };
// Wander: the harmony moves by itself around home. Keys: you play it, one key per chord.
// Progression: the chords you picked, in order, each for its own length, looping.
enum class HarmonyMode : int { Wander = 0, Keys, Progression };
constexpr int kMaxProgression = 16;
constexpr int kMaxSlotBeats = 16; // a progression slot lasts 1..16 quarter notes

// A cell as one number (for parameters and the display): (column + 5) * 8 + row.
// The last column's tension chord sits in a gap instead: its own number would be past the
// range the progression parameters were made with, and that can't change (saved scenes).
constexpr int kLastTensionCode = 7;
inline int cellCode(int column, int row)
{
    constexpr int half = (kHarmonyColumns - 1) / 2;
    return row == kTensionRow && column == half ? kLastTensionCode : (column + half) * 8 + row;
}
// Close: root position. Smooth folds every chord into one octave so the notes move as
// little as possible from chord to chord; SmoothBass adds the root underneath. The rest
// start from the smooth chord too: Drop2 drops its second note from the top an octave;
// Open drops the second and fourth and puts the root underneath (wide, piano-ballad);
// Rootless leaves the root out (neo-soul keys, the bass plays it); Shell is root, third
// and seventh with the top extension; Upper is a root-fifth bass under the colour notes.
enum class ChordVoicing : int { Close = 0, Smooth, SmoothBass, Drop2, Open, Rootless, Shell, Upper };
constexpr int kNumChordVoicings = 8;
enum class StrumDirection : int { Up = 0, Down, Alternate };

const char* pitchClassName(int pitchClass); // "C", "C#", ...
const char* harmonyRowName(int row);        // "Triad", "Add9", ...

struct HarmonyCell
{
    int column = 0; // -5..5 along the chain of thirds, 0 = the tonic chord
    int row = 0;    // 0..4, or kTensionRow
    bool operator==(const HarmonyCell& o) const { return column == o.column && row == o.row; }
    bool operator!=(const HarmonyCell& o) const { return !(*this == o); }
};

struct ChordParams
{
    bool enabled = false;
    int key = 9;       // pitch class of the tonic (9 = A)
    bool minor = true;
    float homeX = 0.5f; // pad position: 0..1 across the columns
    float homeY = 0.0f; //               0..1 up the rows
    int lowestNote = 48; // the voicing starts at or above this

    HarmonyMode mode = HarmonyMode::Wander;
    float wander = 0.3f; // 0 = stays home ... 1 = moves on every chord, sometimes far
    int chordSteps = 16; // length of one chord: 8, 16 or 32 sixteenths
    int phraseBars = 4;  // the walk starts again from home every N bars
    bool frozen = false; // every phrase repeats the walk of phrase `frozenPhrase`
    int frozenPhrase = 0;
    std::uint32_t seed = 1;

    // Progression mode: cell codes (see cellCode), -1 = empty; the slots before the first
    // empty one play.
    std::array<int, kMaxProgression> progression { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    // Each slot's length in quarter notes (1..kMaxSlotBeats); 0 = the chord length.
    std::array<int, kMaxProgression> progressionBeats {};
    // Back to the 1 (like a reset into a sequencer): 0 = loop as long as it is; -1 =
    // hold the last chord to the next bar line, so the loop is whole bars; N > 0 =
    // restart from the first chord every N bars (it loops inside).
    int progressionReset = -1;

    ChordPlay play = ChordPlay::Held;
    std::array<bool, kNumVoices> stabTriggers { false, true, false, false, false, false };
    bool stabsFollowMute = false; // post mute/solo: a muted drum stops triggering stabs (see ArpParams)
    float stabGateSteps = 2.0f;
    int stabEvery = 1;      // Stabs: only every Nth trigger hit (counted from each bar's start)
    float stabChance = 1.0f; // Stabs: chance of each stab to play
    // Held: Push moves every chord change this many 16ths early (negative: late), so a
    // chord can land before (or after) the one. Re-strike plays the held chord again
    // every N 16ths (0 = held until the next chord).
    int heldPush = 0;
    int restrikeSteps = 0;
    float velMin = 50.0f / 127.0f, velMax = 100.0f / 127.0f;
    int shift = 0; // semitones added to the MIDI out (see ArpParams::shift)

    ChordVoicing voicing = ChordVoicing::SmoothBass;
    float strumMs = 0.0f; // time between the notes of a chord (0 = together)
    // Chance of each note of a chord to sound, rolled per note every time the chord
    // starts (a held chord or a stab). If every note misses, the lowest one plays.
    float noteChance = 1.0f;
    StrumDirection strumDirection = StrumDirection::Up;
    // Comp: how much the chord part improvises the way it plays, as a keyboard player
    // comps: a grace note slid into the top note, the upper notes struck again in short
    // rhythmic answers (to the stab trigger drums, the "cues", and now and then on an
    // offbeat of their own), while the bass note holds. 0 = plays exactly as set.
    // Held: all of it; Stabs: grace notes into the stabs.
    float comp = 0.0f;
};

struct Chord
{
    int count = 0;
    std::array<int, kMaxChordNotes> notes {}; // MIDI notes, low to high
};

// Where the harmony is at a step.
struct ChordPosition
{
    bool valid = false;
    HarmonyCell cell;
    std::int64_t serial = 0; // changes whenever a new chord starts (even the same one again)
};

class Chords
{
public:
    static HarmonyCell homeCell(const ChordParams& p);
    static HarmonyCell cellFromCode(int code);
    static int progressionLength(const ChordParams& p); // the slots that play
    // Progression mode: which slot plays at a step (-1: none, the progression is empty).
    static int progressionSlotAt(const ChordParams& p, std::int64_t step);
    static int slotSteps(const ChordParams& p, int slot); // a slot's length in 16ths
    static int progressionSteps(const ChordParams& p);     // the whole loop, in 16ths
    // Where in its slot a step is: the slot's first step (relative to the loop) in `start`.
    static int progressionSlotStart(const ChordParams& p, int slot);
    // Progression mode, with the reset: the slot at a (fractional) step, how far into it
    // (0..1, a held last chord counts its hold), and a number that changes with every
    // chord start. slot -1: the progression is empty.
    struct ProgressionPlace
    {
        int slot = -1;
        float fraction = 0.0f;
        std::int64_t serial = 0;
    };
    static ProgressionPlace progressionPlace(const ChordParams& p, double step);
    // Wander: the chords of the walk of the phrase a step is in (Catch: the caught one),
    // at most kMaxProgression, as cell codes. What "Use walk" turns into a progression.
    static std::array<int, kMaxProgression> walkOf(const ChordParams& p, std::int64_t step);
    // Pad coordinates of a cell's centre (the inverse of homeCell).
    static float columnToX(int column);
    static float rowToY(int row);

    static int phraseSteps(const ChordParams& p);
    // Index of the phrase a step is in (what Catch stores to freeze it).
    static std::int64_t phraseAt(const ChordParams& p, std::int64_t step);
    // Wander mode: where the walk is at a step. A pure function of the step.
    static ChordPosition positionAt(const ChordParams& p, std::int64_t step);
    // Keys mode: the cell a chord key plays (0..kNumChordKeys-1): seven columns
    // around home, the second octave one row richer.
    static HarmonyCell keyCell(const ChordParams& p, int key);

    static int rootPitchClass(const ChordParams& p, int column);
    static bool isMinorChord(const ChordParams& p, int column);
    static Chord build(const ChordParams& p, HarmonyCell cell);
    // The notes of `chord` that pass Note chance for one start (`serial`: which start).
    static Chord thin(const ChordParams& p, const Chord& chord, std::int64_t serial);
    static std::string name(const ChordParams& p, HarmonyCell cell); // "Am7", "G9sus"
};

} // namespace gristo
