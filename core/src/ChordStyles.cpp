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

std::vector<ChordStyle> build()
{
    // Degrees are semitones above the tonic of the progression's own mode.
    return {
        { "Jazz", "ii-V-Is, turnarounds, rich sevenths and ninths",
          { { "ii - V - I", M, { { 2, m, N9, 4 }, { 7, M, N9, 4 }, { 0, M, N9, 8 } } },
            { "I - vi - ii - V (turnaround)", M, { { 0, M, S7, 4 }, { 9, m, S7, 4 }, { 2, m, S7, 4 }, { 7, M, S7, 4 } } },
            { "iii - vi - ii - V - I", M, { { 4, m, S7, 4 }, { 9, m, S7, 4 }, { 2, m, N9, 4 }, { 7, M, N9, 4 }, { 0, M, N9, 16 } } },
            { "II7 - V7 - I (bridge)", M, { { 2, M, S7, 8 }, { 7, M, S7, 8 }, { 0, M, N9, 16 } } },
            { "Minor blues i - iv - i - v", m, { { 0, m, S7, 8 }, { 5, m, S7, 8 }, { 0, m, S7, 4 }, { 7, m, S7, 4 } } },
            { "Imaj9 - II7 - ii9 - V", M, { { 0, M, N9, 4 }, { 2, M, S7, 4 }, { 2, m, N9, 4 }, { 7, M, N9, 4 } } },
            { "vi - ii - V - I", M, { { 9, m, N9, 4 }, { 2, m, N9, 4 }, { 7, M, N9, 4 }, { 0, M, N9, 4 } } },
            { "Dorian vamp i7 - IV7", m, { { 0, m, S7, 8 }, { 5, M, S7, 8 } } },
            { "Imaj7 - IV7 (blues colour)", M, { { 0, M, S7, 8 }, { 5, M, S7, 8 } } } } },
        { "Neo-soul", "Lush ninths that drift, the IV and the vi at the heart",
          { { "IVmaj9 - iii7 - vi9", M, { { 5, M, N9, 4 }, { 4, m, S7, 4 }, { 9, m, N9, 8 } } },
            { "ii9 - Imaj9", M, { { 2, m, N9, 8 }, { 0, M, N9, 8 } } },
            { "IV - V - iii - vi (royal road)", M, { { 5, M, S7, 4 }, { 7, M, X, 4 }, { 4, m, S7, 4 }, { 9, m, N9, 4 } } },
            { "vi9 - ii9 - Imaj9", M, { { 9, m, N9, 4 }, { 2, m, N9, 4 }, { 0, M, N9, 8 } } },
            { "i9 - iv9 (minor vamp)", m, { { 0, m, N9, 8 }, { 5, m, N9, 8 } } },
            { "i9 - IV9 (Dorian)", m, { { 0, m, N9, 8 }, { 5, M, N9, 8 } } },
            { "ii9 - iii7 - IVmaj9 - V", M, { { 2, m, N9, 4 }, { 4, m, S7, 4 }, { 5, M, N9, 4 }, { 7, M, X, 4 } } },
            { "Imaj9 - vi9 - ii9 - V9", M, { { 0, M, N9, 4 }, { 9, m, N9, 4 }, { 2, m, N9, 4 }, { 7, M, N9, 4 } } } } },
        { "Lo-fi", "Dusty sevenths walking down, a bit wistful",
          { { "IVmaj7 - iii7 - ii7 - Imaj7", M, { { 5, M, S7, 4 }, { 4, m, S7, 4 }, { 2, m, S7, 4 }, { 0, M, S7, 4 } } },
            { "ii7 - V - Imaj7 - vi7", M, { { 2, m, S7, 4 }, { 7, M, N9, 4 }, { 0, M, S7, 4 }, { 9, m, S7, 4 } } },
            { "i9 - VImaj7 - III - VII", m, { { 0, m, N9, 4 }, { 8, M, S7, 4 }, { 3, M, S7, 4 }, { 10, M, A9, 4 } } },
            { "vi9 - IVmaj7 (wistful)", M, { { 9, m, N9, 8 }, { 5, M, S7, 8 } } },
            { "ii9 - V - Imaj7 (slow)", M, { { 2, m, N9, 8 }, { 7, M, N9, 8 }, { 0, M, S7, 16 } } },
            { "i7 - iv7 - VII - IIImaj7", m, { { 0, m, S7, 4 }, { 5, m, S7, 4 }, { 10, M, S7, 4 }, { 3, M, S7, 4 } } } } },
        { "Trap", "Minor, dark, simple: triads over the 808",
          { { "i - VI - III - VII", m, { { 0, m, T, 4 }, { 8, M, T, 4 }, { 3, M, T, 4 }, { 10, M, T, 4 } } },
            { "i - iv (dark)", m, { { 0, m, A9, 8 }, { 5, m, A9, 8 } } },
            { "i - VI - iv - v", m, { { 0, m, T, 4 }, { 8, M, T, 4 }, { 5, m, T, 4 }, { 7, m, T, 4 } } },
            { "i - bII (Phrygian)", m, { { 0, m, T, 8 }, { 1, M, T, 8 } } },
            { "i - v - VI - iv", m, { { 0, m, A9, 4 }, { 7, m, A9, 4 }, { 8, M, A9, 4 }, { 5, m, A9, 4 } } },
            { "i - III - VII - VI", m, { { 0, m, T, 4 }, { 3, M, T, 4 }, { 10, M, T, 4 }, { 8, M, T, 4 } } },
            { "i - VII - VI - v (descent)", m, { { 0, m, T, 4 }, { 10, M, T, 4 }, { 8, M, T, 4 }, { 7, m, T, 4 } } },
            { "i - ii (eerie)", m, { { 0, m, A9, 8 }, { 2, m, A9, 8 } } } } },
        { "Jungle", "Liquid and atmospheric: minor ninths, long pads",
          { { "i9 - VImaj7", m, { { 0, m, N9, 8 }, { 8, M, S7, 8 } } },
            { "i - VII - VI - VII", m, { { 0, m, A9, 4 }, { 10, M, A9, 4 }, { 8, M, A9, 4 }, { 10, M, A9, 4 } } },
            { "iv9 - i9", m, { { 5, m, N9, 8 }, { 0, m, N9, 8 } } },
            { "VImaj9 - VII - i9 (liquid)", m, { { 8, M, N9, 8 }, { 10, M, A9, 8 }, { 0, m, N9, 16 } } },
            { "iv9 - VII9 - IIImaj9 - VImaj9", m, { { 5, m, N9, 4 }, { 10, M, N9, 4 }, { 3, M, N9, 4 }, { 8, M, N9, 4 } } },
            { "i9 - iv9 - VI - VII", m, { { 0, m, N9, 4 }, { 5, m, N9, 4 }, { 8, M, S7, 4 }, { 10, M, A9, 4 } } },
            { "i11 - iv11 (atmospheric)", m, { { 0, m, X, 16 }, { 5, m, X, 16 } } } } },
        { "House", "Vamps and stabs: minor sevenths, deep ninths",
          { { "i7 - iv7 (vamp)", m, { { 0, m, S7, 8 }, { 5, m, S7, 8 } } },
            { "i9 - VImaj9 - VII (deep)", m, { { 0, m, N9, 8 }, { 8, M, N9, 4 }, { 10, M, A9, 4 } } },
            { "IVmaj7 - Imaj7 (classic)", M, { { 5, M, S7, 8 }, { 0, M, S7, 8 } } },
            { "ii9 - V - iii7 - vi9 (2-step)", M, { { 2, m, N9, 4 }, { 7, M, X, 4 }, { 4, m, S7, 4 }, { 9, m, N9, 4 } } },
            { "i7 - VI7 - VII - v7 (garage)", m, { { 0, m, S7, 4 }, { 8, M, S7, 4 }, { 10, M, S7, 4 }, { 7, m, S7, 4 } } },
            { "vi7 - II7 (disco)", M, { { 9, m, S7, 8 }, { 2, M, S7, 8 } } },
            { "IVmaj7 - iii7 - vi7 (French touch)", M, { { 5, M, S7, 4 }, { 4, m, S7, 4 }, { 9, m, S7, 8 } } } } },
        { "Melancholic", "Minor and bittersweet, falling back home",
          { { "i - iv - VII - III", m, { { 0, m, A9, 4 }, { 5, m, A9, 4 }, { 10, M, A9, 4 }, { 3, M, A9, 4 } } },
            { "VI - VII - i", m, { { 8, M, S7, 4 }, { 10, M, S7, 4 }, { 0, m, A9, 8 } } },
            { "vi - IV - I - V", M, { { 9, m, A9, 4 }, { 5, M, A9, 4 }, { 0, M, A9, 4 }, { 7, M, A9, 4 } } },
            { "i - VI - III - VII (slow)", m, { { 0, m, N9, 8 }, { 8, M, N9, 8 }, { 3, M, N9, 8 }, { 10, M, N9, 8 } } },
            { "i - v", m, { { 0, m, A9, 8 }, { 7, m, A9, 8 } } },
            { "vi - V - IV - V", M, { { 9, m, A9, 4 }, { 7, M, A9, 4 }, { 5, M, A9, 4 }, { 7, M, A9, 4 } } },
            { "i - VI - III - v", m, { { 0, m, A9, 4 }, { 8, M, A9, 4 }, { 3, M, A9, 4 }, { 7, m, A9, 4 } } },
            { "Imaj7 - iii (bittersweet)", M, { { 0, M, S7, 8 }, { 4, m, A9, 8 } } } } },
        { "Ethereal", "Ambient, after Harold Budd and Eno: slow major sevenths and ninths that float",
          { { "Imaj9 - II (Lydian float)", M, { { 0, M, N9, 16 }, { 2, M, A9, 16 } } },
            { "Imaj7 - bVIImaj7 (planing)", M, { { 0, M, S7, 16 }, { 10, M, S7, 16 } } },
            { "Imaj7 - vi9 - IVmaj9 - iii7", M, { { 0, M, S7, 8 }, { 9, m, N9, 8 }, { 5, M, N9, 8 }, { 4, m, S7, 8 } } },
            { "vi11 - IVmaj9", M, { { 9, m, X, 16 }, { 5, M, N9, 16 } } },
            { "IVmaj9 - I6/9", M, { { 5, M, N9, 16 }, { 0, M, X, 16 } } },
            { "i9 - VImaj9 (fog)", m, { { 0, m, N9, 16 }, { 8, M, N9, 16 } } },
            { "IVmaj7 - Imaj7 - vi9 (drift)", M, { { 5, M, S7, 16 }, { 0, M, S7, 16 }, { 9, m, N9, 16 } } },
            { "Imaj9 - iii9 (shimmer)", M, { { 0, M, N9, 16 }, { 4, m, N9, 16 } } },
            { "Imaj7 - II - iii7 (Lydian)", M, { { 0, M, S7, 8 }, { 2, M, A9, 8 }, { 4, m, S7, 16 } } } } },
        { "Gospel", "Church chords: plagal amens, walking ii-Vs, rich ninths",
          { { "I - IVmaj9 (amen)", M, { { 0, M, N9, 8 }, { 5, M, N9, 8 } } },
            { "I - iii7 - vi9 - ii9 - V9", M, { { 0, M, X, 4 }, { 4, m, S7, 4 }, { 9, m, N9, 4 }, { 2, m, N9, 4 }, { 7, M, N9, 4 } } },
            { "IV - V - iii - vi", M, { { 5, M, N9, 4 }, { 7, M, X, 4 }, { 4, m, S7, 4 }, { 9, m, N9, 4 } } },
            { "vi9 - ii9 - V9 - I", M, { { 9, m, N9, 4 }, { 2, m, N9, 4 }, { 7, M, N9, 4 }, { 0, M, X, 4 } } } } },
        { "R&B", "90s slow jams: major ninths, the iii and the vi, a little blue",
          { { "Imaj9 - iii7 - vi9 - V", M, { { 0, M, N9, 4 }, { 4, m, S7, 4 }, { 9, m, N9, 4 }, { 7, M, X, 4 } } },
            { "ii9 - V9 - Imaj9 - IVmaj9", M, { { 2, m, N9, 4 }, { 7, M, N9, 4 }, { 0, M, N9, 4 }, { 5, M, N9, 4 } } },
            { "i9 - iv9 - VImaj9 - VII", m, { { 0, m, N9, 4 }, { 5, m, N9, 4 }, { 8, M, N9, 4 }, { 10, M, A9, 4 } } },
            { "IVmaj9 - iii7 (late night)", M, { { 5, M, N9, 8 }, { 4, m, S7, 8 } } } } },
        { "Afro", "Afrobeats and amapiano: bright loops, minor-seventh vamps",
          { { "vi - IV - I - V (afro-pop)", M, { { 9, m, A9, 4 }, { 5, M, A9, 4 }, { 0, M, A9, 4 }, { 7, M, A9, 4 } } },
            { "IV - V - vi", M, { { 5, M, A9, 4 }, { 7, M, A9, 4 }, { 9, m, A9, 8 } } },
            { "i7 - iv7 - VImaj7 - v7 (amapiano)", m, { { 0, m, S7, 4 }, { 5, m, S7, 4 }, { 8, M, S7, 4 }, { 7, m, S7, 4 } } },
            { "ii9 - Imaj9 (log drum vamp)", M, { { 2, m, N9, 8 }, { 0, M, N9, 8 } } } } },
        { "Synthwave", "Eighties minor: big triads, the VI and the VII lifting",
          { { "i - VI - VII", m, { { 0, m, A9, 8 }, { 8, M, A9, 4 }, { 10, M, A9, 4 } } },
            { "VI - VII - i", m, { { 8, M, T, 4 }, { 10, M, T, 4 }, { 0, m, T, 8 } } },
            { "i - iv - VI - VII", m, { { 0, m, T, 4 }, { 5, m, T, 4 }, { 8, M, T, 4 }, { 10, M, T, 4 } } },
            { "vi - IV - I - V (drive)", M, { { 9, m, T, 4 }, { 5, M, T, 4 }, { 0, M, T, 4 }, { 7, M, T, 4 } } } } },
        { "Cinematic", "Film harmony: modal colour, slow and wide",
          { { "I - II - IV - I (Lydian hero)", M, { { 0, M, T, 4 }, { 2, M, T, 4 }, { 5, M, T, 4 }, { 0, M, T, 4 } } },
            { "i - IV (Dorian hope)", m, { { 0, m, T, 8 }, { 5, M, T, 8 } } },
            { "VI - III - VII - i (epic)", m, { { 8, M, T, 4 }, { 3, M, T, 4 }, { 10, M, T, 4 }, { 0, m, T, 4 } } },
            { "i - bII (dread)", m, { { 0, m, A9, 8 }, { 1, M, T, 8 } } },
            { "i - bV (the tritone)", m, { { 0, m, T, 8 }, { 6, M, T, 8 } } } } },
        { "Bossa", "Bossa nova: sevenths moving by step, the II7 borrowed",
          { { "Imaj7 - II7 - ii7 - V", M, { { 0, M, S7, 8 }, { 2, M, S7, 8 }, { 2, m, S7, 4 }, { 7, M, N9, 4 } } },
            { "ii9 - V - Imaj9 - vi9", M, { { 2, m, N9, 4 }, { 7, M, N9, 4 }, { 0, M, N9, 4 }, { 9, m, N9, 4 } } },
            { "i7 - iv7 - VII - IIImaj7", m, { { 0, m, S7, 4 }, { 5, m, S7, 4 }, { 10, M, S7, 4 }, { 3, M, S7, 4 } } } } },
        { "Dream pop", "Hazy and bright: added ninths, long chords, nothing resolved",
          { { "Imaj7 - vi - IV - V", M, { { 0, M, S7, 4 }, { 9, m, A9, 4 }, { 5, M, A9, 4 }, { 7, M, A9, 4 } } },
            { "IV - I - V - vi", M, { { 5, M, A9, 4 }, { 0, M, A9, 4 }, { 7, M, A9, 4 }, { 9, m, A9, 4 } } },
            { "Imaj9 - IVmaj9 (shoegaze)", M, { { 0, M, N9, 16 }, { 5, M, N9, 16 } } } } },
        { "Dub", "Reggae and dub: two chords, plenty of space",
          { { "i - VII (one drop)", m, { { 0, m, T, 8 }, { 10, M, T, 8 } } },
            { "I - IV (skank)", M, { { 0, M, T, 8 }, { 5, M, T, 8 } } },
            { "i - iv", m, { { 0, m, T, 8 }, { 5, m, T, 8 } } },
            { "I - V - vi - IV (roots)", M, { { 0, M, T, 4 }, { 7, M, T, 4 }, { 9, m, T, 4 }, { 5, M, T, 4 } } } } },
        { "Boom bap", "Dusty loops: a sample's two or four jazzy chords, round and round",
          { { "i9 - iv9 (sample flip)", m, { { 0, m, N9, 8 }, { 5, m, N9, 8 } } },
            { "ii7 - V7", M, { { 2, m, S7, 8 }, { 7, M, S7, 8 } } },
            { "Imaj7 - vi7 (dusty)", M, { { 0, M, S7, 8 }, { 9, m, S7, 8 } } },
            { "i7 - VImaj7", m, { { 0, m, S7, 8 }, { 8, M, S7, 8 } } } } },
    };
}

int degreeOf(const ChordParams& p, int column) { return floorMod(Chords::rootPitchClass(p, column) - p.key, 12); }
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
    return cellCode(best, std::clamp(chord.row, 0, kHarmonyRows - 1));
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
    const bool fromMinor = Chords::isMinorChord(p, from.column);
    for (const auto& progression : styles[static_cast<size_t>(styleIndex)].progressions)
    {
        if (progression.minorKey != p.minor)
            continue;
        const auto& chords = progression.chords;
        for (size_t i = 0; i < chords.size(); ++i)
        {
            if (chords[i].degree != fromDegree || chords[i].minor != fromMinor)
                continue;
            const StyleChord& next = chords[(i + 1) % chords.size()];
            for (int column = -kHalf; column <= kHalf; ++column)
                if (degreeOf(p, column) == next.degree && Chords::isMinorChord(p, column) == next.minor)
                    for (int row = 0; row < kHarmonyRows; ++row)
                        weight[static_cast<size_t>(cellCode(column, row))] += row == next.row ? 1.0f : 0.35f;
        }
    }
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
