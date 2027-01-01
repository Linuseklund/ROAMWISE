#include "Surface.h"

namespace dimma
{
namespace
{
using juce::Colour;
using juce::String;
using juce::uint8;

// Controller numbers in DAW mode, from the programmer's reference guide.
constexpr int firstFader = 5, firstKnob = 13, firstPad = 37, firstRelative = 77;
constexpr int soloArm = 65, muteSelect = 66, trackRight = 102, trackLeft = 103, novation = 104,
              pageUp = 106, pageDown = 107, playButton = 116, recordButton = 118;
constexpr int stationaryScreen = 53, passingScreen = 54;
constexpr int featureChannel = 0xb6, askChannel = 0xb7, modeSelect = 30, shiftButton = 63, fadersCatch = 70, touchEvents = 71;
constexpr int dawControl = 2;
constexpr std::array<int, 3> relativeRows { 69, 72, 73 };
constexpr int playFinger = 99;

constexpr juce::uint32 green = 0xff40d060, blue = 0xff4090ff, teal = 0xff20d0a8, amber = 0xffffa020, red = 0xffff4030,
                       violet = 0xffb050ff, cyan = 0xff20c8ff, indigo = 0xff6068ff, white = 0xffd0d0c8, lamp = 0xffffa838;

using C = Surface::Control;

// Two pages of 24 knobs plus the faders reach every setting there is, except
// the trigger mode, which is on Shift + Solo/Arm.
constexpr std::array<std::array<C, Surface::numKnobs>, Surface::numPages> knobs {{
    {{ { "waveA", "Oscillators", "A wave", teal },     { "waveB", "Oscillators", "B wave", teal },  { "tuneB", "Oscillators", "B tune", teal },      { "mixAB", "Oscillators", "A/B mix", teal },
       { "fm", "Oscillators", "FM B to A", teal },     { "pw", "Oscillators", "Pulse width", teal }, { "detune", "Oscillators", "Detune", teal },     { "sub", "Oscillators", "Sub", teal },
       { "fltMode", "Filter", "Mode", amber },         { "cutoff", "Filter", "Cutoff", amber },     { "reso", "Filter", "Resonance", amber },         { "fltEnv", "Filter", "Envelope", amber },
       { "lfoRate", "Filter", "LFO rate", amber },     { "lfoDepth", "Filter", "LFO depth", amber }, { "attack", "Chord", "Attack", blue },           { "decay", "Chord", "Decay", blue },
       { "distType", "Distortion", "Type", red },      { "drive", "Distortion", "Drive", red },     { "distTone", "Distortion", "Tone", red },        { "distMix", "Distortion", "Mix", red },
       { "phRate", "Phaser", "Rate", violet },         { "phDepth", "Phaser", "Depth", violet },    { "phFb", "Phaser", "Feedback", violet },         { "phMix", "Phaser", "Mix", violet } }},
    {{ { "pattern", "Rhythm", "Pattern", green },      { "rate", "Rhythm", "Rate", green },         { "swing", "Rhythm", "Swing", green },            { "gate", "Rhythm", "Gate", green },
       { "accent", "Rhythm", "Accent", green },        { "prob", "Rhythm", "Chance", green },       { "tempo", "Rhythm", "Tempo", green },            { "human", "Rhythm", "Humanize", green },
       { "chord", "Chord", "Type", blue },             { "inversion", "Chord", "Inversion", blue }, { "octave", "Chord", "Octave", blue },            { "open", "Chord", "Open voicing", blue },
       { "rvSize", "Reverb", "Size", indigo },         { "rvDecay", "Reverb", "Decay", indigo },    { "rvDamp", "Reverb", "Damping", indigo },        { "dust", "Output", "Dust", white },
       { "dlTime", "Delay", "Time", cyan },            { "dlFb", "Delay", "Feedback", cyan },       { "dlTone", "Delay", "Tone", cyan },              { "dlWow", "Delay", "Wow", cyan },
       { "dlPing", "Delay", "Ping-pong", cyan },       { "dlMix", "Delay", "Mix", cyan },           { "lowCut", "Output", "Low cut", white },         { "width", "Output", "Width", white } }}
}};

// What you want under your fingers while playing, the same on both pages.
constexpr std::array<C, Surface::numFaders> faders {{
    { "cutoff", "Filter", "Cutoff", amber }, { "fltEnv", "Filter", "Envelope", amber }, { "decay", "Chord", "Decay", blue },    { "drive", "Distortion", "Drive", red },
    { "dlFb", "Delay", "Feedback", cyan },   { "dlMix", "Delay", "Mix", cyan },         { "rvMix", "Reverb", "Mix", indigo },   { "volume", "Output", "Volume", white }
}};

struct Scale { const char* name; std::vector<int> notes; };
const std::array<Scale, 4>& scales()
{
    static const std::array<Scale, 4> s {{ { "minor", { 0, 2, 3, 5, 7, 8, 10 } }, { "dorian", { 0, 2, 3, 5, 7, 9, 10 } },
                                           { "major", { 0, 2, 4, 5, 7, 9, 11 } }, { "minor pentatonic", { 0, 3, 5, 7, 10 } } }};
    return s;
}

const char* noteName (int note)
{
    static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return names[(note % 12 + 12) % 12];
}

Colour dimmed (Colour c, float amount)
{
    return Colour::fromFloatRGBA (c.getFloatRed() * amount, c.getFloatGreen() * amount, c.getFloatBlue() * amount, 1.0f);
}

// The controller's screen only knows ASCII.
String ascii (const String& s)
{
    String out;
    for (auto c : s)
    {
        if (c >= 32 && c < 127)
            out << String::charToString (c);
        else if (c == 0xe5 || c == 0xe4)
            out << "a";
        else if (c == 0xc5 || c == 0xc4)
            out << "A";
        else if (c == 0xf6)
            out << "o";
        else if (c == 0xd6)
            out << "O";
        else if (c == 0xe9)
            out << "e";
    }
    return out.substring (0, 20);
}
} // namespace

//==============================================================================
void Hands::press (int id, int note, float velocity)
{
    if (! juce::isPositiveAndBelow (note, 128))
        return;

    const juce::ScopedLock l (lock);
    const auto old = fingers.find (id);
    const bool again = old != fingers.end() && ! old->second.down && old->second.note == note;
    const bool othersDown = std::any_of (fingers.begin(), fingers.end(), [] (const auto& f) { return f.second.down; });
    if (again && ! othersDown)
    {
        stop (id);
        return;
    }
    if (old != fingers.end())
        stop (id);

    // The new note starts before the held ones stop, so the pattern runs on without a gap.
    std::vector<int> ringing;
    if (! othersDown)
        for (const auto& f : fingers)
            ringing.push_back (f.first);
    if (count[(size_t) note]++ == 0)
        keys.noteOn (1, note, velocity);
    fingers[id] = { note, true };
    for (int other : ringing)
        stop (other);
}

void Hands::release (int id)
{
    const juce::ScopedLock l (lock);
    const auto f = fingers.find (id);
    if (f == fingers.end())
        return;
    f->second.down = false;
    if (! latch)
        stop (id);
}

void Hands::stop (int id)
{
    const auto f = fingers.find (id);
    if (f == fingers.end())
        return;
    const int note = f->second.note;
    fingers.erase (f);
    if (--count[(size_t) note] == 0)
        keys.noteOff (1, note, 0.0f);
}

void Hands::setHold (bool on)
{
    const juce::ScopedLock l (lock);
    latch = on;
    if (! on)
        for (auto f = fingers.begin(); f != fingers.end();)
        {
            const auto next = std::next (f);
            if (! f->second.down)
                stop (f->first);
            f = next;
        }
}

void Hands::stopAll()
{
    const juce::ScopedLock l (lock);
    while (! fingers.empty())
        stop (fingers.begin()->first);
}

void Hands::forgetSilenced()
{
    const juce::ScopedLock l (lock);
    for (auto f = fingers.begin(); f != fingers.end();)
    {
        const auto next = std::next (f);
        if (! keys.isNoteOn (1, f->second.note))
        {
            --count[(size_t) f->second.note];
            fingers.erase (f);
        }
        f = next;
    }
}

bool Hands::any() const { const juce::ScopedLock l (lock); return ! fingers.empty(); }
bool Hands::sounding (int id) const { const juce::ScopedLock l (lock); return fingers.count (id) > 0; }

//==============================================================================
Surface::Surface (DimmaProcessor& p) : hands (p.keyboard), processor (p)
{
    faderAt.fill (-1);
    for (auto& m : moved)
        m = -1;
}

const Surface::Control& Surface::knob (int page, int index) { return knobs[(size_t) page][(size_t) index]; }
const Surface::Control& Surface::fader (int index)          { return faders[(size_t) index]; }
const char* Surface::pageName (int page)                    { return page == 0 ? "Sound" : "Rhythm, chord, space"; }

String Surface::valueText (const Control& c) const { return processor.apvts.getParameter (c.id)->getCurrentValueAsText(); }
float  Surface::position (const Control& c) const  { return processor.apvts.getParameter (c.id)->getValue(); }

//==============================================================================
String Surface::keyText() const { return String (noteName (root)) + " " + scales()[(size_t) scale.load()].name; }

String Surface::padsText() const
{
    return pads == Pads::steps ? "Steps " + String (firstStep() + 1) + " to " + String (firstStep() + numPads) : pads == Pads::piano ? "Piano from " + String (noteName (0)) + String (lowestC() / 12 - 2) : keyText();
}

int Surface::firstStep() const { return secondHalf && processor.currentSteps().length > numPads ? numPads : 0; }

int Surface::padNote (int index) const
{
    const bool upper = index < 8;
    const int column = index % 8;
    if (pads == Pads::piano)
    {
        static constexpr int white[] = { 0, 2, 4, 5, 7, 9, 11, 12 }, black[] = { 1, 3, -1, 6, 8, 10, -1, 13 };
        const int step = upper ? black[column] : white[column];
        return step < 0 ? -1 : lowestC() + step;
    }
    const auto& notes = scales()[(size_t) scale.load()].notes;
    const int size = (int) notes.size();
    const int from = lowestC() + (root > 6 ? root - 12 : root.load()) + (upper ? 12 : 0);
    return from + 12 * (column / size) + notes[(size_t) (column % size)];
}

String Surface::padText (int index) const
{
    if (shift)
        return index < 12 ? String (noteName (index)) : String (scales()[(size_t) index - 12].name).replace (" pentatonic", " 5");
    if (pads == Pads::steps)
        return String (firstStep() + index + 1);
    const int note = padNote (index);
    return note < 0 ? String() : noteName (note) + String (note / 12 - 2);
}

bool Surface::padLit (int index) const
{
    if (shift)
        return index < 12 ? root == index : scale == index - 12;
    if (pads == Pads::steps)
        return processor.engine.displayStep == firstStep() + index;
    return hands.sounding (index);
}

//==============================================================================
void Surface::setPage (int p)
{
    page = (p + numPages) % numPages;
    leftover.fill (0.0f);
    lastTouched = -1;
}

void Surface::startSomething()
{
    hands.press (playFinger, lastNote >= 0 ? lastNote : lowestC() + (root > 6 ? root - 12 : root.load()));
    hands.release (playFinger);
}

void Surface::setHold (bool on)
{
    hands.setHold (on);
    if (on && ! hands.any())
        startSomething();
}

void Surface::moveOctave (int direction) { octave = juce::jlimit (-2, 3, octave + direction); }

void Surface::stopEverything()
{
    hands.setHold (false);
    hands.stopAll();
    processor.panic();
}

void Surface::tapTempo (double time)
{
    if (! taps.empty() && time - taps.back() > 1500.0)
        taps.clear();
    taps.push_back (time);
    if (taps.size() > 5)
        taps.erase (taps.begin());
    if (taps.size() < 3)
        return;
    processor.rememberForUndo (true);
    processor.setValue ("tempo", (float) (60000.0 * (double) (taps.size() - 1) / (taps.back() - taps.front())));
}

void Surface::padPressed (int index)
{
    if (shift)
    {
        if (index < 12)
            root = index;
        else
            scale = index - 12;
        say ("Key", keyText());
        return;
    }
    if (pads == Pads::steps)
    {
        static const char* names[] = { "Off", "Ghost", "Normal", "Accent" };
        index += firstStep();
        const int level = (processor.currentSteps()[index] + stepAccent) % (stepAccent + 1); // one down, and round again
        processor.rememberForUndo();
        processor.setStep (index, level);
        say ("Step " + String (index + 1), names[level]);
        return;
    }
    lastNote = padNote (index); // the note itself already started in receive()
}

void Surface::button (const Event& e)
{
    if (e.cc >= firstPad && e.cc < firstPad + numPads)
        return padPressed (e.cc - firstPad);

    const auto sound = [this] { say (processor.presetName(), processor.presetAbout()); };
    switch (e.cc)
    {
        case pageUp:
        case pageDown:
            if (shift)
            {
                moveOctave (e.cc == pageUp ? 1 : -1);
                say ("Octave", (octave > 0 ? "+" : "") + String (octave.load()));
                break;
            }
            setPage (page + (e.cc == pageUp ? -1 : 1));
            say ("Page " + String (page + 1), pageName (page));
            break;

        case trackLeft:
        case trackRight:
            if (shift)
            {
                const bool back = e.cc == trackLeft, possible = back ? processor.canUndo() : processor.canRedo();
                if (possible)
                    back ? processor.undo() : processor.redo();
                say (back ? "Undo" : "Redo", possible ? processor.presetName() : String ("Nothing left"));
                break;
            }
            processor.stepPreset (e.cc == trackLeft ? -1 : 1);
            sound();
            break;

        case playButton:
            if (shift)
            {
                stopEverything();
                say ("All sound off", {});
                break;
            }
            setHold (! hands.hold());
            say ("Hold", hands.hold() ? "On" : "Off");
            break;

        case recordButton:
            if (shift)
            {
                processor.randomiseAll();
                sound();
                break;
            }
            if (onRecord)
                onRecord();
            say (recording ? "Recording" : "Recording stopped", recording ? "" : "Music / Dimma");
            break;

        case soloArm:
            if (shift)
            {
                processor.rememberForUndo();
                processor.setValue ("trigger", processor.value ("trigger") < 0.5f ? 1.0f : 0.0f);
                say ("Trigger", processor.apvts.getParameter ("trigger")->getCurrentValueAsText());
                break;
            }
            pads = pads == Pads::scale ? Pads::piano : Pads::scale;
            say ("Buttons", padsText());
            break;

        case muteSelect:
            if (shift)
            {
                const bool isLong = processor.currentSteps().length > numPads;
                processor.setPatternLength (isLong ? numSteps : maxSteps);
                say ("Pattern", isLong ? "16 steps" : "32 steps");
                break;
            }
            if (pads != Pads::steps) // notes, the first 16 steps, the last 16 if there are any, notes
            {
                pads = Pads::steps;
                secondHalf = false;
            }
            else if (firstStep() == 0 && processor.currentSteps().length > numPads)
                secondHalf = true;
            else
                pads = Pads::scale;
            say ("Buttons", padsText());
            break;

        case novation:
            tapTempo (e.time);
            say ("Tempo", processor.apvts.getParameter ("tempo")->getCurrentValueAsText());
            break;

        default: break;
    }
}

void Surface::turn (int index, int ticks)
{
    const auto& c = knob (page, index);
    auto* param = processor.apvts.getParameter (c.id);
    const auto& range = param->getNormalisableRange();
    const float before = processor.value (c.id);
    float after = before;
    lastTouched = firstKnob + index;

    if (range.interval >= 1.0f) // choices and whole numbers move a notch at a time
    {
        const float perNotch = range.end - range.start > 30.0f ? 2.0f : 5.0f;
        auto& rest = leftover[(size_t) index];
        if (rest * (float) ticks < 0.0f)
            rest = 0.0f;
        rest += (float) ticks;
        const float notches = std::trunc (rest / perNotch);
        rest -= notches * perNotch;
        after = juce::jlimit (range.start, range.end, before + notches);
    }
    else if (juce::String (c.id) == "tempo")
        after = juce::jlimit (range.start, range.end, before + 0.5f * (float) ticks);
    else
        after = range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, param->getValue() + (float) ticks / 127.0f));

    if (! juce::exactlyEqual (after, before))
    {
        processor.rememberForUndo (true);
        processor.setValue (c.id, after);
    }
    showControl (lastTouched, c);
}

