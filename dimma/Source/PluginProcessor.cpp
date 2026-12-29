#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "Presets.h"

namespace dimma
{
namespace
{
const juce::Identifier stateType { "DIMMA" }, stepsProperty { "steps" }, programProperty { "program" },
    nameProperty { "presetName" }, aboutProperty { "presetAbout" }, widthProperty { "editorWidth" }, modifiedProperty { "modified" };

const char* const yourPreset = "your preset";

juce::String utf8 (const char* text) { return juce::String::fromUTF8 (text); }
}

DimmaProcessor::DimmaProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, stateType, createParameterLayout())
{
   #define X(id) raw.id = apvts.getRawParameterValue (#id); jassert (raw.id != nullptr);
    DIMMA_PARAMETERS (X)
   #undef X
    jassert (getParameters().size() == 50);

    setUserSteps (factorySteps (patternIndex()));
    name  = utf8 (factoryPresets()[0].name);
    about = utf8 (factoryPresets()[0].about);
    markClean();
}

bool DimmaProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    return layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void DimmaProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, juce::jmax (16, samplesPerBlock));
    setLatencySamples (engine.latencySamples());
}

EngineParams DimmaProcessor::toEngine (const Values& v, const Steps& own)
{
    const auto index = [] (float x, size_t size) { return (size_t) juce::jlimit (0, (int) size - 1, juce::roundToInt (x)); };
    const auto whole = [] (float x) { return juce::roundToInt (x); };

    EngineParams p;
    const int pattern = whole (v.pattern);
    p.steps       = pattern < userPattern ? factorySteps (pattern) : own;
    p.stepBeats   = stepRates[index (v.rate, stepRates.size())].beats;
    p.swing       = v.swing;
    p.gate        = v.gate;
    p.accent      = v.accent;
    p.probability = v.prob;
    p.midiTrigger = whole (v.trigger) == 1;

    p.chordType = whole (v.chord);
    p.inversion = whole (v.inversion);
    p.octave    = whole (v.octave);
    p.open      = v.open > 0.5f;
    p.attack    = v.attack;
    p.decay     = v.decay;

    p.waveA = whole (v.waveA);
    p.waveB = whole (v.waveB);
    p.tuneB = whole (v.tuneB);
    p.mixAB = v.mixAB;
    p.fm    = v.fm;
    p.pulseWidth = v.pw;
    p.detune = v.detune;
    p.sub    = v.sub;

    p.filterMode = whole (v.fltMode);
    p.cutoff     = v.cutoff;
    p.resonance  = v.reso;
    p.filterEnv  = v.fltEnv;
    p.lfoRate    = v.lfoRate;
    p.lfoDepth   = v.lfoDepth;

    p.distType = whole (v.distType);
    p.drive    = v.drive;
    p.distTone = v.distTone;
    p.distMix  = v.distMix;

    p.phaserRate     = v.phRate;
    p.phaserDepth    = v.phDepth;
    p.phaserFeedback = v.phFb;
    p.phaserMix      = v.phMix;

    p.delayBeats    = (float) delayTimes[index (v.dlTime, delayTimes.size())].beats;
    p.delayFeedback = v.dlFb;
    p.delayTone     = v.dlTone;
    p.delayWow      = v.dlWow;
    p.delayPing     = v.dlPing;
    p.delayMix      = v.dlMix;

    constexpr float smallest = 0.6f; // any smaller and the reverb turns into a tuned box
    p.reverbSize  = smallest + (dsp::Reverb::maxSize - smallest) * v.rvSize;
    p.reverbDecay = v.rvDecay;
    p.reverbDamp  = v.rvDamp;
    p.reverbMix   = v.rvMix;

    p.lowCut = v.lowCut;
    p.width  = v.width;
    p.dust   = v.dust;
    p.volume = juce::Decibels::decibelsToGain (v.volume, -59.9f);
    return p;
}

