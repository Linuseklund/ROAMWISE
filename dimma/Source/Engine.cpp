#include "Engine.h"

namespace dimma
{
using dsp::clamp;
using dsp::frac;
using dsp::lerp;

namespace
{
constexpr float outputGain = 3.75f; // brings a typical chord up to a sensible track level

constexpr std::array<float, 7> superSpread { -0.0440f, -0.0251f, -0.0078f, 0.0f, 0.0080f, 0.0249f, 0.0430f };

float noteToHz (int note) { return 440.0f * std::exp2 ((float) (note - 69) / 12.0f); }

// Seven saws: the centre one in both speakers, the rest alternating.
void superSawSample (std::array<float, 7>& phase, float inc, float spread, float& left, float& right)
{
    float l = 0.0f, r = 0.0f;
    for (size_t i = 0; i < 7; ++i)
    {
        const float dt = inc * (1.0f + superSpread[i] * spread);
        phase[i] = frac (phase[i] + dt);
        const float v = 2.0f * phase[i] - 1.0f - dsp::polyBlep (phase[i], dt);
        if (i == 3)        { l += v * 0.8f; r += v * 0.8f; }
        else if (i & 1)    { l += v * 0.75f; r += v * 0.2f; }
        else               { r += v * 0.75f; l += v * 0.2f; }
    }
    left = l * 0.52f;
    right = r * 0.52f;
}
} // namespace

//==============================================================================
void Engine::prepare (double sampleRate, int maxBlockSize)
{
    sr = (float) sampleRate;

    // 4x up to 48 kHz-ish sessions, 2x above: enough to keep the clippers clean.
    const size_t stages = sampleRate < 80000.0 ? 2 : 1;
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        2, stages, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampler->initProcessing ((size_t) maxBlockSize);
    latency = (int) std::lround (oversampler->getLatencyInSamples());

    for (auto& s : scratch)
        s.assign ((size_t) maxBlockSize, 0.0f);

    const float controlRate = sr / (float) controlInterval;
    for (auto* s : { &cutoff, &subLevel, &mixAB, &fmAmount })
        s->prepare (controlRate, 12.0f);
    for (auto* s : { &volume, &lowCut, &width })
        s->prepare (sr, 15.0f);
    dcCoeff = dsp::onePoleCoeff (8.0f, sr);

    distortion.prepare (sr * (float) (1 << stages));
    phaser.prepare (sr);
    delay.prepare (sr);
    reverb.prepare (sr);
    dust.prepare (sr);
    reset();
}

void Engine::reset()
{
    for (auto& h : hits)
        h.active = false;

    velocity.fill (0);
    keyDown.fill (false);
    sustain = false;
    numHeld = 0;
    pitchBend = 1.0f;

    settled = false;
    if (oversampler != nullptr)
        oversampler->reset();
    distortion.reset();
    phaser.reset();
    delay.reset();
    reverb.reset();
    restartMovement();
    dc[0] = dc[1] = cut1[0] = cut1[1] = cut2[0] = cut2[1] = 0.0f;
    dust.hush();
    lastOut[0] = lastOut[1] = falling[0] = falling[1] = 0.0f;
    cutAt = -1;
    limiterInput = 0.0f;
    silenceRequested = false;
    bypassed = false;

    rng = {};
    now = 0;
    ageCounter = 0;
    controlCountdown = 0;
    lastPeak = 0.0f;
    groupRoot = -1;
    groupPending = false;
    samplesSinceGroup = 1 << 28;
    freeRunning = false;
    wasPlaying = false;
    freePpq = expectedPpq = 0;
    nextStep = 0;
    lastStepLevel = 0;
    lastStepStruck = false;
    samplesSinceStep = 1 << 28;
    pendingStrike = -1;
    displayStep = -1;
    displayRoot = -1;
    displayNotesLow = displayNotesHigh = 0;
}

// Without this the first notes after loading would play through controls that
// are still gliding up from zero.
void Engine::snapToTargets()
{
    for (auto* s : { &cutoff, &volume, &subLevel, &mixAB, &fmAmount,
                     &distortion.drive, &distortion.mix, &distortion.tone,
                     &phaser.depth, &phaser.feedback, &phaser.mix,
                     &delay.time, &delay.feedback, &delay.tone, &delay.wow, &delay.ping, &delay.mix,
                     &reverb.size, &reverb.mix, &dust.amount, &lowCut, &width })
        s->snap();
    settled = true;
}

void Engine::restartMovement()
{
    lfoPhase = 0.0f;
    phaser.restartLfo();
    delay.restartWow();
    reverb.restartWobble();
}

void Engine::clearTails()
{
    if (oversampler != nullptr)
        oversampler->reset();
    distortion.reset();
    phaser.reset();
    delay.reset();
    reverb.reset();
    dc[0] = dc[1] = cut1[0] = cut1[1] = cut2[0] = cut2[1] = 0.0f;
}

void Engine::processBypassed (const EngineParams& params, const Transport& transport, const juce::MidiBuffer& midi,
                              float* left, float* right, int numSamples)
{
    if (! bypassed)
    {
        process (params, transport, midi, left, right, numSamples);
        const int fade = juce::jmin (numSamples, (int) (0.01f * sr));
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = i < fade ? 1.0f - (float) i / (float) fade : 0.0f;
            left[i] *= g;
            right[i] *= g;
        }
        for (auto& h : hits)
            h.active = false;
        clearTails();
        lastOut[0] = lastOut[1] = falling[0] = falling[1] = 0.0f;
        bypassed = numSamples > 0;
    }
    else
    {
        for (const auto event : midi)
            handleMidi (event.getMessage(), 0);
        for (auto& h : hits)
            h.active = false;
        std::fill (left, left + numSamples, 0.0f);
        std::fill (right, right + numSamples, 0.0f);
    }

