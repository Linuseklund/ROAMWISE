#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "Chords.h"
#include "Dsp.h"
#include "Patterns.h"

#include <atomic>

namespace dimma
{
// Everything the engine needs to know, in the units it works in.
struct EngineParams
{
    Steps steps {};
    double stepBeats = 0.25;
    float swing = 0, human = 0, gate = 1, accent = 0.5f, probability = 1;
    bool  midiTrigger = false;

    int   chordType = 0, inversion = 0, octave = 0;
    bool  open = false;
    float attack = 0.002f, decay = 1.0f; // seconds

    int   waveA = 0, waveB = 1, tuneB = 0;
    float mixAB = 0, fm = 0, pulseWidth = 0.3f, detune = 0, sub = 0;

    int   filterMode = 0;
    float cutoff = 1000, resonance = 0, filterEnv = 0, lfoRate = 0.2f, lfoDepth = 0;

    int   distType = 0;
    float drive = 0, distTone = 6000, distMix = 0;

    float phaserRate = 0.2f, phaserDepth = 0.5f, phaserFeedback = 0, phaserMix = 0;

    float delayBeats = 0.75f, delayFeedback = 0.5f, delayTone = 2500, delayWow = 0, delayPing = 0, delayMix = 0;

    float reverbSize = 1, reverbDecay = 3, reverbDamp = 5000, reverbMix = 0;

    float lowCut = 20, width = 1, dust = 0, volume = 1;
};

struct Transport
{
    bool   playing = false; // the host is rolling and told us where it is
    double ppq = 0.0, bpm = 120.0;
};

class Engine
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void process (const EngineParams&, const Transport&, const juce::MidiBuffer&, float* left, float* right, int numSamples);

    // Bypassed: fades out, then keeps an ear on the keys so none get stuck.
    void processBypassed (const EngineParams&, const Transport&, const juce::MidiBuffer&, float* left, float* right, int numSamples);

    // Stops echoes, reverb and voices. Safe to call from any thread.
    void silence() { silenceRequested = true; }

    int latencySamples() const { return latency; }

    // Highest level since the last reset, before the output limiter.
    float peakBeforeLimiter() const { return limiterInput; }

    // Read by the editor.
    std::atomic<int>      displayStep { -1 };
    std::atomic<int>      displayRoot { -1 };
    std::atomic<uint64_t> displayNotesLow { 0 }, displayNotesHigh { 0 };

private:
    static constexpr int controlInterval = 16;
    static constexpr int numHits = 16;

    struct Note
    {
        float ratioA = 0, ratioB = 0; // phase step per sample before detune and bend
        std::array<float, 2> phaseA {}, phaseB {}, lastMod {};
        std::array<float, 7> superA {}, superB {};
        float pan = 0;
        dsp::Random noise;
    };

    enum class Stage { attack, decay, release };

    // One strike of a chord, with its own envelopes and filter.
    struct Hit
    {
        bool active = false;
        Stage stage = Stage::attack;
        int  midiNote = -1;     // >= 0 when a key owns this hit (MIDI trigger)
        int  gateSamples = -1;  // < 0: ring out
        int  numNotes = 0;
        std::array<Note, maxChordNotes> notes;
        float level = 0, accent = 0, amp = 0, fenv = 0;
        float releaseCoeff = 0, cutoffG = -1;
        float subPhase = 0, subRatio = 0;
        dsp::Ladder filter[2];
        dsp::HalfBand halfBand[2][2]; // stage, side
        uint32_t age = 0;
    };

    void  handleMidi (const juce::MidiMessage&, int samplePos);
    void  noteOn (int note, int velocity, int samplePos);
    void  noteOff (int note);
    void  releaseKey (int note);
    void  cut (int samplePos);
    void  chokeAll (float seconds);
    void  strike (float level, float accent, const Chord&, int subNote, int midiNote, int gateSamples);
    void  strikeKeys();
    void  clearTails();
    void  restartMovement();
    void  strikePattern (int stepLevel);
    void  fireStep (int64_t step);
    Chord heldChord() const;
    int   lowestKey() const;
    bool  anyKeyIsNew() const;
    void  publishChord (const Chord&, int root);

    double stepStart (int64_t step) const;
    float  whim (int64_t step, int which) const;
    void   syncTo (double ppq);

    void renderVoices (int start, int count);
    void renderHit (Hit&, float* left, float* right, int count);
    void renderEffects (float* left, float* right, int count);
    void snapToTargets();

    float sr = 48000.0f;
    int   latency = 0;
    EngineParams p;

    std::array<Hit, numHits> hits;
    uint32_t ageCounter = 0;
    dsp::Random rng;
    float lfoPhase = 0, pitchBend = 1;
    int   controlCountdown = 0;
    bool  settled = false; // false until the first block after a reset
    dsp::Smoothed cutoff, volume, subLevel, mixAB, fmAmount;

    // Keys
    std::array<int, 128> velocity {};      // 0 when not sounding
    std::array<bool, 128> keyDown {};
    std::array<int64_t, 128> pressedAt {}; // in samples since reset
    int64_t now = 0;
    bool sustain = false;
    int  numHeld = 0;

    // MIDI trigger: keys that go down together make one chord
    int  groupRoot = -1, groupVelocity = 0, samplesSinceGroup = 1 << 28;
    bool groupPending = false;

    // Clock
    double blockPpq = 0, ppqPerSample = 0, expectedPpq = 0, freePpq = 0;
    double lastStepBeats = 0;
    bool   wasPlaying = false;
    bool   freeRunning = false;            // pattern started by a key, with no transport
    int64_t nextStep = 0;
    int    lastStepLevel = 0;
    int64_t lastStep = 0;
    bool   lastStepStruck = false;
    Chord  lastChord;
    int    samplesSinceStep = 1 << 28;
    int    pendingStrike = -1;             // countdown in samples

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    std::vector<float> scratch[2];
    dsp::Distortion distortion;
    dsp::Phaser     phaser;
    dsp::TapeDelay  delay;
    dsp::Reverb     reverb;
    dsp::Dust       dust;
    float dc[2] {}, dcCoeff = 0, cut1[2] {}, cut2[2] {}, limiterInput = 0, lastPeak = 0;
    float lastOut[2] {}, falling[2] {};    // eases the output to zero after a sudden stop
    int   cutAt = -1;                      // where in this block everything stops, if it does
    dsp::Smoothed lowCut, width;
    std::atomic<bool> silenceRequested { false };
    bool  bypassed = false;
};
} // namespace dimma
