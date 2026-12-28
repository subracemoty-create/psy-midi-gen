#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Small DSP voice set used for previewing patterns inside the plugin / standalone app.
// Mirrors the browser version: mono saw/square -> resonant lowpass with envelope -> soft clip.
namespace psy
{
inline double mtof (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

inline float polyBlep (double t, double dt)
{
    if (t < dt)        { t /= dt;               return (float) (t + t - t * t - 1.0); }
    if (t > 1.0 - dt)  { t = (t - 1.0) / dt;    return (float) (t * t + t + t + 1.0); }
    return 0.0f;
}

struct SynthParams
{
    bool  square = false;
    float cut = 380.0f;   // Hz
    float res = 6.0f;     // dB (same scale as the WebAudio BiquadFilter Q)
    float env = 1500.0f;  // Hz of filter sweep
    float dec = 0.14f;    // seconds
    float vol = 0.8f;
};

class MonoSynth
{
public:
    void prepare (double sampleRate) { sr = sampleRate; reset(); }

    void reset()
    {
        phase = 0.0; freq = freqTarget = 110.0;
        amp = ampTarget = 0.0f; fenv = 0.0f;
        ic1 = ic2 = 0.0f; gate = false; attackLeft = fenvHold = 0; note = -1;
    }

    void setParams (const SynthParams& p) { params = p; }
    int currentNote() const { return note; }

    void noteOn (int n, int vel, bool acc, bool glide)
    {
        note = n;
        freqTarget = mtof (n);
        accent = acc;
        const float g = 0.16f + 0.30f * ((float) vel / 127.0f) * (acc ? 1.15f : 1.0f);

        if (! glide || ! gate)
        {
            // restart the waveform on every new (non-slid) note so its punch lands exactly on the step,
            // like a hardware mono synth; only when the previous note has died away, to avoid a click
            if (amp < 0.1f) phase = 0.0;
            freq = freqTarget;
            ampPeak = g;
            sustain = g * 0.55f;
            attackLeft = (int) (0.012 * sr);
            fenvHold = (int) (0.006 * sr);
            envAmt = params.env * (acc ? 1.7f : 1.0f) * (0.45f + (float) vel / 230.0f);
            glideOn = false;
        }
        else
        {
            sustain = g * 0.6f;
            attackLeft = 0;
            glideOn = true;
        }
        gate = true;
    }

    void tie() { gate = true; }
    void noteOff() { gate = false; note = -1; }

    float next()
    {
        if (glideOn) freq += (freqTarget - freq) * coef (0.018f);
        else         freq = freqTarget;

        float target, tc;
        if (! gate)               { target = 0.0f;     tc = 0.008f; }
        else if (attackLeft > 0)  { target = ampPeak;  tc = 0.002f; --attackLeft; }
        else                      { target = sustain;  tc = std::max (0.01f, params.dec * 1.2f); }
        amp += (target - amp) * coef (tc);

        if (fenvHold > 0) { fenv += (1.0f - fenv) * coef (0.0015f); --fenvHold; }
        else              fenv += (0.0f - fenv) * coef (std::max (0.005f, params.dec * (accent ? 0.45f : 0.33f)));

        // oscillator
        const double dt = freq / sr;
        phase += dt;
        if (phase >= 1.0) phase -= 1.0;
        float x;
        if (params.square)
        {
            x = phase < 0.5 ? 1.0f : -1.0f;
            x += polyBlep (phase, dt);
            x -= polyBlep (std::fmod (phase + 0.5, 1.0), dt);
        }
        else
        {
            x = (float) (2.0 * phase - 1.0) - polyBlep (phase, dt);
        }

        // TPT state-variable lowpass
        const float fc = std::clamp (params.cut + envAmt * fenv, 30.0f, (float) (0.45 * sr));
        const float qDb = params.res * (accent ? 1.25f : 1.0f);
        const float q = std::max (0.5f, std::pow (10.0f, qDb / 20.0f));
        const float k = 1.0f / q;
        const float g = std::tan (3.14159265f * fc / (float) sr);
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;

        return std::tanh (v2 * amp * 1.6f) * params.vol;
    }

private:
    float coef (float tcSeconds) const { return 1.0f - std::exp (-1.0f / (tcSeconds * (float) sr)); }

    SynthParams params;
    double sr = 44100.0, phase = 0.0, freq = 110.0, freqTarget = 110.0;
    float amp = 0.0f, ampTarget = 0.0f, ampPeak = 0.3f, sustain = 0.2f, fenv = 0.0f, envAmt = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;
    bool gate = false, accent = false, glideOn = false;
    int attackLeft = 0, fenvHold = 0, note = -1;
};

class Kick
{
public:
    void prepare (double sampleRate) { sr = sampleRate; active = false; duck = 1.0f; }
    void trigger() { t = 0; phase = 0.0; active = true; duck = 0.35f; duckHold = (int) (0.04 * sr); }

    float next()
    {
        if (duckHold > 0) --duckHold;
        else duck += (1.0f - duck) * (1.0f - std::exp (-1.0f / (0.05f * (float) sr)));

        if (! active) return 0.0f;
        const double time = (double) t / sr;
        const double f = time < 0.06 ? 170.0 * std::pow (46.0 / 170.0, time / 0.06) : 46.0;
        phase += f / sr;
        const float a = time < 0.03 ? 1.1f : 1.1f * std::exp (-(float) (time - 0.03) / 0.07f);
        ++t;
        if (time > 0.45) active = false;
        return a * (float) std::sin (6.283185307 * phase);
    }

    float duckGain() const { return duck; }

private:
    double sr = 44100.0, phase = 0.0;
    int64_t t = 0;
    int duckHold = 0;
    bool active = false;
    float duck = 1.0f;
};

class Hat
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate; level = 0.0f;
        const float rc = 1.0f / (6.283185f * 8000.0f), dt = 1.0f / (float) sr;
        a = rc / (rc + dt);
    }
    void trigger() { level = 0.2f; hold = (int) (0.005 * sr); }

    float next()
    {
        if (level < 1.0e-4f) return 0.0f;
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        const float x = (float) (seed & 0xffff) / 32768.0f - 1.0f;
        hp = a * (hp + x - prev); prev = x;
        const float out = hp * level;
        if (hold > 0) --hold; else level *= std::exp (-1.0f / (0.022f * (float) sr));
        return out;
    }

private:
    double sr = 44100.0;
    float a = 0.5f, hp = 0.0f, prev = 0.0f, level = 0.0f;
    int hold = 0;
    uint32_t seed = 22222u;
};
} // namespace psy
