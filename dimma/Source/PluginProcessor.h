#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <numeric>
#include <optional>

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
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override         { process (b, m, false); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { process (b, m, true); }
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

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

    // Everything below is for the message thread. ---------------------------------

    void setValue (const juce::String& id, float realValue, bool asGesture = true);
    float value (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }

    int   patternIndex() const;
    Steps currentSteps() const;
    void  setStep (int index, int level); // turns a factory pattern into your own
    void  setPattern (int index, bool asGesture = false);
    void  generatePattern();

    void randomise (Module);
    void randomiseAll();

    // Call before a change; doing it twice, or without changing anything, is harmless.
    // With joinPrevious, a quick run of small changes counts as one.
    void rememberForUndo (bool joinPrevious = false);
    void undo() { stepHistory (undoStack, redoStack); }
    void redo() { stepHistory (redoStack, undoStack); }
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }

    void panic(); // stops all sound, and forgets any keys the mouse is holding

    void loadFactoryPreset (int index);
    void stepPreset (int direction); // factory presets first, then your own
    bool loadPresetFile (const juce::File&);
    bool savePresetFile (const juce::File&);
    static juce::File presetFolder();
    static juce::Array<juce::File> userPresets();
    juce::String presetName() const;
    juce::String presetAbout() const;
    bool isModified() const;

    // Shared with the editor --------------------------------------------------------
    APVTS apvts;
    Engine engine;
    juce::MidiKeyboardState keyboard;
    std::atomic<float> displayBpm { 0.0f };
    std::atomic<bool>  hostHasTempo { false };
    std::atomic<int>   editorWidth { 0 };
    int readAnalyser (float* dest, int maxSamples);

private:
    struct Snapshot
    {
        Values values;
        Steps  steps {};
        juce::String name, about;
        int program = 0;
        Values cleanValues; // as they were when the preset was loaded or saved
        Steps  cleanSteps {};
        bool   dirtyFromStart = false;
        bool sameSound (const Snapshot&) const;
    };

    void process (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool bypassed);
    static EngineParams toEngine (const Values&, const Steps& userSteps);
    Values currentValues() const;
    Values defaultValues() const;
    Values presetValues (int index) const;
    Steps  userStepsNow() const;
    void   setUserSteps (const Steps&);
    void   applyValues (const Values&);
    static bool same (const Values&, const Values&);
    void   markClean();
    void   tellHost (bool programChanged = false);
    void   setPresetName (const juce::String& name, const juce::String& about);

    Snapshot takeSnapshot() const;
    void stepHistory (std::vector<Snapshot>& from, std::vector<Snapshot>& to);

    void  roll (Values&, Module);
    void  rollUntilUsable (std::initializer_list<Module>);
    float probeLevel (const Values&);

    juce::ValueTree saveState();
    Values valuesFromTree (const juce::ValueTree&) const;
    static std::optional<Steps> stepsFromText (const juce::String&);

    struct Raw
    {
       #define X(name) const std::atomic<float>* name = nullptr;
        DIMMA_PARAMETERS (X)
       #undef X
    } raw;

    std::array<std::atomic<int>, numSteps> userSteps {};
    std::atomic<int> currentProgram { 0 };

    // Hosts may load state from other threads than the one drawing the name.
    juce::CriticalSection nameLock;
    juce::String name, about;
    Values cleanValues;
    Steps  cleanSteps {};
    bool   dirtyFromStart = false;

    std::vector<Snapshot> undoStack, redoStack;
    std::atomic<bool> historyIsStale { false };
    juce::uint32 lastSmallChange = 0;
    juce::Random random;
    std::unique_ptr<Engine> probe;

    juce::AbstractFifo analyserFifo { 8192 };
    std::array<float, 8192> analyserData {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DimmaProcessor)
};
} // namespace dimma
