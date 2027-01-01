#include "PluginEditor.h"

#include "Presets.h"

#include <map>

namespace dimma
{
using juce::Colour;
using juce::Graphics;
using juce::Justification;
using juce::MouseEvent;
using juce::String;

//==============================================================================
namespace
{
juce::PopupMenu::Options menuBelow (juce::Component& c)
{
    return juce::PopupMenu::Options().withTargetComponent (c).withParentComponent (c.getTopLevelComponent());
}

// What each knob does to the sound, for the line at the bottom.
String hintFor (const String& id)
{
    static const std::map<String, const char*> hints {
        { "rate", "Length of one step. T is triplet, D is dotted." },
        { "swing", "Delays every second step. At 100% it lands halfway to the next one." },
        { "gate", "How much of the time to the next step the chord may ring." },
        { "human", "Plays like a hand: steps come a little late, by up to 30 ms, and not all equally hard. The same way each time." },
        { "accent", "How much louder and brighter the tallest steps are." },
        { "prob", "How likely each step is to play. Below 100% the pattern varies, the same way each time the song plays." },
        { "chord", "The chord built on the lowest key you hold. Thru plays exactly the keys you hold instead." },
        { "inversion", "Moves the lowest notes of the chord up an octave." },
        { "octave", "Moves the whole chord." },
        { "attack", "Time for each strike to reach full level." },
        { "decay", "Time for each strike to die away." },
        { "waveA", "The main oscillator." },
        { "waveB", "The second oscillator. Also what bends A when FM is up." },
        { "tuneB", "B in semitones above or below A." },
        { "mixAB", "Balance between the two oscillators." },
        { "fm", "Lets B bend the pitch of A at audio speed. Bells and metal." },
        { "pw", "How narrow the Pulse wave is. 50% is a square. Does nothing to the other waves." },
        { "detune", "Spreads each note into a slightly out-of-tune pair, left and right." },
        { "sub", "Sine an octave below the root." },
        { "fltMode", "Lowpass keeps what is below the cutoff, highpass what is above, bandpass what is around it." },
        { "cutoff", "Where the filter starts to cut." },
        { "reso", "Emphasis at the cutoff." },
        { "fltEnv", "How far each strike throws the filter open before it falls back." },
        { "lfoRate", "Speed of the slow movement in the filter." },
        { "lfoDepth", "How far the slow movement reaches." },
        { "distType", "Tape is soft, Tube is lopsided, Fuzz is hard, Crush lowers the resolution." },
        { "drive", "How hard the sound is pushed. The level stays about the same." },
        { "distTone", "Takes the top off the distorted sound." },
        { "distMix", "Clean sound against distorted." },
        { "phRate", "Speed of the sweep." },
        { "phDepth", "How far the sweep reaches." },
        { "phFb", "Makes the sweep sharper." },
        { "phMix", "Amount of phasing. Deepest at 50%." },
        { "dlTime", "Time between echoes, in step with the song." },
        { "dlFb", "How much of each echo comes back. Above 100% it builds up on its own; Panic stops it." },
        { "dlTone", "Each echo gets darker by this much." },
        { "dlWow", "Uneven tape speed." },
        { "dlPing", "Throws the echoes from side to side." },
        { "dlMix", "Clean sound against echoes." },
        { "rvSize", "Size of the room." },
        { "rvDecay", "Time for the reverb to die away." },
        { "rvDamp", "Above this the reverb dies away faster." },
        { "rvMix", "Clean sound against reverb." },
        { "lowCut", "Clears out the bottom to leave room for kick and bass." },
        { "width", "0% is mono, 100% as made, above that wider." },
        { "dust", "Hiss and crackle, only while something sounds." },
        { "volume", "Output level. Not touched by Randomise all." },
    };
    const auto found = hints.find (id);
    jassert (found != hints.end());
    return found != hints.end() ? found->second : "";
}

String presetTitle (const Preset& p) { return String::fromUTF8 (p.name) + "   " + String::fromUTF8 (p.about); }
} // namespace

//==============================================================================
Adjustable::Adjustable (const String& title)
{
    setTitle (title);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
}

bool Adjustable::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::upKey || key == juce::KeyPress::rightKey)
        adjust (1);
    else if (key == juce::KeyPress::downKey || key == juce::KeyPress::leftKey)
        adjust (-1);
    else if (key == juce::KeyPress::returnKey)
        open();
    else
        return false;
    return true;
}

void Adjustable::paintOverChildren (Graphics& g)
{
    if (hasKeyboardFocus (false))
        draw::focus (g, getLocalBounds());
}

void Adjustable::valueChanged()
{
    if (auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
}

std::unique_ptr<juce::AccessibilityHandler> Adjustable::createAccessibilityHandler()
{
    struct Value final : public juce::AccessibilityTextValueInterface
    {
        explicit Value (Adjustable& a) : owner (a) {}
        bool isReadOnly() const override { return true; }
        String getCurrentValueAsString() const override { return owner.valueText(); }
        void setValueAsString (const String&) override {}
        Adjustable& owner;
    };

    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::comboBox,
        juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { open(); })
                                    .addAction (juce::AccessibilityActionType::showMenu, [this] { open(); }),
        juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}

//==============================================================================
Knob::Knob (DimmaProcessor& p, const String& id, const String& label)
    : Slider (RotaryHorizontalVerticalDrag, NoTextBox), processor (p), caption (label),
      param (*p.apvts.getParameter (id)), choices (dynamic_cast<juce::AudioParameterChoice*> (&param))
{
    setTitle (param.getName (64));
    setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    setTooltip (hintFor (id));
    setScrollWheelEnabled (true);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
    attachment = std::make_unique<APVTS::SliderAttachment> (p.apvts, id, *this);
}

void Knob::paint (Graphics& g)
{
    const bool active = dragging;
    const auto area = getLocalBounds().toFloat();
    if (hasKeyboardFocus (false))
        draw::focus (g, getLocalBounds().reduced (2, 0));

    g.setFont (Look::medium (13.0f));
    g.setColour (colour::label);
    g.drawText (caption, getLocalBounds().removeFromTop (17), Justification::centred, false);

    // A list clicks from one mark to the next, anything else has a scale from 0 to 10.
    const int marks = choices != nullptr ? juce::jmax (2, choices->choices.size()) : 11;
    draw::dial (g, { area.getCentreX(), 17.0f + 29.0f }, 28.0f, (float) valueToProportionOfLength (getValue()), marks, tint, active, isMouseOver());

    auto valueArea = getLocalBounds().removeFromBottom (20);
    const auto text = param.getCurrentValueAsText();
    g.setFont (Look::semi (13.0f));
    g.setColour (active ? colour::alert : colour::text);

    if (choices != nullptr)
    {
        // A small caret says "this opens".
        const float w = juce::GlyphArrangement::getStringWidth (Look::semi (13.0f), text);
        const float x = area.getCentreX() + w * 0.5f + 1.0f, y = (float) valueArea.getCentreY() - 1.0f;
        g.drawText (text, valueArea.translated (-4, 0), Justification::centred, false);
        juce::Path caret;
        caret.addTriangle (x, y, x + 7.0f, y, x + 3.5f, y + 4.5f);
        g.setColour (colour::label);
        g.fillPath (caret);
    }
    else if (typing == nullptr)
        g.drawText (text, valueArea, Justification::centred, false);
}

