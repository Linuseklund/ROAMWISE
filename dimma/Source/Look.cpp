#include "Look.h"

#include "DimmaFontsData.h"

namespace dimma
{
using juce::Colour;
using juce::ColourGradient;
namespace Colours = juce::Colours;
using juce::Graphics;
using juce::Point;
using juce::Rectangle;

namespace
{
juce::Typeface::Ptr load (const void* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); }

juce::Typeface::Ptr barlow (bool semi)
{
    static const auto m = load (DimmaFonts::BarlowMedium_ttf, DimmaFonts::BarlowMedium_ttfSize);
    static const auto s = load (DimmaFonts::BarlowSemiBold_ttf, DimmaFonts::BarlowSemiBold_ttfSize);
    return semi ? s : m;
}

// Light comes from above, a little from the left.
ColourGradient lit (Colour top, Colour bottom, Rectangle<float> r, float slant = 0.0f)
{
    return { top, r.getX() + r.getWidth() * (0.5f - slant), r.getY(), bottom, r.getX() + r.getWidth() * (0.5f + slant), r.getBottom(), false };
}

// Long fine scratches from left to right, a tile that joins up with itself.
const juce::Image& brushing()
{
    static const auto tile = []
    {
        constexpr int w = 320, h = 160;
        juce::Image image (juce::Image::ARGB, w, h, true);
        Graphics g (image);
        juce::Random random (76);
        for (int i = 0; i < 1500; ++i)
        {
            const float length = 30.0f + 170.0f * random.nextFloat(), x = (float) w * random.nextFloat();
            const float y = (float) random.nextInt (h);
            const auto shade = (random.nextBool() ? Colours::white : Colours::black).withAlpha (0.012f + 0.03f * random.nextFloat());
            for (float shift : { 0.0f, (float) -w })
            {
                const Rectangle<float> scratch (x + shift, y, length, 1.0f);
                ColourGradient fade (shade.withAlpha (0.0f), scratch.getX(), 0.0f, shade.withAlpha (0.0f), scratch.getRight(), 0.0f, false);
                fade.addColour (0.5, shade);
                g.setGradientFill (fade);
                g.fillRect (scratch);
            }
        }
        return image;
    }();
    return tile;
}
} // namespace

Colour colour::section (size_t index)
{
    static constexpr juce::uint32 all[] = { 0xffe3ad35, 0xffee9136, 0xff9dab45, 0xff45a39c, 0xffe0623a, 0xffab77a8, 0xff5f9ccb, 0xff7f95b8, 0xffcfc6ae };
    return Colour (all[index % std::size (all)]);
}

//==============================================================================
Look::Look()
{
    setDefaultSansSerifTypeface (barlow (false));
    setColour (juce::PopupMenu::backgroundColourId, colour::raised);
    setColour (juce::PopupMenu::textColourId, colour::text);
    setColour (juce::PopupMenu::headerTextColourId, colour::label);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colour::sea);
    setColour (juce::PopupMenu::highlightedTextColourId, colour::text);

    // The sound settings in the app are JUCE's own.
    setColour (juce::ComboBox::backgroundColourId, colour::raised);
    setColour (juce::ComboBox::textColourId, colour::text);
    setColour (juce::ComboBox::outlineColourId, colour::edge);
    setColour (juce::ComboBox::arrowColourId, colour::label);
    setColour (juce::Label::textColourId, colour::text);
    setColour (juce::ListBox::backgroundColourId, colour::raised);
    setColour (juce::ListBox::textColourId, colour::text);
    setColour (juce::ToggleButton::textColourId, colour::text);
    setColour (juce::ToggleButton::tickColourId, colour::text);
    setColour (juce::TextButton::buttonColourId, colour::raised);
    setColour (juce::TextButton::textColourOffId, colour::text);
}

juce::Font Look::medium (float size) { return juce::Font (juce::FontOptions (barlow (false)).withPointHeight (size)); }
juce::Font Look::semi (float size)   { return juce::Font (juce::FontOptions (barlow (true)).withPointHeight (size)); }

juce::Font Look::plate (float size)
{
    static const auto jost = load (DimmaFonts::JostSemiBold_ttf, DimmaFonts::JostSemiBold_ttfSize);
    return juce::Font (juce::FontOptions (jost).withPointHeight (size));
}

void Look::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (colour::raised);
    g.setColour (colour::edge);
    g.drawRect (0, 0, w, h);
}

void Look::drawPopupMenuSectionHeader (Graphics& g, const Rectangle<int>& area, const juce::String& name)
{
    g.setFont (semi (14.0f));
    g.setColour (colour::alert);
    g.drawText (name, area.reduced (10, 0), juce::Justification::centredLeft, true);
}

void Look::drawCornerResizer (Graphics& g, int w, int h, bool over, bool dragging)
{
    g.setColour (over || dragging ? colour::alert : colour::label);
    for (float d : { 5.0f, 9.0f })
        g.drawLine ((float) w - 3.0f - d, (float) h - 3.0f, (float) w - 3.0f, (float) h - 3.0f - d, 1.5f);
}

//==============================================================================
void draw::metal (Graphics& g, Rectangle<int> r)
{
    g.setGradientFill (lit (colour::ground.brighter (0.13f), colour::ground.darker (0.08f), r.toFloat()));
    g.fillRect (r);
    g.setTiledImageFill (brushing(), r.getX(), r.getY(), 1.0f);
    g.fillRect (r);
}

