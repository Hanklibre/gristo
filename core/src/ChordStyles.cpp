#include "gristo/ChordStyles.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace gristo {

namespace {
constexpr bool M = false, m = true;
constexpr int kHalf = (kHarmonyColumns - 1) / 2;
// Triad, add9, 7th, 9th, 11th / 6-9 / sus: the map's rows.
constexpr int T = 0, A9 = 1, S7 = 2, N9 = 3, X = 4;

// The chords of the tension row (see Chords.h), by what they do in a minor key.
StyleChord V7(int beats) { return { 7, m, kTensionRow, beats }; }         // the leading note: has to go home
StyleChord iio(int beats) { return { 2, m, kTensionRow, beats }; }        // half-diminished, leans into V7
StyleChord I7(int beats) { return { 0, m, kTensionRow, beats }; }         // home turned into a push towards iv
StyleChord flat6minor(int beats) { return { 8, M, kTensionRow, beats }; } // no key holds it and home together

std::vector<ChordStyle> build()
{
    // All in minor, degrees in semitones above its tonic. The feelings come first: each is
    // one way harmony is known to work on people, and `why` says which. What they draw on
    // is in docs/CHORDS-RESEARCH.md, section 6.
    return {
        { "Longing", "Chords that lean towards home, and take their time to get there", true,
          { { "Pull home: i - iv - V7", "The V7 holds the note just under home. It wants to rise, and you wait two bars for it.",
              { { 0, m, A9, 4 }, { 5, m, S7, 4 }, V7(8) } },
            { "Almost home: iv - V7 - VI", "The V7 promises home and lands on the VI instead: close, but not it.",
              { { 5, m, N9, 4 }, V7(4), { 8, M, S7, 8 } } },
            { "The sigh: ii\xc3\xb8 - V7 - i", "Two tense chords in a row, each falling a fifth, then home.",
              { iio(4), V7(4), { 0, m, N9, 8 } } },
            { "Falling fifths: iv - VII - III - VI - ii\xc3\xb8 - V7 - i", "Root after root falls a fifth, through the light of the major and back into the dark.",
              { { 5, m, S7, 4 }, { 10, M, S7, 4 }, { 3, M, S7, 4 }, { 8, M, S7, 4 }, iio(4), V7(4), { 0, m, A9, 8 } } },
            { "Tears: i - I7 - iv - V7", "Home itself turns into a push: one note brightens and leans into the iv.",
              { { 0, m, A9, 4 }, I7(4), { 5, m, N9, 4 }, V7(4) } },
            { "Held breath: i - VI - V7", "The VI sinks by a half step onto the V7, and the loop hangs there.",
              { { 0, m, N9, 8 }, { 8, M, S7, 4 }, V7(4) } },
            { "Unanswered: iv - v", "Home never sounds. You hear it by its absence.",
              { { 5, m, N9, 8 }, { 7, m, S7, 8 } } } } },
        { "Grief", "The falling bass of the old laments, and chords that sink", true,
          { { "Lament: i - VII - VI - V7", "The bass walks down four steps. Composers have used it for mourning since the 1600s.",
              { { 0, m, T, 4 }, { 10, M, T, 4 }, { 8, M, T, 4 }, V7(4) } },
            { "Slow lament: i9 - VII - VImaj7 - V7", "The same fall at half the speed, with softer chords.",
              { { 0, m, N9, 8 }, { 10, M, A9, 8 }, { 8, M, S7, 8 }, V7(8) } },
            { "Funeral: i - iv", "Two minor chords and nothing else: no light, no way out.",
              { { 0, m, T, 8 }, { 5, m, T, 8 } } },
            { "Loss: i - VI - iv - V7", "Falls by thirds into the iv, then the V7 opens the wound again.",
              { { 0, m, A9, 4 }, { 8, M, S7, 4 }, { 5, m, A9, 4 }, V7(4) } },
            { "The Neapolitan: i - bII - V7 - i", "The flat second is a half step above home: heavy, unexpected, classic tragedy.",
              { { 0, m, T, 4 }, { 1, M, S7, 4 }, V7(4), { 0, m, T, 4 } } },
            { "Goodbye: i - v - VI - iv", "The soft v doesn't pull, so nothing resists the sinking.",
              { { 0, m, A9, 4 }, { 7, m, A9, 4 }, { 8, M, A9, 4 }, { 5, m, A9, 4 } } } } },
        { "Nostalgia", "Minor, with the major key glimpsed through it", true,
          { { "Remember: i - VI - III - VII", "The middle chords belong to the major key next door; home stays minor.",
              { { 0, m, N9, 4 }, { 8, M, S7, 4 }, { 3, M, S7, 4 }, { 10, M, A9, 4 } } },
            { "The light turns: III - V7 - i - VI", "A warm major chord, then one note rises a half step and it is minor again.",
              { { 3, M, S7, 4 }, V7(4), { 0, m, N9, 4 }, { 8, M, S7, 4 } } },
            { "Old photograph: VI - III", "Two warm chords that never say where home is.",
              { { 8, M, N9, 8 }, { 3, M, S7, 8 } } },
            { "Long walk back: i - v - VI - III - iv - i - iv - V7", "Falls and steps up, over and over, like a canon. Eight chords before it repeats.",
              { { 0, m, A9, 4 }, { 7, m, S7, 4 }, { 8, M, S7, 4 }, { 3, M, S7, 4 }, { 5, m, S7, 4 }, { 0, m, A9, 4 }, { 5, m, N9, 4 }, V7(4) } },
            { "Summer gone: iv - VII - III - VI", "Falling fifths that settle in the major and slip past it.",
              { { 5, m, N9, 4 }, { 10, M, N9, 4 }, { 3, M, N9, 4 }, { 8, M, N9, 4 } } },
            { "Half remembered: i - III - VI - iv", "Each chord keeps at least two notes of the last one, so it fades more than it moves.",
              { { 0, m, N9, 4 }, { 3, M, S7, 4 }, { 8, M, S7, 4 }, { 5, m, N9, 4 } } } } },
        { "Hope", "Still minor, but the chords climb", true,
          { { "A window: i - IV", "The major IV raises one note of the scale: minor that has let some air in.",
              { { 0, m, N9, 8 }, { 5, M, N9, 8 } } },
            { "Rising sun: i - III - IV - VI", "The roots climb all the way up, and drop back to start again.",
              { { 0, m, T, 4 }, { 3, M, T, 4 }, { 5, M, T, 4 }, { 8, M, T, 4 } } },
            { "Lift: VI - VII - i", "Two whole steps up into home.",
              { { 8, M, A9, 4 }, { 10, M, A9, 4 }, { 0, m, A9, 8 } } },
            { "Climb: iv - VI - VII - i", "Starts low and keeps rising until it is home.",
              { { 5, m, A9, 4 }, { 8, M, A9, 4 }, { 10, M, A9, 4 }, { 0, m, A9, 4 } } },
            { "Royal road: VI - VII - v - i", "Rises, then gives way: hopeful and hurt at once.",
              { { 8, M, S7, 4 }, { 10, M, S7, 4 }, { 7, m, S7, 4 }, { 0, m, N9, 4 } } },
            { "After rain: III - VII - i - IV", "Begins in the light and ends on the bright IV; the minor passes in between.",
              { { 3, M, A9, 4 }, { 10, M, A9, 4 }, { 0, m, A9, 4 }, { 5, M, A9, 4 } } } } },
        { "Resigned", "No leading note, so no pull: it accepts", true,
          { { "Letting go: i - v", "The minor v is home's quiet neighbour. It asks for nothing.",
              { { 0, m, A9, 8 }, { 7, m, A9, 8 } } },
            { "Down the stairs: VI - v - iv - i", "The bass steps down, and home is simply where it stops.",
              { { 8, M, S7, 4 }, { 7, m, S7, 4 }, { 5, m, S7, 4 }, { 0, m, N9, 4 } } },
            { "Tired lament: i - VII - VI - v", "The old falling bass, but its last chord doesn't fight.",
              { { 0, m, A9, 4 }, { 10, M, A9, 4 }, { 8, M, S7, 4 }, { 7, m, S7, 4 } } },
            { "Back and forth: i - v - iv - v", "Three minor chords, circling.",
              { { 0, m, S7, 4 }, { 7, m, S7, 4 }, { 5, m, S7, 4 }, { 7, m, S7, 4 } } },
            { "Empty room: i - VII - iv", "Opens for a moment, then sinks lower than it began.",
              { { 0, m, N9, 8 }, { 10, M, A9, 4 }, { 5, m, N9, 4 } } } } },
        { "Dread", "Half steps, tritones and chords from no key", true,
          { { "The door: i - bII", "A chord a half step above home, pressing down on it.",
              { { 0, m, T, 8 }, { 1, M, T, 8 } } },
            { "The floor gives way: i - bvi", "Two minor chords no key holds together: film's sound for the uncanny.",
              { { 0, m, T, 8 }, flat6minor(8) } },
            { "The tritone: i - bV", "As far from home as a chord can be.",
              { { 0, m, T, 8 }, { 6, M, T, 8 } } },
            { "Closing in: i - VI - bII - V7", "Falls into the flat second, then the V7 shuts the loop.",
              { { 0, m, T, 4 }, { 8, M, T, 4 }, { 1, M, T, 4 }, V7(4) } },
            { "Watched: i - ii\xc3\xb8", "The half-diminished chord hovers over home without moving on.",
              { { 0, m, A9, 8 }, iio(8) } },
            { "Cold: i - bvii", "Minor a whole step below minor: the warmth drains out.",
              { { 0, m, A9, 8 }, { 10, m, A9, 8 } } } } },
        { "Weightless", "Slow, wide and unresolved: loss without the drama", true,
          { { "Fog: i9 - VImaj9", "They share four notes. Only the bass really moves.",
              { { 0, m, N9, 16 }, { 8, M, N9, 16 } } },
            { "Two shores: i11 - iv11", "Wide minor chords, a long time on each.",
              { { 0, m, X, 16 }, { 5, m, X, 16 } } },
            { "Above it all: VImaj9 - i9", "Starts away from home, so home feels like the drift.",
              { { 8, M, N9, 16 }, { 0, m, N9, 16 } } },
            { "Slow light: i11 - IV9", "Minor with one raised note, very slowly.",
              { { 0, m, X, 16 }, { 5, M, N9, 16 } } },
            { "Undertow: VImaj7 - bIImaj7 - i9", "Two soft major sevenths a fifth apart, then minor underneath.",
              { { 8, M, S7, 8 }, { 1, M, S7, 8 }, { 0, m, N9, 16 } } } } },
        { "Defiant", "Minor with its fists up: big moves, strong roots", true,
          { { "Epic: VI - III - VII - i", "Major chords on the way, and home saved for last.",
              { { 8, M, T, 4 }, { 3, M, T, 4 }, { 10, M, T, 4 }, { 0, m, T, 4 } } },
            { "March: i - VI - III - V7", "Three broad chords, then the V7 kicks it round again.",
              { { 0, m, T, 4 }, { 8, M, T, 4 }, { 3, M, T, 4 }, V7(4) } },
            { "Stand: i - iv - VI - V7", "Rises to the VI, then drops a half step onto the V7.",
              { { 0, m, T, 4 }, { 5, m, T, 4 }, { 8, M, T, 4 }, V7(4) } },
            { "Run: i - III - VII - VI", "No V7 and no rest: always already moving.",
              { { 0, m, T, 4 }, { 3, M, T, 4 }, { 10, M, T, 4 }, { 8, M, T, 4 } } },
            { "Charge: i - VII - VI - VII", "Down two steps, and straight back up.",
              { { 0, m, A9, 4 }, { 10, M, A9, 4 }, { 8, M, A9, 4 }, { 10, M, A9, 4 } } } } },

        { "Jazz", "Minor ii-V-Is, blues and rich sevenths", false,
          { { "ii\xc3\xb8 - V7 - i", "", { iio(4), V7(4), { 0, m, N9, 8 } } },
            { "i - VI - ii\xc3\xb8 - V7 (turnaround)", "", { { 0, m, S7, 4 }, { 8, M, S7, 4 }, iio(4), V7(4) } },
            { "Minor blues", "", { { 0, m, S7, 16 }, { 5, m, S7, 8 }, { 0, m, S7, 8 }, { 8, M, S7, 4 }, V7(4), { 0, m, S7, 8 } } },
            { "iv - VII - III - VI (autumn)", "", { { 5, m, S7, 4 }, { 10, M, S7, 4 }, { 3, M, S7, 4 }, { 8, M, S7, 4 } } },
            { "Dorian vamp i7 - IV7", "", { { 0, m, S7, 8 }, { 5, M, S7, 8 } } },
            { "i - I7 - iv - V7", "", { { 0, m, N9, 4 }, I7(4), { 5, m, N9, 4 }, V7(4) } } } },
        { "Neo-soul", "Lush minor ninths that drift", false,
          { { "i9 - iv9", "", { { 0, m, N9, 8 }, { 5, m, N9, 8 } } },
            { "i9 - IV9 (Dorian)", "", { { 0, m, N9, 8 }, { 5, M, N9, 8 } } },
            { "VImaj9 - v7 - i9", "", { { 8, M, N9, 4 }, { 7, m, S7, 4 }, { 0, m, N9, 8 } } },
            { "iv9 - VImaj9 - V7 - i9", "", { { 5, m, N9, 4 }, { 8, M, N9, 4 }, V7(4), { 0, m, N9, 4 } } },
            { "VImaj7 - V7 - i9 - I7", "", { { 8, M, S7, 4 }, V7(4), { 0, m, N9, 4 }, I7(4), { 5, m, N9, 16 } } } } },
        { "Lo-fi", "Dusty minor sevenths, a bit wistful", false,
          { { "i9 - VImaj7 - III - VII", "", { { 0, m, N9, 4 }, { 8, M, S7, 4 }, { 3, M, S7, 4 }, { 10, M, A9, 4 } } },
            { "i7 - iv7 - VII - IIImaj7", "", { { 0, m, S7, 4 }, { 5, m, S7, 4 }, { 10, M, S7, 4 }, { 3, M, S7, 4 } } },
            { "VImaj7 - v7 - iv7 - i7", "", { { 8, M, S7, 4 }, { 7, m, S7, 4 }, { 5, m, S7, 4 }, { 0, m, S7, 4 } } },
            { "i9 - VImaj7 (wistful)", "", { { 0, m, N9, 8 }, { 8, M, S7, 8 } } },
            { "iv9 - V7 - i9 (slow)", "", { { 5, m, N9, 8 }, V7(8), { 0, m, N9, 16 } } } } },
        { "Trap", "Dark and simple: minor triads over the 808", false,
          { { "i - VI - III - VII", "", { { 0, m, T, 4 }, { 8, M, T, 4 }, { 3, M, T, 4 }, { 10, M, T, 4 } } },
            { "i - VI - iv - V7", "", { { 0, m, T, 4 }, { 8, M, T, 4 }, { 5, m, T, 4 }, V7(4) } },
            { "i - bII (Phrygian)", "", { { 0, m, T, 8 }, { 1, M, T, 8 } } },
            { "i - iv (dark)", "", { { 0, m, A9, 8 }, { 5, m, A9, 8 } } },
            { "i - bvi (eerie)", "", { { 0, m, T, 8 }, flat6minor(8) } },
            { "i - VII - VI - V7 (descent)", "", { { 0, m, T, 4 }, { 10, M, T, 4 }, { 8, M, T, 4 }, V7(4) } } } },
        { "Jungle", "Liquid and atmospheric: minor ninths, long pads", false,
          { { "i9 - VImaj7", "", { { 0, m, N9, 8 }, { 8, M, S7, 8 } } },
            { "i - VII - VI - VII", "", { { 0, m, A9, 4 }, { 10, M, A9, 4 }, { 8, M, A9, 4 }, { 10, M, A9, 4 } } },
            { "VImaj9 - VII - i9 (liquid)", "", { { 8, M, N9, 8 }, { 10, M, A9, 8 }, { 0, m, N9, 16 } } },
            { "iv9 - VII9 - IIImaj9 - VImaj9", "", { { 5, m, N9, 4 }, { 10, M, N9, 4 }, { 3, M, N9, 4 }, { 8, M, N9, 4 } } },
            { "i9 - iv9 - VI - VII", "", { { 0, m, N9, 4 }, { 5, m, N9, 4 }, { 8, M, S7, 4 }, { 10, M, A9, 4 } } },
            { "i11 - iv11 (atmospheric)", "", { { 0, m, X, 16 }, { 5, m, X, 16 } } } } },
        { "House", "Vamps and stabs: minor sevenths, deep ninths", false,
          { { "i7 - iv7 (vamp)", "", { { 0, m, S7, 8 }, { 5, m, S7, 8 } } },
            { "i9 - VImaj9 - VII (deep)", "", { { 0, m, N9, 8 }, { 8, M, N9, 4 }, { 10, M, A9, 4 } } },
            { "i7 - VI7 - VII - v7 (garage)", "", { { 0, m, S7, 4 }, { 8, M, S7, 4 }, { 10, M, S7, 4 }, { 7, m, S7, 4 } } },
            { "i7 - IV7 (disco)", "", { { 0, m, S7, 8 }, { 5, M, S7, 8 } } },
            { "VImaj7 - v7 - i7 (French touch)", "", { { 8, M, S7, 4 }, { 7, m, S7, 4 }, { 0, m, S7, 8 } } } } },
        { "Gospel", "The minor side of church: walking fifths and strong V7s", false,
          { { "i - I7 - iv - V7", "", { { 0, m, S7, 4 }, I7(4), { 5, m, N9, 4 }, V7(4) } },
            { "iv - i - V7 - i", "", { { 5, m, S7, 4 }, { 0, m, S7, 4 }, V7(4), { 0, m, S7, 4 } } },
            { "VI - ii\xc3\xb8 - V7 - i", "", { { 8, M, S7, 4 }, iio(4), V7(4), { 0, m, N9, 4 } } } } },
        { "R&B", "Slow jams after midnight: minor ninths, a little blue", false,
          { { "i9 - iv9 - VImaj9 - VII", "", { { 0, m, N9, 4 }, { 5, m, N9, 4 }, { 8, M, N9, 4 }, { 10, M, A9, 4 } } },
            { "VImaj9 - v7 (late night)", "", { { 8, M, N9, 8 }, { 7, m, S7, 8 } } },
            { "VImaj9 - V7 - i9", "", { { 8, M, N9, 4 }, V7(4), { 0, m, N9, 8 } } },
            { "i9 - v7 - VImaj9 - iv9", "", { { 0, m, N9, 4 }, { 7, m, S7, 4 }, { 8, M, N9, 4 }, { 5, m, N9, 4 } } } } },
        { "Afro", "Afrobeats and amapiano: minor-seventh loops", false,
          { { "i7 - iv7 - VImaj7 - v7 (amapiano)", "", { { 0, m, S7, 4 }, { 5, m, S7, 4 }, { 8, M, S7, 4 }, { 7, m, S7, 4 } } },
            { "i - VI - III - VII (afro-pop)", "", { { 0, m, A9, 4 }, { 8, M, A9, 4 }, { 3, M, A9, 4 }, { 10, M, A9, 4 } } },
            { "VI - VII - i", "", { { 8, M, A9, 4 }, { 10, M, A9, 4 }, { 0, m, A9, 8 } } },
            { "iv9 - i9 (log drum vamp)", "", { { 5, m, N9, 8 }, { 0, m, N9, 8 } } } } },
        { "Synthwave", "Eighties minor: big triads, the VI and the VII lifting", false,
          { { "i - VI - VII", "", { { 0, m, A9, 8 }, { 8, M, A9, 4 }, { 10, M, A9, 4 } } },
            { "i - iv - VI - VII", "", { { 0, m, T, 4 }, { 5, m, T, 4 }, { 8, M, T, 4 }, { 10, M, T, 4 } } },
            { "i - VI - III - VII (drive)", "", { { 0, m, T, 4 }, { 8, M, T, 4 }, { 3, M, T, 4 }, { 10, M, T, 4 } } },
            { "i - VI - iv - V7 (night)", "", { { 0, m, T, 4 }, { 8, M, T, 4 }, { 5, m, T, 4 }, V7(4) } } } },
        { "Bossa", "Minor bossa: sevenths that sigh into each other", false,
          { { "i7 - ii\xc3\xb8 - V7 - i7", "", { { 0, m, S7, 4 }, iio(4), V7(4), { 0, m, S7, 4 } } },
            { "i7 - iv7 - VII - IIImaj7", "", { { 0, m, S7, 4 }, { 5, m, S7, 4 }, { 10, M, S7, 4 }, { 3, M, S7, 4 } } },
            { "i9 - bIImaj7 (Rio at night)", "", { { 0, m, N9, 8 }, { 1, M, S7, 8 } } } } },
        { "Dream pop", "Hazy: added ninths, long chords, nothing resolved", false,
          { { "VI - i - VII - iv", "", { { 8, M, A9, 4 }, { 0, m, A9, 4 }, { 10, M, A9, 4 }, { 5, m, A9, 4 } } },
            { "i - III - VI (haze)", "", { { 0, m, A9, 8 }, { 3, M, A9, 4 }, { 8, M, S7, 4 } } },
            { "VImaj9 - i9 (shoegaze)", "", { { 8, M, N9, 16 }, { 0, m, N9, 16 } } } } },
        { "Dub", "Two chords, plenty of space", false,
          { { "i - VII (one drop)", "", { { 0, m, T, 8 }, { 10, M, T, 8 } } },
            { "i - iv", "", { { 0, m, T, 8 }, { 5, m, T, 8 } } },
            { "i - v (steppers)", "", { { 0, m, T, 8 }, { 7, m, T, 8 } } } } },
        { "Boom bap", "Dusty loops: a sample's two or four minor chords", false,
          { { "i9 - iv9 (sample flip)", "", { { 0, m, N9, 8 }, { 5, m, N9, 8 } } },
            { "i7 - VImaj7", "", { { 0, m, S7, 8 }, { 8, M, S7, 8 } } },
            { "ii\xc3\xb8 - V7 - i7", "", { iio(4), V7(4), { 0, m, S7, 8 } } },
            { "i7 - VImaj7 - V7", "", { { 0, m, S7, 8 }, { 8, M, S7, 4 }, V7(4) } } } },
    };
}

// Where chords tend to go in a minor key whatever the style (functional harmony: tension
// resolves, the rest by how well the roots and shared notes lead). Blended in under the
// style's own moves, so the map has an answer from every chord.
struct Move
{
    int from;
    bool fromMinor, fromTension;
    int to;
    bool toMinor, toTension;
    float weight;
};
constexpr Move kMoves[] = {
    { 7, m, true, 0, m, false, 1.0f },  { 7, m, true, 8, M, false, 0.6f },  // V7 goes home, or lets you down gently
    { 2, m, true, 7, m, true, 1.0f },   { 0, m, true, 5, m, false, 1.0f },
    { 1, M, false, 7, m, true, 1.0f },  { 1, M, false, 0, m, false, 0.6f },
    { 5, m, false, 7, m, true, 1.0f },  { 5, m, false, 0, m, false, 0.7f }, { 5, m, false, 10, M, false, 0.6f },
    { 8, M, false, 10, M, false, 0.8f }, { 8, M, false, 7, m, true, 0.8f },  { 8, M, false, 5, m, false, 0.6f },
    { 10, M, false, 0, m, false, 0.8f }, { 10, M, false, 8, M, false, 0.8f }, { 10, M, false, 3, M, false, 0.8f },
    { 3, M, false, 8, M, false, 0.8f }, { 3, M, false, 10, M, false, 0.6f }, { 3, M, false, 7, m, true, 0.6f },
    { 7, m, false, 8, M, false, 0.8f }, { 7, m, false, 0, m, false, 0.7f }, { 7, m, false, 5, m, false, 0.5f },
    { 0, m, false, 8, M, false, 1.0f }, { 0, m, false, 5, m, false, 1.0f }, { 0, m, false, 10, M, false, 0.7f },
    { 0, m, false, 7, m, false, 0.5f }, { 5, M, false, 0, m, false, 1.0f }, { 5, M, false, 8, M, false, 0.5f },
    { 2, m, false, 7, m, true, 1.0f },  { 6, M, false, 0, m, false, 1.0f }, { 8, M, true, 0, m, false, 1.0f },
    { 10, m, false, 0, m, false, 1.0f }, { 10, M, true, 0, m, false, 1.0f },
    { 5, m, true, 10, M, false, 1.0f },  { 10, m, true, 3, M, false, 1.0f },
};

// Semitones above the minor tonic; in a major key, above its relative minor's (the same map).
int degreeOf(const ChordParams& p, int column) { return floorMod(Chords::rootPitchClass(p, column) - p.key - (p.minor ? 0 : 9), 12); }
} // namespace

