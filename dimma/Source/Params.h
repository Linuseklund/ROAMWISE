#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Chords.h"
#include "Dsp.h"
#include "Patterns.h"

// Every parameter the host can see. The id strings are saved in projects and
// presets, so they must never be renamed.
namespace dimma
{
struct Division { const char* name; double beats; };

inline constexpr std::array<Division, 6> stepRates {{
    { "1/4", 1.0 }, { "1/8", 0.5 }, { "1/8T", 1.0 / 3.0 }, { "1/16", 0.25 }, { "1/16T", 1.0 / 6.0 }, { "1/32", 0.125 },
}};

inline constexpr std::array<Division, 12> delayTimes {{
    { "1/32", 0.125 }, { "1/16T", 1.0 / 6.0 }, { "1/16", 0.25 }, { "1/8T", 1.0 / 3.0 }, { "1/16D", 0.375 }, { "1/8", 0.5 },
    { "1/4T", 2.0 / 3.0 }, { "3/16", 0.75 }, { "1/4", 1.0 }, { "5/16", 1.25 }, { "3/8", 1.5 }, { "1/2", 2.0 },
}};

enum class Module { rhythm, chord, oscillators, filter, distortion, phaser, delay, reverb };

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout createParameterLayout();
} // namespace dimma