void Knob::mouseMove (const MouseEvent& e)
{
    setMouseCursor (! overValue (e.getPosition()) ? juce::MouseCursor::NormalCursor
                    : choices != nullptr ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::IBeamCursor);
    Slider::mouseMove (e);
}

void Knob::mouseDown (const MouseEvent& e)
{
    finishTyping (true);
    menuPress = choices != nullptr && (overValue (e.getPosition()) || e.mods.isPopupMenu());
    if (menuPress)
        showChoices();
    else if (e.mods.isLeftButtonDown())
    {
        dragging = true;
        dragPosition = valueToProportionOfLength (getValue());
        lastMouse = e.position;
    }
    repaint();
}

void Knob::mouseDrag (const MouseEvent& e)
{
    if (! dragging || (gesture == nullptr && ! e.mouseWasDraggedSinceMouseDown()))
        return;
    if (gesture == nullptr)
    {
        processor.rememberForUndo();
        gesture = std::make_unique<ScopedDragNotification> (*this);
    }

    // Shift can be pressed and let go mid-drag without the value jumping.
    const auto  moved = e.position - lastMouse;
    const float perPixel = (e.mods.isShiftDown() ? 0.1f : 1.0f) / (choices != nullptr ? 160.0f : 220.0f);
    lastMouse = e.position;
    dragPosition = juce::jlimit (0.0, 1.0, dragPosition + (double) ((moved.x - moved.y) * perPixel));
    setValue (proportionOfLengthToValue (dragPosition), juce::sendNotificationSync);
}

void Knob::mouseUp (const MouseEvent& e)
{
    const bool click = dragging && gesture == nullptr && ! e.mouseWasDraggedSinceMouseDown();
    gesture.reset();
    dragging = false;
    if (click && choices == nullptr && overValue (e.getPosition()))
        typeValue();
    menuPress = false;
    repaint();
}

void Knob::mouseDoubleClick (const MouseEvent& e)
{
    if (overValue (e.getPosition()))
        return;
    processor.rememberForUndo();
    Slider::mouseDoubleClick (e);
}

void Knob::mouseWheelMove (const MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    processor.rememberForUndo (true);
    Slider::mouseWheelMove (e, wheel);
}

bool Knob::keyPressed (const juce::KeyPress& key)
{
    const auto code = key.getKeyCode();
    const bool up = code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey;
    const bool down = code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey;
    if (up || down)
    {
        const double step = getInterval() > 0.0 ? getInterval() / (getMaximum() - getMinimum())
                                                : key.getModifiers().isShiftDown() ? 0.002 : 0.02;
        nudge (up ? step : -step);
        return true;
    }
    if (code == juce::KeyPress::returnKey)
    {
        if (choices != nullptr)
            showChoices();
        else
            typeValue();
        return true;
    }
    return false;
}

void Knob::nudge (double proportion)
{
    processor.rememberForUndo (true);
    const ScopedDragNotification notify (*this);
    setValue (proportionOfLengthToValue (juce::jlimit (0.0, 1.0, valueToProportionOfLength (getValue()) + proportion)), juce::sendNotificationSync);
}

void Knob::typeValue()
{
    backToKnob = hasKeyboardFocus (false);
    typing = std::make_unique<juce::TextEditor>();
    typing->setFont (Look::semi (13.0f));
    typing->setJustification (Justification::centred);
    typing->setIndents (0, 0);
    typing->setBorder ({});
    typing->setColour (juce::TextEditor::backgroundColourId, colour::well);
    typing->setColour (juce::TextEditor::textColourId, colour::lamp);
    typing->setColour (juce::TextEditor::highlightColourId, colour::label);
    typing->setColour (juce::TextEditor::highlightedTextColourId, colour::glow);
    typing->setColour (juce::TextEditor::outlineColourId, colour::lamp);
    typing->setColour (juce::TextEditor::focusedOutlineColourId, colour::lamp);
    typing->setColour (juce::CaretComponent::caretColourId, colour::lamp);
    typing->setTitle (getTitle());
    typing->setBounds (getLocalBounds().removeFromBottom (20).reduced (3, 0));
    addAndMakeVisible (*typing);
    typing->setText (param.getCurrentValueAsText(), false);
    typing->grabKeyboardFocus();
    typing->selectAll();
    typing->onReturnKey = [this] { finishTyping (true); };
    typing->onEscapeKey = [this] { finishTyping (false); };
    typing->onFocusLost = [this] { finishTyping (true); };
    repaint();
}

void Knob::finishTyping (bool keep)
{
    if (typing == nullptr)
        return;

    // The box is still busy calling us, so it is thrown away a moment later.
    std::shared_ptr<juce::TextEditor> box (typing.release());
    box->onFocusLost = nullptr;
    const auto text = box->getText().trim();
    if (keep && (text.containsAnyOf ("0123456789") || text.equalsIgnoreCase ("off")) && text != param.getCurrentValueAsText())
    {
        processor.rememberForUndo();
        const ScopedDragNotification notify (*this);
        setValue (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, param.getValueForText (text))), juce::sendNotificationSync);
    }
    removeChildComponent (box.get());
    juce::MessageManager::callAsync ([box] {});
    if (backToKnob)
        grabKeyboardFocus();
    else
        giveAwayKeyboardFocus();
    repaint();
}

void Knob::showChoices()
{
    juce::PopupMenu menu;
    for (int i = 0; i < choices->choices.size(); ++i)
        menu.addItem (i + 1, choices->choices[i], true, i == choices->getIndex());
    menu.setLookAndFeel (&getLookAndFeel());
    menu.showMenuAsync (menuBelow (*this), [safe = SafePointer<Knob> (this)] (int result)
    {
        if (safe == nullptr || result == 0)
            return;
        safe->processor.rememberForUndo();
        const ScopedDragNotification notify (*safe);
        safe->setValue (result - 1, juce::sendNotificationSync);
    });
}

//==============================================================================
void TextButton::paintButton (Graphics& g, bool over, bool down)
{
    draw::key (g, getLocalBounds().toFloat(), down ? colour::lamp : tint, { .over = over, .sunk = down, .enabled = isEnabled() });
    g.setColour (colour::text.withMultipliedAlpha (isEnabled() ? 1.0f : 0.45f));
    g.setFont (Look::semi (13.5f));
    g.drawText (getName(), getLocalBounds().translated (0, down ? 1 : -1), Justification::centred, false);
    if (hasKeyboardFocus (false))
        draw::focus (g, getLocalBounds());
}

