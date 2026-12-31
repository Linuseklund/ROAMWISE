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
    Steps s;
    s.length = userLength;
    for (int i = 0; i < s.length; ++i)
        s[i] = userSteps[(size_t) i].load (std::memory_order_relaxed);
    return s;
}

void DimmaProcessor::setUserSteps (const Steps& s)
{
    for (int i = 0; i < maxSteps; ++i)
        userSteps[(size_t) i] = juce::jlimit (0, 3, s[i]);
    userLength = s.length;
}

Steps DimmaProcessor::currentSteps() const
{
    const int index = patternIndex();
    return index < userPattern ? factorySteps (index) : userStepsNow();
}

void DimmaProcessor::setStep (int index, int level)
{
    auto steps = currentSteps();
    if (index < steps.length)
        steps[index] = level;
    setUserSteps (steps);
    setPattern (userPattern);
    tellHost(); // the steps are not parameters, so the host would not notice otherwise
}

void DimmaProcessor::setPatternLength (int length)
{
    const auto steps = currentSteps();
    if (steps.length == length)
        return;
    rememberForUndo();
    setUserSteps (steps.withLength (length));
    setPattern (userPattern);
    tellHost();
}

void DimmaProcessor::setPattern (int index, bool asGesture)
{
    setValue ("pattern", (float) juce::jlimit (0, userPattern, index), asGesture);
}

void DimmaProcessor::generatePattern()
{
    rememberForUndo();
    setUserSteps (dice.pattern (currentSteps().length));
    setPattern (userPattern);
    tellHost();
}

//==============================================================================
void DimmaProcessor::randomise (Module module)
{
    rememberForUndo();
    if (module == Module::rhythm)
    {
        setPattern (dice.random.nextInt (userPattern));
        return;
    }
    applyValues (dice.roll (currentValues(), { module }));
    tellHost();
}

void DimmaProcessor::randomiseAll()
{
    rememberForUndo();
    applyValues (dice.roll (currentValues(), Dice::everything));
    tellHost();
    setPresetName ("Untitled", "randomised, not saved");
    markClean();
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
    const auto own = userStepsNow();
    for (int i = 0; i < own.length; ++i)
        steps << own[i];
    state.setProperty (stepsProperty, steps, nullptr);
    state.setProperty (programProperty, currentProgram.load(), nullptr);
    state.setProperty (nameProperty, presetName(), nullptr);
    state.setProperty (aboutProperty, presetAbout(), nullptr);
    state.setProperty (modifiedProperty, isModified(), nullptr);
    return state;
}

std::optional<Steps> DimmaProcessor::stepsFromText (const juce::String& text)
{
    if ((text.length() != numSteps && text.length() != maxSteps) || ! text.containsOnly ("0123"))
        return {};
    Steps s;
    s.length = text.length();
    for (int i = 0; i < s.length; ++i)
        s[i] = text.substring (i, i + 1).getIntValue();
    return s;
}

// Anything the file does not mention goes to its default.
Values DimmaProcessor::valuesFromTree (const juce::ValueTree& state) const
{
    auto v = defaultValues();
    for (const auto child : state)
        if (auto* slot = v.find (child["id"].toString().toStdString()))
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
