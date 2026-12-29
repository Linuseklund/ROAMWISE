// Offline tests: the real plug-in is driven by a pretend host and the audio it
// makes is measured.
//
//   DimmaTests                    run everything
//   DimmaTests render <folder>    write a wav per factory preset, with levels
//   DimmaTests shot <file.png>    draw the editor while it plays

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Presets.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>
#include <set>

using namespace dimma;

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    failures += ok ? 0 : 1;
}

struct Host final : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = true;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        info.setIsPlaying (playing);
        return info;
    }
};

struct NoteEvent { double seconds; int note; int velocity; }; // velocity 0 = off

struct Rig
{
    DimmaProcessor synth;
    Host host;
    double sampleRate = 48000.0;
    int blockSize = 512;

    Rig (double sr = 48000.0, int block = 512) : sampleRate (sr), blockSize (block)
    {
        synth.setPlayHead (&host);
        prepare();
    }

    void prepare()
    {
        synth.setRateAndBufferSizeDetails (sampleRate, blockSize);
        synth.prepareToPlay (sampleRate, blockSize);
    }

    void set (const char* id, float v) { synth.setValue (id, v); }

    // Dry, bright and steady, so timing and pitch are easy to read off.
    void plain()
    {
        synth.loadFactoryPreset (synth.getNumPrograms() - 1);
        set ("volume", 0.0f);
    }

    juce::AudioBuffer<float> run (double seconds, std::vector<NoteEvent> notes)
    {
        const int total = (int) (seconds * sampleRate);
        juce::AudioBuffer<float> out (2, total), block (2, blockSize);
        for (int pos = 0; pos < total; pos += blockSize)
        {
            const int n = juce::jmin (blockSize, total - pos);
            juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), 2, n);
            juce::MidiBuffer midi;
            for (const auto& e : notes)
                if (const int at = (int) std::lround (e.seconds * sampleRate); at >= pos && at < pos + n)
                    midi.addEvent (e.velocity > 0 ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.velocity)
                                                  : juce::MidiMessage::noteOff (1, e.note), at - pos);
            synth.processBlock (view, midi);
            if (host.playing)
                host.ppq += n * host.bpm / 60.0 / sampleRate;
            for (int c = 0; c < 2; ++c)
                out.copyFrom (c, pos, view, c, 0, n);
        }
        return out;
    }
};

float peak (const juce::AudioBuffer<float>& b, double from, double to, double sr)
{
    const int a = juce::jlimit (0, b.getNumSamples(), (int) (from * sr)), e = juce::jlimit (a, b.getNumSamples(), (int) (to * sr));
    return b.getMagnitude (a, e - a);
}

// Rough loudness: RMS over the busiest 400 ms.
float loudness (const juce::AudioBuffer<float>& b, double sr)
{
    const int window = (int) (0.4 * sr);
    float best = 0.0f;
    for (int i = 0; i + window <= b.getNumSamples(); i += window / 2)
        best = juce::jmax (best, 0.5f * (b.getRMSLevel (0, i, window) + b.getRMSLevel (1, i, window)));
    return juce::Decibels::gainToDecibels (best);
}

bool allFinite (const juce::AudioBuffer<float>& b, float limit = 1.0f)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > limit)
                return false;
    return true;
}

// First sample louder than the threshold after each stretch of silence.
std::vector<int> onsets (const juce::AudioBuffer<float>& b, float threshold, int silence)
{
    std::vector<int> found;
    int quietFor = silence;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float a = juce::jmax (std::abs (b.getSample (0, i)), std::abs (b.getSample (1, i)));
        if (a > threshold)
        {
            if (quietFor >= silence)
                found.push_back (i);
            quietFor = 0;
        }
        else
            ++quietFor;
    }
    return found;
}

// Energy at one frequency (Goertzel).
double energyAt (const juce::AudioBuffer<float>& b, double hz, int start, int length, double sr)
{
    const double w = juce::MathConstants<double>::twoPi * hz / sr, k = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (int i = 0; i < length; ++i)
    {
        const double hann = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / length);
        const double s = 0.5 * (b.getSample (0, start + i) + b.getSample (1, start + i)) * hann + k * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    return std::sqrt (juce::jmax (0.0, s1 * s1 + s2 * s2 - k * s1 * s2)) / length;
}