// A fader that stands somewhere else than the sound does nothing until it
// passes the sound's value, so nothing jumps.
void Surface::slide (int index, int at)
{
    const auto i = (size_t) index;
    const auto& c = fader (index);
    const float now = position (c) * 127.0f;
    const int  before = faderAt[i];
    faderAt[i] = at;
    lastTouched = firstFader + index;

    if (! caught[i])
        caught[i] = std::abs ((float) at - now) <= 2.0f || (before >= 0 && ((float) before - now) * ((float) at - now) <= 0.0f);
    if (! caught[i])
        return showControl (lastTouched, c, (float) at < now ? " (move up)" : " (move down)");

    processor.rememberForUndo (true);
    processor.setValue (c.id, processor.apvts.getParameter (c.id)->convertFrom0to1 ((float) at / 127.0f));
    faderWrote[i] = position (c);
    showControl (lastTouched, c);
}

//==============================================================================
void Surface::receive (const juce::MidiMessage& m)
{
    const auto* data = m.getRawData();
    if (m.getRawDataSize() != 3)
        return;
    const int status = data[0], cc = data[1], value = data[2];

    if (status == 0x9f && cc == 0x0c)
    {
        inDawMode = value > 0;
        return;
    }
    if (status == 0xbf) // knobs and faders
    {
        if (cc >= firstRelative && cc < firstRelative + numKnobs)
            turned[(size_t) (cc - firstRelative)] += value - 64;
        else if (cc >= firstFader && cc < firstFader + numFaders)
            moved[(size_t) (cc - firstFader)] = value;
        return;
    }
    if (status == featureChannel && cc == shiftButton)
    {
        shift = value > 0;
        return;
    }
    if (status == featureChannel)
        for (size_t row = 0; row < relativeRows.size(); ++row)
            if (cc == relativeRows[row])
                relative[row] = value > 0;
    const bool modeReport = status == featureChannel && cc == modeSelect;
    if (status != 0xb0 && ! modeReport)
        return;

    if (! modeReport && cc >= firstPad && cc < firstPad + numPads)
    {
        // Notes start here and now, without waiting for the screen.
        const int index = cc - firstPad;
        if (value == 0)
            hands.release (index);
        else if (! shift && pads != Pads::steps)
            hands.press (index, padNote (index));
    }
    if (value == 0)
        return;
    const juce::ScopedLock l (eventLock);
    if (events.size() < 256)
        events.push_back ({ modeReport ? -1 : cc, value, juce::Time::getMillisecondCounterHiRes() });
}