void draw::field (Graphics& g, Rectangle<float> r)
{
    const auto line = r.reduced (0.5f);
    g.setColour (colour::panel.withAlpha (0.5f));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Colours::white.withAlpha (0.5f)); // the lower lip of the groove catches the light
    g.drawRoundedRectangle (line.translated (0.0f, 1.0f), 3.0f, 1.0f);
    g.setColour (colour::edge.withAlpha (0.75f));
    g.drawRoundedRectangle (line, 3.0f, 1.0f);
}

void draw::window (Graphics& g, Rectangle<float> r)
{
    g.setColour (Colours::white.withAlpha (0.55f));
    g.fillRoundedRectangle (r.withTrimmedTop (1.0f), 3.0f);
    const auto hole = r.withTrimmedBottom (1.0f);
    g.setColour (colour::well);
    g.fillRoundedRectangle (hole, 3.0f);
    g.setGradientFill (lit (Colours::black.withAlpha (0.7f), Colours::transparentBlack, hole.withHeight (juce::jmin (9.0f, hole.getHeight() * 0.35f))));
    g.fillRoundedRectangle (hole, 3.0f);
}

void draw::screw (Graphics& g, Point<float> c, float radius, float turn)
{
    const auto head = Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (c);
    g.setColour (Colours::black.withAlpha (0.3f));
    g.fillEllipse (head.expanded (0.8f).translated (0.0f, 0.8f));
    g.setGradientFill (lit (Colour (0xfff4f1e8), Colour (0xff807c71), head, 0.3f));
    g.fillEllipse (head);
    g.setColour (colour::edge);
    const auto slot = Point<float>().getPointOnCircumference (radius * 0.85f, turn);
    g.drawLine ({ c - slot, c + slot }, juce::jmax (1.0f, radius * 0.32f));
}

void draw::key (Graphics& g, Rectangle<float> r, Colour face, Press p)
{
    const float strength = p.enabled ? 1.0f : 0.35f;
    if (! p.enabled)
        face = face.interpolatedWith (colour::ground, 0.65f);
    else if (p.over)
        face = face.brighter (0.2f);

    g.setColour (Colours::white.withAlpha (0.5f * strength));
    g.fillRoundedRectangle (r.withTrimmedTop (1.0f), 3.0f);
    const auto hole = r.withTrimmedBottom (1.0f);
    g.setColour (colour::edge.withAlpha (strength));
    g.fillRoundedRectangle (hole, 3.0f);

    // Up, its front edge shows below it. Down, the shadow of the hole shows above.
    const auto top = p.sunk ? hole.reduced (1.5f).withTrimmedTop (1.5f) : hole.reduced (1.0f).withTrimmedBottom (2.0f);
    g.setGradientFill (p.sunk ? lit (face.darker (0.14f), face, top) : lit (face.brighter (0.2f), face.darker (0.1f), top));
    g.fillRoundedRectangle (top, 2.0f);
    if (! p.sunk)
    {
        g.setColour (face.darker (0.4f));
        g.fillRect (top.getX() + 1.0f, top.getBottom(), top.getWidth() - 2.0f, 1.4f);
    }
}

void draw::dial (Graphics& g, Point<float> c, float radius, float turn, int positions, Colour cap, bool held, bool over)
{
    const float from = -0.75f * juce::MathConstants<float>::pi, at = from * (1.0f - 2.0f * turn);
    const auto round = [c] (float r) { return Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); };
    const auto spoke = [&] (float a, float inner, float outer, float width)
    {
        g.drawLine ({ c.getPointOnCircumference (inner, a), c.getPointOnCircumference (outer, a) }, width);
    };

    g.setColour (colour::text);
    for (int i = 0; i < positions; ++i)
    {
        const bool end = i == 0 || i == positions - 1 || 2 * i == positions - 1;
        spoke (from * (1.0f - 2.0f * (float) i / (float) (positions - 1)), radius * (end ? 0.85f : 0.9f), radius, end ? 1.5f : 1.0f);
    }

    const float body = radius * 0.8f;
    g.setColour (Colours::black.withAlpha (0.27f));
    g.fillEllipse (round (body).translated (0.8f, 2.4f));
    g.setGradientFill (lit (Colour (over ? 0xff716c60 : 0xff5b574d), Colour (0xff100f0c), round (body), 0.25f));
    g.fillEllipse (round (body));
    g.setColour (Colours::black.withAlpha (0.5f));
    for (int i = 0; i < 32; ++i) // grooves that turn with it
        spoke (at + juce::MathConstants<float>::twoPi * (float) i / 32.0f, body * 0.85f, body * 0.985f, radius * 0.04f);
    g.setGradientFill (lit (Colour (0xff24221d), Colour (0xff3a372f), round (body * 0.8f), 0.25f));
    g.fillEllipse (round (body * 0.8f));
    g.setGradientFill (lit (cap.brighter (0.35f), cap.darker (0.3f), round (body * 0.5f), 0.25f));
    g.fillEllipse (round (body * 0.5f));
    g.setColour (held ? colour::lamp : colour::glow);
    spoke (at, body * 0.5f, body * 0.97f, radius * 0.09f);
}

void draw::focus (Graphics& g, Rectangle<int> area)
{
    const auto r = area.toFloat().reduced (1.5f);
    g.setColour (colour::text); // one line for the metal, one for the windows
    g.drawRoundedRectangle (r, 3.0f, 3.0f);
    g.setColour (colour::glow);
    g.drawRoundedRectangle (r, 3.0f, 1.2f);
}
} // namespace dimma