    // Nothing that arrived meanwhile should go off when we come back.
    groupPending = false;
    pendingStrike = -1;
    wasPlaying = false;
    freeRunning = false;
    displayStep = displayRoot = -1;
    displayNotesLow = displayNotesHigh = 0;
}

//==============================================================================
// What a loose hand does to a step, 0 to 1. It depends only on the place in the
// song, so a bounce has the same feel as what was heard.
float Engine::whim (int64_t step, int which) const
{
    uint64_t x = ((uint64_t) step * 4 + (uint64_t) which + 1) * 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return (float) ((x ^ (x >> 31)) >> 40) / (float) (1 << 24);
}

// Steps are only ever late, never early, so none is lost at the start of a take.
// The very first one is on time: it answers the key that started the pattern.
double Engine::stepStart (int64_t step) const
{
    const double late = (step & 1) != 0 ? 0.5 * (double) p.swing : 0.0;
    const double loose = step == 0 ? 0.0 : (double) (p.human * whim (step, 0)) * juce::jmin (0.06, 0.2 * p.stepBeats);
    return ((double) step + late) * p.stepBeats + loose;
}

void Engine::syncTo (double ppq)
{
    nextStep = (int64_t) std::floor (ppq / p.stepBeats) - 1;
    while (stepStart (nextStep) < ppq - 0.5 * ppqPerSample)
        ++nextStep;
}