double noteHz (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

// Short, sine-like blips that leave silence between steps.
void blips (Rig& r)
{
    r.plain();
    r.set ("chord", 10.0f);
    r.set ("attack", 0.001f);
    r.set ("decay", 0.05f);
    r.set ("accent", 0.0f);
}

//==============================================================================
void testPatterns()
{
    std::cout << "Patterns\n";
    std::set<std::string> shapes, names;
    bool lengths = true, hits = true;
    for (auto& p : patterns)
    {
        const std::string s = p.steps;
        lengths = lengths && s.size() == numSteps && s.find_first_not_of ("#+-.") == std::string::npos;
        hits = hits && s.find_first_of ("#+") != std::string::npos;
        shapes.insert (s);
        names.insert (p.name);
    }
    check (lengths, "all are 16 steps");
    check (hits, "none is empty");
    check (shapes.size() == patterns.size() && names.size() == patterns.size(), "all 64 differ, in name and in rhythm");
}

void testTiming()
{
    std::cout << "Timing\n";
    for (const auto& [sr, block] : { std::pair (44100.0, 512), { 48000.0, 64 }, { 96000.0, 1000 } })
    {
        Rig r (sr, block);
        blips (r);
        r.set ("pattern", 1.0f); // Dotted: steps 1 4 7 10 13
        r.host.bpm = 128.0;
        const auto out = r.run (3.75, { { 0.0, 48, 100 } }); // two bars at 128 is 3.75 s
        const auto found = onsets (out, 0.01f, (int) (0.1 * sr));

        std::vector<double> expected;
        for (int bar = 0; bar < 2; ++bar)
            for (int step : { 0, 3, 6, 9, 12 })
                expected.push_back ((bar * 16 + step) * 0.25 * 60.0 / 128.0);

        double worst = 0.0;
        if (found.size() == expected.size())
            for (size_t i = 0; i < found.size(); ++i)
                worst = juce::jmax (worst, std::abs (found[i] / sr - expected[i]) * 1000.0);
        check (found.size() == expected.size() && worst < 1.5,
               juce::String (sr, 0) + " Hz, block " + juce::String (block) + ": " + juce::String ((int) found.size()) + " of "
                   + juce::String ((int) expected.size()) + " hits, worst " + juce::String (worst, 2) + " ms");
    }

    {
        Rig r;
        blips (r);
        r.set ("pattern", 40.0f); // Eighths, played as sixteenths with swing
        r.set ("pattern", 46.0f); // Sixteenths
        r.set ("swing", 1.0f);
        const auto found = onsets (r.run (1.0, { { 0.0, 48, 100 } }), 0.01f, (int) (0.03 * 48000));
        const bool ok = found.size() >= 2 && std::abs ((found[1] - found[0]) / 48000.0 - 0.1875) < 0.0015;
        check (ok, "full swing pushes the second sixteenth halfway to the next");
    }

    {
        Rig r;
        blips (r);
        r.set ("pattern", 0.0f); // One hit, on step 1
        const auto found = onsets (r.run (1.9, { { 0.012, 48, 100 } }), 0.01f, 4800);
        check (found.size() == 1 && found[0] < (int) (0.016 * 48000), "a key 12 ms late still gets its step");
    }

    {
        Rig r;
        blips (r);
        r.host.playing = false;
        r.set ("pattern", 1.0f);
        const auto found = onsets (r.run (1.0, { { 0.21, 48, 100 } }), 0.01f, 4800);
        check (! found.empty() && std::abs (found[0] / 48000.0 - 0.21) < 0.002, "with the transport stopped, the pattern starts with the key");
    }

    {
        Rig r;
        blips (r);
        r.set ("pattern", 0.0f);
        r.run (1.0, { { 0.0, 48, 100 } });
        r.host.ppq = 0.0; // the host loops back mid-bar
        const auto found = onsets (r.run (1.0, {}), 0.01f, 4800);
        check (found.size() == 1 && found[0] < 100, "follows the host when it loops");
    }

    {
        Rig a (48000.0, 512), b (48000.0, 37);
        for (auto* r : { &a, &b })
            r->synth.loadFactoryPreset (0);
        const auto x = a.run (1.5, { { 0.0, 48, 100 } }), y = b.run (1.5, { { 0.0, 48, 100 } });
        float diff = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (x.getSample (0, i) - y.getSample (0, i)));
        check (diff < 0.02f, "same sound at any block size (largest difference " + juce::String (diff, 5) + ")");
    }
}

