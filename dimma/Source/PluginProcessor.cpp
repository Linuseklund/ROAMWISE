#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "Presets.h"

namespace dimma
{
namespace
{
const juce::Identifier stateType { "DIMMA" }, stepsProperty { "steps" }, programProperty { "program" },
    nameProperty { "presetName" }, aboutProperty { "presetAbout" }, widthProperty { "editorWidth" };
}

DimmaProcessor::DimmaProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, stateType, createParameterLayout())
{
#define DIMMA_RAW(name) raw.name = raw.get (apvts, #name);
    DIMMA_RAW (pattern) DIMMA_RAW (trigger) DIMMA_RAW (rate) DIMMA_RAW (swing) DIMMA_RAW (gate) DIMMA_RAW (accent) DIMMA_RAW (prob) DIMMA_RAW (tempo)
    DIMMA_RAW (chord) DIMMA_RAW (inversion) DIMMA_RAW (octave) DIMMA_RAW (open) DIMMA_RAW (attack) DIMMA_RAW (decay)
    DIMMA_RAW (waveA) DIMMA_RAW (waveB) DIMMA_RAW (tuneB) DIMMA_RAW (mixAB) DIMMA_RAW (fm) DIMMA_RAW (pw) DIMMA_RAW (detune) DIMMA_RAW (sub)
    DIMMA_RAW (fltMode) DIMMA_RAW (cutoff) DIMMA_RAW (reso) DIMMA_RAW (fltEnv) DIMMA_RAW (lfoRate) DIMMA_RAW (lfoDepth)
    DIMMA_RAW (distType) DIMMA_RAW (drive) DIMMA_RAW (distTone) DIMMA_RAW (distMix)
    DIMMA_RAW (phRate) DIMMA_RAW (phDepth) DIMMA_RAW (phFb) DIMMA_RAW (phMix)
    DIMMA_RAW (dlTime) DIMMA_RAW (dlFb) DIMMA_RAW (dlTone) DIMMA_RAW (dlWow) DIMMA_RAW (dlPing) DIMMA_RAW (dlMix)
    DIMMA_RAW (rvSize) DIMMA_RAW (rvDecay) DIMMA_RAW (rvDamp) DIMMA_RAW (rvMix) DIMMA_RAW (dust) DIMMA_RAW (volume)
#undef DIMMA_RAW

    const auto first = factorySteps (1);
    for (size_t i = 0; i < numSteps; ++i)
        userSteps[i] = first[i];

    presetName  = juce::String::fromUTF8 (factoryPresets()[0].name);
    presetAbout = juce::String::fromUTF8 (factoryPresets()[0].about);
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

EngineParams DimmaProcessor::collectParams() const
{
    const auto f = [] (const std::atomic<float>* v) { return v->load (std::memory_order_relaxed); };
    const auto i = [] (const std::atomic<float>* v) { return juce::roundToInt (v->load (std::memory_order_relaxed)); };

    EngineParams p;
    p.steps       = currentSteps();
    p.stepBeats   = stepRates[(size_t) i (raw.rate)].beats;
    p.swing       = f (raw.swing);
    p.gate        = f (raw.gate);
    p.accent      = f (raw.accent);
    p.probability = f (raw.prob);
    p.midiTrigger = i (raw.trigger) == 1;

    p.chordType = i (raw.chord);
    p.inversion = i (raw.inversion);
    p.octave    = i (raw.octave);
    p.open      = f (raw.open) > 0.5f;
    p.attack    = f (raw.attack);
    p.decay     = f (raw.decay);

    p.waveA = i (raw.waveA);
    p.waveB = i (raw.waveB);
    p.tuneB = i (raw.tuneB);
    p.mixAB = f (raw.mixAB);
    p.fm    = f (raw.fm);
    p.pulseWidth = f (raw.pw);
    p.detune = f (raw.detune);
    p.sub    = f (raw.sub);

    p.filterMode = i (raw.fltMode);
    p.cutoff     = f (raw.cutoff);
    p.resonance  = f (raw.reso);
    p.filterEnv  = f (raw.fltEnv);
    p.lfoRate    = f (raw.lfoRate);
    p.lfoDepth   = f (raw.lfoDepth);

    p.distType = i (raw.distType);
    p.drive    = f (raw.drive);
    p.distTone = f (raw.distTone);
    p.distMix  = f (raw.distMix);

    p.phaserRate     = f (raw.phRate);
    p.phaserDepth    = f (raw.phDepth);
    p.phaserFeedback = f (raw.phFb);
    p.phaserMix      = f (raw.phMix);

    p.delayBeats    = (float) delayTimes[(size_t) i (raw.dlTime)].beats;
    p.delayFeedback = f (raw.dlFb);
    p.delayTone     = f (raw.dlTone);
    p.delayWow      = f (raw.dlWow);
    p.delayPing     = f (raw.dlPing);
    p.delayMix      = f (raw.dlMix);

    p.reverbSize  = 0.35f + (dsp::Reverb::maxSize - 0.35f) * f (raw.rvSize);
    p.reverbDecay = f (raw.rvDecay);
    p.reverbDamp  = f (raw.rvDamp);
    p.reverbMix   = f (raw.rvMix);

    p.dust   = f (raw.dust);
    p.volume = juce::Decibels::decibelsToGain (f (raw.volume), -59.9f);
    return p;
}

void DimmaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0)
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

    engine.process (collectParams(), transport, midi, buffer.getWritePointer (0), buffer.getWritePointer (1), n);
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
int DimmaProcessor::patternIndex() const { return juce::roundToInt (raw.pattern->load()); }