void DimmaProcessor::process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool bypassed)
{
    const juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2)
        return;

    keyboard.processNextMidiBuffer (midi, 0, n, true);

    Transport transport;
    transport.bpm = raw.tempo->load();
    bool hasTempo = false;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            if (const auto bpm = position->getBpm(); bpm && *bpm > 0.0)
            {
                transport.bpm = *bpm;
                hasTempo = true;
            }
            if (const auto ppq = position->getPpqPosition())
            {
                transport.ppq = *ppq;
                transport.playing = position->getIsPlaying();
            }
        }
    displayBpm = (float) transport.bpm;
    hostHasTempo = hasTempo;

    const auto params = toEngine (currentValues(), userStepsNow());
    if (bypassed)
        engine.processBypassed (params, transport, midi, buffer.getWritePointer (0), buffer.getWritePointer (1), n);
    else
        engine.process (params, transport, midi, buffer.getWritePointer (0), buffer.getWritePointer (1), n);
    midi.clear();

    const auto scope = analyserFifo.write (juce::jmin (n, analyserFifo.getFreeSpace()));
    int read = 0;
    scope.forEach ([&] (int index)
    {
        analyserData[(size_t) index] = 0.5f * (buffer.getSample (0, read) + buffer.getSample (1, read));
        ++read;
    });
}

int DimmaProcessor::readAnalyser (float* dest, int maxSamples)
{
    const auto scope = analyserFifo.read (juce::jmin (maxSamples, analyserFifo.getNumReady()));
    int written = 0;
    scope.forEach ([&] (int index) { dest[written++] = analyserData[(size_t) index]; });
    return written;
}

//==============================================================================
Values DimmaProcessor::currentValues() const
{
    Values v;
   #define X(id) v.id = raw.id->load (std::memory_order_relaxed);
    DIMMA_PARAMETERS (X)
   #undef X
    return v;
}

Values DimmaProcessor::defaultValues() const
{
    Values v;
   #define X(id) v.id = apvts.getParameter (#id)->convertFrom0to1 (apvts.getParameter (#id)->getDefaultValue());
    DIMMA_PARAMETERS (X)
   #undef X
    return v;
}

Values DimmaProcessor::presetValues (int index) const
{
    auto v = defaultValues();
    v.tempo = value ("tempo"); // belongs to the room, not the sound
    for (const auto& change : factoryPresets()[(size_t) index].values)
        if (auto* slot = v.find (change.id))
            *slot = change.value;
        else
            jassertfalse;
    return v;
}

void DimmaProcessor::setValue (const juce::String& id, float realValue, bool asGesture)
{
    auto* param = apvts.getParameter (id);
    jassert (param != nullptr);
    const float normalised = param->convertTo0to1 (param->getNormalisableRange().snapToLegalValue (realValue));
    if (juce::exactlyEqual (param->getValue(), normalised))
        return;

    if (asGesture)
        param->beginChangeGesture();
    param->setValueNotifyingHost (normalised);
    if (asGesture)
        param->endChangeGesture();
}

// Presets, dice and undo move many knobs at once. Without a gesture per knob
// the host sees one new state, not dozens of separate edits.
void DimmaProcessor::applyValues (const Values& values)
{
    values.visit ([this] (const char* id, float v) { setValue (id, v, false); });
}

bool DimmaProcessor::same (const Values& a, const Values& b)
{
    const auto close = [] (float x, float y) { return std::abs (x - y) <= 1.0e-4f * juce::jmax (1.0f, std::abs (x), std::abs (y)); };
   #define X(id) if (! close (a.id, b.id)) return false;
    DIMMA_PARAMETERS (X)
   #undef X
    return true;
}

void DimmaProcessor::tellHost (bool programChanged)
{
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true).withProgramChanged (programChanged));
}

//==============================================================================
int DimmaProcessor::patternIndex() const { return juce::roundToInt (raw.pattern->load()); }

Steps DimmaProcessor::userStepsNow() const
{
    Steps s {};
    for (size_t i = 0; i < numSteps; ++i)
        s[i] = userSteps[i].load (std::memory_order_relaxed);
    return s;
}

void DimmaProcessor::setUserSteps (const Steps& s)
{
    for (size_t i = 0; i < numSteps; ++i)
        userSteps[i] = juce::jlimit (0, 3, s[i]);
}