void Engine::process (const EngineParams& params, const Transport& transport, const juce::MidiBuffer& midi,
                      float* left, float* right, int numSamples)
{
    p = params;
    const double bpm = juce::jlimit (20.0, 999.0, transport.bpm);
    ppqPerSample = bpm / (60.0 * (double) sr);

    cutoff.target   = std::log2 (p.cutoff);
    subLevel.target = p.sub;
    mixAB.target    = p.mixAB;
    fmAmount.target = p.fm * p.fm * 1.2f;
    volume.target   = p.volume;

    distortion.type          = p.distType;
    distortion.drive.target  = p.drive;
    distortion.mix.target    = p.distMix;
    distortion.tone.target   = p.distTone;
    phaser.rateHz            = p.phaserRate;
    phaser.depth.target      = p.phaserDepth;
    phaser.feedback.target   = p.phaserFeedback;
    phaser.mix.target        = p.phaserMix;

    double delaySeconds = (double) p.delayBeats * 60.0 / bpm;
    while (delaySeconds > (double) dsp::TapeDelay::maxSeconds)
        delaySeconds *= 0.5;
    delay.time.target     = (float) delaySeconds;
    delay.feedback.target = p.delayFeedback;
    delay.tone.target     = p.delayTone;
    delay.wow.target      = p.delayWow;
    delay.ping.target     = p.delayPing;
    delay.mix.target      = p.delayMix;
    reverb.size.target    = p.reverbSize;
    reverb.mix.target     = p.reverbMix;
    reverb.decaySeconds   = p.reverbDecay;
    reverb.dampHz         = p.reverbDamp;
    dust.amount.target    = p.dust;
    lowCut.target         = p.lowCut;
    width.target          = p.width;
    if (! settled)
        snapToTargets();
    bypassed = false;

    cutAt = -1;
    if (silenceRequested.exchange (false))
        cut (0);

    // Where are we in the pattern?
    // Swing and humanize only move the steps still to come, so turning them never plays one twice.
    const bool gridChanged = ! juce::exactlyEqual (lastStepBeats, p.stepBeats);
    lastStepBeats = p.stepBeats;

    if (transport.playing)
    {
        // Start every take from the same place, so a bounce matches what was heard.
        // Not while something is still ringing, since that would be heard as a jump.
        if (! wasPlaying && lastPeak < 0.0003f)
            restartMovement();
        freeRunning = false;
        blockPpq = transport.ppq;
        const bool jumped = ! wasPlaying || std::abs (blockPpq - expectedPpq) > juce::jmax (1.0e-4, 8.0 * ppqPerSample);
        if (jumped)
        {
            samplesSinceStep = 1 << 28;
            pendingStrike = -1;
        }
        if (jumped || gridChanged)
            syncTo (blockPpq);
    }
    else
    {
        // Pressing stop with a key down does not start a new pattern; the next key does.
        if (wasPlaying)
            freePpq = 0.0;
        blockPpq = freePpq;
        if (wasPlaying || gridChanged)
            syncTo (blockPpq);
    }
    wasPlaying = transport.playing;

    std::fill (left, left + numSamples, 0.0f);
    std::fill (right, right + numSamples, 0.0f);

    const int maxChunk = (int) scratch[0].size();
    auto event = midi.begin();
    int pos = 0;

    // Walk from event to event so notes and steps land on the exact sample.
    // Keys are handled before a step on the same sample: a chord written on the
    // beat is heard on that beat.
    while (pos < numSamples)
    {
        while (event != midi.end() && (*event).samplePosition <= pos)
        {
            handleMidi ((*event).getMessage(), pos);
            ++event;
        }

        if (groupPending)
            strikeKeys();

        int stepAt = numSamples;
        for (;;)
        {
            const double offset = (stepStart (nextStep) - blockPpq) / ppqPerSample;
            stepAt = offset > (double) numSamples ? numSamples : (int) std::ceil (offset - 0.01);
            if (stepAt > pos)
                break;
            fireStep (nextStep++);
        }

        if (pendingStrike == 0)
        {
            pendingStrike = -1;
            strikePattern (lastStepLevel);
        }

        int end = juce::jmin (numSamples, stepAt, pos + maxChunk);
        if (event != midi.end())
            end = juce::jmin (end, (*event).samplePosition);
        if (pendingStrike > 0)
            end = juce::jmin (end, pos + pendingStrike);

        const int count = end - pos;
        std::fill_n (scratch[0].begin(), count, 0.0f);
        std::fill_n (scratch[1].begin(), count, 0.0f);
        renderVoices (0, count);
        std::copy_n (scratch[0].begin(), count, left + pos);
        std::copy_n (scratch[1].begin(), count, right + pos);

        if (pendingStrike > 0)
            pendingStrike -= count;
        samplesSinceStep = juce::jmin (samplesSinceStep + count, 1 << 28);
        samplesSinceGroup = juce::jmin (samplesSinceGroup + count, 1 << 28);
        now += count;
        pos = end;
    }

    // An empty block can still carry notes.
    for (; event != midi.end(); ++event)
        handleMidi ((*event).getMessage(), 0);

    if (numSamples > 0)
        lastPeak = juce::FloatVectorOperations::findMaximum (left, numSamples) - juce::FloatVectorOperations::findMinimum (left, numSamples);
    expectedPpq = blockPpq + (double) numSamples * ppqPerSample;
    if (! transport.playing)
        freePpq = expectedPpq;

    const auto effects = [&] (int from, int to)
    {
        for (; from < to; from += maxChunk)
            renderEffects (left + from, right + from, juce::jmin (maxChunk, to - from));
    };
    if (cutAt >= 0)
    {
        // The effects are emptied where the stop came, so that nothing played before it echoes on.
        effects (0, cutAt);
        falling[0] = cutAt > 0 ? left[cutAt - 1]  : lastOut[0];
        falling[1] = cutAt > 0 ? right[cutAt - 1] : lastOut[1];
        clearTails();
        dust.hush();
    }
    effects (juce::jmax (0, cutAt), numSamples);

    if (std::abs (falling[0]) + std::abs (falling[1]) > 1.0e-6f)
    {
        const float fall = dsp::decayCoeff (0.01f, sr);
        for (int i = juce::jmax (0, cutAt); i < numSamples; ++i)
        {
            left[i]  = juce::jlimit (-1.0f, 1.0f, left[i]  + (falling[0] *= fall));
            right[i] = juce::jlimit (-1.0f, 1.0f, right[i] + (falling[1] *= fall));
        }
    }
    if (numSamples > 0)
    {
        lastOut[0] = left[numSamples - 1];
        lastOut[1] = right[numSamples - 1];
    }

    if (std::none_of (hits.begin(), hits.end(), [] (const Hit& h) { return h.active; }))
    {
        displayNotesLow = displayNotesHigh = 0;
        if (numHeld == 0)
            displayRoot = -1;
    }
    if (p.midiTrigger || (! transport.playing && ! freeRunning))
        displayStep = -1;
}