Steps DimmaProcessor::currentSteps() const
{
    const int index = patternIndex();
    if (index < userPattern)
        return factorySteps (index);

    Steps s {};
    for (size_t i = 0; i < numSteps; ++i)
        s[i] = userSteps[i].load (std::memory_order_relaxed);
    return s;
}

void DimmaProcessor::setStep (int index, int level)
{
    const auto steps = currentSteps();
    for (size_t i = 0; i < numSteps; ++i)
        userSteps[i] = (int) i == index ? juce::jlimit (0, 3, level) : steps[i];
    if (patternIndex() != userPattern)
        setPattern (userPattern);
}

void DimmaProcessor::setPattern (int index) { setValue ("pattern", (float) juce::jlimit (0, userPattern, index)); }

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

    for (size_t i = 0; i < numSteps; ++i)
        userSteps[i] = steps[i];
    setPattern (userPattern);
}

//==============================================================================
void DimmaProcessor::setValue (const juce::String& id, float realValue)
{
    if (auto* param = apvts.getParameter (id))
    {
        const float normalised = param->convertTo0to1 (param->getNormalisableRange().snapToLegalValue (realValue));
        if (juce::exactlyEqual (param->getValue(), normalised))
            return;
        param->beginChangeGesture();
        param->setValueNotifyingHost (normalised);
        param->endChangeGesture();
    }
    else
        jassertfalse;
}

void DimmaProcessor::randomise (Module module)
{
    rememberForUndo();
    randomiseModule (module);
}

void DimmaProcessor::randomiseAll()
{
    rememberForUndo();
    for (auto m : { Module::rhythm, Module::chord, Module::oscillators, Module::filter,
                    Module::distortion, Module::phaser, Module::delay, Module::reverb })
        randomiseModule (m);
    presetName  = "Untitled";
    presetAbout = "randomised, not saved";
}

// Ranges are narrower than the knobs on purpose: every roll should be usable.
void DimmaProcessor::randomiseModule (Module module)
{
    const auto range  = [this] (float lo, float hi) { return lo + (hi - lo) * random.nextFloat(); };
    const auto octave = [this] (float lo, float hi) { return lo * std::pow (hi / lo, random.nextFloat()); };
    const auto chance = [this] (float p) { return random.nextFloat() < p; };
    const auto pick   = [this] (std::initializer_list<float> v) { return *(v.begin() + random.nextInt ((int) v.size())); };

    switch (module)
    {
        case Module::rhythm:
            setPattern (random.nextInt (userPattern));
            break;

        case Module::chord:
            setValue ("chord", (float) random.nextInt (thruChord));
            setValue ("inversion", (float) random.nextInt (3));
            setValue ("octave", pick ({ -1, 0, 0, 0, 1 }));
            setValue ("open", chance (0.4f) ? 1.0f : 0.0f);
            setValue ("attack", chance (0.8f) ? octave (0.001f, 0.01f) : octave (0.01f, 0.12f));
            setValue ("decay", octave (0.25f, 3.5f));
            break;

        case Module::oscillators:
            setValue ("waveA", (float) random.nextInt (dsp::noise)); // noise alone has no chord in it
            setValue ("waveB", (float) random.nextInt (dsp::numWaves));
            setValue ("tuneB", pick ({ -12, 0, 0, 0, 7, 12, 12, 19, 24 }));
            setValue ("mixAB", range (0.0f, 0.6f));
            setValue ("fm", chance (0.65f) ? 0.0f : range (0.1f, 0.5f));
            setValue ("pw", range (0.08f, 0.5f));
            setValue ("detune", range (0.0f, 0.6f));
            setValue ("sub", chance (0.5f) ? 0.0f : range (0.2f, 0.6f));
            break;

        case Module::filter:
        {
            const float mode = pick ({ 0, 0, 0, 0, 1, 2 });
            setValue ("fltMode", mode);
            setValue ("cutoff", mode < 0.5f ? octave (280.0f, 2600.0f) : mode < 1.5f ? octave (450.0f, 2200.0f) : octave (90.0f, 600.0f));
            setValue ("reso", range (0.0f, 0.65f));
            setValue ("fltEnv", range (0.1f, 0.6f));
            setValue ("lfoRate", octave (0.03f, 0.6f));
            setValue ("lfoDepth", range (0.0f, 0.5f));
            break;
        }

        case Module::distortion:
            setValue ("distType", (float) random.nextInt (4));
            setValue ("drive", range (0.1f, 0.7f));
            setValue ("distTone", octave (2200.0f, 11000.0f));
            setValue ("distMix", range (0.15f, 0.8f));
            break;

        case Module::phaser:
            setValue ("phRate", octave (0.04f, 1.2f));
            setValue ("phDepth", range (0.3f, 0.95f));
            setValue ("phFb", range (0.0f, 0.75f));
            setValue ("phMix", range (0.0f, 0.65f));
            break;

        case Module::delay:
            setValue ("dlTime", pick ({ 2, 3, 4, 5, 7, 7, 7, 8, 9, 10 }));
            setValue ("dlFb", range (0.35f, 0.82f));
            setValue ("dlTone", octave (1200.0f, 6000.0f));
            setValue ("dlWow", range (0.0f, 0.7f));
            setValue ("dlPing", range (0.0f, 1.0f));
            setValue ("dlMix", range (0.15f, 0.5f));
            break;

        case Module::reverb:
            setValue ("rvSize", range (0.3f, 1.0f));
            setValue ("rvDecay", octave (1.2f, 11.0f));
            setValue ("rvDamp", octave (2000.0f, 9000.0f));
            setValue ("rvMix", range (0.08f, 0.45f));
            break;
    }
}

