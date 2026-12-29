#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "Look.h"
#include "PluginProcessor.h"

#include <deque>
#include <optional>

namespace dimma
{
//==============================================================================
// Label, dial and value in one. Choices also open as a menu from the value.
class Knob final : public juce::Slider
{
public:
    Knob (DimmaProcessor&, const juce::String& id, const juce::String& label);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    bool overValue (juce::Point<int> p) const { return p.y > getHeight() - 22; }
    void showChoices();

    juce::String caption;
    juce::RangedAudioParameter& param;
    juce::AudioParameterChoice* choices;
    bool menuPress = false;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
class TextButton final : public juce::Button
{
public:
    explicit TextButton (const juce::String& name) : Button (name) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

class ArrowButton final : public juce::Button
{
public:
    ArrowButton (const juce::String& name, bool pointsRight) : Button (name), right (pointsRight) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    bool right;
};

class DiceButton final : public juce::Button
{
public:
    explicit DiceButton (const juce::String& name) : Button (name) { setTooltip (name); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

// Two or more words side by side, one of them lit. A bool or a choice.
class Selector final : public juce::Component
{
public:
    Selector (DimmaProcessor&, const juce::String& id, juce::StringArray options);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    juce::StringArray options;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

//==============================================================================
class StepGrid final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StepGrid (DimmaProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void refresh();
private:
    juce::Rectangle<float> cell (int index) const;
    int indexAt (juce::Point<float>) const;
    DimmaProcessor& processor;
    Steps steps {};
    int playing = -1, paintLevel = 0, lastPainted = -1;
};

class PatternDisplay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PatternDisplay (DimmaProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refresh();
private:
    void showPatterns();
    DimmaProcessor& processor;
    int pattern = -1;
    float bpm = 0, tempoAtPress = 0;
    bool hostTempo = false, draggingTempo = false;
};

//==============================================================================
// The spectrum, drawn as banks of fog: older curves drift up and thin out.
class FogDisplay final : public juce::Component
{
public:
    explicit FogDisplay (DimmaProcessor&);
    void paint (juce::Graphics&) override;
    void refresh();
private:
    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder, numPoints = 72, numBanks = 9;
    using Curve = std::array<float, numPoints>;
    DimmaProcessor& processor;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> history {};
    std::array<float, fftSize * 2> work {};
    int historyPos = 0, frame = 0;
    Curve level {};
    std::array<Curve, numBanks> banks {};
    bool quiet = false;
};

//==============================================================================
// Lights up the notes the synth is really playing, and can be played with the mouse.
class Keys final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Keys (DimmaProcessor&);
    ~Keys() override { release(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { press (e); }
    void mouseDrag (const juce::MouseEvent& e) override { press (e); }
    void mouseUp (const juce::MouseEvent&) override     { release(); }
    void refresh();
private:
    static constexpr int lowest = 24, highest = 96;
    juce::Rectangle<float> key (int note) const;
    static bool isBlack (int note);
    void press (const juce::MouseEvent&);
    void release();
    DimmaProcessor& processor;
    uint64_t low = 0, high = 0;
    int root = -1, pressed = -1;
};

//==============================================================================
class PresetDisplay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PresetDisplay (DimmaProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
    void step (int direction);
private:
    DimmaProcessor& processor;
    juce::String name, about;
};

//==============================================================================
class Panel final : public juce::Component
{
public:
    explicit Panel (const juce::String& title) : heading (title) { setInterceptsMouseClicks (false, true); }
    void paint (juce::Graphics&) override;
    void setNote (const juce::String&); // small text after the heading
private:
    juce::String heading, note;
};

class DimmaEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DimmaEditor (DimmaProcessor&);
    ~DimmaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseWidth = 1200, baseHeight = 762;

private:
    struct Content final : public juce::Component
    {
        void paint (juce::Graphics&) override;
    };

    struct Section
    {
        std::unique_ptr<Panel> panel;
        std::vector<std::unique_ptr<Knob>> knobs;
        std::unique_ptr<DiceButton> dice;
        int columns = 1;
    };

    void timerCallback() override;
    Section& addSection (const juce::String& title, int columns, std::optional<Module>,
                         std::initializer_list<std::pair<const char*, const char*>> knobs);
    void layOutSection (Section&, juce::Rectangle<int>);
    void layOut();
    void savePreset();
    juce::String chordText() const;

    DimmaProcessor& processor;
    Look look;
    Content content;
    juce::TooltipWindow tooltips { this, 700 };

    FogDisplay fog;
    PresetDisplay preset;
    ArrowButton previousPreset { "Previous preset", false }, nextPreset { "Next preset", true };
    TextButton save { "Save" }, undo { "Undo" }, randomiseAll { "Randomise all" };

    std::deque<Section> sections;
    PatternDisplay pattern;
    StepGrid steps;
    ArrowButton previousPattern { "Previous pattern", false }, nextPattern { "Next pattern", true };
    TextButton randomPattern { "Random" }, generate { "Generate" };
    Selector trigger, open;
    Keys keys;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DimmaEditor)
};
} // namespace dimma