//==============================================================================
void Engine::handleMidi (const juce::MidiMessage& m, int samplePos)
{
    if (m.isNoteOn())
        noteOn (m.getNoteNumber(), m.getVelocity(), samplePos);
    else if (m.isNoteOff())
        noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())
        pitchBend = std::exp2 ((float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f / 12.0f);
    else if (m.isSustainPedalOn())
        sustain = true;
    else if (m.isSustainPedalOff())
    {
        sustain = false;
        for (int n = 0; n < 128; ++n)
            if (! keyDown[(size_t) n])
                releaseKey (n);
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        sustain = false;
        keyDown.fill (false);
        for (int n = 0; n < 128; ++n)
            releaseKey (n);
        if (m.isAllSoundOff())
            cut (samplePos);
    }
}

void Engine::noteOn (int note, int vel, int samplePos)
{
    const bool first = numHeld == 0;
    if (velocity[(size_t) note] == 0)
        ++numHeld;
    velocity[(size_t) note] = juce::jmax (1, vel);
    keyDown[(size_t) note] = true;
    pressedAt[(size_t) note] = now;

    const bool thru = p.chordType == thruChord;
    const int  settle = thru ? (int) (0.003f * sr) : 0; // wait for the rest of a played chord

    if (p.midiTrigger)
    {
        if (thru)
        {
            Chord chord;
            chord.add (note + 12 * p.octave);
            strike (0.35f + 0.65f * (float) vel / 127.0f, vel >= 112 ? 1.0f + 0.4f * p.accent : 1.0f, chord, chord.notes[0], note, -1);
            publishChord (heldChord(), lowestKey());
            return;
        }

        // Keys that land together are one chord with the lowest as its root.
        const bool together = (float) samplesSinceGroup < 0.030f * sr && groupRoot >= 0;
        if (! together)
            samplesSinceGroup = 0;
        if (! together || note < groupRoot)
        {
            groupRoot = note;
            groupVelocity = vel;
            groupPending = true;
        }
        return;
    }

    if (! wasPlaying && (first || ! freeRunning))
    {
        freeRunning = true;        // No transport to follow: the pattern starts with the key.
        blockPpq = -(double) (samplePos + settle) * ppqPerSample;
        nextStep = 0;
        samplesSinceStep = 1 << 28;
        return;
    }

    // A note that lands a hair after its step still gets that step.
    if (lastStepLevel != stepOff)
    {
        const bool missed  = ! lastStepStruck && (float) samplesSinceStep < 0.040f * sr;
        const bool changed = lastStepStruck && (float) samplesSinceStep < 0.030f * sr && ! (heldChord() == lastChord);
        if (missed || changed)
            pendingStrike = settle;
    }
}