Steps DimmaProcessor::currentSteps() const
{
    const int index = patternIndex();
    return index < userPattern ? factorySteps (index) : userStepsNow();
}

void DimmaProcessor::setStep (int index, int level)
{
    auto steps = currentSteps();
    steps[(size_t) index] = level;
    setUserSteps (steps);
    setPattern (userPattern);
    tellHost(); // the steps are not parameters, so the host would not notice otherwise
}

void DimmaProcessor::setPattern (int index, bool asGesture)
{
    setValue ("pattern", (float) juce::jlimit (0, userPattern, index), asGesture);
}

// Spreads a handful of hits as evenly as they will go, rotates them, then
// roughs it up with accents and ghosts. Uneven counts are favoured because
// they are the ones that roll against the beat.
void DimmaProcessor::generatePattern()
{
    rememberForUndo();
    constexpr int counts[] = { 3, 3, 4, 5, 5, 5, 6, 7, 7, 9 };
    const int hits = counts[random.nextInt (juce::numElementsInArray (counts))];
    const int rotation = random.nextInt (numSteps);

    Steps steps {};
    for (int i = 0; i < hits; ++i)
        steps[(size_t) ((i * numSteps / hits + rotation) % numSteps)] = random.nextFloat() < 0.3f ? stepAccent : stepNormal;

    const int ghosts = random.nextInt (4);
    for (int i = 0; i < ghosts; ++i)
        if (auto& s = steps[(size_t) random.nextInt (numSteps)]; s == stepOff)
            s = stepGhost;

    if (std::find (steps.begin(), steps.end(), (int) stepAccent) == steps.end())
        *std::find (steps.begin(), steps.end(), (int) stepNormal) = stepAccent;

    setUserSteps (steps);
    setPattern (userPattern);
    tellHost();
}

//==============================================================================
void DimmaProcessor::randomise (Module module)
{
    rememberForUndo();
    if (module == Module::rhythm)
    {
        setPattern (random.nextInt (userPattern));
        return;
    }
    rollUntilUsable ({ module });
}

void DimmaProcessor::randomiseAll()
{
    rememberForUndo();
    rollUntilUsable ({ Module::rhythm, Module::chord, Module::oscillators, Module::filter,
                       Module::distortion, Module::phaser, Module::delay, Module::reverb });
    setPresetName ("Untitled", "randomised, not saved");
    markClean();
}

// The odd combination is nearly silent or far too loud. Each roll is played on
// a spare engine first, and rolled again if it would jump out of the mix.
void DimmaProcessor::rollUntilUsable (std::initializer_list<Module> modules)
{
    const auto before = currentValues();
    const float target = modules.size() > 1 ? -18.5f : juce::jlimit (-24.0f, -12.0f, probeLevel (before));

    Values best = before;
    float bestError = 1.0e9f;
    for (int attempt = 0; attempt < 10 && bestError > 3.5f; ++attempt)
    {
        auto candidate = before;
        for (auto m : modules)
            roll (candidate, m);
        const float error = std::abs (probeLevel (candidate) - target);
        if (error < bestError)
        {
            bestError = error;
            best = candidate;
        }
    }
    applyValues (best);
    tellHost();
}

// Loudest 400 ms of a couple of bars, in dB, at the default volume.
float DimmaProcessor::probeLevel (const Values& values)
{
    constexpr double rate = 24000.0;
    constexpr int block = 480, blocks = 90;

    if (probe == nullptr)
    {
        probe = std::make_unique<Engine>();
        probe->prepare (rate, block);
    }
    probe->reset();

    auto v = values;
    v.volume = -3.0f;
    v.trigger = 0.0f;
    v.prob = 1.0f;
    v.dust = 0.0f;
    if (juce::roundToInt (v.chord) == thruChord)
        v.chord = 0.0f;
    auto params = toEngine (v, userStepsNow());
    params.steps = factorySteps (40); // eighths, so that no pattern is judged by its gaps

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
    std::array<float, (size_t) block> left, right;
    std::array<float, (size_t) blocks> energy {};
    Transport transport;
    transport.playing = true;

    for (size_t b = 0; b < (size_t) blocks; ++b)
    {
        probe->process (params, transport, midi, left.data(), right.data(), block);
        transport.ppq += block * transport.bpm / 60.0 / rate;
        midi.clear();
        for (size_t i = 0; i < (size_t) block; ++i)
            energy[b] += 0.5f * (left[i] * left[i] + right[i] * right[i]);
    }

    constexpr size_t window = 20;
    float loudest = 0.0f;
    for (size_t b = 0; b + window <= (size_t) blocks; ++b)
        loudest = juce::jmax (loudest, std::accumulate (energy.begin() + (std::ptrdiff_t) b, energy.begin() + (std::ptrdiff_t) (b + window), 0.0f));
    return juce::Decibels::gainToDecibels (std::sqrt (loudest / (float) (window * (size_t) block)));
}

