// Offline tests: the real plug-in is driven by a pretend host and the audio it
// makes is measured.
//
//   DimmaTests                    run everything
//   DimmaTests <group> ...        run some of it, see the bottom of this file
//   DimmaTests render <folder>    write a wav per factory preset, with levels
//   DimmaTests shot <file.png>    draw the editor while it plays
//   DimmaTests phone <folder>     write data.js for the phone app, and answers to check it against

#include "../Mobile/Core.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Presets.h"
#include "Surface.h"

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
        r.set ("pattern", 24.0f); // Every third: steps 1 4 7 10 13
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
        const auto take = [] (float human, int block)
        {
            Rig r (48000.0, block);
            blips (r);
            r.set ("pattern", 46.0f);
            r.set ("human", human);
            r.host.bpm = 120.0;
            return r.run (4.0, { { 0.0, 48, 100 } });
        };
        const auto loose = take (1.0f, 512);
        const auto found = onsets (loose, 0.01f, (int) (0.06 * 48000));
        double least = 1.0, most = 0.0;
        for (size_t i = 0; i < found.size(); ++i)
        {
            const double late = found[i] / 48000.0 - 0.125 * (double) i;
            least = juce::jmin (least, late);
            most = juce::jmax (most, late);
        }
        check (found.size() == 32 && least > -0.002 && most > 0.015 && most < 0.034,
               "humanize: every step is there, " + juce::String (least * 1000.0, 1) + " to " + juce::String (most * 1000.0, 1) + " ms late");
        check (onsets (take (1.0f, 64), 0.01f, (int) (0.06 * 48000)).size() == found.size()
                   && std::abs (onsets (take (1.0f, 64), 0.01f, (int) (0.06 * 48000)).back() - found.back()) <= 1, "humanize is the same whatever the block size");

        Rig r;
        blips (r);
        r.set ("pattern", 46.0f);
        r.host.bpm = 120.0;
        int count = 0;
        for (int i = 0; i < 16; ++i) // turned all the time while it plays
        {
            r.set ("human", (float) (i % 5) * 0.25f);
            r.set ("swing", (float) (i % 3) * 0.5f);
            count += (int) onsets (r.run (0.25, i == 0 ? std::vector<NoteEvent> { { 0.0, 48, 100 } } : std::vector<NoteEvent> {}), 0.01f, (int) (0.03 * 48000)).size();
        }
        check (count >= 26 && count <= 33, "turning swing and humanize while it plays does not double the steps (" + juce::String (count) + " of 32)");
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
        r.set ("pattern", 24.0f);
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