void Engine::strikeKeys()
{
    groupPending = false;
    if (velocity[(size_t) groupRoot] == 0)
        return;
    const auto chord = buildChord (p.chordType, p.inversion, p.open, p.octave, groupRoot);
    chokeAll (0.02f);
    strike (0.35f + 0.65f * (float) groupVelocity / 127.0f, groupVelocity >= 112 ? 1.0f + 0.4f * p.accent : 1.0f,
            chord, groupRoot + 12 * p.octave, groupRoot, -1);
    publishChord (chord, groupRoot);
}

void Engine::noteOff (int note)
{
    keyDown[(size_t) note] = false;
    if (! sustain)
        releaseKey (note);
}

void Engine::releaseKey (int note)
{
    if (velocity[(size_t) note] == 0)
        return;

    velocity[(size_t) note] = 0;
    --numHeld;

    for (auto& h : hits)
        if (h.active && h.midiNote == note)
        {
            h.midiNote = -1;
            h.stage = Stage::release;
            h.releaseCoeff = dsp::decayCoeff (0.16f, sr);
        }

    if (numHeld == 0)
        freeRunning = false;

    // Played legato, the old key is often let go just after the beat. If it was
    // still the root when the step struck, strike again with the right one.
    // Letting go of a chord that has been held a while is not that.
    else if (! p.midiTrigger && lastStepStruck && (float) samplesSinceStep < 0.045f * sr && anyKeyIsNew() && ! (heldChord() == lastChord))
        pendingStrike = 0;
}

void Engine::cut (int samplePos)
{
    for (auto& h : hits)
        h.active = false;
    pendingStrike = -1;
    cutAt = samplePos;
}

void Engine::chokeAll (float seconds)
{
    const float coeff = dsp::decayCoeff (seconds, sr);
    for (auto& h : hits)
        if (h.active)
        {
            h.releaseCoeff = h.stage == Stage::release ? juce::jmin (h.releaseCoeff, coeff) : coeff;
            h.stage = Stage::release;
        }
}

int Engine::lowestKey() const
{
    for (int n = 0; n < 128; ++n)
        if (velocity[(size_t) n] > 0)
            return n;
    return -1;
}

bool Engine::anyKeyIsNew() const
{
    for (size_t n = 0; n < 128; ++n)
        if (velocity[n] > 0 && (float) (now - pressedAt[n]) < 0.12f * sr)
            return true;
    return false;
}

Chord Engine::heldChord() const
{
    if (p.chordType != thruChord)
        return numHeld > 0 ? buildChord (p.chordType, p.inversion, p.open, p.octave, lowestKey()) : Chord {};

    Chord chord;
    for (int n = 0; n < 128; ++n)
        if (velocity[(size_t) n] > 0)
            chord.add (n + 12 * p.octave);
    return chord;
}

void Engine::publishChord (const Chord& chord, int root)
{
    uint64_t low = 0, high = 0;
    for (int i = 0; i < chord.count; ++i)
    {
        const int n = chord.notes[(size_t) i];
        if (n >= 0 && n < 64)         low  |= uint64_t { 1 } << n;
        else if (n >= 64 && n < 128)  high |= uint64_t { 1 } << (n - 64);
    }
    displayNotesLow = low;
    displayNotesHigh = high;
    displayRoot = root;
}