// Ranges are narrower than the knobs on purpose: every roll should be usable.
void DimmaProcessor::roll (Values& v, Module module)
{
    const auto range  = [this] (float lo, float hi) { return lo + (hi - lo) * random.nextFloat(); };
    const auto octave = [this] (float lo, float hi) { return lo * std::pow (hi / lo, random.nextFloat()); };
    const auto chance = [this] (float p) { return random.nextFloat() < p; };
    const auto pick   = [this] (std::initializer_list<float> x) { return *(x.begin() + random.nextInt ((int) x.size())); };

    switch (module)
    {
        case Module::rhythm:
            v.pattern = (float) random.nextInt (userPattern);
            v.swing   = chance (0.6f) ? 0.0f : range (0.1f, 0.5f);
            v.gate    = chance (0.7f) ? 1.0f : range (0.4f, 0.9f);
            v.accent  = range (0.3f, 0.8f);
            break;

        case Module::chord:
            v.chord     = (float) random.nextInt (thruChord);
            v.inversion = (float) random.nextInt (3);
            v.octave    = pick ({ -1, 0, 0, 0, 1 });
            v.open      = chance (0.4f) ? 1.0f : 0.0f;
            v.attack    = chance (0.8f) ? octave (0.001f, 0.01f) : octave (0.01f, 0.12f);
            v.decay     = octave (0.25f, 3.5f);
            break;

        case Module::oscillators:
            v.waveA  = (float) random.nextInt (dsp::noise); // noise alone has no chord in it
            v.waveB  = (float) random.nextInt (dsp::numWaves);
            v.tuneB  = pick ({ -12, 0, 0, 0, 7, 12, 12, 19, 24 });
            v.mixAB  = range (0.0f, 0.6f);
            v.fm     = chance (0.65f) ? 0.0f : range (0.1f, 0.5f);
            v.pw     = range (0.08f, 0.5f);
            v.detune = range (0.0f, 0.6f);
            v.sub    = chance (0.5f) ? 0.0f : range (0.2f, 0.6f);
            break;

        case Module::filter:
            v.fltMode  = pick ({ 0, 0, 0, 0, 1, 2 });
            v.cutoff   = v.fltMode < 0.5f ? octave (350.0f, 3500.0f) : v.fltMode < 1.5f ? octave (450.0f, 2200.0f) : octave (90.0f, 600.0f);
            v.reso     = range (0.0f, 0.65f);
            v.fltEnv   = range (0.1f, 0.6f);
            v.lfoRate  = octave (0.03f, 0.6f);
            v.lfoDepth = range (0.0f, 0.5f);
            break;

        case Module::distortion:
            v.distType = (float) random.nextInt (4);
            v.drive    = range (0.1f, 0.7f);
            v.distTone = octave (2500.0f, 14000.0f);
            v.distMix  = range (0.15f, 0.8f);
            break;

        case Module::phaser:
            v.phRate  = octave (0.04f, 1.2f);
            v.phDepth = range (0.3f, 0.95f);
            v.phFb    = range (0.0f, 0.75f);
            v.phMix   = range (0.0f, 0.65f);
            break;

        case Module::delay:
            v.dlTime = pick ({ 2, 3, 4, 5, 7, 7, 7, 8, 9, 10 });
            v.dlFb   = range (0.35f, 0.82f);
            v.dlTone = octave (1400.0f, 7000.0f);
            v.dlWow  = range (0.0f, 0.7f);
            v.dlPing = range (0.0f, 1.0f);
            v.dlMix  = range (0.15f, 0.5f);
            break;

        case Module::reverb:
            v.rvSize  = range (0.2f, 1.0f);
            v.rvDecay = octave (1.2f, 11.0f);
            v.rvDamp  = octave (2500.0f, 11000.0f);
            v.rvMix   = range (0.08f, 0.45f);
            break;
    }
}

