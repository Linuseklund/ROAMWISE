#pragma once

#include <string_view>

#include "Chords.h"
#include "Engine.h"
#include "Patterns.h"

// Every setting there is, shared by the plug-in and the phone app. The id
// strings are saved in projects and presets, so they must never be renamed.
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

// One line per parameter id. Used wherever all of them are handled at once.
#define DIMMA_PARAMETERS(X) \
    X (pattern) X (trigger) X (rate) X (swing) X (gate) X (accent) X (prob) X (tempo) \
    X (chord) X (inversion) X (octave) X (open) X (attack) X (decay) \
    X (waveA) X (waveB) X (tuneB) X (mixAB) X (fm) X (pw) X (detune) X (sub) \
    X (fltMode) X (cutoff) X (reso) X (fltEnv) X (lfoRate) X (lfoDepth) \
    X (distType) X (drive) X (distTone) X (distMix) \
    X (phRate) X (phDepth) X (phFb) X (phMix) \
    X (dlTime) X (dlFb) X (dlTone) X (dlWow) X (dlPing) X (dlMix) \
    X (rvSize) X (rvDecay) X (rvDamp) X (rvMix) \
    X (lowCut) X (width) X (dust) X (volume) \
    X (human) // the phone saves values by place, so new ones go last

// A complete set of values in real units.
struct Values
{
   #define X(name) float name = 0.0f;
    DIMMA_PARAMETERS (X)
   #undef X

    float* find (std::string_view id)
    {
       #define X(name) if (id == #name) return &name;
        DIMMA_PARAMETERS (X)
       #undef X
        return nullptr;
    }

    template <typename Visitor>
    void visit (Visitor&& v) const
    {
       #define X(name) v (#name, name);
        DIMMA_PARAMETERS (X)
       #undef X
    }
};

EngineParams toEngine (const Values&, const Steps& userSteps);
} // namespace dimma