void ArrowButton::paintButton (Graphics& g, bool over, bool down)
{
    draw::key (g, getLocalBounds().toFloat(), down ? colour::lamp : colour::raised, { .over = over, .sunk = down });
    const auto c = getLocalBounds().toFloat().getCentre().translated (0.0f, down ? 1.0f : -1.0f);
    const float s = right ? 1.0f : -1.0f;
    juce::Path chevron;
    chevron.startNewSubPath (c.x - 2.5f * s, c.y - 5.0f);
    chevron.lineTo (c.x + 2.5f * s, c.y);
    chevron.lineTo (c.x - 2.5f * s, c.y + 5.0f);
    g.setColour (colour::text);
    g.strokePath (chevron, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (hasKeyboardFocus (false))
        draw::focus (g, getLocalBounds());
}

void DiceButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto die = juce::Rectangle<float> (21.0f, 22.0f).withCentre (getLocalBounds().toFloat().getCentre());
    draw::key (g, die, down ? colour::lamp : colour::raised, { .over = over, .sunk = down });
    g.setColour (colour::text);
    const auto c = die.getCentre().translated (0.0f, down ? 0.5f : -1.0f);
    for (auto offset : { juce::Point<float> (-4.5f, -4.5f), { 4.5f, -4.5f }, { 0.0f, 0.0f }, { -4.5f, 4.5f }, { 4.5f, 4.5f } })
        g.fillEllipse (juce::Rectangle<float> (3.2f, 3.2f).withCentre (c + offset));
    if (hasKeyboardFocus (false))
        draw::focus (g, getLocalBounds());
}