void testChords()
{
    std::cout << "Chords\n";
    Rig r;
    r.plain();
    r.set ("waveA", 4.0f); // sine
    r.set ("pattern", 0.0f);
    r.set ("decay", 5.0f);

    for (int type = 0; type < (int) chordTypes.size(); ++type)
    {
        r.set ("chord", (float) type);
        r.synth.reset();
        r.host.ppq = 0.0;
        const auto out = r.run (1.5, { { 0.0, 48, 127 }, { 1.4, 48, 0 } });
        const auto expected = buildChord (type, 0, false, 0, 48);
        juce::String wrong;
        double weakest = 1.0e9, strongestOther = 0.0;
        for (int n = 40; n <= 80; ++n)
        {
            const double e = energyAt (out, noteHz (n), 4800, 48000, 48000.0);
            const bool inChord = std::find (expected.notes.begin(), expected.notes.begin() + expected.count, n) != expected.notes.begin() + expected.count;
            if (inChord) weakest = juce::jmin (weakest, e);
            else         strongestOther = juce::jmax (strongestOther, e);
        }
        check (weakest > 8.0 * strongestOther, juce::String (chordTypes[(size_t) type].name) + " sounds its own notes and no others");
    }

    const auto closed = buildChord (0, 0, false, 0, 60), first = buildChord (0, 1, false, 0, 60), open = buildChord (0, 0, true, 0, 60);
    check (closed.notes[0] == 60 && first.notes[0] == 63 && first.notes[3] == 72, "first inversion moves the root up an octave");
    check (open.notes[0] == 60 && open.notes[3] == 82, "open voicing spreads the chord");

    {
        r.set ("chord", (float) thruChord);
        r.synth.reset();
        r.host.ppq = 0.0;
        const auto out = r.run (1.2, { { 0.0, 50, 100 }, { 0.001, 57, 100 }, { 0.002, 65, 100 } });
        bool ok = true;
        for (int n : { 50, 57, 65 })
            ok = ok && energyAt (out, noteHz (n), 4800, 48000, 48000.0) > 8.0 * energyAt (out, noteHz (60), 4800, 48000, 48000.0);
        check (ok, "Thru plays the notes you hold, even slightly strummed");
    }
}

void testTriggerAndSilence()
{
    std::cout << "Playing\n";
    {
        Rig r;
        const auto out = r.run (1.0, {});
        check (out.getMagnitude (0, out.getNumSamples()) < 1.0e-6f, "silent until a key is pressed");
    }
    {
        Rig r;
        r.plain();
        r.set ("trigger", 1.0f);
        r.set ("decay", 5.0f);
        const auto out = r.run (1.5, { { 0.10, 48, 100 }, { 0.60, 48, 0 } });
        check (peak (out, 0.0, 0.099, 48000) < 1.0e-5f && peak (out, 0.11, 0.2, 48000) > 0.05f, "MIDI trigger sounds with the key");
        check (peak (out, 0.45, 0.6, 48000) > 0.05f && peak (out, 0.9, 1.5, 48000) < 0.001f, "and stops with it");
    }
    {
        Rig r;
        r.set ("dlFb", 0.5f);
        r.set ("rvDecay", 2.0f);
        const auto out = r.run (16.0, { { 0.0, 48, 100 }, { 1.0, 48, 0 } });
        check (peak (out, 1.5, 2.5, 48000) > 0.005f, "echoes carry on after the key is let go");
        check (peak (out, 15.0, 16.0, 48000) < 0.001f, "and die away");
    }
    {
        Rig r;
        blips (r);
        r.set ("pattern", 46.0f);
        r.set ("prob", 0.5f);
        const auto found = onsets (r.run (16.0, { { 0.0, 48, 100 } }), 0.01f, (int) (0.03 * 48000));
        check (found.size() > 40 && found.size() < 88, "50% chance plays about half of 128 steps (" + juce::String ((int) found.size()) + ")");
    }
}

void testDelayTime()
{
    std::cout << "Delay\n";
    for (int i : { 5, 7, 8 })
    {
        Rig r;
        blips (r);
        r.set ("pattern", 0.0f);
        r.set ("dlTime", (float) i);
        r.set ("dlMix", 0.5f);
        r.set ("dlFb", 0.0f);
        r.set ("dlPing", 0.0f);
        r.set ("dlWow", 0.0f);
        r.set ("dlTone", 12000.0f);
        r.prepare(); // settle the tape at its new length
        const auto found = onsets (r.run (1.8, { { 0.0, 48, 100 } }), 0.02f, 4800);
        const double expected = delayTimes[(size_t) i].beats * 0.5;
        const double got = found.size() == 2 ? (found[1] - found[0]) / 48000.0 : -1.0;
        check (std::abs (got - expected) < 0.002, juce::String (delayTimes[(size_t) i].name) + " echoes after " + juce::String (got, 4) + " s, wants " + juce::String (expected, 4));
    }
    {
        Rig r;
        r.synth.loadFactoryPreset (8);
        r.set ("dlFb", 1.1f);
        const auto out = r.run (30.0, { { 0.0, 48, 127 }, { 2.0, 48, 0 } });
        check (peak (out, 28.0, 30.0, 48000) > 0.02f && allFinite (out), "110% feedback howls without running away (" + juce::String (peak (out, 28.0, 30.0, 48000), 2) + ")");
    }
}

