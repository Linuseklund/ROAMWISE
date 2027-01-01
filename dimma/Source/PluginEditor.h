#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "Look.h"
#include "PluginProcessor.h"

#include <deque>
#include <optional>

namespace dimma
{
//==============================================================================
// Something that is not a knob but can still be set from the keyboard and read
// out by a screen reader. The mouse never takes the keyboard away from the
// host, so space still starts and stops the transport.
class Adjustable : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Adjustable (const juce::String& title);
    virtual juce::String valueText() const = 0;
    virtual void adjust (int direction) = 0; // arrow keys
    virtual void open() {}                   // return
    bool keyPressed (const juce::KeyPress&) override;
    void paintOverChildren (juce::Graphics&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
protected:
    void valueChanged(); // call when valueText() has something new to say
};

//==============================================================================
// Label, dial and value in one. Drag the dial, or click the value to type it;
// choices open as a menu instead.
class Knob final : public juce::Slider
{
public:
    Knob (DimmaProcessor&, const juce::String& id, const juce::String& label);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }
    void resized() override {}

    juce::Colour tint = colour::sea;

private:
    bool overValue (juce::Point<int> p) const { return p.y > getHeight() - 22; }
    void showChoices();
    void typeValue();
    void finishTyping (bool keep);
    void nudge (double proportion);

    DimmaProcessor& processor;
    juce::String caption;
    juce::RangedAudioParameter& param;
    juce::AudioParameterChoice* choices;
    bool menuPress = false, dragging = false, backToKnob = false;
    double dragPosition = 0.0;
    juce::Point<float> lastMouse;
    std::unique_ptr<ScopedDragNotification> gesture;
    std::unique_ptr<juce::TextEditor> typing;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
class TextButton final : public juce::Button
{
public:
    TextButton (const juce::String& name, const juce::String& hint) : Button (name) { setMouseClickGrabsKeyboardFocus (false); setTooltip (hint); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::Colour tint = colour::raised;
};

class ArrowButton final : public juce::Button
{
public:
    ArrowButton (const juce::String& name, bool pointsRight) : Button (name), right (pointsRight) { setMouseClickGrabsKeyboardFocus (false); setTooltip (name); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    bool right;
};

class DiceButton final : public juce::Button
{
public:
    DiceButton (const juce::String& name, const juce::String& hint) : Button (name) { setMouseClickGrabsKeyboardFocus (false); setTooltip (hint); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

// Two or more words side by side, one of them lit.
class Switch : public Adjustable
{
public:
    Switch (const juce::String& name, juce::StringArray options, const juce::String& hint);
    juce::String valueText() const override { return options[selected]; }
    void adjust (int direction) override { choose (selected + direction); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    juce::Colour tint = colour::sea;
protected:
    void show (int index);
    virtual void chosen (int index) = 0;
private:
    void choose (int index);
    juce::StringArray options;
    int selected = 0;
};

// A bool or a choice.
class Selector final : public Switch
{
public:
    Selector (DimmaProcessor&, const juce::String& id, juce::StringArray options, const juce::String& hint);
private:
    void chosen (int index) override;
    DimmaProcessor& processor;
    juce::ParameterAttachment attachment;
};

// 16 or 32 steps. Belongs to the pattern, so it is not a parameter.
class LengthSwitch final : public Switch
{
public:
    explicit LengthSwitch (DimmaProcessor&);
    void refresh();
private:
    void chosen (int index) override;
    DimmaProcessor& processor;
};

//==============================================================================
class StepGrid final : public Adjustable
{
public:
    explicit StepGrid (DimmaProcessor&);
    juce::String valueText() const override;
    void adjust (int direction) override;
    bool keyPressed (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void refresh();
private:
    juce::Rectangle<float> cell (int index) const;
    int indexAt (juce::Point<float>) const;
    DimmaProcessor& processor;
    Steps steps {};
    int playing = -1, paintLevel = 0, lastPainted = -1, cursor = 0;
};

class PatternDisplay final : public Adjustable
{
public:
    explicit PatternDisplay (DimmaProcessor&);
    juce::String valueText() const override;
    void adjust (int direction) override;
    void open() override { showPatterns(); }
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
// The spectrum on a cathode ray tube: older curves drift up and fade.
class FogDisplay final : public juce::Component
{
public:
    explicit FogDisplay (DimmaProcessor&);
    void paint (juce::Graphics&) override;
    void refresh();
    float loudness() const { return std::sqrt (smoothed); }
private:
    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder, numPoints = 72, numBanks = 9;
    using Curve = std::array<float, numPoints>;
    DimmaProcessor& processor;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> history {};
    std::array<float, fftSize * 2> work {};
    int historyPos = 0, frame = 0;
    float smoothed = 0.0f;
    Curve level {};
    std::array<Curve, numBanks> banks {};
    bool quiet = false;
};

// A needle, with some weight to it.
class Meter final : public juce::Component
{
public:
    Meter() { setInterceptsMouseClicks (false, false); setAccessible (false); }
    void paint (juce::Graphics&) override;
    void show (float loudness); // 40 times a second
private:
    float needle = 0.0f, speed = 0.0f, drawn = 0.0f;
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
class PresetDisplay final : public Adjustable
{
public:
    explicit PresetDisplay (DimmaProcessor&);
    juce::String valueText() const override { return name + (modified ? ", edited" : ""); }
    void adjust (int direction) override { processor.stepPreset (direction); }
    void open() override { showPresets(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { showPresets(); }
    void refresh();
private:
    void showPresets();
    DimmaProcessor& processor;
    juce::String name, about;
    bool modified = false;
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

// One line at the bottom that explains whatever the mouse is on.
class HintLine final : public juce::Component
{
public:
    HintLine() { setInterceptsMouseClicks (false, false); setAccessible (false); }
    void paint (juce::Graphics&) override;
    void show (const juce::String& newTitle, const juce::String& newText);
private:
    juce::String title, text;
};

class DimmaEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DimmaEditor (DimmaProcessor&);
    ~DimmaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseWidth = 1200, baseHeight = 782;
    static constexpr float smallestScale = 0.8f, largestScale = 2.0f;

private:
    struct Content final : public juce::Component
    {
        void paint (juce::Graphics&) override;
        std::vector<juce::Point<float>> arrows;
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
    void updateHint();

    DimmaProcessor& processor;
    Look look;
    Content content;

    FogDisplay fog;
    Meter meter;
    PresetDisplay preset;
    ArrowButton previousPreset { "Previous preset", false }, nextPreset { "Next preset", true };
    TextButton save { "Save", "Keep this sound as a preset file in Documents, Dimma Presets." },
               undo { "Undo", "Takes back the last thing you changed. Reaches a hundred steps back." },
               redo { "Redo", "Puts back what Undo took away." },
               panic { "Panic", "Stops all sound at once, echoes and reverb included." },
               randomiseAll { "Randomise all", "New pattern, chord, sound and effects. Leaves rate, chance, trigger, dust, low cut, width and volume alone." };

    std::deque<Section> sections;
    PatternDisplay pattern;
    StepGrid steps;
    ArrowButton previousPattern { "Previous pattern", false }, nextPattern { "Next pattern", true };
    TextButton randomPattern { "Random", "Picks one of the 64 patterns." },
               generate { "Generate", "Makes up a new pattern on the spot." };
    LengthSwitch length;
    Selector trigger, open;
    Keys keys;
    HintLine hint;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DimmaEditor)
};
} // namespace dimma
