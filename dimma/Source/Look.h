#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace dimma
{
// A measuring instrument from the seventies: brushed metal with engraved words,
// dark windows, Bakelite knobs and ivory keys.
namespace colour
{
inline const juce::Colour ground { 0xffc6c3b7 };   // the metal behind everything
inline const juce::Colour panel  { 0xffd6d3c7 };
inline const juce::Colour raised { 0xffece8db };   // keys
inline const juce::Colour track  { 0xff99958a };
inline const juce::Colour text   { 0xff1d1b17 };
inline const juce::Colour label  { 0xff4b483f };
inline const juce::Colour edge   { 0xff2c2a24 };
inline const juce::Colour alert  { 0xffa8370f };   // being touched, as words on the metal
inline const juce::Colour sea    { 0xff45a39c };   // how something is set
inline const juce::Colour lamp   { 0xffff8a3a };   // what is sounding or being touched right now

inline const juce::Colour well     { 0xff171612 }; // dark windows, and on them:
inline const juce::Colour glow     { 0xfff0ead9 };
inline const juce::Colour dusk     { 0xffa29c8b };
inline const juce::Colour phosphor { 0xff9fe88f };

inline const juce::Colour rhythm { 0xffe3ad35 };
juce::Colour section (size_t index);               // each panel's own, in the order they are shown
}

class Look final : public juce::LookAndFeel_V4
{
public:
    Look();
    static juce::Font medium (float size);
    static juce::Font semi (float size);
    static juce::Font plate (float size);          // names of things

    juce::Font getPopupMenuFont() override { return medium (15.0f); }
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    void drawCornerResizer (juce::Graphics&, int width, int height, bool over, bool dragging) override;
};

namespace draw
{
struct Press { bool over = false, sunk = false, enabled = true; };

void metal (juce::Graphics&, juce::Rectangle<int>);
void field (juce::Graphics&, juce::Rectangle<float>);          // an engraved frame
void window (juce::Graphics&, juce::Rectangle<float>);         // a sunken dark one
void screw (juce::Graphics&, juce::Point<float>, float radius, float turn);
void key (juce::Graphics&, juce::Rectangle<float>, juce::Colour, Press);
// positions: how many marks around it, the last at full turn. turn: 0 to 1.
void dial (juce::Graphics&, juce::Point<float> centre, float radius, float turn, int positions, juce::Colour cap, bool held, bool over);
void focus (juce::Graphics&, juce::Rectangle<int>);
}
} // namespace dimma