void testState()
{
    std::cout << "Saving\n";
    juce::MemoryBlock data;
    std::vector<float> before;
    Steps steps;
    {
        Rig r;
        r.synth.randomiseAll();
        r.synth.generatePattern();
        r.synth.setStep (3, stepGhost);
        r.synth.presetName = juce::String::fromUTF8 ("Min \xc3\xa5\xc3\xa4\xc3\xb6");
        steps = r.synth.currentSteps();
        for (auto* p : r.synth.getParameters())
            before.push_back (p->getValue());
        r.synth.getStateInformation (data);
    }
    {
        Rig r;
        r.synth.setStateInformation (data.getData(), (int) data.getSize());
        r.synth.setCurrentProgram (r.synth.getCurrentProgram());
        float worst = 0.0f;
        for (size_t i = 0; i < before.size(); ++i)
            worst = juce::jmax (worst, std::abs (r.synth.getParameters()[(int) i]->getValue() - before[i]));
        check (worst < 0.0001f, "a saved project comes back exactly");
        check (r.synth.currentSteps() == steps, "with your own pattern");
        check (r.synth.presetName == juce::String::fromUTF8 ("Min \xc3\xa5\xc3\xa4\xc3\xb6"), "and the preset name");
    }
    {
        Rig r;
        const char junk[] = "not a preset at all";
        r.synth.setStateInformation (junk, (int) sizeof (junk));
        r.synth.setStateInformation (data.getData(), (int) data.getSize() / 2);
        check (allFinite (r.run (0.2, { { 0.0, 48, 100 } })), "damaged data is ignored");
    }
    {
        Rig r;
        const float cutoff = r.synth.value ("cutoff");
        r.synth.randomiseAll();
        r.synth.undo();
        check (juce::approximatelyEqual (r.synth.value ("cutoff"), cutoff) && r.synth.patternIndex() == 1, "undo brings the sound back");
    }
    {
        Rig r;
        const auto file = juce::File::createTempFile (".dimma");
        r.synth.loadFactoryPreset (5);
        r.synth.savePresetFile (file);
        r.synth.loadFactoryPreset (0);
        const bool loaded = r.synth.loadPresetFile (file);
        check (loaded && std::abs (r.synth.value ("fm") - 0.52f) < 0.001f, "preset files load");
        file.deleteFile();
    }
    {
        Rig r;
        bool ok = true;
        for (auto* p : r.synth.getParameters())
            for (float v : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f })
                if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    const float back = q->getValueForText (q->getText (v, 64));
                    const float real = q->convertFrom0to1 (q->convertTo0to1 (q->convertFrom0to1 (v)));
                    if (std::abs (q->convertTo0to1 (real) - back) > 0.02f)
                    {
                        ok = false;
                        std::cout << "        " << q->paramID << " " << q->getText (v, 64) << "\n";
                    }
                }
        check (ok, "values can be typed the way they are shown");
    }
}

void testPresets()
{
    std::cout << "Presets\n";
    bool idsOk = true, clean = true;
    float quietest = 100.0f, loudest = -100.0f;
    Rig ids;
    for (const auto& preset : factoryPresets())
        for (const auto& v : preset.values)
        {
            auto* p = ids.synth.apvts.getParameter (v.id);
            idsOk = idsOk && p != nullptr && p->getNormalisableRange().getRange().getStart() <= v.value && p->getNormalisableRange().getRange().getEnd() >= v.value;
        }
    check (idsOk, "every value belongs to a knob and is inside its range");

    for (int i = 0; i < ids.synth.getNumPrograms(); ++i)
    {
        Rig r;
        r.synth.loadFactoryPreset (i);
        const auto out = r.run (6.0, { { 0.0, 45, 100 } });
        const float level = loudness (out, 48000.0);
        clean = clean && allFinite (out);
        quietest = juce::jmin (quietest, level);
        loudest = juce::jmax (loudest, level);
    }
    check (clean, "none clips");
    check (loudest - quietest < 7.0f && loudest < -8.0f, "levels sit close together (" + juce::String (quietest, 1) + " to " + juce::String (loudest, 1) + " dB)");
}

