#pragma once

#include <array>
#include <cstddef>

namespace dimma
{
inline constexpr int numSteps = 16;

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

using Steps = std::array<int, numSteps>;

inline Steps factorySteps (int index)
{
    Steps s {};
    if (index >= 0 && index < userPattern)
        for (size_t i = 0; i < numSteps; ++i)
            s[i] = levelFromChar (patterns[(size_t) index].steps[i]);
    return s;
}
} // namespace dimma