void testLength()
{
    std::cout << "16 and 32 steps\n";
    {
        Rig r;
        blips (r);
        r.set ("pattern", 0.0f); // One hit
        r.host.bpm = 240.0;      // a sixteenth is 1/16 s, 32 of them 2 s
        r.synth.setPatternLength (32);
        r.synth.setStep (16, stepOff);
        r.synth.setStep (27, stepAccent);
        const auto found = onsets (r.run (3.9, { { 0.0, 48, 100 } }), 0.01f, 2000);
        const int expected[] = { 0, 27, 32, 59 };
        bool ok = found.size() == 4;
        for (size_t i = 0; ok && i < 4; ++i)
            ok = std::abs (found[i] / 48000.0 - expected[i] / 16.0) < 0.0015;
        check (ok, "the second half plays its own steps, and it all comes round after 32");
    }
    {
        Rig a, b;
        b.synth.setPatternLength (32);
        const auto x = a.run (4.5, { { 0.0, 48, 100 } }), y = b.run (4.5, { { 0.0, 48, 100 } });
        float apart = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            apart = juce::jmax (apart, std::abs (x.getSample (0, i) - y.getSample (0, i)));
        check (apart <= 0.0f && b.synth.isModified(), "going to 32 changes nothing you hear until a step is changed");
        const auto before = b.synth.currentSteps();
        b.synth.setPatternLength (16);
        check (b.synth.currentSteps() == a.synth.currentSteps(), "and back to 16 is the first half");
        b.synth.undo();
        check (b.synth.currentSteps() == before, "undo brings the second half back");
    }
    {
        Rig r;
        r.synth.setPatternLength (32);
        r.synth.setStep (20, stepGhost);
        const auto steps = r.synth.currentSteps();
        juce::MemoryBlock data;
        r.synth.getStateInformation (data);
        const auto file = juce::File::createTempFile (".dimma");
        r.synth.savePresetFile (file);
        Rig project, preset;
        project.synth.setStateInformation (data.getData(), (int) data.getSize());
        preset.synth.loadPresetFile (file);
        check (project.synth.currentSteps() == steps && preset.synth.currentSteps() == steps, "32 steps are saved in projects and presets");
        juce::String text;
        for (int i = 0; i < 32; ++i)
            text << steps[i];
        file.replaceWithText (file.loadFileAsString().replace (text, "3000200010002000"));
        preset.synth.loadPresetFile (file);
        check (preset.synth.currentSteps().length == 16 && preset.synth.currentSteps()[0] == stepAccent && preset.synth.currentSteps()[4] == stepNormal, "presets from before, with 16, still load");
        file.deleteFile();
    }
    {
        Dice dice;
        bool different = true, sized = true;
        for (int seed = 0; seed < 500; ++seed)
        {
            dice.random.setSeed (seed);
            const auto s = dice.pattern (32);
            different = different && ! (s == s.withLength (16).withLength (32));
            sized = sized && dice.pattern (16).length == 16 && s.length == 32;
        }
        check (different && sized, "Generate makes 32 steps that are never the same 16 twice");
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
        const float chords = peak (out, 0.0, 2.0, 48000), howl = peak (out, 28.0, 30.0, 48000);
        check (howl > 0.02f && howl < 0.8f * chords && allFinite (out), "110% feedback sustains on its own but stays under the chords (" + juce::String (howl, 2) + " against " + juce::String (chords, 2) + ")");
        r.synth.panic();
        check (peak (r.run (1.0, {}), 0.05, 1.0, 48000) < 1.0e-4f, "Panic stops it");

        r.run (6.0, { { 0.0, 48, 127 }, { 2.0, 48, 0 } });
        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer off;
        off.addEvent (juce::MidiMessage::allSoundOff (1), 0);
        r.synth.processBlock (block, off);
        check (peak (r.run (1.0, {}), 0.05, 1.0, 48000) < 1.0e-4f, "and so does All Sound Off from the host");
    }

    // Pressed while the chord is sounding, nothing of it may slip into the echo.
    for (const bool fromHost : { false, true })
    {
        float left = 0.0f, jump = 0.0f, usual = 0.0f;
        for (int i = 0; i < 12; ++i)
        {
            Rig r;
            r.synth.loadFactoryPreset (i);
            r.set ("dlMix", 0.6f);
            r.set ("dlFb", 1.0f);
            r.set ("rvMix", 0.6f);
            r.set ("dust", 0.5f);
            const auto before = r.run (1.0 + 0.037 * i, { { 0.0, 48, 127 } });
            juce::AudioBuffer<float> block (2, 512);
            juce::MidiBuffer off;
            const int at = fromHost ? 40 * i : 0;
            if (fromHost)
                off.addEvent (juce::MidiMessage::allSoundOff (1), at);
            else
            {
                r.synth.panic();
                off.addEvent (juce::MidiMessage::noteOff (1, 48), 0);
            }
            r.synth.processBlock (block, off);

            float last = before.getSample (0, before.getNumSamples() - 1);
            for (int k = before.getNumSamples() - 9600; k < before.getNumSamples(); ++k)
                usual = juce::jmax (usual, std::abs (before.getSample (0, k) - before.getSample (0, k - 1)));
            for (int k = 0; k < 512; ++k)
                jump = juce::jmax (jump, std::abs (block.getSample (0, k) - std::exchange (last, block.getSample (0, k))));
            left = juce::jmax (left, peak (r.run (1.5, {}), 0.01, 1.5, 48000));
        }
        check (left < 1.0e-4f && jump <= usual, juce::String (fromHost ? "All Sound Off" : "Panic") + " in the middle of a chord leaves nothing behind (" + juce::String (left, 6)
               + "), without a click (" + juce::String (jump, 3) + ", the chords move by up to " + juce::String (usual, 3) + ")");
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
        const auto named = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String::fromUTF8 ("Min \xc3\xa5\xc3\xa4\xc3\xb6.dimma"));
        r.synth.savePresetFile (named);
        named.deleteFile();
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
        check (r.synth.presetName() == juce::String::fromUTF8 ("Min \xc3\xa5\xc3\xa4\xc3\xb6"), "and the preset name");

        // A host may leave a switch or a list somewhere between two positions.
        juce::Random random (7);
        worst = 0.0f;
        for (int round = 0; round < 20; ++round)
        {
            for (auto* p : r.synth.getParameters())
                p->setValueNotifyingHost (random.nextFloat());
            r.synth.setStateInformation (data.getData(), (int) data.getSize());
            for (size_t i = 0; i < before.size(); ++i)
                worst = juce::jmax (worst, std::abs (r.synth.getParameters()[(int) i]->getValue() - before[i]));
        }
        check (worst < 0.0001f, "whatever the knobs were set to before (" + juce::String (worst, 3) + ")");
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

// The lowest note that is clearly sounding.
int lowestSounding (const juce::AudioBuffer<float>& b, double from, double length)
{
    double loudest = 0.0;
    std::array<double, 128> e {};
    for (int n = 30; n < 90; ++n)
        loudest = juce::jmax (loudest, e[(size_t) n] = energyAt (b, noteHz (n), (int) (from * 48000), (int) (length * 48000), 48000));
    for (int n = 30; n < 90; ++n)
        if (e[(size_t) n] > 0.4 * loudest)
            return n;
    return -1;
}

double decibels (double ratio) { return 20.0 * std::log10 (juce::jmax (1.0e-9, ratio)); }

void testPlayingLikeAPerson()
{
    std::cout << "Keys that are not quite on time\n";
    for (const auto& [from, to] : { std::pair (57, 62), { 62, 57 } })
    {
        juce::String wrong;
        for (double overlap : { -0.010, -0.002, 0.001, 0.005, 0.012, 0.020, 0.030 })
            for (double early : { -0.012, 0.0, 0.010 })
            {
                Rig r;
                r.plain();
                r.set ("waveA", 4.0f); // sine
                r.set ("decay", 1.0f);
                // Bar two starts at 2 s; the new key comes around then, the old one goes a little later.
                const double press = 2.0 - early;
                const auto out = r.run (2.5, { { 0.0, from, 100 }, { press, to, 100 }, { press + overlap, from, 0 } });
                if (lowestSounding (out, 2.07, 0.25) != to)
                    wrong << " " << juce::roundToInt (overlap * 1000) << "/" << juce::roundToInt (early * 1000);
            }
        check (wrong.isEmpty(), juce::String (to > from ? "a higher" : "a lower") + " key takes over on the beat, with gaps and overlaps up to 30 ms" + wrong);
    }

    {
        Rig r;
        blips (r);
        r.set ("pattern", 0.0f);
        const auto out = r.run (1.0, { { 0.0, 45, 100 }, { 0.0, 57, 100 }, { 0.02, 45, 0 } });
        check (onsets (out, 0.01f, 480).size() <= 2, "a short chord does not stutter");
    }

    // MIDI trigger: three fingers, one chord
    {
        Rig one, three;
        for (auto* r : { &one, &three })
        {
            r->plain();
            r->set ("waveA", 4.0f);
            r->set ("trigger", 1.0f);
        }
        const auto a = one.run (0.6, { { 0.1, 45, 100 } }), b = three.run (0.6, { { 0.1, 52, 100 }, { 0.104, 45, 100 }, { 0.109, 57, 100 } });
        const double change = decibels (loudness (b, 48000) > -90 ? std::pow (10.0, (loudness (b, 48000) - loudness (a, 48000)) / 20.0) : 0.0);
        check (lowestSounding (b, 0.2, 0.3) == 45 && std::abs (change) < 1.0, "MIDI trigger: keys pressed together make one chord on the lowest (" + juce::String (change, 1) + " dB)");
    }

    // Stop with a key down
    for (int pattern : { 0, 46 })
    {
        Rig r;
        blips (r);
        r.set ("pattern", (float) pattern);
        r.run (0.30, { { 0.0, 48, 100 } });
        r.host.playing = false;
        const auto after = r.run (1.5, { { 1.0, 48, 0 }, { 1.2, 48, 100 } });
        check (peak (after, 0.12, 1.19, 48000) < 0.001f && peak (after, 1.2, 1.3, 48000) > 0.05f, "pressing stop with a key down is silent, and the next key starts afresh");
    }

    // The sub belongs to the root whatever the voicing
    for (int inversion = 0; inversion < 4; ++inversion)
    {
        Rig r;
        r.plain();
        r.set ("waveA", 4.0f);
        r.set ("sub", 1.0f);
        r.set ("inversion", (float) inversion);
        r.set ("decay", 5.0f);
        const auto out = r.run (1.2, { { 0.0, 57, 100 } });
        const double root = energyAt (out, noteHz (45), 4800, 48000, 48000), third = energyAt (out, noteHz (48), 4800, 48000, 48000);
        check (root > 10.0 * third, "sub plays the root in inversion " + juce::String (inversion));
    }
}

void testBypass()
{
    std::cout << "Bypass\n";
    Rig r;
    r.set ("dlFb", 0.9f);
    r.set ("pattern", 46.0f);
    r.run (1.0, { { 0.0, 48, 100 } });

    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer midi;
    r.synth.processBlockBypassed (block, midi);
    float jump = 0.0f;
    for (int i = 1; i < 512; ++i)
        jump = juce::jmax (jump, std::abs (block.getSample (0, i) - block.getSample (0, i - 1)));
    check (jump < 0.2f && std::abs (block.getSample (0, 511)) < 1.0e-6f, "fades out");

    midi.addEvent (juce::MidiMessage::noteOff (1, 48), 10); // let go while bypassed
    r.synth.processBlockBypassed (block, midi);
    check (block.getMagnitude (0, 512) < 1.0e-6f, "stays silent");
    check (peak (r.run (2.0, {}), 0.0, 2.0, 48000) < 1.0e-4f, "comes back without stuck notes or old echoes");
    check (peak (r.run (0.5, { { 0.0, 48, 100 } }), 0.0, 0.5, 48000) > 0.05f, "and plays again");
}

void testEvenness()
{
    std::cout << "Evenness\n";

    // Every strike should have the same bottom end.
    for (int preset : { 0, 1, 11 })
    {
        Rig r;
        r.synth.loadFactoryPreset (preset);
        for (auto* id : { "dlMix", "rvMix", "phMix", "lfoDepth", "prob" })
            r.set (id, juce::String (id) == "prob" ? 1.0f : 0.0f);
        r.set ("pattern", 38.0f);
        r.set ("lowCut", 20.0f);
        r.set ("accent", 0.0f);
        const int root = 45 + 12 * juce::roundToInt (r.synth.value ("octave"));
        const auto out = r.run (12.0, { { 0.0, 45, 100 } });
        double lo = 1.0e9, hi = 0.0;
        for (int beat = 1; beat < 23; ++beat)
        {
            const double e = energyAt (out, noteHz (root), beat * 24000 + 1200, 9600, 48000);
            lo = juce::jmin (lo, e);
            hi = juce::jmax (hi, e);
        }
        check (decibels (hi / lo) < 3.0, "root note varies " + juce::String (decibels (hi / lo), 1) + " dB between strikes in " + juce::String::fromUTF8 (factoryPresets()[(size_t) preset].name));
    }

    // Left and right
    for (float ping : { 0.0f, 0.5f, 1.0f })
    {
        Rig r;
        r.set ("dlPing", ping);
        r.set ("open", 1.0f);
        r.set ("pattern", 24.0f);
        const auto out = r.run (24.0, { { 0.0, 48, 100 } });
        const double lean = decibels (out.getRMSLevel (0, 0, out.getNumSamples()) / out.getRMSLevel (1, 0, out.getNumSamples()));
        check (std::abs (lean) < 0.7, "sits in the middle with ping-pong at " + juce::String (juce::roundToInt (ping * 100)) + "% (" + juce::String (lean, 2) + " dB)");
    }

    // Changing the colour should not change the level much.
    const auto level = [] (std::initializer_list<std::pair<const char*, float>> values)
    {
        Rig r;
        for (auto& [id, v] : values)
            r.set (id, v);
        r.set ("dlMix", 0.0f);
        r.set ("rvMix", 0.0f);
        r.set ("lowCut", 20.0f);
        return loudness (r.run (3.0, { { 0.0, 48, 100 } }), 48000);
    };
    const float lowpass = level ({ { "fltMode", 0.0f } }), band = level ({ { "fltMode", 1.0f } }), high = level ({ { "fltMode", 2.0f } });
    check (std::abs (band - lowpass) < 5.0f && std::abs (high - lowpass) < 6.5f, "filter modes: lowpass " + juce::String (lowpass, 1) + ", bandpass " + juce::String (band, 1) + ", highpass " + juce::String (high, 1) + " dB");

    juce::String detail;
    float lo = 100.0f, hi = -100.0f;
    for (int type = 0; type < 4; ++type)
        for (float drive : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            const float l = level ({ { "distType", (float) type }, { "drive", drive }, { "distMix", 1.0f }, { "distTone", 16000.0f } });
            lo = juce::jmin (lo, l);
            hi = juce::jmax (hi, l);
            detail << " " << juce::String (l, 1);
        }
    check (hi - lo < 4.0f, "drive changes the level by " + juce::String (hi - lo, 1) + " dB at most, over all four types:" + detail);

    // Dice
    Rig r;
    int far = 0;
    lo = 100.0f;
    hi = -100.0f;
    constexpr int rolls = 40;
    for (int i = 0; i < rolls; ++i)
    {
        r.synth.randomiseAll();
        r.synth.reset();
        const float l = loudness (r.run (4.0, { { 0.0, 48, 100 } }), 48000);
        far += l < -26.0f || l > -9.0f ? 1 : 0;
        lo = juce::jmin (lo, l);
        hi = juce::jmax (hi, l);
    }
    check (far == 0, "Randomise all, " + juce::String (rolls) + " times: between " + juce::String (lo, 1) + " and " + juce::String (hi, 1) + " dB");
}

void testSound()
{
    std::cout << "Sound\n";
    {
        // With B at the same pitch, everything real is a multiple of the note.
        double worst = -200.0;
        juce::String detail;
        for (int note : { 60, 72, 84 })
        {
            Rig r;
            r.plain();
            r.set ("chord", (float) thruChord);
            r.set ("fm", 0.5f);
            r.set ("pattern", 0.0f);
            r.set ("decay", 10.0f);
            const auto out = r.run (1.6, { { 0.0, note, 100 } });

            constexpr int order = 15, size = 1 << order;
            juce::dsp::FFT fft (order);
            juce::dsp::WindowingFunction<float> window ((size_t) size, juce::dsp::WindowingFunction<float>::blackmanHarris);
            std::vector<float> d ((size_t) size * 2);
            std::copy_n (out.getReadPointer (0) + 24000, size, d.begin());
            window.multiplyWithWindowingTable (d.data(), (size_t) size);
            fft.performFrequencyOnlyForwardTransform (d.data(), true);

            // The odd fold-back lands right on a harmonic; the rest shows up in between.
            const double f = noteHz (note) * size / 48000.0;
            double real = 0.0, folded = 0.0;
            for (int bin = 20; bin < size / 2; ++bin)
            {
                const double away = std::abs (bin - f * std::round (bin / f));
                const double e = (double) d[(size_t) bin] * d[(size_t) bin];
                if (away < 0.12 * f)     real += e;
                else if (away > 0.2 * f) folded += e;
            }
            worst = juce::jmax (worst, 0.5 * decibels (folded / real));
            detail << " " << juce::String (0.5 * decibels (folded / real), 1);
        }
        check (worst < -38.0, "frequency modulation folds back " + juce::String (worst, 1) + " dB below the sound:" + detail);
    }
    {
        // Crush at full drive: the tail should thin out, not be switched off.
        Rig r;
        r.plain();
        r.set ("pattern", 0.0f);
        r.set ("decay", 5.0f);
        r.set ("distType", 3.0f);
        r.set ("drive", 1.0f);
        r.set ("distMix", 1.0f);
        const auto out = r.run (1.9, { { 0.0, 48, 100 } });
        const double early = out.getRMSLevel (0, 4800, 4800), late = out.getRMSLevel (0, 67200, 4800);
        check (decibels (late / early) > -40.0 && decibels (late / early) < -6.0, "Crush lets a tail fade (" + juce::String (decibels (late / early), 1) + " dB after 1.3 s)");
    }
    {
        // How far single tones stick out of the reverb tail, at each size.
        juce::String sizes;
        double worst = 0.0;
        for (float size : { 0.0f, 0.5f, 1.0f })
        {
            Rig r;
            r.synth.setValue ("rvSize", size);
            r.synth.setValue ("rvMix", 1.0f);
            r.synth.setValue ("rvDecay", 3.0f);
            r.synth.setValue ("dlMix", 0.0f);
            r.synth.setValue ("phMix", 0.0f);
            r.synth.setValue ("waveA", (float) dsp::noise);
            r.synth.setValue ("mixAB", 0.0f);
            r.synth.setValue ("fltMode", 0.0f);
            r.synth.setValue ("cutoff", 16000.0f);
            r.synth.setValue ("reso", 0.0f);
            r.synth.setValue ("decay", 0.08f);
            r.synth.setValue ("pattern", 0.0f);
            const auto out = r.run (1.9, { { 0.0, 48, 100 } });

            constexpr int order = 15, n = 1 << order;
            juce::dsp::FFT fft (order);
            juce::dsp::WindowingFunction<float> window ((size_t) n, juce::dsp::WindowingFunction<float>::hann);
            std::vector<float> d ((size_t) n * 2);
            std::copy_n (out.getReadPointer (0) + 48000, n, d.begin());
            window.multiplyWithWindowingTable (d.data(), (size_t) n);
            fft.performFrequencyOnlyForwardTransform (d.data(), true);
            const auto bin = [] (double hz) { return (std::ptrdiff_t) (hz * n / 48000.0); };
            double sticksOut = 0.0;
            for (double from = 200.0; from < 3000.0; from += 150.0) // against its neighbours, since the tail is not flat
            {
                std::vector<float> band (d.begin() + bin (from), d.begin() + bin (from + 300.0));
                const float top = *std::max_element (band.begin(), band.end());
                std::nth_element (band.begin(), band.begin() + (std::ptrdiff_t) band.size() / 2, band.end());
                sticksOut = juce::jmax (sticksOut, decibels (top / band[band.size() / 2]));
            }
            worst = juce::jmax (worst, sticksOut);
            sizes << " " << juce::String (sticksOut, 0);
        }
        check (worst < 26.0, "no reverb size rings: strongest tone over the middle one," + sizes + " dB");
    }
    {
        // The same song should bounce the same way twice.
        Rig r;
        r.synth.loadFactoryPreset (18);
        r.set ("prob", 0.5f);
        r.set ("dust", 0.0f);
        const std::vector<NoteEvent> song { { 0.0, 48, 100 }, { 3.9, 48, 0 } };
        r.synth.prepareToPlay (48000.0, 512);
        const auto first = r.run (6.0, song);
        r.synth.prepareToPlay (48000.0, 512);
        r.host.ppq = 0.0;
        const auto second = r.run (6.0, song);
        float diff = 0.0f;
        for (int i = 0; i < first.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (first.getSample (0, i) - second.getSample (0, i)));
        check (diff < 1.0e-5f, "two bounces of the same song are the same, chance and all");
    }
}

struct Listener final : juce::AudioProcessorListener
{
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { ++values; }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { changes += d.nonParameterStateChanged ? 1 : 0; }
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { ++gestures; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override {}
    int values = 0, changes = 0, gestures = 0;
};

void testHostAndHistory()
{
    std::cout << "Host and undo\n";
    {
        Rig r;
        Listener host;
        r.synth.addListener (&host);
        r.synth.setPattern (userPattern);
        host = {};
        r.synth.setStep (2, stepAccent);
        check (host.changes > 0, "editing a step tells the host the project has changed");
        host = {};
        r.synth.loadFactoryPreset (3);
        r.synth.randomiseAll();
        check (host.values > 0 && host.gestures == 0 && host.changes >= 2, "presets and dice do not pose as knob movements");
        host = {};
        r.set ("cutoff", 500.0f);
        check (host.gestures == 1, "but a knob does");
        r.synth.removeListener (&host);
    }
    {
        Rig r;
        const auto turn = [&r] (const char* id, float v) { r.synth.rememberForUndo(); r.set (id, v); };
        const float cutoff = r.synth.value ("cutoff"), reso = r.synth.value ("reso");
        turn ("cutoff", 2000.0f);
        turn ("reso", 0.7f);
        r.synth.randomiseAll();
        turn ("volume", -20.0f);

        r.synth.undo();
        check (std::abs (r.synth.value ("volume") + 3.0f) < 0.05f && r.synth.presetName() == "Untitled", "undo takes back one thing at a time");
        r.synth.undo();
        check (std::abs (r.synth.value ("cutoff") - 2000.0f) < 1.0f && std::abs (r.synth.value ("reso") - 0.7f) < 0.001f && r.synth.presetName() == "Vinga", "a roll comes off without touching what was set before it");
        r.synth.undo();
        r.synth.undo();
        check (std::abs (r.synth.value ("cutoff") - cutoff) < 1.0f && std::abs (r.synth.value ("reso") - reso) < 0.001f && ! r.synth.isModified(), "all the way back is unedited");
        r.synth.redo();
        r.synth.redo();
        check (std::abs (r.synth.value ("reso") - 0.7f) < 0.001f && r.synth.isModified() && r.synth.canRedo(), "redo goes forward again");

        juce::MemoryBlock state;
        r.synth.getStateInformation (state);
        r.synth.setStateInformation (state.getData(), (int) state.getSize());
        check (r.synth.isModified(), "a project remembers that the preset was edited");
        r.synth.undo();
        check (std::abs (r.synth.value ("reso") - 0.7f) < 0.001f, "undo does not reach back past loading a project");
    }
}

template <typename Type>
void collect (juce::Component& c, std::vector<Type*>& found)
{
    for (auto* child : c.getChildren())
    {
        if (auto* t = dynamic_cast<Type*> (child))
            found.push_back (t);
        collect (*child, found);
    }
}

void testEditor()
{
    std::cout << "Editor\n";
    Rig r;
    std::unique_ptr<juce::AudioProcessorEditor> editor (r.synth.createEditor());
    std::vector<Knob*> knobs;
    std::vector<Adjustable*> others;
    collect (*editor, knobs);
    collect (*editor, others);

    const auto knob = [&] (const juce::String& title) -> Knob&
    {
        for (auto* k : knobs)
            if (k->getTitle() == title)
                return *k;
        std::cout << "no knob called " << title << "\n";
        std::abort();
    };

    // 51 parameters: all but pattern, trigger, open and tempo are knobs.
    bool explained = knobs.size() == 47;
    bool inside = true;
    for (auto* k : knobs)
        inside = inside && k->getParentComponent()->getLocalBounds().reduced (20, 0).contains (k->getBounds());
    check (inside, "every knob is inside the window");
    for (auto* k : knobs)
        explained = explained && k->getTitle().isNotEmpty() && k->getTooltip().isNotEmpty() && k->getWantsKeyboardFocus();
    for (auto* a : others)
        explained = explained && a->getTitle().isNotEmpty() && a->getTooltip().isNotEmpty() && a->valueText().isNotEmpty();
    check (explained, "every control has a name, an explanation and can be reached from the keyboard");

    auto source = juce::Desktop::getInstance().getMainMouseSource();
    const auto drag = [&] (juce::Component& c, float from, float to, int modifiers)
    {
        const auto now = juce::Time::getCurrentTime();
        const juce::Point<float> start ((float) c.getWidth() * 0.5f, from), end ((float) c.getWidth() * 0.5f, to);
        const auto event = [&] (juce::Point<float> p, bool moved)
        {
            return juce::MouseEvent (source, p, juce::ModifierKeys (modifiers | juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, start, now, 1, moved);
        };
        c.mouseDown (event (start, false));
        c.mouseDrag (event (end, true));
        c.mouseUp (event (end, true));
    };

    auto& mix = knob ("Reverb mix");
    r.set ("rvMix", 0.2f);
    drag (mix, 60.0f, 38.0f, 0);
    const float coarse = r.synth.value ("rvMix") - 0.2f;
    r.set ("rvMix", 0.2f);
    drag (mix, 60.0f, 38.0f, juce::ModifierKeys::shiftModifier);
    const float fine = r.synth.value ("rvMix") - 0.2f;
    check (std::abs (coarse - 0.1f) < 0.005f && std::abs (fine - 0.01f) < 0.002f, "22 pixels up is " + juce::String (coarse * 100.0f, 1) + "%, with Shift " + juce::String (fine * 100.0f, 1) + "%");
    r.synth.undo();
    check (std::abs (r.synth.value ("rvMix") - 0.2f) < 0.001f, "and Undo takes a drag back");

    auto& cutoff = knob ("Cutoff");
    r.set ("cutoff", 700.0f);
    cutoff.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    check (r.synth.value ("cutoff") > 750.0f && r.synth.value ("cutoff") < 850.0f, "arrow keys turn a knob");

    cutoff.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    std::vector<juce::TextEditor*> boxes;
    collect (cutoff, boxes);
    if (boxes.size() == 1)
    {
        boxes[0]->setText ("1.2 kHz");
        boxes[0]->onReturnKey();
    }
    boxes.clear();
    collect (cutoff, boxes);
    check (std::abs (r.synth.value ("cutoff") - 1200.0f) < 2.0f && boxes.empty(), "a typed value is used (" + juce::String (r.synth.value ("cutoff"), 0) + " Hz)");

    // Presets: factory and your own in one row
    if (DimmaProcessor::userPresets().isEmpty())
    {
        const auto file = DimmaProcessor::presetFolder().getChildFile ("Zz test.dimma");
        r.synth.savePresetFile (file);
        r.synth.loadFactoryPreset (0);
        r.synth.stepPreset (-1);
        const bool wentToMine = r.synth.presetName() == "Zz test" && ! r.synth.isModified();
        r.synth.stepPreset (1);
        check (wentToMine && r.synth.presetName() == "Vinga", "the arrows reach your own presets too");
        file.deleteFile();
        if (DimmaProcessor::presetFolder().getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
            DimmaProcessor::presetFolder().deleteFile();
    }
}

void testPresets()
{
    std::cout << "Presets\n";
    bool idsOk = true, clean = true;
    float quietest = 100.0f, loudest = -100.0f, hottest = 0.0f;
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
        hottest = juce::jmax (hottest, r.synth.engine.peakBeforeLimiter());
        quietest = juce::jmin (quietest, level);
        loudest = juce::jmax (loudest, level);
    }
    check (clean, "none goes over full scale");
    check (hottest < 1.0f, "and none leans on the limiter (highest peak into it " + juce::String (hottest, 2) + ")");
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
std::array<float, dimmaNumValues> valuesInOrder (const DimmaProcessor& synth)
{
    std::array<float, dimmaNumValues> v {};
    size_t i = 0;
   #define X(name) v[i++] = synth.value (#name);
    DIMMA_PARAMETERS (X)
   #undef X
    return v;
}

std::vector<int32_t> stepsInOrder (const Steps& now) { return { now.level.begin(), now.level.begin() + now.length }; }

const std::vector<NoteEvent> phoneTune { { 0.0, 48, 100 }, { 0.75, 48, 0 }, { 0.75, 53, 100 }, { 1.5, 53, 0 } };

juce::AudioBuffer<float> phoneRender (const std::array<float, dimmaNumValues>& values, const std::vector<int32_t>& steps, int samples)
{
    juce::AudioBuffer<float> out (2, samples);
    auto* core = dimmaCreate();
    dimmaPrepare (core, 48000.0, 128);
    dimmaSet (core, values.data(), steps.data(), (int) steps.size());
    for (int pos = 0; pos < samples; pos += 128)
    {
        for (const auto& e : phoneTune)
            if ((int) (e.seconds * 48000.0) / 128 * 128 == pos)
                dimmaNote (core, e.note, e.velocity);
        dimmaRender (core, out.getWritePointer (0, pos), out.getWritePointer (1, pos), 128);
    }
    dimmaDestroy (core);
    return out;
}

// Everything the phone's screen needs to know about the settings.
juce::String phoneData()
{
    DimmaProcessor synth;
    const auto quoted = [] (const juce::String& t) { return juce::JSON::toString (juce::var (t), true); };
    const auto figure = [] (double v) { return juce::String (v, 7).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."); };
    const auto list = [&] (const auto& values) { juce::StringArray a; for (auto v : values) a.add (figure ((double) v)); return "[" + a.joinIntoString (",") + "]"; };

    juce::String js = "// Written by DimmaTests phone <folder>. Do not edit.\n\"use strict\";\nconst DATA = {\nparams: [\n";
   #define X(name) \
    { \
        auto* p = synth.apvts.getParameter (#name); \
        const auto& range = p->getNormalisableRange(); \
        js << "{id:" << quoted (#name) << ",label:" << quoted (p->getName (99)) << ",lo:" << figure (range.start) << ",hi:" << figure (range.end) \
           << ",mid:" << figure (p->convertFrom0to1 (0.5f)) << ",def:" << figure (p->convertFrom0to1 (p->getDefaultValue())); \
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) \
        { \
            juce::StringArray items; \
            for (const auto& item : c->choices) items.add (quoted (item)); \
            js << ",items:[" << items.joinIntoString (",") << "]"; \
        } \
        js << "},\n"; \
    }
    DIMMA_PARAMETERS (X)
   #undef X
    js << "],\npresets: [\n";
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
    {
        synth.loadFactoryPreset (i);
        js << "{name:" << quoted (synth.presetName()) << ",about:" << quoted (synth.presetAbout()) << ",values:" << list (valuesInOrder (synth)) << "},\n";
    }
    js << "],\npatterns: [\n";
    for (int i = 0; i < userPattern; ++i)
        js << "{name:" << quoted (juce::String::fromUTF8 (patterns[(size_t) i].name)) << ",steps:" << list (stepsInOrder (factorySteps (i))) << "},\n";
    js << "],\nchords: [\n";
    for (const auto& c : chordTypes)
        js << quoted (c.suffix) << ",\n";
    return js << "],\n};\n";
}

// Computers do not all round the last digit the same way.
bool sameButForRounding (const std::string& a, const std::string& b)
{
    const char *x = a.c_str(), *y = b.c_str();
    while (*x != 0 && *y != 0)
    {
        if (std::isdigit ((unsigned char) *x) && std::isdigit ((unsigned char) *y))
        {
            char *endX = nullptr, *endY = nullptr;
            const double p = std::strtod (x, &endX), q = std::strtod (y, &endY);
            if (std::abs (p - q) > 1.0e-5 * juce::jmax (1.0, std::abs (q)))
                return false;
            x = endX;
            y = endY;
        }
        else if (*x++ != *y++)
            return false;
    }
    return *x == *y;
}

void testPhone()
{
    std::cout << "\nPhone app\n";
    const juce::File written (DIMMA_SOURCE_DIR "/Mobile/web/data.js");
    check (sameButForRounding (written.loadFileAsString().removeCharacters ("\r").toStdString(), phoneData().toStdString()), "its list of settings and presets matches the plug-in");

    {
        auto* core = dimmaCreate();
        dimmaPrepare (core, 48000.0, 128);
        juce::AudioBuffer<float> b (2, 128);
        dimmaNote (core, 48, 100);
        for (int i = 0; i < 20; ++i)
            dimmaRender (core, b.getWritePointer (0), b.getWritePointer (1), 128);
        const bool silent = b.getMagnitude (0, 128) <= 0.0f;
        DimmaProcessor synth;
        dimmaSet (core, valuesInOrder (synth).data(), stepsInOrder (synth.currentSteps()).data(), numSteps);
        float loudest = 0.0f;
        for (int i = 0; i < 200; ++i)
        {
            dimmaRender (core, b.getWritePointer (0), b.getWritePointer (1), 128);
            loudest = juce::jmax (loudest, b.getMagnitude (0, 128));
        }
        dimmaDestroy (core);
        check (silent && std::isfinite (loudest) && loudest > 0.02f, "waits in silence for its first settings, then plays (" + juce::String (loudest, 3) + ")");
    }

    float worst = 0.0f;
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
    {
        Rig r (48000.0, 128);
        r.synth.setPlayHead (nullptr);
        r.synth.loadFactoryPreset (i);
        auto tune = phoneTune;
        for (auto& e : tune) // the phone hears its keys at the start of a block
            e.seconds = (int) (e.seconds * 48000.0) / 128 * 128 / 48000.0;
        const auto a = r.run (128 * 750 / 48000.0, tune);
        const auto b = phoneRender (valuesInOrder (r.synth), stepsInOrder (r.synth.currentSteps()), 128 * 750);
        for (int c = 0; c < 2; ++c)
            for (int n = 0; n < a.getNumSamples(); ++n)
                worst = juce::jmax (worst, std::abs (a.getSample (c, n) - b.getSample (c, n)));
    }
    {
        Rig r (48000.0, 128);
        r.synth.setPlayHead (nullptr);
        r.set ("rate", 5.0f); // 1/32, so that both halves are heard
        r.set ("tempo", 200.0f);
        r.synth.setPatternLength (32);
        for (int i = 16; i < 32; ++i)
            r.synth.setStep (i, i % 3);
        const auto a = r.run (128 * 750 / 48000.0, { { 0.0, 48, 100 } });
        auto* core = dimmaCreate();
        dimmaPrepare (core, 48000.0, 128);
        const auto steps = stepsInOrder (r.synth.currentSteps());
        dimmaSet (core, valuesInOrder (r.synth).data(), steps.data(), (int) steps.size());
        dimmaNote (core, 48, 100);
        juce::AudioBuffer<float> b (2, a.getNumSamples());
        for (int at = 0; at < b.getNumSamples(); at += 128)
            dimmaRender (core, b.getWritePointer (0, at), b.getWritePointer (1, at), 128);
        dimmaDestroy (core);
        float apart = 0.0f;
        for (int n = 0; n < a.getNumSamples(); ++n)
            apart = juce::jmax (apart, std::abs (a.getSample (0, n) - b.getSample (0, n)));
        check (steps.size() == 32 && apart < 1.0e-5f, "32 steps sound the same as in the plug-in (" + juce::String (apart, 7) + ")");
    }
    check (worst < 1.0e-5f, "every preset sounds the same as in the plug-in (" + juce::String (worst, 7) + ")");
}

// data.js for the app, and what the plug-in shows and plays, for Mobile/web/check.cjs.
int phone (const juce::File& folder)
{
    folder.createDirectory();
    folder.getChildFile ("data.js").replaceWithText (phoneData(), false, false, "\n");

    DimmaProcessor synth;
    juce::Array<juce::var> texts;
   #define X(name) \
    { \
        auto* p = synth.apvts.getParameter (#name); \
        for (int i = 0; i <= 20; ++i) \
        { \
            const float v = p->convertFrom0to1 (p->convertTo0to1 (p->convertFrom0to1 ((float) i / 20.0f))); \
            texts.add (juce::Array<juce::var> { #name, i / 20.0, v, p->getText (p->convertTo0to1 (v), 99) }); \
        } \
    }
    DIMMA_PARAMETERS (X)
   #undef X
    folder.getChildFile ("texts.json").replaceWithText (juce::JSON::toString (juce::var (texts), true));

    folder.getChildFile ("sound.f32").deleteFile();
    juce::FileOutputStream sound (folder.getChildFile ("sound.f32"));
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
    {
        synth.loadFactoryPreset (i);
        const auto out = phoneRender (valuesInOrder (synth), stepsInOrder (synth.currentSteps()), 128 * 750);
        sound.write (out.getReadPointer (0), sizeof (float) * 128 * 750);
        sound.write (out.getReadPointer (1), sizeof (float) * 128 * 750);
    }
    return 0;
}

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
            if (++ticks == 76)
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
// A pretend Launch Control XL 3, which answers like the real one.
struct Panel
{
    explicit Panel (Rig& r, int misses = 0) : rig (r), deaf (misses), surface (r.synth)
    {
        features[30] = 29; // it was last used in its own mode 16
        surface.send = [this] (const juce::MidiMessage& m)
        {
            sent.push_back (m);
            const auto* d = m.getRawData();
            if (m.getRawDataSize() == 3 && d[0] == 0x9f && d[1] == 0x0c)
                surface.receive (m);
            else if (m.getRawDataSize() == 3 && deaf > 0)
                --deaf; // the real one misses messages just after the switch
            else if (m.getRawDataSize() == 3 && d[0] == 0xb6)
            {
                features[d[1]] = d[2];
                if (d[1] == 30)
                    surface.receive (m);
            }
            else if (m.getRawDataSize() == 3 && d[0] == 0xb7)
                surface.receive ({ 0xb6, d[1], features[d[1]] });
        };
        surface.connect();
        ticks (90);
    }

    void ticks (int n)                { for (int i = 0; i < n; ++i) surface.tick(); }
    void control (int cc, int value)  { surface.receive ({ 0xbf, cc, value }); ticks (1); }
    void button (int cc, bool down)   { surface.receive ({ 0xb0, cc, down ? 127 : 0 }); ticks (1); }
    void click (int cc)               { button (cc, true); button (cc, false); }
    void shift (bool down)            { surface.receive ({ 0xb6, 63, down ? 127 : 0 }); ticks (1); }

    bool wrote (const juce::String& text) const // anywhere on the screen since the last clear
    {
        for (const auto& m : sent)
            if (m.isSysEx() && juce::String::fromUTF8 ((const char*) m.getSysExData() + 8, juce::jmax (0, m.getSysExDataSize() - 8)).contains (text)
                && m.getSysExData()[5] == 6)
                return true;
        return false;
    }

    Rig& rig;
    std::vector<juce::MidiMessage> sent;
    std::map<int, int> features;
    int deaf = 0;
    dimma::Surface surface;
};

void testPanel()
{
    std::cout << "Launch Control XL 3\n";
    Rig r;
    r.host.playing = false;
    Panel p (r);
    auto& synth = r.synth;

    check (p.surface.isReady() && p.sent.front().getRawData()[0] == 0x9f, "it is switched to DAW mode");
    std::set<int> lit;
    for (const auto& m : p.sent)
        if (m.isSysEx() && m.getSysExData()[5] == 1)
            lit.insert (m.getSysExData()[7]);
    check (lit.size() == 24 + 16 + 9 && p.wrote ("Vinga"), "all " + juce::String ((int) lit.size()) + " lights are set and the screen shows the preset");
    p.sent.clear();
    p.ticks (120);
    check (p.sent.empty(), "nothing is sent while nothing changes");

    // Every setting can be reached
    std::set<juce::String> reached { "trigger" };
    bool allKnobsWork = true;
    for (int page = 0; page < dimma::Surface::numPages; ++page)
    {
        for (int i = 0; i < dimma::Surface::numKnobs; ++i)
        {
            const auto& c = dimma::Surface::knob (page, i);
            reached.insert (c.id);
            auto* param = synth.apvts.getParameter (c.id);
            param->setValueNotifyingHost (0.0f);
            p.control (77 + i, 64 + 20);
            const float up = param->getValue();
            p.control (77 + i, 64 - 40);
            allKnobsWork = allKnobsWork && up > 0.0f && param->getValue() < up;
        }
        p.click (107);
    }
    for (int i = 0; i < dimma::Surface::numFaders; ++i)
        reached.insert (dimma::Surface::fader (i).id);
    check (allKnobsWork, "all 48 knobs turn their setting up and down");
    check ((int) reached.size() == synth.getParameters().size(), "all " + juce::String ((int) reached.size()) + " settings can be reached");

    // Faders wait until they meet the sound
    synth.loadFactoryPreset (0);
    p.ticks (1);
    const auto now = [&] { return synth.apvts.getParameter ("cutoff")->getValue(); };
    const float before = now();
    const int at = juce::roundToInt (before * 127.0f);
    p.sent.clear();
    p.control (5, at - 20);
    check (juce::exactlyEqual (now(), before) && p.wrote ("move up"), "a fader in the wrong place changes nothing, and says which way to go");
    p.control (5, at + 6);
    p.control (5, 120);
    check (std::abs (now() - 120.0f / 127.0f) < 0.005f, "once it has passed the value it takes over");
    synth.loadFactoryPreset (1);
    p.ticks (1);
    const float next = now();
    p.control (5, 119);
    check (juce::exactlyEqual (now(), next), "and has to catch it again after a new preset");

    // Notes
    synth.loadFactoryPreset (0);
    p.button (45, true);
    const bool plays = peak (r.run (0.5, {}), 0.0, 0.5, 48000.0) > 0.01f && synth.engine.displayRoot == 48;
    p.button (45, false);
    check (plays && ! p.surface.hands.any(), "the first button plays C, and lets go");
    p.click (116); // hold, with nothing played: starts by itself
    r.run (0.1, {});
    const bool started = synth.engine.displayRoot == 48;
    p.click (47);
    r.run (2.0, {});
    check (started && synth.engine.displayRoot == 51 && p.surface.hands.any(), "with hold on it keeps playing and moves to the next button");
    p.click (47);
    check (! p.surface.hands.any(), "the same button again stops it");
    p.click (45);
    synth.panic();
    p.ticks (1);
    check (! p.surface.hands.any(), "Panic in the window is noticed");
    p.click (116);

    // Steps, key, tempo
    p.click (66);
    const auto steps = synth.currentSteps();
    p.click (37);
    const auto changed = synth.currentSteps();
    check (changed[0] != steps[0] && ! p.surface.hands.any(), "in step mode the buttons change the pattern and play nothing");
    p.shift (true);
    p.click (66);
    p.shift (false);
    p.click (66);
    const auto thirtyTwo = synth.currentSteps();
    p.click (37 + 4);
    check (thirtyTwo.length == 32 && p.surface.padsText() == "Steps 17 to 32" && synth.currentSteps()[4] == thirtyTwo[4] && synth.currentSteps()[20] != thirtyTwo[20],
           "Shift and Mute/Select makes it 32 steps, and one more press shows the last 16");
    p.click (66);
    check (p.surface.pads == dimma::Surface::Pads::scale, "the press after that gives the notes back");
    p.shift (true);
    p.click (37 + 9);
    p.click (37 + 14);
    p.shift (false);
    check (p.surface.keyText() == "A major" && p.surface.padNote (8) == 45 && p.surface.padNote (10) == 49 && ! p.surface.hands.any(), "Shift and the buttons choose the key");
    p.click (65);
    check (p.surface.padNote (8) == 48 && p.surface.padNote (0) == 49 && p.surface.padNote (2) == -1, "Solo/Arm turns them into a piano");

    // Its own modes are left alone
    p.features[30] = 6;
    p.surface.receive ({ 0xb6, 30, 6 });
    p.ticks (1);
    p.sent.clear();
    synth.loadFactoryPreset (2);
    p.ticks (30);
    const bool quiet = p.sent.empty();
    p.surface.takeOver(); // coming back to the window, or a click on the line at the bottom
    p.ticks (30);
    check (p.surface.isReady() && quiet && ! p.sent.empty(), "nothing is drawn over the controller's own modes, and all comes back after");
    p.sent.clear();
    p.surface.disconnect();
    check (! p.sent.empty() && p.sent.back().getRawData()[0] == 0x9f && p.sent.back().getRawData()[2] == 0, "it is handed back when Dimma closes");

    // As it went the first time on the real thing
    bool allGood = true;
    for (int misses = 1; misses <= 12; ++misses)
    {
        Rig other;
        Panel slow (other, misses);
        slow.ticks (60);
        allGood = allGood && slow.surface.isReady() && slow.features[30] == 2 && slow.features[69] == 127 && slow.features[72] == 127 && slow.features[73] == 127;
    }
    check (allGood, "a controller that misses the first messages still ends up in the right mode, all three knob rows too");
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

    if (args.size() == 2 && args[0] == "phone")
        return phone (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));

    const std::pair<const char*, void (*)()> groups[] = {
        { "patterns", testPatterns }, { "timing", testTiming }, { "length", testLength },   { "chords", testChords },     { "playing", testTriggerAndSilence },
        { "person", testPlayingLikeAPerson }, { "bypass", testBypass }, { "delay", testDelayTime }, { "even", testEvenness },
        { "sound", testSound },       { "state", testState },     { "host", testHostAndHistory }, { "editor", testEditor },
        { "presets", testPresets },   { "abuse", testAbuse },     { "phone", testPhone },
        { "panel", testPanel } };
    for (auto& [name, run] : groups)
        if (args.isEmpty() || args.contains (name))
            run();

    std::cout << (failures == 0 ? "\nAll good\n" : "\n" + juce::String (failures) + " failed\n");
    return failures == 0 ? 0 : 1;
}
