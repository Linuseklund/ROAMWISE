#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "Engine.h"
#include "Params.h"

namespace dimma
{
class DimmaProcessor final : public juce::AudioProcessor
{
public:
    DimmaProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Pattern -------------------------------------------------------------------
    int   patternIndex() const;
    Steps currentSteps() const;
    void  setStep (int index, int level); // turns a factory pattern into your own
    void  setPattern (int index);
    void  generatePattern();

    // Presets, randomising, undo: message thread only ----------------------------
    void randomise (Module);
    void randomiseAll();
    void rememberForUndo();
    bool canUndo() const { return ! undoStack.empty(); }
    void undo();

    void loadFactoryPreset (int index);
    bool loadPresetFile (const juce::File&);
    bool savePresetFile (const juce::File&);
    static juce::File presetFolder();
    juce::String presetName, presetAbout;

    void setValue (const juce::String& id, float realValue);
    float value (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }

    // Shared with the editor ------------------------------------------------------
    APVTS apvts;
    Engine engine;
    juce::MidiKeyboardState keyboard;
    std::atomic<float> displayBpm { 0.0f };
    std::atomic<bool>  hostHasTempo { false };
    std::atomic<int>   editorWidth { 0 };
    int readAnalyser (float* dest, int maxSamples);

private:
    EngineParams collectParams() const;
    juce::ValueTree captureState();
    void applyState (const juce::ValueTree&);
    void restoreSteps (const juce::String&);
    void randomiseModule (Module);

    struct Raw
    {
        const std::atomic<float>* get (APVTS& s, const char* id) { auto* v = s.getRawParameterValue (id); jassert (v != nullptr); return v; }
        const std::atomic<float> *pattern, *trigger, *rate, *swing, *gate, *accent, *prob, *tempo,
            *chord, *inversion, *octave, *open, *attack, *decay,
            *waveA, *waveB, *tuneB, *mixAB, *fm, *pw, *detune, *sub,
            *fltMode, *cutoff, *reso, *fltEnv, *lfoRate, *lfoDepth,
            *distType, *drive, *distTone, *distMix, *phRate, *phDepth, *phFb, *phMix,
            *dlTime, *dlFb, *dlTone, *dlWow, *dlPing, *dlMix, *rvSize, *rvDecay, *rvDamp, *rvMix, *dust, *volume;
    } raw;

    std::array<std::atomic<int>, numSteps> userSteps {};
    std::atomic<int> currentProgram { 0 };
    std::vector<juce::ValueTree> undoStack;
    juce::Random random;

    juce::AbstractFifo analyserFifo { 8192 };
    std::array<float, 8192> analyserData {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DimmaProcessor)
};
} // namespace dimma
