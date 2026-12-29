#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// Building blocks for the sound engine. Nothing in this file knows about JUCE,
// parameters or hosts: samples in, samples out.
namespace dimma::dsp
{
constexpr float pi    = 3.14159265358979f;
constexpr float twoPi = 6.28318530717959f;

inline float clamp (float x, float lo, float hi) noexcept { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerp  (float a, float b, float t) noexcept   { return a + (b - a) * t; }
inline float frac  (float x) noexcept                     { return x - std::floor (x); }

// Padé approximation. Clamped where it reaches +-1, so it can never run away.
inline float fastTanh (float x) noexcept
{
    x = clamp (x, -4.97f, 4.97f);
    const float x2 = x * x;
    return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)))
             / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f)));
}

// Sine by table, phase given in cycles (0..1).
inline float sin01 (float phase) noexcept
{
    static const auto table = []
    {
        std::array<float, 2049> t {};
        for (size_t i = 0; i < t.size(); ++i)
            t[i] = (float) std::sin (2.0 * 3.14159265358979323846 * (double) i / 2048.0);
        return t;
    }();

    const float x = frac (phase) * 2048.0f;
    const int   i = std::min ((int) x, 2047);
    return lerp (table[(size_t) i], table[(size_t) i + 1], x - (float) i);
}

// Coefficient that takes an exponential decay down 60 dB in the given time.
inline float decayCoeff (float seconds, float sampleRate) noexcept
{
    return std::exp (-6.90775528f / std::max (1.0f, seconds * sampleRate));
}

inline float onePoleCoeff (float hz, float sampleRate) noexcept
{
    return 1.0f - std::exp (-twoPi * std::min (hz, sampleRate * 0.49f) / sampleRate);
}

struct Random
{
    uint32_t state = 0x9E3779B9u;

    uint32_t next() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    float unipolar() noexcept { return (float) (next() >> 8) * (1.0f / 16777216.0f); }
    float bipolar() noexcept  { return unipolar() * 2.0f - 1.0f; }
};

struct Smoothed
{
    float value = 0.0f, target = 0.0f, coeff = 1.0f;

    void prepare (float sampleRate, float milliseconds) noexcept
    {
        coeff = 1.0f - std::exp (-1.0f / std::max (1.0f, sampleRate * milliseconds * 0.001f));
    }

    void  snap() noexcept { value = target; }
    float next() noexcept { return value += coeff * (target - value); }
};

//==============================================================================
enum Wave { saw, square, pulse, triangle, sine, superSaw, organ, noise, numWaves };

inline float polyBlep (float t, float dt) noexcept
{
    if (t < dt)        { t /= dt;               return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt;   return t * t + t + t + 1.0f; }
    return 0.0f;
}

// One sample of a basic waveform. p is the phase in 0..1, dt the phase step
// (used for anti-aliasing). Levels are trimmed so the waves sound equally loud.
inline float oscillator (int wave, float p, float dt, float width, Random& rng) noexcept
{
    switch (wave)
    {
        case saw:
            return 0.95f * (2.0f * p - 1.0f - polyBlep (p, dt));

        case square:
        case pulse:
        {
            const float w = wave == square ? 0.5f : width;
            float v = p < w ? 1.0f : -1.0f;
            v += polyBlep (p, dt) - polyBlep (frac (p - w + 1.0f), dt);
            return 0.62f * (v - (2.0f * w - 1.0f));
        }

        case triangle: return 1.05f * (4.0f * std::abs (p - 0.5f) - 1.0f);
        case sine:     return 0.9f * sin01 (p);

        case organ:
            return 0.52f * (sin01 (p) + 0.62f * sin01 (p * 2.0f) + 0.45f * sin01 (p * 3.0f)
                            + 0.28f * sin01 (p * 4.0f) + 0.16f * sin01 (p * 6.0f));

        case noise:    return 0.7f * rng.bipolar();
        default:       return 0.0f;
    }
}

//==============================================================================
// Four-pole ladder with a zero-delay feedback loop and a soft-clipping input,
// so high resonance sings instead of blowing up.
struct Ladder
{
    enum Mode { lowpass, bandpass, highpass };

    float s[4] {};

    void reset() noexcept { s[0] = s[1] = s[2] = s[3] = 0.0f; }