const std::vector<ChordStyle>& chordStyles()
{
    static const std::vector<ChordStyle> styles = build();
    return styles;
}

int styleChordCell(const ChordParams& p, const StyleChord& chord)
{
    const int home = Chords::homeCell(p).column;
    int best = -100;
    for (int column = -kHalf; column <= kHalf; ++column)
        if (degreeOf(p, column) == floorMod(chord.degree, 12) && Chords::isMinorChord(p, column) == chord.minor
            && (best == -100 || std::abs(column - home) < std::abs(best - home)))
            best = column;
    if (best == -100)
        return -1;
    return cellCode(best, std::clamp(chord.row, 0, kMapRows - 1));
}

std::vector<std::pair<int, int>> styleProgressionCells(const ChordParams& p, const StyleProgression& progression)
{
    std::vector<std::pair<int, int>> cells;
    for (const auto& chord : progression.chords)
        if (const int cell = styleChordCell(p, chord); cell >= 0 && static_cast<int>(cells.size()) < kMaxProgression)
            cells.emplace_back(cell, std::clamp(chord.beats, 1, kMaxSlotBeats));
    return cells;
}

std::vector<float> styleSuggestions(const ChordParams& p, int styleIndex, int fromCell)
{
    std::vector<float> weight(static_cast<size_t>(kHarmonyColumns * 8), 0.0f);
    const auto& styles = chordStyles();
    if (styleIndex < 0 || styleIndex >= static_cast<int>(styles.size()) || fromCell < 0)
        return weight;
    const HarmonyCell from = Chords::cellFromCode(fromCell);
    const int fromDegree = degreeOf(p, from.column);
    const bool fromMinor = Chords::isMinorChord(p, from.column), fromTension = from.row == kTensionRow;
    // A move to a chord: strongest in the colour asked for, fainter in the others. A tension
    // chord is itself only in its own row.
    auto add = [&](int degree, bool minor, int toRow, float amount) {
        for (int column = -kHalf; column <= kHalf; ++column)
            if (degreeOf(p, column) == degree && Chords::isMinorChord(p, column) == minor)
            {
                if (toRow == kTensionRow)
                    weight[static_cast<size_t>(cellCode(column, kTensionRow))] += amount;
                else
                    for (int row = 0; row < kHarmonyRows; ++row)
                        weight[static_cast<size_t>(cellCode(column, row))] += amount * (row == toRow ? 1.0f : 0.35f);
            }
    };
    for (const auto& progression : styles[static_cast<size_t>(styleIndex)].progressions)
    {
        const auto& chords = progression.chords;
        for (size_t i = 0; i < chords.size(); ++i)
            if (chords[i].degree == fromDegree && chords[i].minor == fromMinor && (chords[i].row == kTensionRow) == fromTension)
            {
                const StyleChord& next = chords[(i + 1) % chords.size()];
                add(next.degree, next.minor, next.row, 1.0f);
            }
    }
    for (const Move& move : kMoves)
        if (move.from == fromDegree && move.fromMinor == fromMinor && move.fromTension == fromTension)
            add(move.to, move.toMinor, move.toTension ? kTensionRow : fromTension ? 2 : from.row, 0.4f * move.weight);
    const float top = *std::max_element(weight.begin(), weight.end());
    if (top > 0.0f)
        for (auto& w : weight)
            w /= top;
    return weight;
}