void Surface::connect()
{
    online = true;
    inDawMode = false;
    mode = 0;
    sinceConnect = 0;
    insist = true;
    for (auto& r : relative)
        r = false;
    resendAll();
    if (send)
        send ({ 0x9f, 0x0c, 0x7f });
}

void Surface::disconnect()
{
    if (online && send)
    {
        for (int row : relativeRows)
            send ({ featureChannel, row, 0 });
        send ({ 0x9f, 0x0c, 0x00 }); // back to the controller's own modes
    }
    online = false;
    inDawMode = false;
    shift = false;
    mode = 0;
    for (int i = 0; i < numPads; ++i)
        hands.release (i);
}

// Right after it is switched to DAW mode the controller misses some of what it
// is told. So nothing is taken for granted: say it, ask, and say it again until
// the answer is right.
void Surface::settle()
{
    if (! inDawMode || sinceConnect % 15 != 0)
        return;
    if (insist)
    {
        send ({ featureChannel, modeSelect, dawControl });
        send ({ askChannel, modeSelect, 0 });
        return;
    }
    if (! isReady())
        return;
    for (size_t row = 0; row < relativeRows.size(); ++row)
        if (! relative[row])
        {
            for (int feature : { fadersCatch, touchEvents }) // we catch the faders ourselves, and touch is not used
                send ({ featureChannel, feature, 0 });
            send ({ featureChannel, relativeRows[row], 127 });
            send ({ askChannel, relativeRows[row], 0 });
        }
}

