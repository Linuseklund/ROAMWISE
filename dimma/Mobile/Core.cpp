#include "Core.h"

#include "../Source/Dice.h"

namespace
{
using namespace dimma;

constexpr int count ()
{
    int n = 0;
   #define X(name) ++n;
    DIMMA_PARAMETERS (X)
   #undef X
    return n;
}
static_assert (count() == dimmaNumValues && maxSteps == dimmaMaxSteps);

// Whatever the screen says, a pattern is 16 or 32 steps.
int validLength (int steps) { return steps > numSteps ? maxSteps : numSteps; }

Values fromArray (const float* in)
{
    Values v;
   #define X(name) v.name = *in++;
    DIMMA_PARAMETERS (X)
   #undef X
    return v;
}

void toArray (const Values& v, float* out)
{
   #define X(name) *out++ = v.name;
    DIMMA_PARAMETERS (X)
   #undef X
}
} // namespace

struct Dimma
{
    Engine engine;
    Dice dice;
    std::array<std::atomic<float>, dimmaNumValues> values {};
    std::array<std::atomic<int>, dimmaMaxSteps> steps {};
    std::atomic<int> length { numSteps };
    juce::AbstractFifo waiting { 256 };
    std::array<std::pair<int, int>, 256> notes;
    std::atomic<bool> panic { false }, isSet { false };
    juce::MidiBuffer midi;
    std::array<std::atomic<float>, dimmaWaveLength * 2> wave {}; // a torn read only bends a line on the screen
    std::atomic<uint32_t> written { 0 };
};

Dimma* dimmaCreate() { return new Dimma(); }
void dimmaDestroy (Dimma* d) { delete d; }

void dimmaPrepare (Dimma* d, double sampleRate, int maxFrames)
{
    d->midi.ensureSize (2048);
    d->engine.prepare (sampleRate, maxFrames);
}

void dimmaSet (Dimma* d, const float* values, const int32_t* steps, int numGiven)
{
    for (size_t i = 0; i < dimmaNumValues; ++i)
        d->values[i].store (values[i], std::memory_order_relaxed);
    const int length = validLength (numGiven);
    for (int i = 0; i < length; ++i)
        d->steps[(size_t) i].store (juce::jlimit (0, 3, (int) steps[i]), std::memory_order_relaxed);
    d->length.store (length, std::memory_order_relaxed);
    d->isSet.store (true, std::memory_order_release);
}

void dimmaNote (Dimma* d, int note, int velocity)
{
    d->waiting.write (1).forEach ([&] (int i) { d->notes[(size_t) i] = { juce::jlimit (0, 127, note), juce::jlimit (0, 127, velocity) }; });
}

void dimmaPanic (Dimma* d)
{
    d->panic = true;
    d->engine.silence();
}

void dimmaRender (Dimma* d, float* left, float* right, int frames)
{
    if (! d->isSet.load (std::memory_order_acquire)) // the screen has not said what to play yet
    {
        std::fill_n (left, frames, 0.0f);
        std::fill_n (right, frames, 0.0f);
        return;
    }

    const juce::ScopedNoDenormals noDenormals;

    d->midi.clear();
    d->waiting.read (d->waiting.getNumReady()).forEach ([d] (int i)
    {
        const auto [note, velocity] = d->notes[(size_t) i];
        d->midi.addEvent (velocity > 0 ? juce::MidiMessage::noteOn (1, note, (juce::uint8) velocity) : juce::MidiMessage::noteOff (1, note), 0);
    });
    if (d->panic.exchange (false))
    {
        d->midi.clear();
        d->midi.addEvent (juce::MidiMessage::allSoundOff (1), 0);
    }

    std::array<float, dimmaNumValues> now;
    for (size_t i = 0; i < now.size(); ++i)
        now[i] = d->values[i].load (std::memory_order_relaxed);
    Steps own;
    own.length = d->length.load (std::memory_order_relaxed);
    for (int i = 0; i < own.length; ++i)
        own[i] = d->steps[(size_t) i].load (std::memory_order_relaxed);

    const auto values = fromArray (now.data());
    Transport transport; // a phone has no host to follow, so the keys start the pattern
    transport.bpm = values.tempo;
    d->engine.process (toEngine (values, own), transport, d->midi, left, right, frames);

    const auto at = d->written.load (std::memory_order_relaxed);
    for (uint32_t i = 0; i < (uint32_t) frames; ++i)
        d->wave[(at + i) % d->wave.size()].store (0.5f * (left[i] + right[i]), std::memory_order_relaxed);
    d->written.store (at + (uint32_t) frames, std::memory_order_release);
}

void dimmaState (const Dimma* d, int32_t* out)
{
    const uint64_t low = d->engine.displayNotesLow, high = d->engine.displayNotesHigh;
    out[0] = d->engine.displayStep;
    out[1] = d->engine.displayRoot;
    out[2] = (int32_t) (uint32_t) low;
    out[3] = (int32_t) (uint32_t) (low >> 32);
    out[4] = (int32_t) (uint32_t) high;
    out[5] = (int32_t) (uint32_t) (high >> 32);
}

void dimmaWave (const Dimma* d, int16_t* out)
{
    const auto at = d->written.load (std::memory_order_acquire);
    const auto sample = [&] (uint32_t i) { return d->wave[(at + i) % d->wave.size()].load (std::memory_order_relaxed); };
    for (uint32_t i = 0; i < dimmaWaveLength; ++i)
        out[i] = (int16_t) (juce::jlimit (-1.0f, 1.0f, 0.5f * (sample (2 * i) + sample (2 * i + 1))) * 32767.0f);
}

void dimmaRoll (Dimma* d, float* values, int module, uint32_t seed)
{
    d->dice.random.setSeed (seed);
    const auto before = fromArray (values);
    toArray (module < 0 ? d->dice.roll (before, Dice::everything) : d->dice.roll (before, { (Module) module }), values);
}

void dimmaPattern (Dimma* d, int32_t* steps, int numWanted, uint32_t seed)
{
    d->dice.random.setSeed (seed);
    const auto made = d->dice.pattern (validLength (numWanted));
    std::copy_n (made.level.begin(), made.length, steps);
}
