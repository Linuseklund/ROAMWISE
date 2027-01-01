#include "Params.h"

namespace dimma
{
namespace
{
using juce::String;
using juce::StringArray;
using FloatAttributes = juce::AudioParameterFloatAttributes;
using IntAttributes   = juce::AudioParameterIntAttributes;

juce::ParameterID id (const char* name) { return { name, 1 }; }

juce::NormalisableRange<float> skewed (float lo, float hi, float centre)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (centre);
    return r;
}

// Equal steps on the knob are equal ratios in the value, the way pitch and time are heard.
juce::NormalisableRange<float> logarithmic (float lo, float hi)
{
    return { lo, hi,
             [] (float a, float b, float v) { return a * std::pow (b / a, v); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             [] (float a, float b, float v) { return juce::jlimit (a, b, v); } };
}

// Accepts what the display shows ("1.8k", "350 ms", "2.10 s") as well as bare numbers.
float number (const String& text) { return text.retainCharacters ("-.0123456789").getFloatValue(); }

auto percent (const char* name, const char* label, float def, float max = 1.0f)
{
    return std::make_unique<juce::AudioParameterFloat> (id (name), label, juce::NormalisableRange<float> (0.0f, max), def,
        FloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + "%"; })
            .withValueFromStringFunction ([] (const String& t) { return number (t) * 0.01f; }));
}

auto frequency (const char* name, const char* label, float lo, float hi, float def)
{
    return std::make_unique<juce::AudioParameterFloat> (id (name), label, logarithmic (lo, hi), def,
        FloatAttributes()
            .withStringFromValueFunction ([] (float v, int) {
                return v < 1000.0f ? String (juce::roundToInt (v)) + " Hz" : String (v / 1000.0f, v < 10000.0f ? 2 : 1) + " kHz"; })
            .withValueFromStringFunction ([] (const String& t) { return number (t) * (t.containsIgnoreCase ("k") ? 1000.0f : 1.0f); }));
}

auto slowRate (const char* name, const char* label, float hi, float def)
{
    return std::make_unique<juce::AudioParameterFloat> (id (name), label, logarithmic (0.01f, hi), def,
        FloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return String (v, v < 0.1f ? 3 : 2) + " Hz"; })
            .withValueFromStringFunction (number));
}

auto duration (const char* name, const char* label, float lo, float hi, float def)
{
    return std::make_unique<juce::AudioParameterFloat> (id (name), label, logarithmic (lo, hi), def,
        FloatAttributes()
            .withStringFromValueFunction ([] (float v, int) {
                if (v < 0.01f) return String (v * 1000.0f, 1) + " ms";
                if (v < 1.0f)  return String (juce::roundToInt (v * 1000.0f)) + " ms";
                return String (v, 2) + " s"; })
            .withValueFromStringFunction ([] (const String& t) { return number (t) * (t.containsIgnoreCase ("ms") ? 0.001f : 1.0f); }));
}

auto choice (const char* name, const char* label, const StringArray& items, int def)
{
    return std::make_unique<juce::AudioParameterChoice> (id (name), label, items, def);
}

template <typename Items>
StringArray names (const Items& items)
{
    StringArray s;
    for (auto& i : items)
        s.add (String::fromUTF8 (i.name));
    return s;
}
} // namespace