void Surface::tick()
{
    hands.forgetSilenced();

    if (online)
    {
        ++sinceConnect;
        settle();
        if (! inDawMode && sinceConnect > 120) // it never heard us, restarted, or was let go by another program
            connect();
    }

    std::vector<Event> now;
    {
        const juce::ScopedLock l (eventLock);
        now.swap (events);
    }
    for (const auto& e : now)
    {
        if (e.cc >= 0)
        {
            button (e);
            continue;
        }
        const bool was = isReady();
        mode = e.value;
        if (isReady())
            insist = false; // from here on, choosing another mode on the controller is respected
        if (isReady() && ! was)
        {
            for (auto& r : relative)
                r = false;
            resendAll();
        }
    }

    for (int i = 0; i < numFaders; ++i) // someone else moved the setting: the fader has to catch it again
        if (caught[(size_t) i] && std::abs (position (fader (i)) - faderWrote[(size_t) i]) > 0.004f)
            caught[(size_t) i] = false;
    for (int i = 0; i < numKnobs; ++i)
        if (const int ticks = turned[(size_t) i].exchange (0); ticks != 0)
            turn (i, ticks);
    for (int i = 0; i < numFaders; ++i)
        if (const int at = moved[(size_t) i].exchange (-1); at >= 0)
            slide (i, at);

    if (isReady())
    {
        refresh();
        flush();
    }
}