namespace {
std::array<bool, 12> pitchClasses(const ChordParams& p, int cell)
{
    std::array<bool, 12> pcs {};
    const Chord chord = Chords::build(p, Chords::cellFromCode(cell));
    for (int k = 0; k < chord.count; ++k)
        pcs[static_cast<size_t>(floorMod(chord.notes[static_cast<size_t>(k)], 12))] = true;
    return pcs;
}
int commonTones(const std::array<bool, 12>& a, const std::array<bool, 12>& b)
{
    int n = 0;
    for (size_t i = 0; i < 12; ++i)
        n += a[i] && b[i] ? 1 : 0;
    return n;
}
} // namespace

std::vector<int> boldSuggestions(const ChordParams& p, int styleIndex, int fromCell, int count)
{
    std::vector<int> picks;
    if (fromCell < 0)
        return picks;
    const auto safe = styleSuggestions(p, styleIndex, fromCell);
    const HarmonyCell from = Chords::cellFromCode(fromCell);
    const auto fromNotes = pitchClasses(p, fromCell);
    std::vector<std::pair<float, int>> scored;
    for (int column = -kHalf; column <= kHalf; ++column)
        for (int row = 0; row < kHarmonyRows; ++row)
        {
            const int code = cellCode(column, row);
            if (code == fromCell || safe[static_cast<size_t>(code)] > 0.05f)
                continue;
            const int distance = std::abs(column - from.column);
            const int shared = commonTones(fromNotes, pitchClasses(p, code));
            // Bold but connected: far enough to surprise, at least two notes in common.
            if (distance < 2 || shared < 2)
                continue;
            const float score = static_cast<float>(shared) + 0.35f * static_cast<float>(std::min(distance, 4)) + 0.2f * static_cast<float>(row)
                                - 0.5f * static_cast<float>(std::abs(row - from.row));
            scored.emplace_back(score, code);
        }
    std::sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    // At most one per column: the options differ in where they go, not only in colour.
    std::array<bool, kHarmonyColumns> used {};
    for (const auto& [score, code] : scored)
    {
        const int column = Chords::cellFromCode(code).column + kHalf;
        if (used[static_cast<size_t>(column)])
            continue;
        used[static_cast<size_t>(column)] = true;
        picks.push_back(code);
        if (static_cast<int>(picks.size()) >= count)
            break;
    }
    return picks;
}