Switch::Switch (const String& name, juce::StringArray items, const String& hint) : Adjustable (name), options (std::move (items))
{
    setTooltip (hint);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Switch::paint (Graphics& g)
{
    const float w = (float) getWidth() / (float) options.size();
    for (int i = 0; i < options.size(); ++i)
    {
        const auto r = juce::Rectangle<float> ((float) i * w, 0.0f, w, (float) getHeight()).reduced (1.0f, 0.0f);
        draw::key (g, r, i == selected ? tint : colour::raised, { .over = false, .sunk = i == selected });
        g.setColour (colour::text);
        g.setFont (Look::semi (12.5f));
        g.drawText (options[i], r, Justification::centred, false);
    }
}

void Switch::mouseDown (const MouseEvent& e)
{
    choose (e.x * options.size() / juce::jmax (1, getWidth()));
}

void Switch::choose (int index)
{
    index = juce::jlimit (0, options.size() - 1, index);
    if (index != selected)
        chosen (index);
}

void Switch::show (int index)
{
    if (index == selected)
        return;
    selected = index;
    repaint();
    valueChanged();
}

Selector::Selector (DimmaProcessor& p, const String& id, juce::StringArray items, const String& hint)
    : Switch (p.apvts.getParameter (id)->getName (64), std::move (items), hint), processor (p),
      attachment (*p.apvts.getParameter (id), [this] (float v) { show (juce::roundToInt (v)); })
{
    attachment.sendInitialUpdate();
}

void Selector::chosen (int index)
{
    processor.rememberForUndo();
    attachment.setValueAsCompleteGesture ((float) index);
}

LengthSwitch::LengthSwitch (DimmaProcessor& p)
    : Switch ("Pattern length", { "16 steps", "32 steps" }, "32 steps starts as the same 16 played twice, so nothing changes until you change a step."), processor (p)
{
    refresh();
}

void LengthSwitch::refresh() { show (processor.currentSteps().length > numSteps ? 1 : 0); }

void LengthSwitch::chosen (int index)
{
    processor.setPatternLength (index > 0 ? maxSteps : numSteps);
    refresh();
}

//==============================================================================
StepGrid::StepGrid (DimmaProcessor& p) : Adjustable ("Steps"), processor (p)
{
    setTooltip ("Click a step to go from accent to normal, ghost and off. Drag to paint, right-click to clear.");
    steps = p.currentSteps();
}

String StepGrid::valueText() const
{
    static const char* levels[] = { "off", "ghost", "normal", "accent" };
    return "Step " + String (cursor + 1) + ", " + levels[(size_t) steps[cursor]];
}

void StepGrid::adjust (int direction)
{
    const int level = juce::jlimit ((int) stepOff, (int) stepAccent, steps[cursor] + direction);
    if (level == steps[cursor])
        return;
    processor.rememberForUndo();
    processor.setStep (cursor, level);
    refresh();
    valueChanged();
}

// Left and right move between steps, up and down set the one you are on.
bool StepGrid::keyPressed (const juce::KeyPress& key)
{
    const int move = key == juce::KeyPress::rightKey ? 1 : key == juce::KeyPress::leftKey ? -1 : 0;
    if (move == 0)
        return Adjustable::keyPressed (key);
    cursor = (cursor + move + steps.length) % steps.length;
    repaint();
    valueChanged();
    return true;
}

juce::Rectangle<float> StepGrid::cell (int index) const
{
    constexpr float gap = 5.0f, beatGap = 13.0f, side = 10.0f, top = 7.0f;
    const float w = ((float) getWidth() - 2.0f * side - 12.0f * gap - 3.0f * beatGap) / 16.0f;
    const float row = ((float) getHeight() - top) * (float) numSteps / (float) steps.length; // 32 steps are two rows of 16
    const int column = index % numSteps;
    return { side + (float) column * (w + gap) + (float) (column / 4) * (beatGap - gap), top + row * (float) (index / numSteps), w, row - 20.0f };
}

int StepGrid::indexAt (juce::Point<float> p) const
{
    const int first = steps.length > numSteps && p.y >= cell (numSteps).getY() ? numSteps : 0;
    for (int i = first; i < first + numSteps; ++i)
        if (p.x < cell (i).getRight() + 2.5f)
            return i;
    return first + numSteps - 1;
}

void StepGrid::paint (Graphics& g)
{
    draw::window (g, getLocalBounds().toFloat());
    for (int i = 0; i < steps.length; ++i)
    {
        const auto r = cell (i);
        const int  level = steps[i];
        const bool now = i == playing;

        // A slider in its slot: a groove, the travel below the cap, and the cap.
        g.setColour (now ? Colour (0xff49453b) : Colour (i % 4 == 0 ? 0xff33302a : 0xff26241f));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.fillRect (r.withSizeKeepingCentre (3.0f, r.getHeight() - 6.0f));

        const float height = level == stepAccent ? 1.0f : level == stepNormal ? 0.64f : level == stepGhost ? 0.3f : 0.0f;
        const float tall = r.getHeight() > 60.0f ? 11.0f : 8.0f;
        const auto  cap = r.withHeight (tall).withY (r.getY() + (r.getHeight() - tall) * (1.0f - height));
        const auto  face = now ? colour::lamp : level == stepOff ? colour::dusk.darker (0.35f) : colour::rhythm;
        if (level != stepOff)
        {
            g.setColour (face.withAlpha (now ? 0.85f : 0.6f));
            g.fillRoundedRectangle (r.withTop (cap.getCentreY()), 2.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (cap.translated (0.0f, 2.0f), 1.5f);
        g.setGradientFill ({ face.brighter (0.25f), 0.0f, cap.getY(), face.darker (0.45f), 0.0f, cap.getBottom(), false });
        g.fillRoundedRectangle (cap, 1.5f);
        g.setColour (colour::well);
        g.fillRect (cap.withSizeKeepingCentre (cap.getWidth(), 1.2f));

        if (i == cursor && hasKeyboardFocus (false))
            draw::focus (g, r.toNearestInt());

        g.setFont (i % 4 == 0 ? Look::semi (12.5f) : Look::medium (12.5f));
        g.setColour (now ? colour::lamp : i % 4 == 0 ? colour::glow : colour::dusk);
        g.drawText (String (i + 1), juce::Rectangle<float> (r.getX() - 4.0f, r.getBottom() + 2.0f, r.getWidth() + 8.0f, 17.0f), Justification::centred, false);
    }
}

void StepGrid::mouseDown (const MouseEvent& e)
{
    const int i = indexAt (e.position);
    const int level = steps[i];
    paintLevel = e.mods.isPopupMenu() || level == stepGhost ? stepOff : level == stepOff ? stepAccent : level - 1;
    lastPainted = i;
    processor.rememberForUndo();
    processor.setStep (i, paintLevel);
    refresh();
}

void StepGrid::mouseDrag (const MouseEvent& e)
{
    const int i = indexAt (e.position);
    if (i != lastPainted)
    {
        lastPainted = i;
        processor.setStep (i, paintLevel);
        refresh();
    }
}

void StepGrid::refresh()
{
    const auto newSteps = processor.currentSteps();
    const int  step = processor.engine.displayStep;
    if (newSteps != steps || step != playing)
    {
        steps = newSteps;
        cursor %= steps.length;
        playing = step;
        repaint();
    }
}

//==============================================================================
PatternDisplay::PatternDisplay (DimmaProcessor& p) : Adjustable ("Pattern"), processor (p)
{
    setTooltip ("Click to see all patterns. When there is no host tempo, drag the BPM up or down.");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

String PatternDisplay::valueText() const
{
    return pattern >= userPattern ? String ("Your own") : String (pattern + 1) + ", " + patterns[(size_t) juce::jmax (0, pattern)].name;
}

void PatternDisplay::adjust (int direction)
{
    processor.rememberForUndo();
    processor.setPattern ((processor.patternIndex() + direction + userPattern + 1) % (userPattern + 1), true);
}

void PatternDisplay::paint (Graphics& g)
{
    draw::window (g, getLocalBounds().toFloat());

    auto area = getLocalBounds().reduced (12, 9);
    const bool own = pattern == userPattern;

    auto top = area.removeFromTop (area.getHeight() - 20);
    g.setFont (Look::semi (30.0f));
    g.setColour (colour::rhythm);
    g.drawText (own ? String::fromUTF8 ("\xe2\x80\x93") : String (pattern + 1).paddedLeft ('0', 2), top.removeFromLeft (46), Justification::centredLeft, false);
    g.setFont (Look::semi (16.0f));
    g.setColour (colour::glow);
    g.drawFittedText (own ? String ("Your own") : String (patterns[(size_t) juce::jlimit (0, userPattern - 1, pattern)].name),
                      top, Justification::centredLeft, 1);

    g.setFont (Look::medium (13.0f));
    g.setColour (draggingTempo ? colour::lamp : colour::dusk);
    g.drawText ((hostTempo ? "Host  " : "Free  ") + String (bpm, 1) + " BPM", area, Justification::centredLeft, false);
}

void PatternDisplay::mouseDown (const MouseEvent& e)
{
    draggingTempo = ! hostTempo && e.y > getHeight() - 32;
    tempoAtPress = processor.value ("tempo");
    if (draggingTempo)
        processor.rememberForUndo();
    else
        showPatterns();
}

void PatternDisplay::mouseDrag (const MouseEvent& e)
{
    if (draggingTempo)
        processor.setValue ("tempo", tempoAtPress + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * 0.25f);
}

void PatternDisplay::mouseUp (const MouseEvent&)
{
    draggingTempo = false;
    repaint();
}

void PatternDisplay::showPatterns()
{
    juce::PopupMenu menu;
    const std::pair<int, const char*> groups[] = { { 0, "Room for the echo" }, { 12, "Offbeats" }, { 24, "Against the beat" }, { 38, "Straight" }, { 50, "Broken" } };
    for (int i = 0; i < userPattern; ++i)
    {
        for (auto& [start, title] : groups)
            if (i == start)
            {
                if (i > 0)
                    menu.addColumnBreak();
                menu.addSectionHeader (title);
            }
        menu.addItem (i + 1, String (i + 1).paddedLeft ('0', 2) + "  " + patterns[(size_t) i].name, true, i == pattern);
    }
    menu.addSeparator();
    menu.addItem (userPattern + 1, "Your own", true, pattern == userPattern);
    menu.setLookAndFeel (&getLookAndFeel());
    menu.showMenuAsync (menuBelow (*this), [safe = SafePointer<PatternDisplay> (this)] (int result)
    {
        if (safe == nullptr || result == 0)
            return;
        safe->processor.rememberForUndo();
        safe->processor.setPattern (result - 1, true);
    });
}

void PatternDisplay::refresh()
{
    const int  newPattern = processor.patternIndex();
    const bool newHost = processor.hostHasTempo;
    const float newBpm = newHost ? processor.displayBpm.load() : processor.value ("tempo");
    if (newPattern != pattern || newHost != hostTempo || std::abs (newBpm - bpm) > 0.04f)
    {
        const bool moved = newPattern != pattern;
        pattern = newPattern;
        hostTempo = newHost;
        bpm = newBpm;
        repaint();
        if (moved)
            valueChanged();
    }
}

//==============================================================================
FogDisplay::FogDisplay (DimmaProcessor& p) : processor (p) { setInterceptsMouseClicks (false, false); }

void FogDisplay::refresh()
{
    std::array<float, 4096> fresh;
    for (int n = processor.readAnalyser (fresh.data(), (int) fresh.size()), i = 0; i < n; ++i)
    {
        smoothed += (fresh[(size_t) i] * fresh[(size_t) i] - smoothed) * 0.0004f;
        history[(size_t) historyPos] = fresh[(size_t) i];
        historyPos = (historyPos + 1) & (fftSize - 1);
    }

    for (int i = 0; i < fftSize; ++i)
        work[(size_t) i] = history[(size_t) ((historyPos + i) & (fftSize - 1))];
    std::fill (work.begin() + fftSize, work.end(), 0.0f);
    window.multiplyWithWindowingTable (work.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);

    const double sampleRate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
    float loudest = 0.0f;
    for (int i = 0; i < numPoints; ++i)
    {
        const auto binAt = [&] (int point) { return 45.0 * std::pow (12000.0 / 45.0, (double) point / numPoints) * fftSize / sampleRate; };
        const int  a = juce::jlimit (1, fftSize / 2 - 1, (int) binAt (i));
        const int  b = juce::jlimit (a + 1, fftSize / 2, (int) std::ceil (binAt (i + 1)));
        float peak = 0.0f;
        for (int bin = a; bin < b; ++bin)
            peak = juce::jmax (peak, work[(size_t) bin]);

        const float db = juce::Decibels::gainToDecibels (peak / (float) fftSize * 4.0f, -100.0f) + (float) i * 0.22f;
        const float target = juce::jlimit (0.0f, 1.0f, juce::jmap (db, -62.0f, -6.0f, 0.0f, 1.0f));
        auto& v = level[(size_t) i];
        v += (target > v ? 0.6f : 0.14f) * (target - v);
        loudest = juce::jmax (loudest, v);
    }

    if (++frame % 4 == 0)
    {
        std::rotate (banks.rbegin(), banks.rbegin() + 1, banks.rend());
        for (int i = 0; i < numPoints; ++i) // each bank is a little softer than the sound that made it
            banks[0][(size_t) i] = 0.25f * level[(size_t) juce::jmax (0, i - 1)] + 0.5f * level[(size_t) i] + 0.25f * level[(size_t) juce::jmin (numPoints - 1, i + 1)];
        for (auto& bank : banks)
            for (auto v : bank)
                loudest = juce::jmax (loudest, v);

        const bool nowQuiet = loudest < 0.004f;
        if (! (quiet && nowQuiet))
            repaint();
        quiet = nowQuiet;
    }
    else if (! quiet || loudest >= 0.004f)
        repaint();
}

void FogDisplay::paint (Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    draw::window (g, all);
    const auto area = all.reduced (3.0f).withTrimmedBottom (1.0f);
    g.setGradientFill ({ Colour (0xff16301c), area.getCentreX(), area.getBottom(), Colour (0xff07110a), area.getX(), area.getY(), true });
    g.fillRoundedRectangle (area, 3.0f);

    // The squares printed on the glass.
    const float square = area.getHeight() / 4.0f;
    g.setColour (colour::phosphor.withAlpha (0.13f));
    for (int i = 1; i < 4; ++i)
        g.fillRect (area.getX(), area.getY() + square * (float) i, area.getWidth(), 1.0f);
    for (float x = area.getX() + square; x < area.getRight() - 2.0f; x += square)
        g.fillRect (x, area.getY(), 1.0f, area.getHeight());

    const float base = area.getBottom() - 3.0f, usable = area.getHeight() - 20.0f;
    const auto curve = [&] (const Curve& c, float lift, float scale)
    {
        juce::Path path;
        for (int i = 0; i < numPoints; ++i)
        {
            const float x = area.getX() + area.getWidth() * (float) i / (numPoints - 1);
            const float y = base - lift - c[(size_t) i] * scale;
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        return path.createPathWithRoundedCorners (6.0f);
    };

    const Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (area.toNearestInt());
    for (int b = numBanks - 1; b >= 0; --b) // the glow that stays behind on the screen
    {
        const float age = (float) (b + 1) / (float) (numBanks + 1);
        g.setColour (colour::phosphor.withAlpha (0.38f * (1.0f - age)));
        g.strokePath (curve (banks[(size_t) b], age * 16.0f, usable * (1.0f - 0.35f * age)), juce::PathStrokeType (1.0f));
    }

    const auto beam = curve (level, 0.0f, usable);
    g.setColour (colour::phosphor.withAlpha (0.2f));
    g.strokePath (beam, juce::PathStrokeType (5.0f));
    g.setColour (colour::phosphor.brighter (0.4f));
    g.strokePath (beam, juce::PathStrokeType (1.5f));

    g.setGradientFill ({ juce::Colours::white.withAlpha (0.09f), area.getX() + area.getWidth() * 0.25f, area.getY(), juce::Colours::transparentWhite,
                         area.getX() + area.getWidth() * 0.25f, area.getY() + area.getHeight() * 0.55f, false });
    g.fillRoundedRectangle (area, 3.0f);
}

//==============================================================================
void Meter::show (float loudness)
{
    // 0 VU is -18 dB, and the needle is heavy: a third of a second to get there, a little past it, and back.
    constexpr float dt = 1.0f / 40.0f, pull = 190.0f, drag = 21.0f;
    const float target = juce::jlimit (0.0f, 1.06f, std::pow (loudness * 7.94f, 0.9f) * 0.71f);
    speed += (pull * (target - needle) - drag * speed) * dt;
    const float next = juce::jlimit (-0.01f, 1.08f, needle + speed * dt);
    const bool moved = std::abs (next - drawn) > 0.002f;
    needle = next;
    if (moved)
    {
        drawn = next;
        repaint();
    }
}

void Meter::paint (Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    draw::window (g, all);
    const auto card = all.reduced (4.0f).withTrimmedBottom (1.0f);
    g.setGradientFill ({ Colour (0xfff6e7b8), card.getCentreX(), card.getBottom(), Colour (0xffd8c48c), card.getX(), card.getY(), true }); // lit from below
    g.fillRoundedRectangle (card, 2.0f);

    const Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (card.toNearestInt());
    const juce::Point<float> pivot (card.getCentreX(), card.getBottom() + 26.0f);
    const float radius = card.getHeight() + 8.0f;
    const auto angle = [] (float position) { return -0.78f + 1.56f * position; };
    const auto arc = [&] (float a, float b, float width, Colour c)
    {
        juce::Path p;
        p.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angle (a), angle (b), true);
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (width));
    };
    arc (0.0f, 0.71f, 1.2f, colour::text);
    arc (0.71f, 1.0f, 3.0f, colour::alert);

    g.setFont (Look::semi (9.5f));
    for (const auto& [db, name] : { std::pair (-20.0f, "20"), { -10.0f, "10" }, { -7.0f, "7" }, { -5.0f, "5" }, { -3.0f, "3" }, { 0.0f, "0" }, { 3.0f, "3" } })
    {
        const float a = angle (std::pow (juce::Decibels::decibelsToGain (db), 0.9f) * 0.71f);
        g.setColour (db >= 0.0f ? colour::alert : colour::text);
        g.drawLine ({ pivot.getPointOnCircumference (radius, a), pivot.getPointOnCircumference (radius + 4.0f, a) }, 1.2f);
        g.drawText (name, juce::Rectangle<float> (16.0f, 10.0f).withCentre (pivot.getPointOnCircumference (radius + 10.0f, a)), Justification::centred, false);
    }
    g.setColour (colour::text);
    g.setFont (Look::plate (12.0f));
    g.drawText ("VU", card.withTop (card.getBottom() - 21.0f).withHeight (14.0f), Justification::centred, false);

    const juce::Line<float> hand (pivot, pivot.getPointOnCircumference (radius + 3.0f, angle (drawn)));
    g.setColour (juce::Colours::black.withAlpha (0.2f));
    g.drawLine ({ hand.getStart().translated (2.0f, 2.0f), hand.getEnd().translated (2.0f, 2.0f) }, 1.6f);
    g.setColour (colour::text);
    g.drawLine (hand, 1.5f);
    g.setGradientFill ({ juce::Colours::white.withAlpha (0.35f), card.getX(), card.getY(), juce::Colours::transparentWhite, card.getX() + 24.0f, card.getBottom(), false });
    g.fillRect (card);
}

//==============================================================================
Keys::Keys (DimmaProcessor& p) : processor (p)
{
    setTitle ("Keyboard");
    setTooltip ("Play a note here. Lit keys are the notes you are hearing.");
}

bool Keys::isBlack (int note) { return juce::MidiMessage::isMidiNoteBlack (note); }

juce::Rectangle<float> Keys::key (int note) const
{
    const auto whitesBelow = [] (int n) { int c = 0; for (int i = lowest; i < n; ++i) c += isBlack (i) ? 0 : 1; return c; };
    const float w = (float) getWidth() / (float) whitesBelow (highest + 1);
    const float x = (float) whitesBelow (note) * w;
    return isBlack (note) ? juce::Rectangle<float> (x - w * 0.3f, 0.0f, w * 0.6f, (float) getHeight() * 0.6f)
                          : juce::Rectangle<float> (x + 0.5f, 0.0f, w - 1.0f, (float) getHeight());
}

void Keys::paint (Graphics& g)
{
    const auto sounding = [this] (int n) { return n < 64 ? (low >> n) & 1 : (high >> (n - 64)) & 1; };

    g.fillAll (colour::well);
    for (const bool black : { false, true })
        for (int n = lowest; n <= highest; ++n)
        {
            if (isBlack (n) != black)
                continue;
            const auto r = key (n);
            const bool lit = sounding (n), held = n == root;

            if (black) // a gap in the ground colour keeps black keys readable next to lit ones
            {
                g.setColour (colour::well);
                g.fillRect (r.expanded (1.0f, 0.0f).withBottom (r.getBottom() + 1.0f));
            }
            const auto face = lit ? colour::lamp : black ? colour::edge : colour::raised;
            g.setGradientFill ({ face.darker (black || lit ? 0.0f : 0.16f), 0.0f, r.getY(), face.brighter (black ? 0.1f : 0.05f), 0.0f, r.getY() + r.getHeight() * 0.4f, false });
            g.fillRoundedRectangle (r, 2.0f);
            if (! lit) // the front edge, in shadow
            {
                g.setColour (black ? Colour (0xff4b473d) : colour::track);
                g.fillRect (r.reduced (1.0f, 0.0f).withTop (r.getBottom() - 3.0f).withHeight (2.0f));
            }

            if (held)
            {
                g.setColour (black && ! lit ? colour::glow : colour::text);
                g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ r.getCentreX(), r.getBottom() - 9.0f }));
            }
            else if (n % 12 == 0)
            {
                g.setColour (colour::label);
                g.setFont (Look::semi (11.0f));
                g.drawText ("C" + String (n / 12 - 2), r.withTop (r.getBottom() - 18.0f).withHeight (14.0f), Justification::centred, false);
            }
        }
}