//==============================================================================
void Surface::sysex (const Bytes& body)
{
    Bytes all { 0x00, 0x20, 0x29, 0x02, 0x15 };
    all.insert (all.end(), body.begin(), body.end());
    if (send)
        send (juce::MidiMessage::createSysExMessage (all.data(), (int) all.size()));
}

void Surface::light (int cc, Colour c)
{
    shown[cc].wanted = { 0x01, 0x53, (uint8) cc, (uint8) (c.getRed() / 2), (uint8) (c.getGreen() / 2), (uint8) (c.getBlue() / 2) };
}

Surface::Bytes Surface::text (int target, int field, const String& s) const
{
    Bytes b { 0x06, (uint8) target, (uint8) field };
    const auto plain = ascii (s);
    for (auto c : plain)
        b.push_back ((uint8) c);
    return b;
}

void Surface::showControl (int cc, const Control& c, const String& note)
{
    if (! isReady())
        return;
    sysex ({ 0x04, (uint8) cc, 0x62 });
    sysex (text (cc, 0, c.section));
    sysex (text (cc, 1, c.name));
    sysex (text (cc, 2, valueText (c) + note));
    sysex ({ 0x04, (uint8) cc, 0x7f });
}

void Surface::say (const String& first, const String& second)
{
    if (! isReady())
        return;
    sysex ({ 0x04, passingScreen, 0x61 });
    sysex (text (passingScreen, 0, first));
    sysex (text (passingScreen, 1, second));
    sysex ({ 0x04, passingScreen, 0x7f });
}