//==============================================================================
void Engine::fireStep (int64_t step)
{
    const int length = p.steps.length;
    const int index = (int) (((step % length) + length) % length);
    displayStep = index;
    samplesSinceStep = 0;
    lastStepStruck = false;
    lastStep = step;
    lastStepLevel = p.steps[index];
    pendingStrike = -1;

    // With a transport, chance and phase depend only on the place in the song.
    if (wasPlaying)
    {
        rng.state = (uint32_t) ((uint64_t) (step + 1000003) * 0x9E3779B97F4A7C15ull >> 32) | 1u;
        rng.next();
        rng.next();
    }

    if (p.midiTrigger || ! (wasPlaying || freeRunning))
        lastStepLevel = stepOff;
    if (lastStepLevel != stepOff && p.probability < 0.999f && rng.unipolar() >= p.probability)
        lastStepLevel = stepOff;

    if (numHeld > 0)
        strikePattern (lastStepLevel);
}

void Engine::strikePattern (int stepLevel)
{
    const Chord chord = heldChord();
    if (stepLevel == stepOff || chord.count == 0)
        return;

    // The new strike takes over from whatever is still ringing; a correction
    // has to get the wrong chord out of the way faster.
    chokeAll (lastStepStruck ? 0.008f : 0.035f);

    const float normal = 1.0f - 0.55f * p.accent;
    float level = normal, brightness = 1.0f;
    if (stepLevel == stepAccent) { level = 1.0f;            brightness = 1.0f + 0.4f * p.accent; }
    if (stepLevel == stepGhost)  { level = normal * 0.42f;  brightness = 0.65f; }

    level      *= 1.0f - 0.45f * p.human * whim (lastStep, 1);
    brightness *= 1.0f + 0.35f * p.human * (whim (lastStep, 2) - 0.5f);

    const int root = lowestKey();
    level *= 0.35f + 0.65f * (float) velocity[(size_t) root] / 127.0f;

    const int stepSamples = (int) (p.stepBeats / ppqPerSample);
    const int gate = p.gate > 0.995f ? -1 : juce::jmax (64, (int) (p.gate * (float) stepSamples));

    strike (level, brightness, chord, root + 12 * p.octave, -1, gate);
    publishChord (chord, root);
    lastChord = chord;
    lastStepStruck = true;
}

void Engine::strike (float level, float accent, const Chord& chord, int subNote, int midiNote, int gateSamples)
{
    // A free slot, else the oldest one already fading, else the oldest.
    Hit* hit = nullptr;
    for (auto& h : hits)
    {
        if (! h.active) { hit = &h; break; }
        if (hit == nullptr
            || (h.stage == Stage::release) > (hit->stage == Stage::release)
            || ((h.stage == Stage::release) == (hit->stage == Stage::release) && h.age < hit->age))
            hit = &h;
    }

    auto& h = *hit;
    h = {};
    h.active = true;
    h.age = ++ageCounter;
    h.level = level;
    h.accent = accent;
    h.midiNote = midiNote;
    h.gateSamples = gateSamples;
    h.numNotes = chord.count;
    h.subRatio = noteToHz (subNote - 12) / sr;
    const float side = (rng.next() & 0x10000u) != 0 ? 0.22f : -0.22f; // a new side for every strike

    for (int i = 0; i < chord.count; ++i)
    {
        auto& n = h.notes[(size_t) i];
        const float drift = rng.bipolar() * 1.3f;
        n.ratioA = noteToHz (chord.notes[(size_t) i]) * std::exp2 (drift / 1200.0f) / sr;
        n.ratioB = noteToHz (chord.notes[(size_t) i]) * std::exp2 ((drift + rng.bipolar() * 0.4f) / 1200.0f) / sr;

        // A and B start together. With unrelated phases they would cancel at
        // random and the bass would come and go from strike to strike.
        n.phaseA[0] = n.phaseA[1] = i == 0 ? 0.0f : rng.unipolar();
        n.phaseB[0] = n.phaseB[1] = frac (n.phaseA[0] + 1.0f + rng.bipolar() * 0.04f);
        for (size_t k = 0; k < 7; ++k)
        {
            n.superA[k] = k == 3 ? n.phaseA[0] : rng.unipolar();
            n.superB[k] = k == 3 ? n.phaseB[0] : rng.unipolar();
        }
        n.noise.state = rng.next() | 1u;

        // Root in the middle, the rest in pairs either side.
        n.pan = i == 0 || (i == chord.count - 1 && (i & 1) != 0) ? 0.0f : ((i & 1) != 0 ? side : -side);
    }
}

