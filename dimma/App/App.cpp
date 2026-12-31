// Dimma as a program of its own: the plug-in with a sound card, a tempo and a
// Launch Control XL 3 around it.
#include "PluginEditor.h"
#include "Surface.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <iostream>

namespace dimma
{
using juce::String;

//==============================================================================
class Machine final : private juce::AudioIODeviceCallback, private juce::MidiInputCallback, private juce::Timer
{
public:
    Machine() : surface (synth)
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Dimma";
        o.filenameSuffix = ".settings";
        o.folderName = "Dimma";
        o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<juce::PropertiesFile> (o);

        juce::MemoryBlock sound;
        if (sound.fromBase64Encoding (settings->getValue ("sound")) && sound.getSize() > 0)
            synth.setStateInformation (sound.getData(), (int) sound.getSize());
        surface.root   = juce::jlimit (0, 11, settings->getIntValue ("root"));
        surface.scale  = juce::jlimit (0, 3, settings->getIntValue ("scale"));
        surface.octave = juce::jlimit (-2, 3, settings->getIntValue ("octave"));
        surface.setPage (juce::jlimit (0, Surface::numPages - 1, settings->getIntValue ("page")));
        surface.onRecord = [this] { toggleRecording(); };

        const auto audio = settings->getXmlValue ("audio");
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        setup.bufferSize = 128;
        devices.initialise (0, 2, audio.get(), true, {}, audio != nullptr ? nullptr : &setup);
        player.setProcessor (&synth);
        devices.addAudioCallback (this);

        midiWatch = juce::MidiDeviceListConnection::make ([this] { openMidi(); });
        openMidi();
        startTimerHz (60);
    }

    ~Machine() override
    {
        stopTimer();
        midiWatch = {};
        if (recorder != nullptr)
            toggleRecording();
        surface.hands.stopAll();
        surface.disconnect();
        panelInput = nullptr;
        inputs.clear();
        devices.removeAudioCallback (this);
        player.setProcessor (nullptr);
        save();
        devices.closeAudioDevice();
        disk.stopThread (3000);
    }

    String audioText() const
    {
        auto* d = devices.getCurrentAudioDevice();
        return d == nullptr ? String ("No sound output, see Audio") : "Sound to " + d->getName();
    }

    void toggleRecording()
    {
        if (recorder != nullptr)
        {
            std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> finished;
            {
                const juce::SpinLock::ScopedLockType l (recorderLock);
                finished = std::move (recorder);
            }
            surface.recording = false;
            return;
        }

        const auto folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Dimma");
        auto* d = devices.getCurrentAudioDevice();
        if (d == nullptr || ! folder.createDirectory())
            return;
        const auto file = folder.getNonexistentChildFile (juce::Time::getCurrentTime().formatted ("Dimma %Y-%m-%d %H.%M.%S"), ".wav", false);
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        if (stream == nullptr)
            return;
        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (d->getCurrentSampleRate())
                                                                                                      .withNumChannels (2)
                                                                                                      .withBitsPerSample (24));
        if (writer == nullptr)
            return;
        if (! disk.isThreadRunning())
            disk.startThread();
        auto next = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), disk, 1 << 17);
        const juce::SpinLock::ScopedLockType l (recorderLock);
        recorder = std::move (next);
        surface.recording = true;
    }

    DimmaProcessor synth;
    Surface surface;
    juce::AudioDeviceManager devices;
    std::unique_ptr<juce::PropertiesFile> settings;

