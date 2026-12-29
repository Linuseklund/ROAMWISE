#pragma once

#include <algorithm>
#include <array>

namespace dimma
{
struct ChordType
{
    const char* name;   // shown on the knob
    const char* suffix; // shown after the root, "C" + "m7"
    int count;
    std::array<int, 6> intervals;
};

inline constexpr std::array<ChordType, 13> chordTypes {{
    { "m7",       "m7",      4, { 0, 3, 7, 10 } },
    { "m9",       "m9",      5, { 0, 3, 7, 10, 14 } },
    { "m11",      "m11",     6, { 0, 3, 7, 10, 14, 17 } },
    { "m add9",   "m(add9)", 4, { 0, 3, 7, 14 } },
    { "m6/9",     "m6/9",    5, { 0, 3, 7, 9, 14 } },
    { "Minor",    "m",       3, { 0, 3, 7 } },
    { "Rub",      "m9 rub",  5, { 0, 7, 10, 14, 15 } }, // ninth against minor third
    { "Quartal",  "quartal", 4, { 0, 5, 10, 15 } },
    { "7sus4",    "7sus4",   4, { 0, 5, 7, 10 } },
    { "sus2",     "sus2",    3, { 0, 2, 7 } },
    { "Fifths",   "5",       3, { 0, 7, 14 } },
    { "maj7",     "maj7",    4, { 0, 4, 7, 11 } },
    { "maj9",     "maj9",    5, { 0, 4, 7, 11, 14 } },
}};

inline constexpr int thruChord = (int) chordTypes.size(); // play the held notes as they are
inline constexpr int maxChordNotes = 8;

struct Chord
{
    int count = 0;
    std::array<int, maxChordNotes> notes {};

    void add (int note)
    {
        if (count < maxChordNotes)
            notes[(size_t) count++] = note;
    }

    void sort()
    {
        for (int i = 1; i < count; ++i)
            for (int j = i; j > 0 && notes[(size_t) j - 1] > notes[(size_t) j]; --j)
                std::swap (notes[(size_t) j - 1], notes[(size_t) j]);
    }

    bool operator== (const Chord& o) const
    {
        return count == o.count && std::equal (notes.begin(), notes.begin() + count, o.notes.begin());
    }
};

// Inversion lifts the lowest notes an octave, one per step.
// Open lifts every other note, which spreads a close chord over two octaves.
inline Chord buildChord (int type, int inversion, bool open, int octave, int root)
{
    Chord chord;
    const auto& def = chordTypes[(size_t) std::clamp (type, 0, (int) chordTypes.size() - 1)];

    for (int i = 0; i < def.count; ++i)
        chord.add (root + def.intervals[(size_t) i] + octave * 12);

    for (int i = 0; i < std::min (inversion, def.count - 1); ++i)
    {
        chord.notes[0] += 12;
        chord.sort();
    }

    if (open)
    {
        for (int i = 1; i < chord.count; i += 2)
            chord.notes[(size_t) i] += 12;
        chord.sort();
    }

    return chord;
}
} // namespace dimma
