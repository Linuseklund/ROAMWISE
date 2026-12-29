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

// Values are in real units; choices are given by index (patterns count from 0).
// Volumes are set so every preset lands within a few dB of the others.
inline const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets {
        { "Vinga", "minor stab, long echo", {} },

        { "Kullen", "deep and dark", {
            { "pattern", 7 }, { "chord", 1 }, { "octave", -1 }, { "decay", 2.2f }, { "waveB", 0 }, { "mixAB", 0.5f }, { "detune", 0.35f },
            { "cutoff", 360 }, { "reso", 0.35f }, { "fltEnv", 0.42f }, { "drive", 0.45f }, { "distMix", 0.6f },
            { "dlFb", 0.68f }, { "dlTone", 1700 }, { "rvDecay", 6.5f }, { "rvMix", 0.38f }, { "lowCut", 35 }, { "dust", 0.25f }, { "volume", -7.3f } } },

        { "Nidingen", "organ on the offbeat", {
            { "pattern", 12 }, { "chord", 5 }, { "gate", 0.7f }, { "decay", 0.6f }, { "waveA", 6 }, { "waveB", 4 }, { "tuneB", 12 }, { "mixAB", 0.25f },
            { "cutoff", 2600 }, { "reso", 0.12f }, { "fltEnv", 0.25f }, { "distType", 1 }, { "drive", 0.55f }, { "dlFb", 0.6f }, { "dlMix", 0.42f }, { "rvMix", 0.18f }, { "lowCut", 110 }, { "volume", -3.5f } } },

        { "Pater Noster", "long tail, few notes", {
            { "pattern", 8 }, { "chord", 2 }, { "open", 1 }, { "decay", 4.5f }, { "attack", 0.012f }, { "mixAB", 0.4f }, { "detune", 0.45f },
            { "cutoff", 900 }, { "fltEnv", 0.35f }, { "lfoDepth", 0.3f }, { "lfoRate", 0.07f }, { "phMix", 0.35f },
            { "dlTime", 9 }, { "rvSize", 0.95f }, { "rvDecay", 11 }, { "rvMix", 0.5f }, { "lowCut", 90 }, { "volume", -7.6f } } },

        { "Landsort", "driving, resonant", {
            { "pattern", 45 }, { "decay", 0.5f }, { "accent", 0.8f }, { "waveB", 2 }, { "mixAB", 0.35f },
            { "cutoff", 480 }, { "reso", 0.66f }, { "fltEnv", 0.62f }, { "lfoRate", 0.05f }, { "lfoDepth", 0.4f }, { "drive", 0.5f }, { "distMix", 0.7f },
            { "dlMix", 0.25f }, { "rvMix", 0.15f }, { "lowCut", 90 }, { "volume", -3.6f } } },

        { "Utklippan", "bell through tape", {
            { "pattern", 32 }, { "chord", 3 }, { "octave", 1 }, { "decay", 1.6f }, { "waveA", 4 }, { "waveB", 4 }, { "tuneB", 19 }, { "mixAB", 0 }, { "fm", 0.52f }, { "detune", 0.2f },
            { "cutoff", 5200 }, { "reso", 0.05f }, { "fltEnv", 0.2f }, { "drive", 0.2f }, { "distMix", 0.3f }, { "dlWow", 0.55f }, { "dlFb", 0.66f }, { "dlTone", 4500 }, { "dlMix", 0.42f }, { "rvMix", 0.35f }, { "lowCut", 120 }, { "volume", -9.1f } } },

        { "Hanö", "slow filter tide", {
            { "pattern", 24 }, { "chord", 1 }, { "decay", 1.4f }, { "waveB", 0 }, { "mixAB", 0.5f }, { "tuneB", 12 }, { "cutoff", 760 }, { "reso", 0.45f },
            { "fltEnv", 0.25f }, { "lfoRate", 0.04f }, { "lfoDepth", 0.7f }, { "phMix", 0.3f }, { "lowCut", 80 }, { "volume", -6.1f } } },

        { "Falsterbo", "warm house chord", {
            { "pattern", 28 }, { "chord", 12 }, { "inversion", 1 }, { "gate", 0.85f }, { "swing", 0.25f }, { "decay", 0.7f }, { "waveB", 3 }, { "mixAB", 0.4f },
            { "cutoff", 1700 }, { "reso", 0.15f }, { "fltEnv", 0.4f }, { "distType", 1 }, { "drive", 0.5f }, { "distMix", 0.6f }, { "phMix", 0.1f }, { "dlMix", 0.22f }, { "rvDecay", 1.8f }, { "rvMix", 0.2f }, { "lowCut", 120 }, { "volume", -4.7f } } },

        { "Skagerrak", "echo on the edge", {
            { "pattern", 0 }, { "decay", 0.8f }, { "cutoff", 1300 }, { "reso", 0.4f }, { "drive", 0.4f }, { "distMix", 0.6f },
            { "dlFb", 0.96f }, { "dlTone", 2300 }, { "dlWow", 0.5f }, { "dlPing", 0.8f }, { "dlMix", 0.5f }, { "rvMix", 0.3f }, { "lowCut", 110 }, { "volume", -0.7f } } },

        { "Dogger", "broken and gritty", {
            { "pattern", 54 }, { "chord", 7 }, { "decay", 0.55f }, { "waveA", 2 }, { "waveB", 1 }, { "tuneB", -12 }, { "mixAB", 0.35f }, { "pw", 0.16f },
            { "cutoff", 1500 }, { "reso", 0.38f }, { "distType", 3 }, { "drive", 0.62f }, { "distTone", 6500 }, { "distMix", 0.6f }, { "dlTime", 2 }, { "dlFb", 0.5f }, { "rvMix", 0.2f }, { "lowCut", 70 }, { "dust", 0.45f }, { "volume", -3.6f } } },

        { "Fladen", "thin, far-off radio", {
            { "pattern", 25 }, { "chord", 3 }, { "decay", 1.1f }, { "fltMode", 1 }, { "cutoff", 1250 }, { "reso", 0.45f }, { "fltEnv", 0.12f }, { "lfoDepth", 0.25f },
            { "drive", 0.55f }, { "distMix", 0.6f }, { "dlWow", 0.8f }, { "dlFb", 0.7f }, { "dlTone", 3400 }, { "rvMix", 0.35f }, { "lowCut", 250 }, { "dust", 0.55f }, { "volume", -1.6f } } },

        { "Understen", "sub under everything", {
            { "pattern", 24 }, { "octave", -1 }, { "decay", 0.9f }, { "sub", 0.75f }, { "mixAB", 0.2f }, { "cutoff", 520 }, { "reso", 0.2f },
            { "drive", 0.35f }, { "distMix", 0.5f }, { "dlMix", 0.22f }, { "dlTone", 2200 }, { "rvMix", 0.14f }, { "lowCut", 25 }, { "volume", -6.4f } } },

        { "Morups Tånge", "rubbing ninth, phased", {
            { "pattern", 33 }, { "chord", 6 }, { "decay", 1.7f }, { "waveB", 5 }, { "mixAB", 0.55f }, { "detune", 0.4f }, { "cutoff", 1300 }, { "reso", 0.3f }, { "distTone", 11000 },
            { "phRate", 0.09f }, { "phDepth", 0.85f }, { "phFb", 0.7f }, { "phMix", 0.6f }, { "dlTone", 5000 }, { "lowCut", 90 }, { "volume", -5.3f } } },

        { "Väderöarna", "wind and breath", {
            { "pattern", 9 }, { "chord", 1 }, { "attack", 0.05f }, { "decay", 2.4f }, { "waveA", 3 }, { "waveB", 7 }, { "mixAB", 0.4f }, { "cutoff", 1900 }, { "reso", 0.5f }, { "fltEnv", 0.25f },
            { "lfoRate", 0.16f }, { "lfoDepth", 0.4f }, { "distMix", 0.2f }, { "dlFb", 0.65f }, { "rvDecay", 7 }, { "rvMix", 0.5f }, { "lowCut", 100 }, { "volume", -2.9f } } },

        { "Söderarm", "wide supersaw", {
            { "pattern", 28 }, { "chord", 1 }, { "open", 1 }, { "decay", 1.0f }, { "waveA", 5 }, { "waveB", 0 }, { "tuneB", -12 }, { "mixAB", 0.25f }, { "detune", 0.5f },
            { "cutoff", 1500 }, { "reso", 0.18f }, { "fltEnv", 0.6f }, { "distTone", 14000 }, { "dlTone", 5500 }, { "dlMix", 0.3f }, { "rvSize", 0.8f }, { "rvDamp", 9000 }, { "rvMix", 0.3f }, { "lowCut", 80 }, { "width", 1.2f }, { "volume", -5.4f } } },

        { "Bjuröklubb", "cold fifths", {
            { "pattern", 26 }, { "chord", 10 }, { "octave", 1 }, { "decay", 1.3f }, { "waveA", 1 }, { "waveB", 4 }, { "tuneB", 24 }, { "mixAB", 0.2f }, { "fltMode", 2 }, { "cutoff", 420 }, { "reso", 0.3f },
            { "fltEnv", 0.1f }, { "phMix", 0.4f }, { "dlTime", 5 }, { "dlFb", 0.58f }, { "distTone", 5000 }, { "rvDecay", 8 }, { "rvMix", 0.4f }, { "lowCut", 150 }, { "volume", -7.2f } } },

        { "Almagrundet", "stacked fourths", {
            { "pattern", 29 }, { "chord", 7 }, { "inversion", 1 }, { "waveB", 2 }, { "mixAB", 0.45f }, { "pw", 0.12f }, { "cutoff", 1100 }, { "reso", 0.42f },
            { "fltEnv", 0.5f }, { "distType", 1 }, { "drive", 0.55f }, { "distTone", 10000 }, { "dlTime", 10 }, { "dlMix", 0.3f }, { "lowCut", 100 }, { "volume", -2.9f } } },

        { "Häradskär", "swung and hollow", {
            { "pattern", 55 }, { "chord", 4 }, { "swing", 0.45f }, { "decay", 0.5f }, { "accent", 0.7f }, { "waveA", 2 }, { "waveB", 3 }, { "pw", 0.4f }, { "mixAB", 0.4f },
            { "cutoff", 1400 }, { "reso", 0.33f }, { "dlTime", 5 }, { "dlMix", 0.28f }, { "rvDecay", 2.2f }, { "lowCut", 100 }, { "volume", -5.7f } } },

        { "Rödkallen", "quick and nervous", {
            { "pattern", 58 }, { "rate", 5 }, { "octave", 1 }, { "decay", 0.34f }, { "prob", 0.85f }, { "cutoff", 700 }, { "reso", 0.55f }, { "fltEnv", 0.65f },
            { "distType", 2 }, { "drive", 0.35f }, { "distMix", 0.35f }, { "distTone", 6000 }, { "dlFb", 0.7f }, { "dlMix", 0.4f }, { "lowCut", 140 }, { "volume", -2.7f } } },

        { "Svenska Högarna", "slow fog, no edges", {
            { "pattern", 4 }, { "chord", 2 }, { "octave", -1 }, { "open", 1 }, { "attack", 0.35f }, { "decay", 9 }, { "waveA", 5 }, { "waveB", 3 }, { "mixAB", 0.4f }, { "detune", 0.35f },
            { "cutoff", 700 }, { "reso", 0.2f }, { "fltEnv", 0.2f }, { "lfoRate", 0.05f }, { "lfoDepth", 0.45f }, { "phMix", 0.35f }, { "dlTime", 11 }, { "dlMix", 0.3f },
            { "rvSize", 1 }, { "rvDecay", 16 }, { "rvMix", 0.6f }, { "lowCut", 50 }, { "dust", 0.3f }, { "volume", -8.5f } } },

        { "Trubaduren", "MIDI trigger: your own rhythm", {
            { "trigger", 1 }, { "chord", 1 }, { "decay", 1.6f }, { "waveB", 0 }, { "mixAB", 0.4f }, { "cutoff", 1200 }, { "reso", 0.3f }, { "fltEnv", 0.45f },
            { "dlTime", 7 }, { "dlMix", 0.32f }, { "lowCut", 80 }, { "volume", -8.0f } } },

        { "Måseskär", "Thru: your own chords", {
            { "pattern", 50 }, { "chord", 13 }, { "decay", 1.0f }, { "waveA", 0 }, { "waveB", 3 }, { "mixAB", 0.35f }, { "cutoff", 1300 }, { "reso", 0.25f },
            { "distType", 1 }, { "dlTime", 5 }, { "dlMix", 0.3f }, { "lowCut", 80 }, { "volume", -4.7f } } },

        { "Blank chart", "everything off, start here", {
            { "pattern", 38 }, { "waveB", 0 }, { "mixAB", 0 }, { "detune", 0 }, { "cutoff", 16000 }, { "reso", 0 }, { "fltEnv", 0 }, { "lfoDepth", 0 },
            { "distMix", 0 }, { "phMix", 0 }, { "dlMix", 0 }, { "rvMix", 0 }, { "lowCut", 20 }, { "volume", -9.5f } } },
    };
    return presets;
}
} // namespace dimma