private:
    //==============================================================================
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { player.audioDeviceAboutToStart (d); }
    void audioDeviceStopped() override { player.audioDeviceStopped(); }
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                           const juce::AudioIODeviceCallbackContext& context) override
    {
        player.audioDeviceIOCallbackWithContext (in, numIn, out, numOut, n, context);
        const juce::SpinLock::ScopedTryLockType l (recorderLock);
        if (l.isLocked() && recorder != nullptr && numOut >= 2)
            recorder->write (out, n);
    }

    //==============================================================================
    void openMidi()
    {
        const auto available = juce::MidiInput::getAvailableDevices();
        const auto isIn = [] (const auto& list, const String& id) { return std::any_of (list.begin(), list.end(), [&] (const auto& d) { return d.identifier == id; }); };

        for (size_t i = inputs.size(); i-- > 0;)
            if (! isIn (available, inputs[i]->getIdentifier()))
            {
                if (inputs[i].get() == panelInput)
                {
                    panelInput = nullptr;
                    surface.send = nullptr;
                    surface.disconnect();
                    panelOutput.reset();
                }
                inputs.erase (inputs.begin() + (std::ptrdiff_t) i);
            }

        for (const auto& d : available)
        {
            const bool panel = Surface::isPort (d.name);
            if (std::any_of (inputs.begin(), inputs.end(), [&] (const auto& in) { return in->getIdentifier() == d.identifier; })
                || (! panel && d.name.containsIgnoreCase ("LCXL3")) // its other port would only send stray controllers
                || (panel && panelInput != nullptr))
                continue;

            if (panel)
            {
                for (const auto& out : juce::MidiOutput::getAvailableDevices())
                    if (Surface::isPort (out.name) && panelOutput == nullptr)
                        panelOutput = juce::MidiOutput::openDevice (out.identifier);
                if (panelOutput == nullptr)
                    continue;
            }

            auto in = juce::MidiInput::openDevice (d.identifier, this);
            if (in == nullptr)
                continue;
            if (panel)
                panelInput = in.get();
            in->start();
            inputs.push_back (std::move (in));
            if (panel)
            {
                surface.send = [this] (const juce::MidiMessage& m) { if (panelOutput != nullptr) panelOutput->sendMessageNow (m); };
                surface.connect();
            }
        }
    }

    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& m) override
    {
        if (source == panelInput)
            surface.receive (m);
        else
            player.handleIncomingMidiMessage (source, m);
    }

    //==============================================================================
    void timerCallback() override
    {
        surface.tick();
        ++ticks;
        if (ticks % 180 == 0)
            openMidi();
        if (ticks % 90 == 0)
            followOutput();
        if (ticks % 1800 == 0)
            save();
    }

    // Goes where the system's sound goes, until an output is chosen in Audio.
    void followOutput()
    {
        auto* type = devices.getCurrentDeviceTypeObject();
        if (type == nullptr || devices.createStateXml() != nullptr)
            return;
        const auto name = type->getDeviceNames (false)[type->getDefaultDeviceIndex (false)];
        auto setup = devices.getAudioDeviceSetup();
        if (name.isEmpty() || (setup.outputDeviceName == name && devices.getCurrentAudioDevice() != nullptr))
            return;
        setup.outputDeviceName = name;
        setup.inputDeviceName = {};
        setup.sampleRate = 0;
        setup.bufferSize = 128;
        devices.setAudioDeviceSetup (setup, false);
    }

    void save()
    {
        juce::MemoryBlock sound;
        synth.getStateInformation (sound);
        settings->setValue ("sound", sound.toBase64Encoding());
        settings->setValue ("root", surface.root.load());
        settings->setValue ("scale", surface.scale.load());
        settings->setValue ("octave", surface.octave.load());
        settings->setValue ("page", surface.page);
        if (const auto audio = devices.createStateXml())
            settings->setValue ("audio", audio.get());
        settings->saveIfNeeded();
    }

    juce::AudioProcessorPlayer player;
    std::vector<std::unique_ptr<juce::MidiInput>> inputs;
    std::unique_ptr<juce::MidiOutput> panelOutput;
    std::atomic<juce::MidiInput*> panelInput { nullptr };
    juce::MidiDeviceListConnection midiWatch;
    juce::TimeSliceThread disk { "Dimma recorder" };
    juce::SpinLock recorderLock;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> recorder;
    int ticks = 0;
};

//==============================================================================
// The controller drawn on the screen, with what everything on it does right now.
class Map final : public juce::Component
{
public:
    explicit Map (Surface& s) : surface (s) {}

    void mouseDown (const juce::MouseEvent&) override { setVisible (false); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colour::ground);
        const auto line = [&] (const String& s, juce::Rectangle<float> r, juce::Colour c, float size, bool bold)
        {
            g.setColour (c);
            g.setFont (bold ? Look::semi (size) : Look::medium (size));
            g.drawText (s, r, juce::Justification::centred, true);
        };

        g.setColour (colour::text);
        g.setFont (Look::semi (22.0f));
        g.drawText ("Launch Control XL 3", 20, 16, 500, 30, juce::Justification::centredLeft, false);
        g.setFont (Look::medium (15.0f));
        g.setColour (colour::label);
        g.drawText ("Page " + String (surface.page + 1) + ", " + Surface::pageName (surface.page) + ". Click anywhere to close.",
                    20, 44, 700, 22, juce::Justification::centredLeft, false);

