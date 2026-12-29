#pragma once

#include <vector>

namespace dimma
{
struct PresetValue { const char* id; float value; };

struct Preset
{
    const char* name;  // lighthouses and sea areas from the Swedish shipping forecast
    const char* about;
    std::vector<PresetValue> values; // anything not listed is at its default
};

// Values are in real units; choices are given by index.
inline const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets {
        { "Vinga", "classic minor stab", {} },

        { "Kullen", "deep and dark", {
            { "pattern", 7 }, { "chord", 1 }, { "octave", -1 }, { "decay", 2.2f }, { "waveB", 0 }, { "tuneB", 0 }, { "mixAB", 0.5f },
            { "detune", 0.35f }, { "cutoff", 310 }, { "reso", 0.35f }, { "fltEnv", 0.38f }, { "drive", 0.45f }, { "distMix", 0.6f },
            { "dlFb", 0.68f }, { "dlTone", 1500 }, { "rvDecay", 6.5f }, { "rvMix", 0.38f }, { "dust", 0.25f }, { "volume", -4.5f } } },

        { "Nidingen", "organ on the offbeat", {
            { "pattern", 12 }, { "chord", 5 }, { "gate", 0.7f }, { "decay", 0.6f }, { "waveA", 6 }, { "waveB", 4 }, { "tuneB", 12 }, { "mixAB", 0.25f },
            { "cutoff", 1500 }, { "reso", 0.12f }, { "fltEnv", 0.22f }, { "distType", 1 }, { "drive", 0.4f }, { "dlFb", 0.6f }, { "dlMix", 0.42f }, { "rvMix", 0.18f }, { "volume", -1.5f } } },

        { "Pater Noster", "long tail, few notes", {
            { "pattern", 8 }, { "chord", 2 }, { "open", 1 }, { "decay", 4.5f }, { "attack", 0.012f }, { "mixAB", 0.4f }, { "detune", 0.45f },
            { "cutoff", 620 }, { "fltEnv", 0.3f }, { "lfoDepth", 0.3f }, { "lfoRate", 0.07f }, { "phMix", 0.35f },
            { "dlTime", 9 }, { "dlFb", 0.62f }, { "rvSize", 0.95f }, { "rvDecay", 11 }, { "rvMix", 0.5f }, { "volume", -5.5f } } },

        { "Landsort", "driving, resonant", {
            { "pattern", 45 }, { "chord", 0 }, { "decay", 0.35f }, { "accent", 0.8f }, { "waveB", 2 }, { "mixAB", 0.35f },
            { "cutoff", 420 }, { "reso", 0.68f }, { "fltEnv", 0.55f }, { "lfoRate", 0.05f }, { "lfoDepth", 0.4f }, { "drive", 0.5f }, { "distMix", 0.7f },
            { "dlMix", 0.25f }, { "rvMix", 0.15f }, { "volume", -1.5f } } },

        { "Utklippan", "bell through tape", {
            { "pattern", 32 }, { "chord", 3 }, { "octave", 1 }, { "decay", 1.6f }, { "waveA", 4 }, { "waveB", 4 }, { "tuneB", 19 }, { "mixAB", 0 }, { "fm", 0.52f }, { "detune", 0.2f },
            { "cutoff", 3200 }, { "reso", 0.05f }, { "fltEnv", 0.2f }, { "drive", 0.2f }, { "distMix", 0.3f }, { "dlWow", 0.55f }, { "dlFb", 0.66f }, { "dlMix", 0.42f }, { "rvMix", 0.35f }, { "volume", -5 } } },

        { "Hanö", "slow filter tide", {
            { "pattern", 24 }, { "chord", 1 }, { "decay", 1.4f }, { "waveB", 0 }, { "mixAB", 0.5f }, { "tuneB", 12 }, { "cutoff", 560 }, { "reso", 0.45f },
            { "fltEnv", 0.2f }, { "lfoRate", 0.04f }, { "lfoDepth", 0.7f }, { "phMix", 0.3f }, { "dlFb", 0.6f } } },

        { "Falsterbo", "warm house chord", {
            { "pattern", 28 }, { "chord", 12 }, { "inversion", 1 }, { "gate", 0.85f }, { "swing", 0.25f }, { "decay", 0.7f }, { "waveB", 3 }, { "mixAB", 0.4f },
            { "cutoff", 1100 }, { "reso", 0.15f }, { "fltEnv", 0.35f }, { "distType", 1 }, { "drive", 0.5f }, { "distMix", 0.6f }, { "phMix", 0.1f }, { "dlMix", 0.22f }, { "rvDecay", 1.8f }, { "rvMix", 0.2f }, { "volume", -5 } } },

        { "Skagerrak", "echo on the edge", {
            { "pattern", 0 }, { "chord", 0 }, { "decay", 0.8f }, { "cutoff", 950 }, { "reso", 0.4f }, { "drive", 0.4f }, { "distMix", 0.5f },
            { "dlFb", 0.98f }, { "dlTone", 1700 }, { "dlWow", 0.5f }, { "dlPing", 0.8f }, { "dlMix", 0.5f }, { "rvMix", 0.3f }, { "volume", -2 } } },

        { "Dogger", "broken and gritty", {
            { "pattern", 54 }, { "chord", 7 }, { "decay", 0.55f }, { "waveA", 2 }, { "waveB", 1 }, { "tuneB", -12 }, { "mixAB", 0.35f }, { "pw", 0.16f },
            { "cutoff", 1300 }, { "reso", 0.38f }, { "distType", 3 }, { "drive", 0.62f }, { "distTone", 4200 }, { "distMix", 0.55f }, { "dlTime", 2 }, { "dlFb", 0.5f }, { "rvMix", 0.2f }, { "dust", 0.45f }, { "volume", 1 } } },

        { "Fladen", "thin, far-off radio", {
            { "pattern", 25 }, { "chord", 3 }, { "decay", 1.1f }, { "fltMode", 1 }, { "cutoff", 1250 }, { "reso", 0.5f }, { "fltEnv", 0.12f }, { "lfoDepth", 0.25f },
            { "drive", 0.55f }, { "distMix", 0.6f }, { "dlWow", 0.8f }, { "dlFb", 0.7f }, { "dlTone", 3400 }, { "rvMix", 0.35f }, { "dust", 0.55f }, { "volume", 0 } } },

        { "Understen", "sub under everything", {
            { "pattern", 1 }, { "chord", 0 }, { "octave", -1 }, { "decay", 0.9f }, { "sub", 0.75f }, { "mixAB", 0.2f }, { "cutoff", 380 }, { "reso", 0.2f },
            { "drive", 0.35f }, { "distMix", 0.5f }, { "dlMix", 0.25f }, { "dlTone", 1800 }, { "rvMix", 0.15f }, { "volume", -7 } } },

        { "Morups Tånge", "rubbing ninth, phased", {
            { "pattern", 33 }, { "chord", 6 }, { "decay", 1.7f }, { "waveB", 5 }, { "mixAB", 0.55f }, { "detune", 0.4f }, { "cutoff", 800 }, { "reso", 0.3f },
            { "phRate", 0.09f }, { "phDepth", 0.85f }, { "phFb", 0.7f }, { "phMix", 0.6f }, { "dlFb", 0.62f } } },

        { "Väderöarna", "wind and breath", {
            { "pattern", 9 }, { "chord", 1 }, { "attack", 0.05f }, { "decay", 2.4f }, { "waveA", 3 }, { "waveB", 7 }, { "mixAB", 0.35f }, { "cutoff", 1100 }, { "reso", 0.5f }, { "fltEnv", 0.25f },
            { "lfoRate", 0.16f }, { "lfoDepth", 0.4f }, { "distMix", 0.2f }, { "dlFb", 0.65f }, { "rvDecay", 7 }, { "rvMix", 0.5f }, { "volume", -1.5f } } },

        { "Söderarm", "wide supersaw", {
            { "pattern", 28 }, { "chord", 1 }, { "open", 1 }, { "decay", 1.0f }, { "waveA", 5 }, { "waveB", 0 }, { "tuneB", -12 }, { "mixAB", 0.25f }, { "detune", 0.5f },
            { "cutoff", 900 }, { "reso", 0.18f }, { "fltEnv", 0.5f }, { "dlMix", 0.3f }, { "rvSize", 0.8f }, { "rvMix", 0.3f } } },

        { "Bjuröklubb", "cold fifths", {
            { "pattern", 26 }, { "chord", 10 }, { "octave", 1 }, { "decay", 1.3f }, { "waveA", 1 }, { "waveB", 4 }, { "tuneB", 24 }, { "mixAB", 0.2f }, { "fltMode", 2 }, { "cutoff", 420 }, { "reso", 0.3f },
            { "fltEnv", 0.1f }, { "phMix", 0.4f }, { "dlTime", 5 }, { "dlFb", 0.58f }, { "distTone", 5000 }, { "rvDecay", 8 }, { "rvMix", 0.4f }, { "volume", 0.5f } } },

        { "Almagrundet", "stacked fourths", {
            { "pattern", 29 }, { "chord", 7 }, { "inversion", 1 }, { "decay", 0.9f }, { "waveB", 2 }, { "mixAB", 0.45f }, { "pw", 0.12f }, { "cutoff", 750 }, { "reso", 0.42f },
            { "fltEnv", 0.45f }, { "distType", 1 }, { "drive", 0.55f }, { "distMix", 0.5f }, { "dlTime", 10 }, { "dlMix", 0.3f } } },

        { "Häradskär", "swung and hollow", {
            { "pattern", 55 }, { "chord", 4 }, { "swing", 0.45f }, { "decay", 0.5f }, { "accent", 0.7f }, { "waveA", 2 }, { "waveB", 3 }, { "pw", 0.4f }, { "mixAB", 0.4f },
            { "cutoff", 1000 }, { "reso", 0.33f }, { "dlTime", 5 }, { "dlMix", 0.28f }, { "rvDecay", 2.2f }, { "volume", -0.5f } } },

        { "Rödkallen", "quick and nervous", {
            { "pattern", 58 }, { "rate", 5 }, { "chord", 0 }, { "octave", 1 }, { "decay", 0.22f }, { "prob", 0.85f }, { "cutoff", 600 }, { "reso", 0.55f }, { "fltEnv", 0.6f },
            { "distType", 2 }, { "drive", 0.35f }, { "distMix", 0.35f }, { "distTone", 3500 }, { "dlTime", 7 }, { "dlFb", 0.7f }, { "dlMix", 0.4f }, { "rvMix", 0.22f }, { "volume", -1 } } },

        { "Svenska Högarna", "slow fog, no edges", {
            { "pattern", 4 }, { "chord", 2 }, { "octave", -1 }, { "open", 1 }, { "attack", 0.35f }, { "decay", 9 }, { "waveA", 5 }, { "waveB", 3 }, { "mixAB", 0.4f }, { "detune", 0.35f },
            { "cutoff", 520 }, { "reso", 0.2f }, { "fltEnv", 0.15f }, { "lfoRate", 0.05f }, { "lfoDepth", 0.45f }, { "phMix", 0.35f }, { "dlTime", 11 }, { "dlFb", 0.6f }, { "dlMix", 0.3f },
            { "rvSize", 1 }, { "rvDecay", 16 }, { "rvMix", 0.6f }, { "dust", 0.3f }, { "volume", -6 } } },

        { "Blank chart", "everything off, start here", {
            { "pattern", 38 }, { "waveB", 0 }, { "mixAB", 0 }, { "detune", 0 }, { "cutoff", 16000 }, { "reso", 0 }, { "fltEnv", 0 }, { "lfoDepth", 0 },
            { "distMix", 0 }, { "phMix", 0 }, { "dlMix", 0 }, { "rvMix", 0 }, { "volume", -6 } } },
    };
    return presets;
}
} // namespace dimma
