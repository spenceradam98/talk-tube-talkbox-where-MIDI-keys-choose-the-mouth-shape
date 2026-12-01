// Small DSP building blocks: a TPT state-variable filter (the formant resonators), a linear
// parameter smoother, a one-pole low-pass and a tiny deterministic noise source.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tt
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

// Zero-delay-feedback state-variable filter (Simper / Zavalishin form).
struct Svf
{
    double a1 = 1, a2 = 0, a3 = 0, k = 1.4142135623730951;
    double ic1 = 0, ic2 = 0;

    // q = centre / bandwidth
    void set (double hz, double q, double fs)
    {
        hz = std::clamp (hz, 20.0, 0.45 * fs);
        k = 1.0 / std::max (0.3, q);
        const double g = std::tan (kPi * hz / fs);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0; }

    // Band-pass normalised to unity gain at the centre frequency.
    inline double bpNorm (double v0)
    {
        const double v3 = v0 - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return k * v1;
    }
};

struct OnePole
{
    double a = 1, z = 0;
    void setCutoff (double hz, double fs) { a = 1.0 - std::exp (-kTwoPi * std::clamp (hz, 5.0, 0.49 * fs) / fs); }
    void reset (double v = 0) { z = v; }
    inline double lp (double x) { z += a * (x - z); return z; }
};

// Linear ramp to a target over a fixed time.
struct Smoothed
{
    double current = 0, target = 0, step = 0;
    int remaining = 0, rampLen = 1;

    void prepare (double fs, double seconds) { rampLen = std::max (1, (int) (fs * seconds)); }
    void reset (double v) { current = target = v; remaining = 0; step = 0; }
    void set (double v)
    {
        if (v == target) return;
        target = v;
        remaining = rampLen;
        step = (target - current) / rampLen;
    }
    inline double next()
    {
        if (remaining > 0)
        {
            current += step;
            if (--remaining == 0) current = target;
        }
        return current;
    }
};

// xorshift32 white noise in -1..1, the same every run for the same seed.
struct Noise
{
    uint32_t s = 0x9e3779b9u;
    void seed (uint32_t v) { s = v ? v : 1u; }
    inline float next()
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) ((double) s / 2147483648.0 - 1.0);
    }
};

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
} // namespace tt