void Keys::press (const MouseEvent& e)
{
    int hit = -1;
    for (const bool black : { true, false })
        for (int n = lowest; n <= highest && hit < 0; ++n)
            if (isBlack (n) == black && key (n).contains (e.position))
                hit = n;

    if (hit == pressed || hit < 0)
        return;
    const int previous = pressed;
    pressed = hit;
    processor.keyboard.noteOn (1, hit, 0.8f);
    if (previous >= 0)
        processor.keyboard.noteOff (1, previous, 0.0f);
}

void Keys::release()
{
    if (pressed >= 0)
        processor.keyboard.noteOff (1, pressed, 0.0f);
    pressed = -1;
}

void Keys::refresh()
{
    const uint64_t newLow = processor.engine.displayNotesLow, newHigh = processor.engine.displayNotesHigh;
    const int newRoot = processor.engine.displayRoot;
    if (newLow != low || newHigh != high || newRoot != root)
    {
        low = newLow;
        high = newHigh;
        root = newRoot;
        repaint();
    }
}

//==============================================================================
PresetDisplay::PresetDisplay (DimmaProcessor& p) : Adjustable ("Preset"), processor (p)
{
    setTooltip ("Click to see all presets, yours included. Choosing the same one again puts it back as it was.");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PresetDisplay::paint (Graphics& g)
{
    draw::window (g, getLocalBounds().toFloat());
    auto area = getLocalBounds().reduced (12, 0);
    const auto font = Look::semi (16.0f);
    g.setFont (font);
    g.setColour (colour::glow);
    const int w = juce::jmin (area.getWidth(), (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, name)) + 10);
    g.drawText (name, area.removeFromLeft (w), Justification::centredLeft, true);
    g.setFont (Look::medium (13.0f));
    g.setColour (colour::dusk);
    g.drawText (modified ? String ("edited") : about, area.translated (0, 1), Justification::centredLeft, true);
}