//==============================================================================
void Engine::renderVoices (int start, int count)
{
    while (count > 0)
    {
        if (controlCountdown == 0)
        {
            controlCountdown = controlInterval;
            for (auto* s : { &cutoff, &subLevel, &mixAB, &fmAmount })
                s->next();
            lfoPhase = frac (lfoPhase + p.lfoRate * (float) controlInterval / sr);
        }

        const int n = juce::jmin (count, controlCountdown);
        for (auto& h : hits)
            if (h.active)
                renderHit (h, scratch[0].data() + start, scratch[1].data() + start, n);

        controlCountdown -= n;
        start += n;
        count -= n;
    }
}

void Engine::renderHit (Hit& h, float* left, float* right, int count)
{
    float bufL[controlInterval * 4] {}, bufR[controlInterval * 4] {};

    // Frequency modulation makes far more overtones than the plain waves do,
    // so the oscillators run at four times the rate while it is on.
    const float fm = fmAmount.value;
    const int   over = fm > 0.00001f ? 4 : 1;
    const float perSample = pitchBend / (float) over;
    const float gainA = dsp::sin01 (0.25f + 0.25f * mixAB.value), gainB = dsp::sin01 (0.25f * mixAB.value);
    const float cents = p.detune * p.detune * 18.0f + p.detune * 6.0f;
    const float spread[2] = { std::exp2 (-cents / 1200.0f), std::exp2 (cents / 1200.0f) };
    const float superAmount = 0.12f + 0.88f * p.detune;
    const float tuneB = std::exp2 ((float) p.tuneB / 12.0f);
    const bool  needB = gainB > 0.0005f || fm > 0.00001f;
    const float noteGain = 0.5f / std::sqrt ((float) h.numNotes);

    for (int k = 0; k < h.numNotes; ++k)
    {
        auto& n = h.notes[(size_t) k];
        const float baseA = juce::jmin (0.45f, n.ratioA * perSample);
        const float baseB = juce::jmin (0.45f, n.ratioB * perSample * tuneB);
        const float panL = noteGain * (1.0f - n.pan), panR = noteGain * (1.0f + n.pan);

        for (int i = 0; i < count * over; ++i)
        {
            float b[2] {}, a[2] {};

            if (needB)
            {
                if (p.waveB == dsp::superSaw)
                    superSawSample (n.superB, baseB, superAmount, b[0], b[1]);
                else
                    for (size_t c = 0; c < 2; ++c)
                    {
                        const float inc = baseB * spread[1 - c]; // opposite way to A
                        n.phaseB[c] = frac (n.phaseB[c] + inc);
                        b[c] = dsp::oscillator (p.waveB, n.phaseB[c], inc, p.pulseWidth, n.noise);
                    }
            }

            if (p.waveA == dsp::superSaw)
            {
                // Frequency modulation of seven saws at once is just noise; nudge the pitch instead.
                superSawSample (n.superA, juce::jmin (0.45f, baseA * (1.0f + 0.5f * fm * (b[0] + b[1]))), superAmount, a[0], a[1]);
            }
            else
                for (size_t c = 0; c < 2; ++c)
                {
                    const float inc = baseA * spread[c];
                    const float mod = fm * b[c];
                    const float dt  = clamp (std::abs (inc + mod - n.lastMod[c]), 1.0e-6f, 0.5f);
                    n.lastMod[c] = mod;
                    n.phaseA[c] = frac (n.phaseA[c] + inc);
                    a[c] = dsp::oscillator (p.waveA, frac (n.phaseA[c] + mod), dt, p.pulseWidth, n.noise);
                }

            bufL[i] += panL * (a[0] * gainA + b[0] * gainB);
            bufR[i] += panR * (a[1] * gainA + b[1] * gainB);
        }
    }

    for (int stage = 0, n = count * over / 2; n >= count; ++stage, n /= 2)
        for (int i = 0; i < n; ++i)
        {
            bufL[i] = h.halfBand[stage][0].process (bufL[2 * i], bufL[2 * i + 1]);
            bufR[i] = h.halfBand[stage][1].process (bufR[2 * i], bufR[2 * i + 1]);
        }

    // Filter cutoff: knob, strike envelope and LFO, gliding between control ticks.
    const float octaves = cutoff.value + p.filterEnv * h.fenv * h.accent * 4.5f
                        + dsp::sin01 (lfoPhase) * p.lfoDepth * 2.0f;
    const float hz = clamp (std::exp2 (octaves), 20.0f, juce::jmin (20000.0f, sr * 0.45f));
    const float targetG = std::tan (dsp::pi * hz / sr);
    if (h.cutoffG < 0.0f)
        h.cutoffG = targetG;
    const float gStep = (targetG - h.cutoffG) / (float) controlInterval;
    const float k = 4.05f * p.resonance;

    const float attackStep = 1.0f / juce::jmax (1.0f, p.attack * sr);
    const float ampDecay = dsp::decayCoeff (p.decay, sr);
    const float envDecay = dsp::decayCoeff (p.decay * 0.55f, sr);
    const float subInc = h.subRatio * pitchBend, sub = subLevel.value * 0.6f;

    for (int i = 0; i < count; ++i)
    {
        if (h.gateSamples > 0 && --h.gateSamples == 0 && h.stage != Stage::release)
        {
            h.stage = Stage::release;
            h.releaseCoeff = dsp::decayCoeff (0.07f, sr);
        }

        switch (h.stage)
        {
            case Stage::attack:
                h.amp += attackStep;
                if (h.amp >= 1.0f) { h.amp = 1.0f; h.stage = Stage::decay; }
                h.fenv = h.amp;
                break;
            case Stage::decay:   h.amp *= ampDecay;       h.fenv *= envDecay; break;
            case Stage::release: h.amp *= h.releaseCoeff; h.fenv *= envDecay; break;
        }

        h.cutoffG += gStep;
        h.subPhase = frac (h.subPhase + subInc);
        const float s = sub * dsp::sin01 (h.subPhase);
        const float gain = h.amp * h.level;
        left[i]  += gain * (h.filter[0].process (bufL[i], h.cutoffG, k, p.filterMode) + s);
        right[i] += gain * (h.filter[1].process (bufR[i], h.cutoffG, k, p.filterMode) + s);
    }

    if (h.stage != Stage::attack && h.amp < 3.0e-5f)
        h.active = false;
}