        constexpr float left = 220.0f, width = 120.0f;
        for (int i = 0; i < Surface::numKnobs; ++i)
        {
            const auto& c = Surface::knob (surface.page, i);
            const juce::Rectangle<float> cell (left + width * (float) (i % 8), 84.0f + 108.0f * (float) (i / 8), width, 100.0f);
            const auto dial = cell.withSizeKeepingCentre (38.0f, 38.0f).withY (cell.getY() + 4.0f);
            const float from = -2.4f, to = from + 4.8f * surface.position (c);
            juce::Path ring, value;
            ring.addCentredArc (dial.getCentreX(), dial.getCentreY(), 19.0f, 19.0f, 0.0f, from, -from, true);
            value.addCentredArc (dial.getCentreX(), dial.getCentreY(), 19.0f, 19.0f, 0.0f, from, to, true);
            g.setColour (colour::track);
            g.strokePath (ring, juce::PathStrokeType (4.0f));
            g.setColour (surface.lastTouched == 13 + i ? colour::lamp : juce::Colour (c.colour));
            g.strokePath (value, juce::PathStrokeType (4.0f));
            line (String (c.section), cell.withTop (cell.getY() + 46.0f).withHeight (16.0f), colour::label, 12.5f, false);
            line (c.name, cell.withTop (cell.getY() + 61.0f).withHeight (18.0f), colour::text, 14.5f, true);
            line (surface.valueText (c), cell.withTop (cell.getY() + 78.0f).withHeight (16.0f), colour::sea, 13.0f, false);
        }

        for (int i = 0; i < Surface::numFaders; ++i)
        {
            const auto& c = Surface::fader (i);
            const juce::Rectangle<float> cell (left + width * (float) i, 416.0f, width, 176.0f);
            const auto slot = cell.withSizeKeepingCentre (6.0f, 108.0f).withY (cell.getY() + 6.0f);
            const float y = slot.getBottom() - slot.getHeight() * surface.position (c);
            g.setColour (colour::track);
            g.fillRoundedRectangle (slot, 3.0f);
            g.setColour (surface.lastTouched == 5 + i ? colour::lamp : juce::Colour (c.colour));
            g.fillRoundedRectangle (slot.withTop (y), 3.0f);
            g.fillRoundedRectangle (slot.getCentreX() - 17.0f, y - 5.0f, 34.0f, 10.0f, 3.0f);
            line (String (c.section), cell.withTop (cell.getBottom() - 54.0f).withHeight (16.0f), colour::label, 12.5f, false);
            line (c.name, cell.withTop (cell.getBottom() - 39.0f).withHeight (18.0f), colour::text, 14.5f, true);
            line (surface.valueText (c), cell.withTop (cell.getBottom() - 22.0f).withHeight (16.0f), colour::sea, 13.0f, false);
        }

        const auto steps = surface.pads == Surface::Pads::steps;
        for (int i = 0; i < Surface::numPads; ++i)
        {
            const auto r = juce::Rectangle<float> (left + width * (float) (i % 8), 612.0f + 58.0f * (float) (i / 8), width, 50.0f).reduced (4.0f, 0.0f);
            const bool lit = surface.padLit (i);
            g.setColour (lit ? colour::lamp : colour::raised);
            g.fillRoundedRectangle (r, 4.0f);
            line ((steps ? "Step " : "") + surface.padText (i), r, lit ? colour::ground : colour::text, 15.0f, true);
        }