//==============================================================================
bool DimmaProcessor::Snapshot::sameSound (const Snapshot& o) const
{
    return same (values, o.values) && steps == o.steps && name == o.name;
}

DimmaProcessor::Snapshot DimmaProcessor::takeSnapshot() const
{
    const juce::ScopedLock lock (nameLock);
    return { currentValues(), userStepsNow(), name, about, currentProgram, cleanValues, cleanSteps, dirtyFromStart };
}

void DimmaProcessor::rememberForUndo (bool joinPrevious)
{
    const auto time = juce::Time::getMillisecondCounter();
    const bool joins = joinPrevious && time - lastSmallChange < 700 && ! undoStack.empty() && redoStack.empty() && ! historyIsStale;
    lastSmallChange = joinPrevious ? time : 0;
    if (joins)
        return;

    if (historyIsStale.exchange (false)) // another project was loaded meanwhile
        undoStack.clear();
    redoStack.clear();

    auto now = takeSnapshot();
    if (! undoStack.empty() && undoStack.back().sameSound (now))
        return;
    undoStack.push_back (std::move (now));
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
}

void DimmaProcessor::stepHistory (std::vector<Snapshot>& from, std::vector<Snapshot>& to)
{
    if (historyIsStale.exchange (false))
    {
        undoStack.clear();
        redoStack.clear();
        return;
    }

    const auto now = takeSnapshot();
    while (! from.empty() && from.back().sameSound (now)) // a click that changed nothing
        from.pop_back();
    if (from.empty())
        return;

    const auto target = std::move (from.back());
    from.pop_back();
    to.push_back (now);

    setUserSteps (target.steps);
    applyValues (target.values);
    currentProgram = target.program;
    {
        const juce::ScopedLock lock (nameLock);
        name  = target.name;
        about = target.about;
        cleanValues = target.cleanValues;
        cleanSteps  = target.cleanSteps;
        dirtyFromStart = target.dirtyFromStart;
    }
    tellHost();
}

void DimmaProcessor::panic()
{
    keyboard.allNotesOff (0);
    engine.silence();
}

//==============================================================================
juce::String DimmaProcessor::presetName() const  { const juce::ScopedLock lock (nameLock); return name; }
juce::String DimmaProcessor::presetAbout() const { const juce::ScopedLock lock (nameLock); return about; }

void DimmaProcessor::setPresetName (const juce::String& newName, const juce::String& newAbout)
{
    const juce::ScopedLock lock (nameLock);
    name = newName;
    about = newAbout;
}

void DimmaProcessor::markClean()
{
    const juce::ScopedLock lock (nameLock);
    cleanValues = currentValues();
    cleanSteps = currentSteps();
    dirtyFromStart = false;
}

bool DimmaProcessor::isModified() const
{
    const juce::ScopedLock lock (nameLock);
    auto now = currentValues();
    now.tempo = cleanValues.tempo;
    return dirtyFromStart || ! same (now, cleanValues) || currentSteps() != cleanSteps;
}

juce::ValueTree DimmaProcessor::saveState()
{
    auto state = apvts.copyState();
    juce::String steps;
    for (auto s : userStepsNow())
        steps << s;
    state.setProperty (stepsProperty, steps, nullptr);
    state.setProperty (programProperty, currentProgram.load(), nullptr);
    state.setProperty (nameProperty, presetName(), nullptr);
    state.setProperty (aboutProperty, presetAbout(), nullptr);
    state.setProperty (modifiedProperty, isModified(), nullptr);
    return state;
}