    float process (float x, float g, float k, int mode) noexcept
    {
        const float a = 1.0f / (1.0f + g);
        const float G = g * a;
        const float feedback = (((s[0] * G + s[1]) * G + s[2]) * G + s[3]) * a;

        // Lowpass resonance eats bass; give some of it back.
        const float drive = mode == lowpass ? 1.0f + 0.45f * k : 1.0f + 0.15f * k;
        const float u = fastTanh ((x * drive - k * feedback) / (1.0f + k * G * G * G * G));

        float y[4];
        float in = u;
        for (int i = 0; i < 4; ++i)
        {
            const float v = (in - s[i]) * G;
            y[i] = v + s[i];
            s[i] = y[i] + v;
            in = y[i];
        }

        switch (mode)
        {
            // Bandpass and highpass throw away most of a chord, and grow with
            // resonance where lowpass does not. Make up for both.
            case bandpass: return 8.0f / (1.0f + 0.55f * k) * (y[1] - 2.0f * y[2] + y[3]);
            case highpass: return 3.6f / (1.0f + 0.45f * k) * (u - 4.0f * y[0] + 6.0f * y[1] - 4.0f * y[2] + y[3]);
            default:       return y[3];
        }
    }
};

//==============================================================================
// Runs inside the oversampler (see Engine), which is why mix lives here too:
// dry and wet stay phase aligned.
class Distortion
{
public:
    enum Type { tape, tube, fuzz, crush, numTypes };

    int type = tape;
    Smoothed drive, mix, tone;

    void prepare (float oversampledRate)
    {
        rate = oversampledRate;
        for (auto* s : { &drive, &mix, &tone })
            s->prepare (rate, 15.0f);
        dcCoeff = onePoleCoeff (12.0f, rate);
        measureMakeUp();
        reset();
    }

    void reset()
    {
        for (auto& c : ch)
            c = {};
        for (auto* s : { &drive, &mix, &tone })
            s->snap();
        updateTone();
    }

    void process (float* left, float* right, int n) noexcept
    {
        float* io[2] = { left, right };

        for (int i = 0; i < n; ++i)
        {
            const float d = drive.next(), m = mix.next();
            tone.next();
            if ((i & 31) == 0)
                updateTone();
            const float level = makeUpFor (type, d);

            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                const float x = io[c][i];
                float y = shape (type, x, d, s) * level;

                s.dc += dcCoeff * (y - s.dc);
                y -= s.dc;
                s.lp1 += toneCoeff * (y - s.lp1);
                s.lp2 += toneCoeff * (s.lp1 - s.lp2);

                io[c][i] = x + m * (s.lp2 - x);
            }
        }
    }

private:
    struct Channel { float dc = 0, lp1 = 0, lp2 = 0, held = 0, counter = 0; };

    float shape (int kind, float x, float d, Channel& s) const noexcept
    {
        switch (kind)
        {
            case tube:
            {
                constexpr float bias = 0.42f;
                return fastTanh ((1.0f + 22.0f * d * d) * x + bias) - 0.39693f;
            }
            case fuzz:
                return clamp ((1.5f + 60.0f * d * d) * x, -0.8f, 0.8f);
            case crush:
            {
                // The hold time is set in real time, so the grit sounds the
                // same whatever sample rate the session runs at.
                const float hold = rate / lerp (26000.0f, 1800.0f, std::sqrt (d));
                s.counter += 1.0f;
                if (s.counter >= hold)
                {
                    s.counter -= hold;
                    // Steps get finer towards silence, as in old samplers, so
                    // a fading chord crumbles instead of being cut off.
                    const float steps = std::exp2 (lerp (9.0f, 3.5f, d));
                    const float r = std::round (std::sqrt (std::abs (x)) * steps) / steps;
                    s.held = x < 0.0f ? -r * r : r * r;
                }
                return s.held;
            }
            default:
                return fastTanh ((1.0f + 14.0f * d * d) * x);
        }
    }

    // How loud each type is at each drive is measured once with a chord-like
    // signal, so turning Drive changes the colour and not the level.
    void measureMakeUp()
    {
        for (int kind = 0; kind < numTypes; ++kind)
            for (size_t k = 0; k < makeUpPoints; ++k)
            {
                Channel s;
                const float d = (float) k / (float) (makeUpPoints - 1);
                double in = 0.0, out = 0.0, sum = 0.0;
                constexpr int n = 8192;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / rate;
                    const float fade = std::pow (10.0f, -0.9f * (float) i / (float) n); // chords die away
                    const float x = 0.075f * fade * (sin01 (t * 130.8f) + sin01 (t * 155.6f + 0.3f) + sin01 (t * 196.0f + 0.6f) + sin01 (t * 233.1f + 0.8f));
                    const float y = shape (kind, x, d, s);
                    in += (double) (x * x);
                    out += (double) (y * y);
                    sum += (double) y;
                }
                out -= sum * sum / n;
                makeUp[(size_t) kind][k] = (float) std::sqrt (in / std::max (1.0e-9, out));
            }
    }

    float makeUpFor (int kind, float d) const noexcept
    {
        const float x = clamp (d, 0.0f, 1.0f) * (float) (makeUpPoints - 1);
        const auto  i = std::min ((size_t) x, makeUpPoints - 2);
        return lerp (makeUp[(size_t) kind][i], makeUp[(size_t) kind][i + 1], x - (float) i);
    }

    void updateTone() noexcept { toneCoeff = onePoleCoeff (tone.value, rate); }

    static constexpr size_t makeUpPoints = 17;
    std::array<std::array<float, makeUpPoints>, numTypes> makeUp {};
    float rate = 48000.0f, dcCoeff = 0.0f, toneCoeff = 1.0f;
    Channel ch[2];
};