        // The buttons down the left side, and what Shift makes of them.
        const std::tuple<float, const char*, const char*, const char*> side[] = {
            { 92.0f,  "Page",          "Knob page 1 or 2",      "Shift: octave" },
            { 168.0f, "Track",         "Previous, next sound",  "Shift: undo, redo" },
            { 244.0f, "Record",        "Record to Music/Dimma", "Shift: randomise all" },
            { 320.0f, "Play",          "Hold on and off",       "Shift: all sound off" },
            { 420.0f, "Novation logo", "Tap the tempo",         "" },
            { 496.0f, "Shift + buttons", "1 to 12: key",        "13 to 16: scale" },
            { 606.0f, "Solo / Arm",    "Scale or piano",        "Shift: trigger mode" },
            { 670.0f, "Mute / Select", "The steps, 16 at a time", "Shift: 16 or 32 steps" } };
        for (const auto& [y, name, what, shifted] : side)
        {
            const auto text = [&] (const char* s, float dy, juce::Colour c, float size, bool bold)
            {
                g.setColour (c);
                g.setFont (bold ? Look::semi (size) : Look::medium (size));
                g.drawText (s, juce::Rectangle<float> (20.0f, y + dy, 190.0f, 18.0f), juce::Justification::centredLeft, false);
            };
            text (name, 0.0f, colour::text, 14.5f, true);
            text (what, 17.0f, colour::label, 13.5f, false);
            text (shifted, 33.0f, colour::label, 13.5f, false);
        }
    }

private:
    Surface& surface;
};

//==============================================================================
class Content final : public juce::Component, private juce::Timer
{
public:
    static constexpr int width = DimmaEditor::baseWidth, bar = 40, height = DimmaEditor::baseHeight + bar;

    explicit Content (Machine& m) : machine (m), editor (m.synth), map (m.surface)
    {
        setLookAndFeel (&look);
        setWantsKeyboardFocus (true);
        editor.setResizable (false, false);
        addAndMakeVisible (editor);
        addAndMakeVisible (stage);
        stage.setInterceptsMouseClicks (false, true);
        for (auto* c : std::initializer_list<juce::Component*> { &status, &hold, &record, &controller, &audio })
            stage.addAndMakeVisible (c);
        stage.addChildComponent (map);

        stage.addAndMakeVisible (takeBack);
        takeBack.setAlpha (0.0f);
        takeBack.onClick   = [this] { machine.surface.takeOver(); };
        hold.onClick       = [this] { machine.surface.setHold (! machine.surface.hands.hold()); };
        record.onClick     = [this] { machine.toggleRecording(); };
        controller.onClick = [this] { map.setVisible (! map.isVisible()); };
        audio.onClick      = [this] { showAudio(); };
        setSize (width, height);
        startTimerHz (30);
    }

    ~Content() override { setLookAndFeel (nullptr); }

    void showMap() { map.setVisible (true); }

    void paint (juce::Graphics& g) override { g.fillAll (colour::ground); }

    void resized() override
    {
        const float scale = juce::jmin ((float) getWidth() / (float) width, (float) getHeight() / (float) height);
        const int w = juce::roundToInt (scale * (float) width), x = (getWidth() - w) / 2;
        editor.setBounds (x, 0, w, juce::roundToInt (scale * (float) DimmaEditor::baseHeight));
        stage.setTransform (juce::AffineTransform::scale (scale).translated ((float) x, 0.0f));
        stage.setBounds (0, 0, width, height);
        map.setBounds (0, 0, width, DimmaEditor::baseHeight);
        status.setBounds (20, DimmaEditor::baseHeight + 4, 760, 26);
        takeBack.setBounds (status.getBounds());
        int right = width - 20;
        for (auto* b : { &audio, &controller, &record, &hold })
        {
            b->setBounds (right - 92, DimmaEditor::baseHeight + 4, 92, 26);
            right -= 98;
        }
    }

    // A to L play the white notes with the black ones above, Z and X change octave.
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown() || key.getModifiers().isAltDown())
            return false;
        auto& s = machine.surface;
        const int code = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());
        if (code == ' ')
            s.setHold (! s.hands.hold());
        else if (code == 'Z' || code == 'X')
            s.moveOctave (code == 'X' ? 1 : -1);
        else if (const int i = String (typing).indexOfChar ((juce::juce_wchar) code); i >= 0)
        {
            if (typed.addIfNotAlreadyThere (code))
                s.hands.press (200 + i, s.lowestC() + i);
        }
        else
            return false;
        return true;
    }