void testAbuse()
{
    std::cout << "Abuse\n";
    juce::Random random (12345);
    int bad = 0;
    constexpr int rounds = 150;
    for (int i = 0; i < rounds; ++i)
    {
        const double rates[] = { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 };
        const int blocks[] = { 1, 16, 63, 512, 2048 };
        Rig r (rates[random.nextInt (5)], blocks[random.nextInt (5)]);
        r.host.bpm = 30.0 + random.nextDouble() * 250.0;
        r.host.playing = random.nextBool();
        std::vector<NoteEvent> notes;
        for (int k = 0; k < 24; ++k)
            notes.push_back ({ random.nextDouble() * 0.4, random.nextInt (128), random.nextInt (4) == 0 ? 0 : 1 + random.nextInt (127) });
        for (int pass = 0; pass < 3; ++pass)
        {
            for (auto* p : r.synth.getParameters())
                p->setValueNotifyingHost (random.nextInt (4) == 0 ? (float) random.nextInt (2) : random.nextFloat());
            r.host.ppq = random.nextDouble() * 1000.0 - 20.0;
            if (! allFinite (r.run (0.15, notes)))
                ++bad;
        }
    }
    check (bad == 0, juce::String (rounds * 3) + " random settings at odd rates and block sizes: never over full scale, never NaN");

    Rig r;
    r.synth.loadFactoryPreset (14); // supersaw
    r.set ("chord", 2.0f);
    r.set ("waveB", 5.0f);
    r.set ("fm", 0.3f);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    r.run (10.0, { { 0.0, 48, 100 } });
    const double load = (juce::Time::getMillisecondCounterHiRes() - start) / 10000.0 * 100.0;
    check (load < 40.0, "heaviest sound uses " + juce::String (load, 1) + "% of one core");
}

//==============================================================================
int render (const juce::File& folder)
{
    folder.createDirectory();
    juce::WavAudioFormat wav;
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
    {
        Rig r;
        r.host.bpm = 124.0;
        r.synth.loadFactoryPreset (i);
        const double bar = 4 * 60.0 / 124.0;
        const auto out = r.run (bar * 6, { { 0, 45, 100 }, { bar * 2, 45, 0 }, { bar * 2, 41, 100 }, { bar * 3, 41, 0 }, { bar * 3, 43, 100 }, { bar * 4, 43, 0 } });
        const auto name = juce::String (i + 1).paddedLeft ('0', 2) + " " + juce::String::fromUTF8 (factoryPresets()[(size_t) i].name);
        const auto file = folder.getChildFile (name + ".wav");
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        if (auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (24)))
            writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        std::cout << name << "  " << loudness (out, 48000.0) << " dB, peak " << out.getMagnitude (0, out.getNumSamples()) << "\n";
    }
    return 0;
}

int shot (const juce::File& file)
{
    Rig r;
    r.host.bpm = 124.0;
    r.synth.loadFactoryPreset (0);
    std::unique_ptr<juce::AudioProcessorEditor> editor (r.synth.createEditor());

    // Play in real time while the editor's own timer keeps drawing.
    struct Player final : juce::Timer
    {
        explicit Player (Rig& r) : rig (r) { rig.run (0.02, { { 0.0, 48, 100 } }); startTimer (20); }
        void timerCallback() override
        {
            rig.run (0.02, {});
            if (++ticks == 78) // step 13 of Dotted has just been struck
                juce::MessageManager::getInstance()->stopDispatchLoop();
        }
        Rig& rig;
        int ticks = 0;
    };
    {
        Player player (r);
        juce::MessageManager::getInstance()->runDispatchLoop();
    }

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat().writeImageToStream (image, stream);
    std::cout << image.getWidth() << "x" << image.getHeight() << "\n";
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const juce::StringArray args (argv + 1, argc - 1);

    if (args.size() == 2 && args[0] == "render")
        return render (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));
    if (args.size() == 2 && args[0] == "shot")
        return shot (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));

    testPatterns();
    testTiming();
    testChords();
    testTriggerAndSilence();
    testDelayTime();
    testState();
    testPresets();
    testAbuse();

    std::cout << (failures == 0 ? "\nAll good\n" : "\n" + juce::String (failures) + " failed\n");
    return failures == 0 ? 0 : 1;
}