// The licence asks for this to be easy to find. The phone page has the same link.
static constexpr const char* sourceCode = "https://github.com/linuseklund/roamwise/tree/claude/ecstatic-mendel-4ugjun/dimma";

void PresetDisplay::showPresets()
{
    juce::PopupMenu menu;
    const auto& factory = factoryPresets();
    for (size_t i = 0; i < factory.size(); ++i)
        menu.addItem ((int) i + 1, presetTitle (factory[i]), true, String::fromUTF8 (factory[i].name) == name);

    const auto files = DimmaProcessor::userPresets();
    if (! files.isEmpty())
    {
        menu.addColumnBreak();
        menu.addSectionHeader ("Your presets");
        for (int i = 0; i < files.size(); ++i)
            menu.addItem (1000 + i, files[i].getFileNameWithoutExtension(), true, files[i].getFileNameWithoutExtension() == name);
        menu.addSeparator();
        menu.addItem (999, "Show folder");
    }
    menu.addSeparator();
    menu.addItem (998, "Free software, AGPLv3: source code");

    menu.setLookAndFeel (&getLookAndFeel());
    menu.showMenuAsync (menuBelow (*this), [safe = SafePointer<PresetDisplay> (this), files] (int result)
    {
        if (safe == nullptr || result == 0)
            return;
        auto& p = safe->processor;
        if (result == 999)
            DimmaProcessor::presetFolder().revealToUser();
        else if (result == 998)
            juce::URL (sourceCode).launchInDefaultBrowser();
        else
        {
            p.rememberForUndo();
            if (result >= 1000)
                p.loadPresetFile (files[result - 1000]);
            else
                p.loadFactoryPreset (result - 1);
        }
    });
}

void PresetDisplay::refresh()
{
    const auto newName = processor.presetName(), newAbout = processor.presetAbout();
    const bool newModified = processor.isModified();
    if (name != newName || about != newAbout || modified != newModified)
    {
        name = newName;
        about = newAbout;
        modified = newModified;
        repaint();
        valueChanged();
    }
}

//==============================================================================
void Panel::paint (Graphics& g)
{
    draw::field (g, getLocalBounds().toFloat());

    const auto font = Look::plate (15.5f);
    auto title = getLocalBounds().reduced (14, 0).removeFromTop (34);
    g.setFont (font);
    g.setColour (colour::text);
    g.drawText (heading, title, Justification::centredLeft, false);
    title.removeFromLeft ((int) juce::GlyphArrangement::getStringWidth (font, heading) + 12);
    g.setFont (Look::medium (13.5f));
    g.setColour (colour::alert);
    g.drawText (note, title, Justification::centredLeft, false);
}

