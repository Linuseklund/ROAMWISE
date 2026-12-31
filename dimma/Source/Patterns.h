#pragma once

#include <array>
#include <cstddef>

namespace dimma
{
inline constexpr int numSteps = 16, maxSteps = 2 * numSteps; // a factory pattern, and your own at its longest

enum StepLevel { stepOff, stepGhost, stepNormal, stepAccent };

struct Pattern
{
    const char* name;
    const char* steps; // # accent, + normal, - ghost, . rest
};

// Sorted from sparse to busy within each group.
inline constexpr std::array<Pattern, 64> patterns {{
    // Space for the echo to work in
    { "One hit",         "#..............." },
    { "Slow answer",     "#.......-..+...." },
    { "Late one",        "..........#....." },
    { "Off one",         "..#............." },
    { "Two halves",      "#.......+......." },
    { "Second thought",  "#..+............" },
    { "Pickup",          "#.............-+" },
    { "Three and rest",  "#..+..+........." },
    { "Low tide",        "#.........+....." },
    { "Answer late",     "..#........+...." },
    { "Pushed two",      "...#.......+...." },
    { "Before the bar",  "..............+#" },

    // Offbeats
    { "Offbeat",         "..#...#...#...#." },
    { "Offbeat soft",    "..+...-...+...-." },
    { "Offbeat double",  "..#-..#-..#-..#-" },
    { "Offbeat skip",    "..#...#...#....." },
    { "Offbeat push",    "..#...#...#..+#." },
    { "Offbeat late",    "...#...+...#...+" },
    { "Offbeat drag",    "..#...#....+..#." },
    { "Steppers",        "..#.+...#...+..." },
    { "Half chop",       "......#.......#." },
    { "Chop pair",       "..#+......#+...." },
    { "Chop walk",       "..#...#..+..+.#." },
    { "Offbeat ghosts",  "-.#.-.#.-.#.-.#." },

    // Threes against four
    { "Every third",     "#..+..+..+..+..." },
    { "Thirds lean",     ".#..+..+..+..+.." },
    { "Thirds, ghosts",   "#.-+.-+.-+.-+.-." },
    { "Thirds turn",     "#..+..+..+..#.+." },
    { "Three three two", "#..+..+.#..+..+." },
    { "Three two three", "#..+.+..#..+.+.." },
    { "Clave three",     "#..+..+...+.+..." },
    { "Clave two",       "..+.+...#..+..+." },
    { "Rumba",           "#..+...+..+.+..." },
    { "Bossa",           "#..+..+...+..+.." },
    { "Fives",           "#....+....+....+" },
    { "Fives late",      "..#....+....+..." },
    { "Sevens",          "#......+......+." },
    { "Sixes",           "#.....+.....+..." },

    // Straight and driving
    { "Four",            "#...+...+...+..." },
    { "Four and off",    "#...+.-.+...+.-." },
    { "Eighths",         "#.+.+.+.#.+.+.+." },
    { "Eighths fade",    "#.+.+.-.#.+.-.-." },
    { "Pump",            "-.#.-.#.-.#.-.##" },
    { "Gallop",          "#.++#.++#.++#.++" },
    { "Gallop back",     "#+.+#+.+#+.+#+.+" },
    { "Engine",          "#-+-#-+-#-+-#-+-" },
    { "Sixteenths",      "#+++#+++#+++#+++" },
    { "Rising tide",     "-.-.-+-+-+++++##" },
    { "Ebb",             "##+++++-+-+-.-.-" },
    { "Stammer",         "###...+.....++.." },

    // Broken
    { "Broken one",      "#..+......+..+.." },
    { "Broken two",      "#.....+..+....+." },
    { "Broken three",    "..#..+....#+...." },
    { "Broken four",     "#..-..+-..#..-+." },
    { "Trip wire",       "#..+.-....+.-#.." },
    { "Undertow",        "#.-...+..-.+..-." },
    { "Sidewind",        ".+.#....+..#..+." },
    { "Cross current",   "#..+..-.+..#..-+" },
    { "Loose rope",      "..#..-+....#.-.+" },
    { "Double back",     "#+....#+....+.-." },
    { "Lurch",           "#....++....+..#." },
    { "Shallow",         "-..#..-..+..-..#" },
    { "Crosswinds",      "+.-#.-+.-#.-+.-#" },
    { "Whiteout",        "#-+--#-+-+#--+-#" },
}};

inline constexpr int userPattern = (int) patterns.size(); // the index after the last factory pattern

inline constexpr int levelFromChar (char c)
{
    return c == '#' ? stepAccent : c == '+' ? stepNormal : c == '-' ? stepGhost : stepOff;
}

// One round of a pattern, 16 or 32 steps. Whatever is past its end is off.
struct Steps
{
    std::array<int, maxSteps> level {};
    int length = numSteps;

    int& operator[] (int i)       { return level[(size_t) i]; }
    int  operator[] (int i) const { return level[(size_t) i]; }
    bool operator== (const Steps&) const = default;

    // Twice as long is the same rhythm played twice, ready to be changed.
    Steps withLength (int newLength) const
    {
        Steps s;
        s.length = newLength;
        for (int i = 0; i < newLength; ++i)
            s[i] = (*this)[i % length];
        return s;
    }
};

inline Steps factorySteps (int index)
{
    Steps s {};
    if (index >= 0 && index < userPattern)
        for (int i = 0; i < numSteps; ++i)
            s[i] = levelFromChar (patterns[(size_t) index].steps[i]);
    return s;
}
} // namespace dimma