APVTS::ParameterLayout createParameterLayout()
{
    APVTS::ParameterLayout layout;
    auto group = [&layout] (const char* gid, const char* name, auto... params)
    {
        layout.add (std::make_unique<juce::AudioProcessorParameterGroup> (gid, name, "|", std::move (params)...));
    };

    StringArray patternNames = names (patterns);
    patternNames.add ("Your own");
    StringArray chordNames = names (chordTypes);
    chordNames.add ("Thru");
    const StringArray waves { "Saw", "Square", "Pulse", "Triangle", "Sine", "Supersaw", "Organ", "Noise" };

    group ("rhythm", "Rhythm",
        choice  ("pattern", "Pattern", patternNames, 50),
        choice  ("trigger", "Trigger", { "Pattern", "MIDI" }, 0),
        choice  ("rate", "Rhythm rate", names (stepRates), 3),
        percent ("swing", "Swing", 0.0f),
        percent ("human", "Humanize", 0.0f),
        percent ("gate", "Gate", 1.0f),
        percent ("accent", "Accent", 0.5f),
        percent ("prob", "Chance", 1.0f),
        std::make_unique<juce::AudioParameterFloat> (id ("tempo"), "Free tempo", juce::NormalisableRange<float> (60.0f, 200.0f, 0.1f), 122.0f,
            FloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " BPM"; })
                             .withValueFromStringFunction (number)));

    group ("chord", "Chord",
        choice ("chord", "Chord type", chordNames, 0),
        choice ("inversion", "Inversion", { "Root", "1st", "2nd", "3rd" }, 0),
        std::make_unique<juce::AudioParameterInt> (id ("octave"), "Octave", -2, 2, 0,
            IntAttributes().withStringFromValueFunction ([] (int v, int) { return v > 0 ? "+" + String (v) : String (v); })),
        std::make_unique<juce::AudioParameterBool> (id ("open"), "Open voicing", false),
        duration ("attack", "Attack", 0.001f, 1.0f, 0.0015f),
        duration ("decay", "Decay", 0.05f, 10.0f, 0.9f));

    group ("osc", "Oscillators",
        choice ("waveA", "A wave", waves, 0),
        choice ("waveB", "B wave", waves, 1),
        std::make_unique<juce::AudioParameterInt> (id ("tuneB"), "B tune", -24, 24, 0,
            IntAttributes().withStringFromValueFunction ([] (int v, int) { return (v > 0 ? "+" : "") + String (v) + " st"; })),
        std::make_unique<juce::AudioParameterFloat> (id ("mixAB"), "A/B mix", juce::NormalisableRange<float> (0.0f, 1.0f), 0.3f,
            FloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { const int b = juce::roundToInt (v * 100.0f);
                                                                  return String (100 - b) + "/" + String (b); })
                .withValueFromStringFunction ([] (const String& t) {
                    return (t.containsChar ('/') ? number (t.fromLastOccurrenceOf ("/", false, false)) : number (t)) * 0.01f; })),
        percent ("fm", "FM B to A", 0.0f),
        std::make_unique<juce::AudioParameterFloat> (id ("pw"), "Pulse width", juce::NormalisableRange<float> (0.05f, 0.5f), 0.25f,
            FloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + "%"; })
                .withValueFromStringFunction ([] (const String& t) { return number (t) * 0.01f; })),
        percent ("detune", "Detune", 0.3f),
        percent ("sub", "Sub", 0.0f));

    group ("filter", "Filter",
        choice    ("fltMode", "Filter mode", { "Lowpass", "Bandpass", "Highpass" }, 0),
        frequency ("cutoff", "Cutoff", 40.0f, 16000.0f, 850.0f),
        percent   ("reso", "Resonance", 0.32f),
        percent   ("fltEnv", "Filter envelope", 0.5f),
        slowRate  ("lfoRate", "Filter LFO rate", 12.0f, 0.08f),
        percent   ("lfoDepth", "Filter LFO depth", 0.2f));

    group ("dist", "Distortion",
        choice    ("distType", "Distortion type", { "Tape", "Tube", "Fuzz", "Crush" }, 0),
        percent   ("drive", "Drive", 0.35f),
        frequency ("distTone", "Distortion tone", 400.0f, 16000.0f, 8000.0f),
        percent   ("distMix", "Distortion mix", 0.5f));

    group ("phaser", "Phaser",
        slowRate ("phRate", "Phaser rate", 8.0f, 0.22f),
        percent  ("phDepth", "Phaser depth", 0.7f),
        percent  ("phFb", "Phaser feedback", 0.3f),
        percent  ("phMix", "Phaser mix", 0.25f));

    group ("delay", "Delay",
        choice    ("dlTime", "Delay time", names (delayTimes), 7),
        percent   ("dlFb", "Delay feedback", 0.62f, 1.1f),
        frequency ("dlTone", "Delay tone", 300.0f, 12000.0f, 3200.0f),
        percent   ("dlWow", "Delay wow", 0.3f),
        percent   ("dlPing", "Delay ping-pong", 0.5f),
        percent   ("dlMix", "Delay mix", 0.38f));

    group ("reverb", "Reverb",
        percent   ("rvSize", "Reverb size", 0.65f),
        duration  ("rvDecay", "Reverb decay", 0.3f, 20.0f, 3.2f),
        frequency ("rvDamp", "Reverb damping", 800.0f, 16000.0f, 6000.0f),
        percent   ("rvMix", "Reverb mix", 0.22f));

    group ("output", "Output",
        std::make_unique<juce::AudioParameterFloat> (id ("lowCut"), "Low cut", logarithmic (20.0f, 600.0f), 45.0f,
            FloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return v <= 20.5f ? String ("Off") : String (juce::roundToInt (v)) + " Hz"; })
                .withValueFromStringFunction ([] (const String& t) { return t.equalsIgnoreCase ("off") ? 20.0f : number (t); })),
        percent ("width", "Width", 1.0f, 1.5f),
        percent ("dust", "Dust", 0.0f),
        std::make_unique<juce::AudioParameterFloat> (id ("volume"), "Volume", skewed (-60.0f, 6.0f, -12.0f), -3.0f,
            FloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return v <= -59.9f ? String ("Off") : String (v, 1) + " dB"; })
                .withValueFromStringFunction ([] (const String& t) { return t.equalsIgnoreCase ("off") ? -60.0f : number (t); })));

    return layout;
}
} // namespace dimma