void Surface::refresh()
{
    for (int i = 0; i < numKnobs; ++i)
    {
        const auto& c = knob (page, i);
        light (firstKnob + i, dimmed (Colour (c.colour), 0.06f + 0.94f * std::pow (position (c), 1.5f)));
    }

    const auto steps = processor.currentSteps();
    for (int i = 0; i < numPads; ++i)
    {
        Colour c;
        if (shift)
            c = padLit (i) ? Colour (white) : dimmed (Colour (i < 12 ? blue : green), 0.2f);
        else if (pads == Pads::steps)
        {
            static constexpr float levels[] = { 0.0f, 0.08f, 0.3f, 1.0f };
            c = padLit (i) ? Colour (lamp) : dimmed (Colour (teal), levels[steps[firstStep() + i]]);
        }
        else if (padNote (i) < 0)
            c = juce::Colours::black;
        else
            c = padLit (i) ? Colour (lamp) : dimmed (Colour (pads == Pads::scale && (padNote (i) - root) % 12 == 0 ? white : teal), 0.25f);
        light (firstPad + i, c);
    }

    const Colour idle (0xff505050), off (0xff181818);
    for (int cc : { pageUp, pageDown, trackLeft, trackRight })
        light (cc, shift ? Colour (lamp) : idle);
    light (playButton, hands.hold() ? Colour (0xff00ff30) : Colour (0xff003008));
    light (recordButton, recording ? juce::Colours::red : Colour (0xff300000));
    light (soloArm, pads == Pads::steps ? off : idle);
    light (muteSelect, pads == Pads::steps ? Colour (white) : off);
    light (novation, processor.engine.displayStep >= 0 && processor.engine.displayStep % 4 == 0 ? Colour (lamp) : juce::Colours::black);

    // What the screen shows when nothing is being touched.
    Bytes screen { 0x04, stationaryScreen, 0x02 };
    const String lines[] = { processor.presetName() + (processor.isModified() ? " *" : ""), "Page " + String (page + 1), padsText() };
    auto& s = shown[1000];
    s.wanted.clear();
    for (int i = 0; i < 3; ++i)
    {
        const auto t = text (stationaryScreen, i, lines[i]);
        s.wanted.insert (s.wanted.end(), t.begin(), t.end());
    }
    if (s.wanted != s.sent)
    {
        s.sent = s.wanted;
        sysex (screen);
        for (int i = 0; i < 3; ++i)
            sysex (text (stationaryScreen, i, lines[i]));
        sysex ({ 0x04, stationaryScreen, 0x7f });
    }
}

// A dozen lights at a time, so the cable never gets clogged and notes stay quick.
void Surface::flush()
{
    int room = 12;
    for (auto& [key, s] : shown)
        if (s.wanted != s.sent)
        {
            sysex (s.wanted);
            s.sent = s.wanted;
            if (--room == 0)
                return;
        }
}
} // namespace dimma