//==============================================================================
juce::ValueTree DimmaProcessor::captureState()
{
    auto state = apvts.copyState();
    juce::String steps;
    for (auto& s : userSteps)
        steps << s.load();
    state.setProperty (stepsProperty, steps, nullptr);
    state.setProperty (programProperty, currentProgram.load(), nullptr);
    state.setProperty (nameProperty, presetName, nullptr);
    state.setProperty (aboutProperty, presetAbout, nullptr);
    return state;
}

void DimmaProcessor::restoreSteps (const juce::String& text)
{
    if (text.length() == numSteps && text.containsOnly ("0123"))
        for (int i = 0; i < numSteps; ++i)
            userSteps[(size_t) i] = text.substring (i, i + 1).getIntValue();
}

// Parameters a preset does not mention go to their default.
void DimmaProcessor::applyState (const juce::ValueTree& state)
{
    restoreSteps (state[stepsProperty].toString());
    for (auto* p : getParameters())
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto child = state.getChildWithProperty ("id", param->paramID);
            setValue (param->paramID, child.isValid() ? (float) child["value"] : param->convertFrom0to1 (param->getDefaultValue()));
        }
    presetName  = state[nameProperty].toString();
    presetAbout = state[aboutProperty].toString();
}

void DimmaProcessor::rememberForUndo()
{
    undoStack.push_back (captureState());
    if (undoStack.size() > 50)
        undoStack.erase (undoStack.begin());
}

void DimmaProcessor::undo()
{
    if (undoStack.empty())
        return;
    const auto state = undoStack.back();
    undoStack.pop_back();
    applyState (state);
    currentProgram = (int) state[programProperty];
}

void DimmaProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    auto state = captureState();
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
    restoreSteps (state[stepsProperty].toString());
    currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) state[programProperty]);
    presetName  = state[nameProperty].toString();
    presetAbout = state[aboutProperty].toString();
    editorWidth = (int) state[widthProperty];
    apvts.replaceState (state);
}

//==============================================================================
int DimmaProcessor::getNumPrograms() { return (int) factoryPresets().size(); }

const juce::String DimmaProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? juce::String::fromUTF8 (factoryPresets()[(size_t) index].name) : juce::String();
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
    const auto& preset = factoryPresets()[(size_t) index];
    currentProgram = index;

    for (auto* p : getParameters())
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            if (param->paramID == "tempo") // belongs to the room, not the sound
                continue;
            float v = param->convertFrom0to1 (param->getDefaultValue());
            for (const auto& o : preset.values)
                if (param->paramID == o.id)
                    v = o.value;
            setValue (param->paramID, v);
        }

    presetName  = juce::String::fromUTF8 (preset.name);
    presetAbout = juce::String::fromUTF8 (preset.about);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

juce::File DimmaProcessor::presetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Dimma Presets");
}

bool DimmaProcessor::loadPresetFile (const juce::File& file)
{
    const auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (stateType))
        return false;
    applyState (juce::ValueTree::fromXml (*xml));
    presetName  = file.getFileNameWithoutExtension();
    presetAbout = "your preset";
    return true;
}

bool DimmaProcessor::savePresetFile (const juce::File& file)
{
    presetName  = file.getFileNameWithoutExtension();
    presetAbout = "your preset";
    const auto xml = captureState().createXml();
    return xml != nullptr && file.getParentDirectory().createDirectory().wasOk() && xml->writeTo (file);
}

juce::AudioProcessorEditor* DimmaProcessor::createEditor() { return new DimmaEditor (*this); }
} // namespace dimma

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new dimma::DimmaProcessor(); }