ChordRole chordRole(const ChordParams& p, int cell)
{
    if (cell < 0 || !p.minor)
        return {};
    const HarmonyCell at = Chords::cellFromCode(cell);
    const int degree = degreeOf(p, at.column);
    const bool minor = Chords::isMinorChord(p, at.column);
    if (at.row == kTensionRow)
        switch (degree)
        {
            case 0: return { "I7", "home turned into a push: leans into the iv" };
            case 2: return { "ii\xc3\xb8", "uneasy: leans into the V7" };
            case 5: return { "IV7", "restless: leans into the VII" };
            case 7: return { "V7", "longing: the note under home has to rise" };
            case 8: return { "bvi", "the floor gives way: a chord from no key" };
            case 10: return minor ? ChordRole { "VII7", "leans into the III, towards the light" } : ChordRole { "bvii", "cold: the warmth drains out" };
            default: return { "", "a chord from outside the key" };
        }
    switch (degree)
    {
        case 0: return { "i", "home" };
        case 1: return { "bII", "heavy: presses down on home from a half step above" };
        case 2: return { "ii", "cool and open, away from home" };
        case 3: return { "III", "the light next door: warmth that doesn't last" };
        case 5: return minor ? ChordRole { "iv", "sinks: the sigh before home or V7" } : ChordRole { "IV", "hope: minor with one note raised" };
        case 6: return { "bV", "as far from home as it gets" };
        case 7: return { "v", "resigned: next to home, with no pull" };
        case 8: return { "VI", "tender: warm, but not home" };
        case 10: return minor ? ChordRole { "bvii", "cold: the warmth drains out" } : ChordRole { "VII", "opens up: ready to rise home or keep falling" };
        default: return {};
    }
}

int fitBetween(const ChordParams& p, int cell, int before, int after)
{
    if (cell < 0)
        return -1;
    const HarmonyCell at = Chords::cellFromCode(cell);
    const auto b = before >= 0 ? pitchClasses(p, before) : std::array<bool, 12> {};
    const auto a = after >= 0 ? pitchClasses(p, after) : std::array<bool, 12> {};
    int best = cell, bestScore = -1;
    for (int column = std::max(-kHalf, at.column - 2); column <= std::min(kHalf, at.column + 2); ++column)
    {
        const int code = cellCode(column, at.row);
        if (code == before || code == after) // a neighbour repeated isn't a move
            continue;
        const auto notes = pitchClasses(p, code);
        // Common tones with both sides; ties keep the chord that was there.
        const int score = commonTones(notes, b) + commonTones(notes, a);
        if (score > bestScore || (score == bestScore && code == cell))
        {
            best = code;
            bestScore = score;
        }
    }
    return best;
}

} // namespace gristo