//==============================================================================
class Phaser
{
public:
    Smoothed depth, feedback, mix;
    float rateHz = 0.2f;

    void restartLfo() noexcept { phase = 0.0f; }

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (auto* s : { &depth, &feedback, &mix })
            s->prepare (sr, 20.0f);
        reset();
    }

    void reset()
    {
        for (auto& c : ch)
            c = {};
        for (auto* s : { &depth, &feedback, &mix })
            s->snap();
    }

    void process (float* left, float* right, int n) noexcept
    {
        float* io[2] = { left, right };

        for (int i = 0; i < n; ++i)
        {
            phase = frac (phase + rateHz / sr);
            const float dep = depth.next(), fb = feedback.next() * 0.9f, m = mix.next() * 0.5f;

            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                const float lfo = sin01 (phase + (c == 0 ? 0.0f : 0.25f));
                const float hz  = 640.0f * std::exp2 (lfo * dep * 2.1f);
                const float w   = pi * std::min (hz, sr * 0.45f) / sr;
                const float a   = (w - 1.0f) / (w + 1.0f); // tan(w) ~ w this low

                float x = io[c][i] - s.last * fb;
                for (auto& z : s.z)
                {
                    const float y = a * x + z;
                    z = x - a * y;
                    x = y;
                }
                s.last = fastTanh (x);
                io[c][i] += m * (x - io[c][i]);
            }
        }
    }

private:
    struct Channel { float z[6] {}; float last = 0; };
    Channel ch[2];
    float sr = 48000.0f, phase = 0.0f;
};

//==============================================================================
// Tape echo: one filter and one saturator in the feedback path, a transport that
// wobbles, and a head that slides when the time changes.
class TapeDelay
{
public:
    Smoothed time, feedback, tone, wow, ping, mix; // time in seconds, tone in Hz

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        size_t size = 1;
        while ((float) size < sr * (maxSeconds + 0.1f))
            size <<= 1;
        for (auto& b : buffer)
            b.assign (size, 0.0f);
        mask = (int) size - 1;