void Panel::setNote (const String& text)
{
    if (note != text)
    {
        note = text;
        repaint (0, 0, getWidth(), 34);
    }
}

//==============================================================================
void HintLine::show (const String& newTitle, const String& newText)
{
    if (title != newTitle || text != newText)
    {
        title = newTitle;
        text = newText;
        repaint();
    }
}

void HintLine::paint (Graphics& g)
{
    auto area = getLocalBounds();
    if (title.isNotEmpty())
    {
        const auto font = Look::semi (13.5f);
        g.setFont (font);
        g.setColour (colour::text);
        g.drawText (title, area, Justification::centredLeft, false);
        area.removeFromLeft ((int) juce::GlyphArrangement::getStringWidth (font, title) + 10);
    }
    g.setFont (Look::medium (13.5f));
    g.setColour (colour::label);
    g.drawText (text, area, Justification::centredLeft, true);
}

//==============================================================================
void DimmaEditor::Content::paint (Graphics& g)
{
    // The name plate, riveted on.
    const juce::Rectangle<float> plate (20.0f, 14.0f, 160.0f, 42.0f);
    draw::window (g, plate);
    draw::screw (g, { 28.0f, 35.0f }, 2.8f, 0.7f);
    draw::screw (g, { 172.0f, 35.0f }, 2.8f, 2.2f);
    g.setFont (Look::plate (25.0f));
    g.setColour (colour::glow);
    g.drawText ("Dimma", plate, Justification::centred, false);

    g.setFont (Look::medium (13.5f));
    g.setColour (colour::label);
    g.drawText ("Dub chord synth", 21, 61, 160, 18, Justification::centredLeft, false);

    for (int i = 0; i < 4; ++i)
        draw::screw (g, { i % 2 == 0 ? 9.0f : (float) baseWidth - 9.0f, i < 2 ? 9.0f : (float) baseHeight - 30.0f }, 4.0f, 0.5f + 1.3f * (float) i);

    g.setColour (colour::text); // the way the sound goes
    for (const auto& p : arrows)
    {
        juce::Path arrow;
        arrow.addTriangle (p.x + 1.0f, p.y - 5.0f, p.x + 1.0f, p.y + 5.0f, p.x + 7.0f, p.y);
        g.fillPath (arrow);
    }
}

DimmaEditor::DimmaEditor (DimmaProcessor& p)
    : AudioProcessorEditor (p), processor (p), fog (p), preset (p), pattern (p), steps (p), length (p),
      trigger (p, "trigger", { "Pattern", "MIDI" }, "Pattern plays the steps while you hold a key. MIDI strikes the chord once for each key you press."),
      open (p, "open", { "Close", "Open" }, "Open spreads the chord over more octaves."), keys (p)
{
    setLookAndFeel (&look);
    setWantsKeyboardFocus (true); // a click between the controls, then Tab, reaches them all
    addAndMakeVisible (content);
    content.setInterceptsMouseClicks (false, true);

    for (auto* c : std::initializer_list<juce::Component*> { &fog, &meter, &preset, &previousPreset, &nextPreset, &save, &undo, &redo, &panic, &randomiseAll })
        content.addAndMakeVisible (c);

    addSection ("Rhythm", 6, std::nullopt, { { "rate", "Rate" }, { "swing", "Swing" }, { "human", "Humanize" }, { "gate", "Gate" }, { "accent", "Accent" }, { "prob", "Chance" } });
    addSection ("Chord", 5, Module::chord, { { "chord", "Type" }, { "inversion", "Inversion" }, { "octave", "Octave" }, { "attack", "Attack" }, { "decay", "Decay" } });
    addSection ("Oscillators", 8, Module::oscillators, { { "waveA", "A wave" }, { "waveB", "B wave" }, { "tuneB", "B tune" }, { "mixAB", "A/B mix" },
                                                          { "fm", "FM B to A" }, { "pw", "Pulse width" }, { "detune", "Detune" }, { "sub", "Sub" } });
    addSection ("Filter", 3, Module::filter, { { "fltMode", "Mode" }, { "cutoff", "Cutoff" }, { "reso", "Resonance" }, { "fltEnv", "Envelope" }, { "lfoRate", "LFO rate" }, { "lfoDepth", "LFO depth" } });
    addSection ("Distortion", 2, Module::distortion, { { "distType", "Type" }, { "drive", "Drive" }, { "distTone", "Tone" }, { "distMix", "Mix" } });
    addSection ("Phaser", 2, Module::phaser, { { "phRate", "Rate" }, { "phDepth", "Depth" }, { "phFb", "Feedback" }, { "phMix", "Mix" } });
    addSection ("Delay", 3, Module::delay, { { "dlTime", "Time" }, { "dlFb", "Feedback" }, { "dlTone", "Tone" }, { "dlWow", "Wow" }, { "dlPing", "Ping-pong" }, { "dlMix", "Mix" } });
    addSection ("Reverb", 2, Module::reverb, { { "rvSize", "Size" }, { "rvDecay", "Decay" }, { "rvDamp", "Damping" }, { "rvMix", "Mix" } });
    addSection ("Output", 2, std::nullopt, { { "lowCut", "Low cut" }, { "width", "Width" }, { "dust", "Dust" }, { "volume", "Volume" } });

    for (auto* c : std::initializer_list<juce::Component*> { &pattern, &steps, &previousPattern, &nextPattern, &randomPattern, &generate, &trigger, &length, &open, &keys, &hint })
        content.addAndMakeVisible (c);

    previousPreset.onClick = [this] { processor.stepPreset (-1); };
    nextPreset.onClick     = [this] { processor.stepPreset (1); };
    save.onClick           = [this] { savePreset(); };
    undo.onClick           = [this] { processor.undo(); };
    randomiseAll.onClick   = [this] { processor.randomiseAll(); };
    redo.onClick           = [this] { processor.redo(); };
    panic.onClick          = [this] { processor.panic(); };
    previousPattern.onClick = [this] { pattern.adjust (-1); };
    nextPattern.onClick     = [this] { pattern.adjust (1); };
    randomPattern.onClick   = [this] { processor.randomise (Module::rhythm); };
    generate.onClick        = [this] { processor.generatePattern(); };

    randomiseAll.tint = colour::lamp;
    length.tint = trigger.tint = colour::section (0);
    open.tint = colour::section (1);
    layOut();
    timerCallback();

    const int saved = processor.editorWidth; // read first: setting the limits below already resizes

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / baseHeight);
    const auto scaled = [] (int size, float scale) { return juce::roundToInt ((float) size * scale); };
    const int narrowest = scaled (baseWidth, smallestScale), widest = scaled (baseWidth, largestScale);
    setResizeLimits (narrowest, scaled (baseHeight, smallestScale), widest, scaled (baseHeight, largestScale));
    const int w = saved > 0 ? juce::jlimit (narrowest, widest, saved) : baseWidth;
    setSize (w, juce::roundToInt ((double) w * baseHeight / baseWidth));
    startTimerHz (40);
}

