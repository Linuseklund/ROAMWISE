#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace dimma
{
namespace colour
{
inline const juce::Colour ground { 0xff0e1413 };  // behind everything
inline const juce::Colour panel  { 0xff18201e };
inline const juce::Colour well   { 0xff0a0f0e };  // displays and empty steps
inline const juce::Colour raised { 0xff26312e };  // buttons and knob bodies
inline const juce::Colour track  { 0xff32403c };
inline const juce::Colour text   { 0xffe4e9e3 };
inline const juce::Colour label  { 0xff9aaaa3 };
inline const juce::Colour sea    { 0xff7fb8a9 };  // how something is set
inline const juce::Colour lamp   { 0xffffb757 };  // what is sounding or being touched right now
}

class Look final : public juce::LookAndFeel_V4
{
public:
    Look();
    static juce::Font medium (float size);
    static juce::Font semi (float size);

    juce::Font getPopupMenuFont() override { return medium (15.0f); }
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawCornerResizer (juce::Graphics&, int width, int height, bool over, bool dragging) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int width, int height) override;
};
} // namespace dimma
