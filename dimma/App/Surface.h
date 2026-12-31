// The Novation Launch Control XL 3 as the front panel of Dimma.
//
// It talks to the controller's DAW port, following Novation's programmer's
// reference guide. This class only knows about MIDI messages, so the tests can
// play it without any hardware.
#pragma once

#include "PluginProcessor.h"

#include <array>
#include <functional>
#include <map>
#include <vector>

namespace dimma
{
// Notes played from buttons and typing keys. With hold on they keep sounding
// until others are played, or until the same key is pressed again.
class Hands
{
public:
    explicit Hands (juce::MidiKeyboardState& k) : keys (k) {}

    void press (int id, int note, float velocity = 0.8f);
    void release (int id);
    void setHold (bool);
    void stopAll();
    void forgetSilenced(); // after Panic, which goes behind our back

    bool hold() const { return latch; }
    bool any() const;
    bool sounding (int id) const;

private:
    struct Finger { int note; bool down; };
    void stop (int id);

    juce::MidiKeyboardState& keys;
    std::map<int, Finger> fingers;
    std::array<int, 128> count {};
    std::atomic<bool> latch { false };
    juce::CriticalSection lock;
};

class Surface
{
public:
    enum class Pads { scale, piano, steps };

    struct Control
    {
        const char* id;      // which parameter
        const char* section; // first line on the controller's screen
        const char* name;
        juce::uint32 colour;
    };

    static constexpr int numPages = 2, numKnobs = 24, numFaders = 8, numPads = 16;

    explicit Surface (DimmaProcessor&);

    // The cable. receive() may be called from any thread, the rest from the message thread.
    std::function<void (const juce::MidiMessage&)> send;
    void receive (const juce::MidiMessage&);
    void connect();
    void disconnect();
    void tick(); // 60 times a second
    void takeOver() { insist = online && ! isReady(); } // back from one of the controller's own modes
    static bool isPort (const juce::String& name) { return name.containsIgnoreCase ("LCXL3") && name.containsIgnoreCase ("DAW"); }

    bool isConnected() const { return online; }
    bool isReady() const     { return online && inDawMode && (mode == 1 || mode == 2); }

    static const Control& knob (int page, int index);
    static const Control& fader (int index);
    static const char* pageName (int page);
    juce::String valueText (const Control&) const;
    float position (const Control&) const; // 0 to 1
    bool  hasCaught (int faderIndex) const { return caught[(size_t) faderIndex]; }

    int          padNote (int index) const; // -1 for none
    juce::String padText (int index) const;
    bool         padLit (int index) const;
    int          firstStep() const;         // the buttons show 16 steps at a time
    juce::String padsText() const;          // "C minor", "Piano", "Steps 17 to 32"
    juce::String keyText() const;

    void setPage (int);
    void setHold (bool);
    void moveOctave (int);
    void stopEverything();
    int  lowestC() const { return 48 + 12 * octave; }

    int page = 0, lastTouched = -1; // lastTouched: controller number, 5 to 36
    std::atomic<int>  root { 0 }, scale { 0 }, octave { 0 };
    std::atomic<Pads> pads { Pads::scale };
    std::atomic<bool> recording { false };
    std::function<void()> onRecord;
    Hands hands;

private:
    using Bytes = std::vector<juce::uint8>;
    struct Event { int cc, value; double time; };

    void button (const Event&);
    void padPressed (int index);
    void turn (int index, int ticks);
    void slide (int index, int position);
    void tapTempo (double milliseconds);
    void startSomething();

    // Lights and text. What each thing should show is compared with what was
    // sent last, so only changes travel down the cable.
    struct Shown { Bytes wanted, sent; };
    void sysex (const Bytes&);
    void light (int cc, juce::Colour);
    Bytes text (int target, int field, const juce::String&) const;
    void showControl (int cc, const Control&, const juce::String& note = {});
    void say (const juce::String& first, const juce::String& second);
    void settle();
    void refresh();
    void flush();
    void resendAll() { for (auto& s : shown) s.second.sent.clear(); }

    DimmaProcessor& processor;
    bool online = false;
    std::atomic<bool> inDawMode { false }, shift { false };
    bool secondHalf = false;
    int  mode = 0, sinceConnect = 0, lastNote = -1;
    bool insist = false;                       // ask for our mode until it is confirmed
    std::array<std::atomic<bool>, 3> relative {}; // which knob rows have confirmed that they send turns, not positions

    juce::CriticalSection eventLock;
    std::vector<Event> events;
    std::array<std::atomic<int>, numKnobs>  turned {};
    std::array<std::atomic<int>, numFaders> moved {};

    std::array<float, numKnobs>  leftover {};
    std::array<int, numFaders>   faderAt {};
    std::array<float, numFaders> faderWrote {};
    std::array<bool, numFaders>  caught {};
    std::vector<double> taps;
    std::map<int, Shown> shown;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Surface)
};
} // namespace dimma