private:
    static constexpr const char* typing = "AWSEDFTGYHUJKOLP";

    void timerCallback() override
    {
        for (int i = typed.size(); --i >= 0;)
            if (! juce::KeyPress::isKeyCurrentlyDown (typed[i]) && ! juce::KeyPress::isKeyCurrentlyDown (typed[i] + 32))
            {
                machine.surface.hands.release (200 + String (typing).indexOfChar ((juce::juce_wchar) typed[i]));
                typed.remove (i);
            }

        auto& s = machine.surface;
        const String panel = ! s.isConnected() ? "Launch Control XL 3 not found. Connect it with USB."
                           : ! s.isReady()     ? "Launch Control XL 3 is in one of its own modes. Click here to take it back."
                                               : "Launch Control XL 3: page " + String (s.page + 1) + ", buttons " + s.padsText();
        status.show (panel, machine.audioText() + (s.recording ? ". Recording to Music/Dimma" : "")
                                + (s.isConnected() ? "" : ". The keys A to L play too, space holds."));
        hold.setLit (s.hands.hold());
        record.setLit (s.recording);
        controller.setLit (map.isVisible());
        if (map.isVisible())
            map.repaint();
    }

    void showAudio()
    {
        auto panel = std::make_unique<juce::AudioDeviceSelectorComponent> (machine.devices, 0, 0, 2, 2, false, false, true, false);
        panel->setSize (480, 300);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (panel.release());
        o.dialogTitle = "Audio";
        o.dialogBackgroundColour = colour::panel;
        o.componentToCentreAround = this;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    struct BarButton final : juce::Button
    {
        explicit BarButton (const String& name) : Button (name) { setMouseClickGrabsKeyboardFocus (false); }
        void setLit (bool l) { if (lit != l) { lit = l; repaint(); } }
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            g.setColour (lit || down ? colour::lamp : over ? colour::raised.brighter (0.15f) : colour::raised);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 3.0f);
            g.setColour (lit || down ? colour::ground : colour::text);
            g.setFont (Look::semi (13.5f));
            g.drawText (getName(), getLocalBounds(), juce::Justification::centred, false);
        }
        bool lit = false;
    };

    Machine& machine;
    Look look;
    DimmaEditor editor;
    juce::Component stage;
    Map map;
    HintLine status;
    BarButton takeBack { "Use the Launch Control XL 3" }, hold { "Hold" }, record { "Record" }, controller { "Controller" }, audio { "Audio" };
    juce::Array<int> typed;
};

//==============================================================================
class Window final : public juce::DocumentWindow
{
public:
    explicit Window (Machine& m) : DocumentWindow ("Dimma", colour::ground, allButtons), machine (m)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new Content (m), true);
        setResizable (true, false);
        setResizeLimits (720, 520, 4000, 3000);
        const auto saved = machine.settings->getValue ("window");
        if (saved.isEmpty() || ! restoreWindowStateFromString (saved))
        {
            if (const auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            {
                const auto room = screen->userBounds.reduced (10);
                centreWithSize (juce::jmin (getWidth(), (int) room.getWidth()), juce::jmin (getHeight(), (int) room.getHeight()));
            }
        }
        setVisible (true);
        getContentComponent()->grabKeyboardFocus();
    }

    ~Window() override { machine.settings->setValue ("window", getWindowStateAsString()); }

    void activeWindowStatusChanged() override
    {
        DocumentWindow::activeWindowStatusChanged();
        if (isActiveWindow())
            machine.surface.takeOver();
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

private:
    Machine& machine;
};

class App final : public juce::JUCEApplication
{
public:
    const String getApplicationName() override    { return "Dimma"; }
    const String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override    { return false; }

    void initialise (const String& arguments) override
    {
        machine = std::make_unique<Machine>();
        if (arguments.contains ("--check")) // does the controller answer, and is there sound?
        {
            juce::Timer::callAfterDelay (3000, [this]
            {
                const auto& s = machine->surface;
                std::cout << "controller: " << (s.isReady() ? "ready" : s.isConnected() ? "connected, not in DAW mode" : "not found") << "\n"
                          << machine->audioText() << "\n";
                if (auto* d = machine->devices.getCurrentAudioDevice())
                    std::cout << d->getCurrentSampleRate() << " Hz, " << d->getCurrentBufferSizeSamples() << " samples\n";
                std::cout << std::flush;
                quit();
            });
            return;
        }
        window = std::make_unique<Window> (*machine);
        if (arguments.contains ("--map"))
            dynamic_cast<Content*> (window->getContentComponent())->showMap();
    }
    void shutdown() override
    {
        window.reset();
        machine.reset();
    }
    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<Machine> machine;
    std::unique_ptr<Window> window;
};
} // namespace dimma

START_JUCE_APPLICATION (dimma::App)
