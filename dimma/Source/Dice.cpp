#include "Dice.h"

#include <numeric>

namespace dimma
{
// Spreads a handful of hits as evenly as they will go, rotates them, then
// roughs it up with accents and ghosts. Uneven counts are favoured because
// they are the ones that roll against the beat.
Steps Dice::pattern (int length)
{
    constexpr int counts[]     = { 3, 3, 4, 5, 5, 5, 6, 7, 7, 9 },
                  longCounts[] = { 5, 7, 7, 9, 9, 11, 11, 11, 13, 15 }; // an even count would be the same 16 steps twice
    const bool isLong = length > numSteps;
    const int  hits = (isLong ? longCounts : counts)[random.nextInt (juce::numElementsInArray (counts))];
    const int  rotation = random.nextInt (length);

    Steps steps;
    steps.length = length;
    for (int i = 0; i < hits; ++i)
        steps[(i * length / hits + rotation) % length] = random.nextFloat() < 0.3f ? stepAccent : stepNormal;

    const int ghosts = random.nextInt (isLong ? 7 : 4);
    for (int i = 0; i < ghosts; ++i)
        if (auto& s = steps[random.nextInt (length)]; s == stepOff)
            s = stepGhost;

    auto& levels = steps.level;
    if (std::find (levels.begin(), levels.end(), (int) stepAccent) == levels.end())
        *std::find (levels.begin(), levels.end(), (int) stepNormal) = stepAccent;

    return steps;
}

// The odd combination is nearly silent or far too loud. Each roll is played on
// a spare engine first, and rolled again if it would jump out of the mix.
Values Dice::roll (const Values& before, std::initializer_list<Module> modules)
{
    const float target = modules.size() > 1 ? -18.5f : juce::jlimit (-24.0f, -12.0f, level (before));

    Values best = before;
    float bestError = 1.0e9f;
    for (int attempt = 0; attempt < 10 && bestError > 3.5f; ++attempt)
    {
        auto candidate = before;
        for (auto m : modules)
            rollOne (candidate, m);
        const float error = std::abs (level (candidate) - target);
        if (error < bestError)
        {
            bestError = error;
            best = candidate;
        }
    }
    return best;
}

// Loudest 400 ms of a couple of bars, in dB, at the default volume.
float Dice::level (const Values& values)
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
    auto params = toEngine (v, {});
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
void Dice::rollOne (Values& v, Module module)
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
            v.human   = chance (0.5f) ? 0.0f : range (0.1f, 0.4f);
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
} // namespace dimma