DimmaEditor::~DimmaEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

DimmaEditor::Section& DimmaEditor::addSection (const String& title, int columns, std::optional<Module> module,
                                               std::initializer_list<std::pair<const char*, const char*>> knobs)
{
    auto& s = sections.emplace_back();
    s.columns = columns;
    const auto tint = colour::section (sections.size() - 1);
    s.panel = std::make_unique<Panel> (title);
    content.addAndMakeVisible (*s.panel);
    for (const auto& [id, label] : knobs)
    {
        s.knobs.push_back (std::make_unique<Knob> (processor, id, label));
        s.knobs.back()->tint = tint;
        content.addAndMakeVisible (*s.knobs.back());
    }
    if (module)
    {
        s.dice = std::make_unique<DiceButton> ("Randomise " + title.toLowerCase(), "New settings for this panel only.");
        s.dice->onClick = [this, m = *module] { processor.randomise (m); };
        content.addAndMakeVisible (*s.dice);
    }
    return s;
}

void DimmaEditor::layOutSection (Section& s, juce::Rectangle<int> area)
{
    s.panel->setBounds (area);
    if (s.dice != nullptr)
        s.dice->setBounds (area.getRight() - 36, area.getY() + 3, 28, 28);

    auto grid = area.reduced (8, 0).withTrimmedTop (36);
    constexpr int knobHeight = 96, rowStep = 104;
    for (size_t i = 0; i < s.knobs.size(); ++i)
    {
        const int col = (int) i % s.columns, row = (int) i / s.columns;
        const int x0 = grid.getX() + grid.getWidth() * col / s.columns, x1 = grid.getX() + grid.getWidth() * (col + 1) / s.columns;
        s.knobs[i]->setBounds (x0, grid.getY() + row * rowStep, x1 - x0, knobHeight);
    }
}

void DimmaEditor::layOut()
{
    constexpr int margin = 20, gap = 8, full = baseWidth - 2 * margin;

    // Header
    fog.setBounds (196, 14, 428, 66);
    meter.setBounds (632, 14, 126, 66);
    previousPreset.setBounds (780, 14, 30, 34);
    preset.setBounds (814, 14, 332, 34);
    nextPreset.setBounds (1150, 14, 30, 34);
    int x = 780;
    for (auto* b : { &save, &undo, &redo, &panic })
    {
        b->setBounds (x, 54, 64, 26);
        x += 70;
    }
    randomiseAll.setBounds (x, 54, 1180 - x, 26);

    // Rhythm
    auto& rhythm = sections[0];
    const juce::Rectangle<int> rhythmArea (margin, 94, full, 172);
    rhythm.panel->setBounds (rhythmArea);
    pattern.setBounds (margin + 14, 130, 234, 84);
    previousPattern.setBounds (margin + 14, 222, 32, 30);
    nextPattern.setBounds (margin + 50, 222, 32, 30);
    randomPattern.setBounds (margin + 86, 222, 78, 30);
    generate.setBounds (margin + 168, 222, 80, 30);
    steps.setBounds (margin + 256, 128, 496, 131);
    trigger.setBounds (margin + 90, 99, 158, 25);
    length.setBounds (margin + 256 + 496 - 158, 99, 158, 25);
    for (size_t i = 0; i < rhythm.knobs.size(); ++i)
        rhythm.knobs[i]->setBounds (margin + 758 + (int) i * 66, 144, 66, 96);

    // Three rows share one column width, so knobs line up down the panel as far as they can.
    const auto row = [&] (size_t first, size_t last, int y, int height)
    {
        int columns = 0;
        for (size_t i = first; i <= last; ++i)
            columns += sections[i].columns;
        const int panels = (int) (last - first + 1);
        const float cell = (float) (full - gap * (panels - 1) - 16 * panels) / (float) columns;
        float from = (float) margin;
        for (size_t i = first; i <= last; ++i)
        {
            const float w = cell * (float) sections[i].columns + 16.0f;
            const int left = juce::roundToInt (from), right = juce::roundToInt (from + w);
            layOutSection (sections[i], { left, y, right - left, height });
            from += w + (float) gap;
        }
    };
    row (1, 2, 274, 140);
    row (3, 8, 422, 246);
    content.arrows.clear();
    for (size_t i = 3; i < 8; ++i)
        content.arrows.push_back ({ (float) sections[i].panel->getRight(), 545.0f });

    const auto chord = sections[1].panel->getBounds();
    open.setBounds (chord.getRight() - 36 - 112, chord.getY() + 5, 108, 25);

    keys.setBounds (margin, 680, full, 64);
    hint.setBounds (margin, 752, full - 20, 20);
}

void DimmaEditor::paint (Graphics& g) { draw::metal (g, getLocalBounds()); }

void DimmaEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
    content.setBounds (0, 0, baseWidth, baseHeight);
    processor.editorWidth = getWidth();
}

String DimmaEditor::chordText() const
{
    static const char* noteNames[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    const int root = processor.engine.displayRoot, type = juce::roundToInt (processor.value ("chord"));
    if (root < 0)
        return {};
    if (type == thruChord)
        return "Thru";
    return String (noteNames[root % 12]) + chordTypes[(size_t) type].suffix;
}

void DimmaEditor::timerCallback()
{
    steps.refresh();
    pattern.refresh();
    keys.refresh();
    preset.refresh();
    fog.refresh();
    meter.show (fog.loudness());
    sections[1].panel->setNote (chordText());
    undo.setEnabled (processor.canUndo());
    redo.setEnabled (processor.canRedo());
    updateHint();
}

void DimmaEditor::updateHint()
{
    // What the mouse is on, or else what the keyboard is on.
    for (auto* c : { juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse(), juce::Component::getCurrentlyFocusedComponent() })
        for (; c != nullptr && isParentOf (c); c = c->getParentComponent())
            if (auto* client = dynamic_cast<juce::TooltipClient*> (c))
                if (const auto text = client->getTooltip(); text.isNotEmpty())
                {
                    const auto title = c->getTitle().isNotEmpty() ? c->getTitle() : c->getName();
                    hint.show (title == text ? String() : title, text);
                    return;
                }

    hint.show ({}, "Drag a knob to turn it, with Shift for fine steps. Double-click to reset it. Click its value to type a new one.");
}

void DimmaEditor::savePreset()
{
    const auto folder = DimmaProcessor::presetFolder();
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save preset", folder.getChildFile ("My preset.dimma"), "*.dimma");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = SafePointer<DimmaEditor> (this)] (const juce::FileChooser& c)
    {
        const auto file = c.getResult();
        if (safe == nullptr || file == juce::File())
            return;
        if (! safe->processor.savePresetFile (file.withFileExtension ("dimma")))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Preset not saved",
                                                    "Could not write to " + file.getParentDirectory().getFullPathName() + ". Try another folder.");
    });
}
} // namespace dimma