std::optional<Steps> DimmaProcessor::stepsFromText (const juce::String& text)
{
    if (text.length() != numSteps || ! text.containsOnly ("0123"))
        return {};
    Steps s {};
    for (int i = 0; i < numSteps; ++i)
        s[(size_t) i] = text.substring (i, i + 1).getIntValue();
    return s;
}

// Anything the file does not mention goes to its default.
Values DimmaProcessor::valuesFromTree (const juce::ValueTree& state) const
{
    auto v = defaultValues();
    for (const auto child : state)
        if (auto* slot = v.find (child["id"].toString()))
            *slot = (float) child["value"];
    return v;
}

void DimmaProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    auto state = saveState();
    state.setProperty (widthProperty, editorWidth.load(), nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destination);
}

void DimmaProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (stateType))
        return;

    const auto state = juce::ValueTree::fromXml (*xml);
    if (const auto steps = stepsFromText (state[stepsProperty].toString()))
        setUserSteps (*steps);
    currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) state[programProperty]);
    editorWidth = (int) state[widthProperty];
    apvts.replaceState (state);
    applyValues (valuesFromTree (state)); // replaceState skips switches that only look right after rounding

    setPresetName (state[nameProperty].toString(), state[aboutProperty].toString());
    markClean();
    {
        const juce::ScopedLock lock (nameLock);
        dirtyFromStart = (bool) state[modifiedProperty];
    }
    historyIsStale = true;
}

//==============================================================================
int DimmaProcessor::getNumPrograms() { return (int) factoryPresets().size(); }

const juce::String DimmaProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? utf8 (factoryPresets()[(size_t) index].name) : juce::String();
}

// Some hosts re-send the current program after restoring a project. Acting on
// that would wipe the saved sound, so only a real change loads anything.
void DimmaProcessor::setCurrentProgram (int index)
{
    if (index != currentProgram && juce::isPositiveAndBelow (index, getNumPrograms()))
        loadFactoryPreset (index);
}

void DimmaProcessor::loadFactoryPreset (int index)
{
    currentProgram = index;
    applyValues (presetValues (index));
    setPresetName (utf8 (factoryPresets()[(size_t) index].name), utf8 (factoryPresets()[(size_t) index].about));
    markClean();
    tellHost (true);
}

void DimmaProcessor::stepPreset (int direction)
{
    const auto files = userPresets();
    const int factory = getNumPrograms(), total = factory + files.size();

    int current = currentProgram;
    if (presetAbout() == yourPreset)
        for (int i = 0; i < files.size(); ++i)
            if (files[i].getFileNameWithoutExtension() == presetName())
                current = factory + i;

    const int next = (current + direction + total) % total;
    rememberForUndo();
    if (next < factory)
        loadFactoryPreset (next);
    else
        loadPresetFile (files[next - factory]);
}

juce::File DimmaProcessor::presetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Dimma Presets");
}

juce::Array<juce::File> DimmaProcessor::userPresets()
{
    auto files = presetFolder().findChildFiles (juce::File::findFiles, false, "*.dimma");
    files.sort();
    return files;
}

bool DimmaProcessor::loadPresetFile (const juce::File& file)
{
    const auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (stateType))
        return false;

    const auto state = juce::ValueTree::fromXml (*xml);
    if (const auto steps = stepsFromText (state[stepsProperty].toString()))
        setUserSteps (*steps);
    auto values = valuesFromTree (state);
    values.tempo = value ("tempo");
    applyValues (values);
    setPresetName (file.getFileNameWithoutExtension(), yourPreset);
    markClean();
    tellHost();
    return true;
}

bool DimmaProcessor::savePresetFile (const juce::File& file)
{
    const auto oldName = presetName(), oldAbout = presetAbout();
    setPresetName (file.getFileNameWithoutExtension(), yourPreset);
    const auto xml = saveState().createXml();
    if (xml == nullptr || ! file.getParentDirectory().createDirectory().wasOk() || ! xml->writeTo (file))
    {
        setPresetName (oldName, oldAbout);
        return false;
    }
    markClean();
    tellHost();
    return true;
}

juce::AudioProcessorEditor* DimmaProcessor::createEditor() { return new DimmaEditor (*this); }
} // namespace dimma

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new dimma::DimmaProcessor(); }