        time.prepare (sr, 130.0f);
        for (auto* s : { &feedback, &tone, &wow, &ping, &mix })
            s->prepare (sr, 20.0f);
        hpCoeff = onePoleCoeff (85.0f, sr);
        riseCoeff = onePoleCoeff (30.0f, sr);
        fallCoeff = onePoleCoeff (0.5f, sr);
        reset();
    }

    void reset()
    {
        for (auto& b : buffer)
            std::fill (b.begin(), b.end(), 0.0f);
        for (auto* s : { &time, &feedback, &tone, &wow, &ping, &mix })
            s->snap();
        lp[0] = lp[1] = hp[0] = hp[1] = loudness = 0.0f;
        lpCoeff = onePoleCoeff (tone.value, sr);
    }

    void restartWow() noexcept { wowPhase = 0.0f; flutterPhase = 0.3f; }

    void process (float* left, float* right, int n) noexcept
    {
        // The first echo lands on the left and each one after is quieter, which
        // on its own would tip the whole sound to the left.
        const float tilt = std::pow (clamp (feedback.target, 0.45f, 1.0f), 0.5f * ping.target);

        for (int i = 0; i < n; ++i)
        {
            wowPhase     = frac (wowPhase + 0.61f / sr);
            flutterPhase = frac (flutterPhase + 7.3f / sr);

            tone.next();
            if ((i & 31) == 0)
                lpCoeff = onePoleCoeff (tone.value, sr);

            const float w      = wow.next();
            const float wobble = w * sr * (0.0016f * sin01 (wowPhase) + 0.00007f * sin01 (flutterPhase));
            const float base   = clamp (time.next() * sr, 32.0f, (float) (mask - 8));
            const float p = ping.next(), m = mix.next();

            // Feedback near or above 100% would end up louder than the playing.
            // It is let go until the echoes reach a ceiling, then held there.
            float fb = feedback.next();
            if (fb > held)
            {
                const float full = std::min (1.0f, loudness / ceiling);
                fb -= (fb - held) * full * full;
            }

            float echo[2];
            for (int c = 0; c < 2; ++c)
            {
                const float raw = read (c, clamp (base + (c == 0 ? wobble : -wobble * 0.7f), 4.0f, (float) (mask - 4)));
                lp[c] += lpCoeff * (raw - lp[c]);
                hp[c] += hpCoeff * (lp[c] - hp[c]);
                echo[c] = lp[c] - hp[c];
            }

            const float now = std::max (std::abs (echo[0]), std::abs (echo[1]));
            loudness += (now > loudness ? riseCoeff : fallCoeff) * (now - loudness);

            const float inL = left[i], inR = right[i];
            const float mono = 0.6f * (inL + inR);

            // Ping-pong is a rotation between the two sides. A plain crossfade
            // would lose energy whenever wow pulls the sides apart.
            const float keep = sin01 (0.25f + 0.25f * p) * fb, swap = sin01 (0.25f * p) * fb;
            const float toL = lerp (inL, mono, p) + keep * echo[0] + swap * echo[1];
            const float toR = inR * (1.0f - p)    + keep * echo[1] - swap * echo[0];

            buffer[0][(size_t) write] = fastTanh (toL * drive) * (1.035f / drive);
            buffer[1][(size_t) write] = fastTanh (toR * drive) * (1.035f / drive);
            write = (write + 1) & mask;

            const float dry = sin01 (0.25f + 0.25f * m * 0.75f), wet = sin01 (0.25f * m) * 1.1f;
            left[i]  = inL * dry + echo[0] * wet * tilt;
            right[i] = inR * dry + echo[1] * wet / tilt;
        }
    }

    static constexpr float maxSeconds = 3.5f;
    static constexpr float drive = 1.9f; // where the tape gives in
    static constexpr float ceiling = 0.17f, held = 0.9f;

private:
    float read (int c, float delay) const noexcept
    {
        const int   whole = (int) delay;
        const float t = 1.0f - (delay - (float) whole);
        const int   i = write - whole - 1;
        const auto& b   = buffer[c];
        const float a = b[(size_t) ((i - 1) & mask)], y0 = b[(size_t) (i & mask)],
                    y1 = b[(size_t) ((i + 1) & mask)], d = b[(size_t) ((i + 2) & mask)];

        const float c1 = 0.5f * (y1 - a);
        const float c2 = a - 2.5f * y0 + 2.0f * y1 - 0.5f * d;
        const float c3 = 0.5f * (d - a) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }

    std::vector<float> buffer[2];
    int   mask = 0, write = 0;
    float sr = 48000.0f, wowPhase = 0.0f, flutterPhase = 0.3f;
    float lp[2] {}, hp[2] {}, lpCoeff = 1.0f, hpCoeff = 0.0f;
    float loudness = 0.0f, riseCoeff = 0.0f, fallCoeff = 0.0f;
};