//==============================================================================
void Engine::renderEffects (float* left, float* right, int count)
{
    float* io[2] = { left, right };
    juce::dsp::AudioBlock<float> block (io, 2, (size_t) count);

    auto up = oversampler->processSamplesUp (block);
    distortion.process (up.getChannelPointer (0), up.getChannelPointer (1), (int) up.getNumSamples());
    oversampler->processSamplesDown (block);

    phaser.process (left, right, count);
    delay.process (left, right, count);
    reverb.process (left, right, count);
    dust.process (left, right, count, numHeld > 0);

    const float cutCoeff = dsp::onePoleCoeff (lowCut.value, sr);

    for (int i = 0; i < count; ++i)
    {
        lowCut.next();
        const float g = volume.next() * outputGain;
        const float mid = 0.5f * (left[i] + right[i]), side = 0.5f * (left[i] - right[i]) * width.next();
        const float in[2] = { mid + side, mid - side };

        for (int c = 0; c < 2; ++c)
        {
            float x = in[c] * g;
            dc[c] += dcCoeff * (x - dc[c]);
            x -= dc[c];
            if (p.lowCut > 20.5f)
            {
                cut1[c] += cutCoeff * (x - cut1[c]);
                x -= cut1[c];
                cut2[c] += cutCoeff * (x - cut2[c]);
                x -= cut2[c];
            }
            limiterInput = juce::jmax (limiterInput, std::abs (x));
            io[c][i] = dsp::softLimit (x);
        }
    }
}
} // namespace dimma
