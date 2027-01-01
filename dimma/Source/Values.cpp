#include "Values.h"

namespace dimma
{
EngineParams toEngine (const Values& v, const Steps& own)
{
    const auto index = [] (float x, size_t size) { return (size_t) juce::jlimit (0, (int) size - 1, juce::roundToInt (x)); };
    const auto whole = [] (float x) { return juce::roundToInt (x); };

    EngineParams p;
    const int pattern = whole (v.pattern);
    p.steps       = pattern < userPattern ? factorySteps (pattern) : own;
    p.stepBeats   = stepRates[index (v.rate, stepRates.size())].beats;
    p.swing       = v.swing;
    p.human       = v.human;
    p.gate        = v.gate;
    p.accent      = v.accent;
    p.probability = v.prob;
    p.midiTrigger = whole (v.trigger) == 1;

    p.chordType = whole (v.chord);
    p.inversion = whole (v.inversion);
    p.octave    = whole (v.octave);
    p.open      = v.open > 0.5f;
    p.attack    = v.attack;
    p.decay     = v.decay;

    p.waveA = whole (v.waveA);
    p.waveB = whole (v.waveB);
    p.tuneB = whole (v.tuneB);
    p.mixAB = v.mixAB;
    p.fm    = v.fm;
    p.pulseWidth = v.pw;
    p.detune = v.detune;
    p.sub    = v.sub;

    p.filterMode = whole (v.fltMode);
    p.cutoff     = v.cutoff;
    p.resonance  = v.reso;
    p.filterEnv  = v.fltEnv;
    p.lfoRate    = v.lfoRate;
    p.lfoDepth   = v.lfoDepth;

    p.distType = whole (v.distType);
    p.drive    = v.drive;
    p.distTone = v.distTone;
    p.distMix  = v.distMix;

    p.phaserRate     = v.phRate;
    p.phaserDepth    = v.phDepth;
    p.phaserFeedback = v.phFb;
    p.phaserMix      = v.phMix;

    p.delayBeats    = (float) delayTimes[index (v.dlTime, delayTimes.size())].beats;
    p.delayFeedback = v.dlFb;
    p.delayTone     = v.dlTone;
    p.delayWow      = v.dlWow;
    p.delayPing     = v.dlPing;
    p.delayMix      = v.dlMix;

    constexpr float smallest = 0.6f; // any smaller and the reverb turns into a tuned box
    p.reverbSize  = smallest + (dsp::Reverb::maxSize - smallest) * v.rvSize;
    p.reverbDecay = v.rvDecay;
    p.reverbDamp  = v.rvDamp;
    p.reverbMix   = v.rvMix;

    p.lowCut = v.lowCut;
    p.width  = v.width;
    p.dust   = v.dust;
    p.volume = juce::Decibels::decibelsToGain (v.volume, -59.9f);
    return p;
}
} // namespace dimma