//==============================================================================
// Eight-line feedback delay network behind four diffusers.
class Reverb
{
public:
    Smoothed size, mix;
    float decaySeconds = 3.0f, dampHz = 5000.0f;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (size_t i = 0; i < numLines; ++i)
            line[i].assign ((size_t) (sr * lineMs[i] * 0.001f * maxSize) + 64, 0.0f);
        for (size_t i = 0; i < 4; ++i)
            for (auto& d : diffuser[i])
                d.assign ((size_t) (sr * diffMs[i] * 0.001f) + 1, 0.0f);
        for (auto& p : pre)
            p.assign ((size_t) (sr * 0.014f) + 1, 0.0f);
        size.prepare (sr, 220.0f);
        mix.prepare (sr, 20.0f);
        hpCoeff = onePoleCoeff (140.0f, sr);
        reset();
    }

    void reset()
    {
        for (auto& l : line)
            std::fill (l.begin(), l.end(), 0.0f);
        for (auto& stage : diffuser)
            for (auto& d : stage)
                std::fill (d.begin(), d.end(), 0.0f);
        for (auto& p : pre)
            std::fill (p.begin(), p.end(), 0.0f);
        damp.fill (0.0f);
        lineWrite.fill (0);
        diffWrite.fill (0);
        preWrite = 0;
        hp[0] = hp[1] = 0.0f;
        size.snap();
        mix.snap();
    }

    void process (float* left, float* right, int n) noexcept
    {
        const float dampCoeff = onePoleCoeff (dampHz, sr);

        std::array<float, numLines> gain;
        for (size_t i = 0; i < numLines; ++i)
            gain[i] = std::pow (10.0f, -3.0f * lineMs[i] * 0.001f * size.value / decaySeconds);

        for (int n0 = 0; n0 < n; ++n0)
        {
            modPhase = frac (modPhase + 0.37f / sr);
            const float sz = size.next(), m = mix.next();

            float in[2] = { left[n0], right[n0] };
            for (int c = 0; c < 2; ++c)
            {
                std::swap (in[c], pre[(size_t) c][(size_t) preWrite]);
                hp[c] += hpCoeff * (in[c] - hp[c]);
                in[c] -= hp[c];
            }
            preWrite = (preWrite + 1) % (int) pre[0].size();

            for (size_t s = 0; s < 4; ++s)
            {
                auto& w = diffWrite[s];
                for (int c = 0; c < 2; ++c)
                {
                    auto& z = diffuser[s][(size_t) c][(size_t) w];
                    const float g = s < 2 ? 0.72f : 0.6f;
                    const float v = in[c] - g * z;
                    in[c] = z + g * v;
                    z = v;
                }
                w = (w + 1) % (int) diffuser[s][0].size();
            }

            std::array<float, numLines> out;
            float sum = 0.0f;
            for (size_t i = 0; i < numLines; ++i)
            {
                const auto& l = line[i];
                const int   len = (int) l.size();
                const float wobble = sin01 (modPhase * (float) (1 + i % 3) + (float) i * 0.37f) * 0.00035f * sr;
                const float d  = clamp (lineMs[i] * 0.001f * sz * sr + wobble, 2.0f, (float) (len - 2));
                const int   di = (int) d;
                int a = lineWrite[i] - di;     if (a < 0) a += len;
                int b = a - 1;                 if (b < 0) b += len;
                const float v = lerp (l[(size_t) a], l[(size_t) b], d - (float) di);

                damp[i] += dampCoeff * (v - damp[i]);
                out[i] = damp[i] * gain[i];
                sum += out[i];
            }

            for (size_t i = 0; i < numLines; ++i)
            {
                line[i][(size_t) lineWrite[i]] = out[i] - (2.0f / (float) numLines) * sum + 0.35f * in[i & 1];
                if (++lineWrite[i] >= (int) line[i].size())
                    lineWrite[i] = 0;
            }

            // in[] has been through the diffusers: it fills the gap before the long lines speak.
            float wetL = 0.0f, wetR = 0.0f;
            for (size_t i = 0; i < numLines; i += 4)
            {
                wetL += out[i] - out[i + 2];
                wetR += out[i + 1] - out[i + 3];
            }
            wetL = 0.44f * wetL + 0.3f * in[0];
            wetR = 0.44f * wetR + 0.3f * in[1];
            const float dry = sin01 (0.25f + 0.25f * m), wet = sin01 (0.25f * m);
            left[n0]  = left[n0]  * dry + wetL * wet;
            right[n0] = right[n0] * dry + wetR * wet;
        }
    }

    static constexpr float maxSize = 1.7f;
    static constexpr size_t numLines = 16;

    void restartWobble() noexcept { modPhase = 0.0f; }

private:
    static constexpr std::array<float, numLines> lineMs { 31.7f, 34.3f, 37.9f, 40.9f, 43.3f, 46.1f, 49.9f, 53.3f,
                                                              57.1f, 61.3f, 65.9f, 70.1f, 74.9f, 80.3f, 86.1f, 92.9f };
    static constexpr std::array<float, 4> diffMs { 4.77f, 3.59f, 11.3f, 8.17f };

    std::array<std::vector<float>, numLines> line;
    std::array<std::array<std::vector<float>, 2>, 4> diffuser;
    std::array<std::vector<float>, 2> pre;
    std::array<float, numLines> damp {};
    std::array<int, numLines> lineWrite {};
    std::array<int, 4> diffWrite {};
    int   preWrite = 0;
    float hp[2] {}, hpCoeff = 0.0f, sr = 48000.0f, modPhase = 0.0f;
};

//==============================================================================
// Halves the sample rate of the oscillators when they run faster than that.
struct HalfBand
{
    static constexpr int taps = 47;
    std::array<float, taps> z {};
    int pos = 0;

    static const std::array<float, taps>& kernel()
    {
        static const auto k = []
        {
            std::array<float, taps> h {};
            float sum = 0.0f;
            for (int i = 0; i < taps; ++i)
            {
                const float x = (float) (i - taps / 2);
                const float w = 0.42f + 0.5f * std::cos (twoPi * x / (float) (taps + 1)) + 0.08f * std::cos (2.0f * twoPi * x / (float) (taps + 1));
                h[(size_t) i] = w * (i == taps / 2 ? 0.46f : std::sin (pi * 0.46f * x) / (pi * x));
                sum += h[(size_t) i];
            }
            for (auto& v : h)
                v /= sum;
            return h;
        }();
        return k;
    }

    void push (float x) noexcept
    {
        z[(size_t) pos] = x;
        pos = pos + 1 == taps ? 0 : pos + 1;
    }

    float process (float a, float b) noexcept
    {
        push (a);
        push (b);
        const auto& h = kernel();
        float y = 0.0f;
        int j = pos;
        for (int i = 0; i < taps; ++i)
        {
            y += h[(size_t) i] * z[(size_t) j];
            j = j + 1 == taps ? 0 : j + 1;
        }
        return y;
    }
};

//==============================================================================
// Hiss and crackle.
class Dust
{
public:
    Smoothed amount;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        amount.prepare (sr, 60.0f);
        amount.snap();
        lpCoeff = onePoleCoeff (6500.0f, sr);
        hpCoeff = onePoleCoeff (700.0f, sr);
        popDecay = decayCoeff (0.004f, sr);
    }

    void hush() noexcept { presence = pop = lp[0] = lp[1] = hp[0] = hp[1] = 0.0f; }

    // presence follows the music, so an idle track stays silent
    void process (float* left, float* right, int n, bool playing) noexcept
    {
        const float up = 1.0f / (0.2f * sr), down = 1.0f / (2.5f * sr);

        for (int i = 0; i < n; ++i)
        {
            const float a = amount.next();
            presence = clamp (presence + (playing ? up : -down), 0.0f, 1.0f);
            const float level = a * a * presence;
            if (level < 1.0e-6f)
                continue;

            if (rng.unipolar() < 9.0f * a / sr)
            {
                const float r = rng.unipolar();
                pop = (0.08f + 0.9f * r * r * r) * (rng.unipolar() < 0.5f ? -1.0f : 1.0f);
                popPan = rng.unipolar();
            }
            pop *= popDecay;

            float* io[2] = { left, right };
            for (int c = 0; c < 2; ++c)
            {
                const float x = 0.05f * rng.bipolar() + pop * (c == 0 ? 1.0f - 0.7f * popPan : 0.3f + 0.7f * popPan);
                lp[c] += lpCoeff * (x - lp[c]);
                hp[c] += hpCoeff * (lp[c] - hp[c]);
                io[c][i] += level * 0.7f * (lp[c] - hp[c]);
            }
        }
    }

private:
    Random rng;
    float sr = 48000.0f, lpCoeff = 0, hpCoeff = 0, popDecay = 0, pop = 0, popPan = 0.5f, presence = 0;
    float lp[2] {}, hp[2] {};
};

// Transparent below about -3 dBFS, then bends towards (never past) full scale.
inline float softLimit (float x) noexcept
{
    constexpr float knee = 0.7f;
    const float a = std::abs (x);
    if (a <= knee)
        return x;
    const float y = knee + (1.0f - knee) * fastTanh ((a - knee) / (1.0f - knee));
    return x < 0.0f ? -y : y;
}
} // namespace dimma::dsp
