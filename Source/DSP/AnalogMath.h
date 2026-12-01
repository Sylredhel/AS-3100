#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace as3100
{

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

inline float sanitizeFloat(float x) noexcept
{
    return std::isfinite(x) ? x : 0.0f;
}

inline double sanitizeDouble(double x) noexcept
{
    return std::isfinite(x) ? x : 0.0;
}

inline double fastTanh(double x) noexcept
{
    if (x > 6.0) return 1.0;
    if (x < -6.0) return -1.0;
    return std::tanh(x);
}

// PolyBLEP residual for band-limited step discontinuity at phase t in [0, 1)
inline double polyBlep(double t, double dt) noexcept
{
    if (dt <= 0.0)
        return 0.0;
    if (t < dt)
    {
        const double u = t / dt;
        return u + u - u * u - 1.0;
    }
    if (t > 1.0 - dt)
    {
        const double u = (t - 1.0) / dt;
        return u * u + u + u + 1.0;
    }
    return 0.0;
}

// Deterministic xorshift32 PRNG (audio-thread safe, zero allocations)
struct FastRng
{
    uint32_t state = 0x19773100u;

    void seed(uint32_t s) noexcept
    {
        state = (s != 0u) ? s : 0x19773100u;
    }

    uint32_t nextU32() noexcept
    {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }

    // Uniform in [-1.0, +1.0]
    double nextBipolar() noexcept
    {
        return (static_cast<double>(nextU32()) * (2.0 / 4294967295.0)) - 1.0;
    }
};

// KLM-63 Page 8: 2SC644 avalanche noise + 3-pole pinking filter (C315/316/317)
class AnalogNoiseGenerator
{
public:
    void prepare(double sampleRate, uint32_t seedVal = 0x31001977u) noexcept
    {
        sr = std::max(8000.0, sampleRate);
        rng.seed(seedVal);
        // Scale 3-pole pink filter poles for current sample rate (Paul Kellet / KLM-63 RC network)
        const double r = 48000.0 / sr;
        a0 = std::pow(0.99765, r);
        a1 = std::pow(0.96300, r);
        a2 = std::pow(0.57000, r);
        reset();
    }

    void reset() noexcept
    {
        b0 = b1 = b2 = 0.0;
    }

    void processSample(double& whiteOut, double& pinkOut) noexcept
    {
        const double w = rng.nextBipolar();
        b0 = a0 * b0 + w * (1.0 - a0) * 1.85;
        b1 = a1 * b1 + w * (1.0 - a1) * 1.45;
        b2 = a2 * b2 + w * (1.0 - a2) * 0.85;
        whiteOut = w;
        pinkOut = std::clamp((b0 + b1 + b2 + w * 0.14) * 0.92, -1.0, 1.0);
    }

private:
    double sr = 48000.0;
    double a0 = 0.99765, a1 = 0.96300, a2 = 0.57000;
    double b0 = 0.0, b1 = 0.0, b2 = 0.0;
    FastRng rng;
};

// Hamamatsu HTV P873D / P873-G35-201B CdS Vactrol optical dynamics model:
// Fast LED turn-on rise, sluggish dual-time-constant logarithmic CdS decay tail.
class VactrolSlew
{
public:
    void prepare(double sampleRate, double attackMs = 8.0,
                 double fastDecayMs = 38.0, double slowDecayMs = 175.0,
                 double tailWeight = 0.35) noexcept
    {
        sr = std::max(8000.0, sampleRate);
        cAtk = 1.0 - std::exp(-1.0 / std::max(1.0, (attackMs * 0.001) * sr));
        cRelFast = 1.0 - std::exp(-1.0 / std::max(1.0, (fastDecayMs * 0.001) * sr));
        cRelSlow = 1.0 - std::exp(-1.0 / std::max(1.0, (slowDecayMs * 0.001) * sr));
        slowMix = std::clamp(tailWeight, 0.0, 0.85);
    }

    void reset(double initialVal = 0.0) noexcept
    {
        fastState = initialVal;
        slowState = initialVal;
    }

    double process(double target) noexcept
    {
        if (target > fastState)
            fastState += cAtk * (target - fastState);
        else
            fastState += cRelFast * (target - fastState);

        if (target > slowState)
            slowState += (cAtk * 0.65) * (target - slowState);
        else
            slowState += cRelSlow * (target - slowState);

        return (1.0 - slowMix) * fastState + slowMix * slowState;
    }

private:
    double sr = 48000.0;
    double cAtk = 0.0025;
    double cRelFast = 0.0005;
    double cRelSlow = 0.0001;
    double slowMix = 0.35;
    double fastState = 0.0;
    double slowState = 0.0;
};

// Static 2nd-order Cytomic TPT SVF for analog passive/active RC filters
// (KLM-62 39.4 Hz input HPF, KLM-76 15.6 kHz / 10.6 kHz BBD filters, etc.)
class StaticTptSvf
{
public:
    void prepare(double sampleRate, double cutoffHz, double qFactor) noexcept
    {
        const double sr = std::max(8000.0, sampleRate);
        const double fc = std::clamp(cutoffHz, 5.0, sr * 0.45);
        const double q = std::max(0.25, qFactor);
        g = std::tan(kPi * fc / sr);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void reset() noexcept
    {
        ic1eq = 0.0;
        ic2eq = 0.0;
    }

    double processLowPass(double v0) noexcept
    {
        const double v3 = v0 - ic2eq;
        const double v1 = a1 * ic1eq + a2 * v3;
        const double v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = 2.0 * v1 - ic1eq;
        ic2eq = 2.0 * v2 - ic2eq;
        return v2;
    }

    double processHighPass(double v0) noexcept
    {
        const double v3 = v0 - ic2eq;
        const double v1 = a1 * ic1eq + a2 * v3;
        const double v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = 2.0 * v1 - ic1eq;
        ic2eq = 2.0 * v2 - ic2eq;
        return v0 - k * v1 - v2;
    }

private:
    double g = 0.1, k = 1.4142;
    double a1 = 1.0, a2 = 0.0, a3 = 0.0;
    double ic1eq = 0.0, ic2eq = 0.0;
};

// Simple 1-pole DC blocker / coupling capacitor filter
class OnePoleHighPass
{
public:
    void prepare(double sampleRate, double cutoffHz) noexcept
    {
        const double sr = std::max(8000.0, sampleRate);
        const double fc = std::clamp(cutoffHz, 1.0, sr * 0.25);
        r = std::exp(-kTwoPi * fc / sr);
        gain = 0.5 * (1.0 + r);
    }

    void reset() noexcept
    {
        x1 = 0.0;
        y1 = 0.0;
    }

    double process(double x) noexcept
    {
        const double y = gain * (x - x1) + r * y1;
        x1 = x;
        y1 = y;
        return y;
    }

private:
    double r = 0.995;
    double gain = 0.9975;
    double x1 = 0.0;
    double y1 = 0.0;
};

// Very slow independent analog thermal pitch drift per master oscillator
class ThermalDrift
{
public:
    void prepare(double sampleRate, uint32_t seedVal, double maxCents = 0.22) noexcept
    {
        sr = std::max(8000.0, sampleRate);
        rng.seed(seedVal);
        scaleCents = maxCents;
        // ~0.06 Hz - 0.12 Hz random walk LPF
        const double fc = 0.06 + 0.06 * (0.5 * (rng.nextBipolar() + 1.0));
        coeff = 1.0 - std::exp(-kTwoPi * fc / sr);
        state1 = rng.nextBipolar() * 0.35;
        state2 = state1;
        stepCounter = 0;
        target = rng.nextBipolar();
    }

    double processCents() noexcept
    {
        // Update drift target every ~0.4 s
        if (++stepCounter >= static_cast<int>(sr * 0.4))
        {
            stepCounter = 0;
            target = rng.nextBipolar();
        }
        state1 += coeff * (target - state1);
        state2 += coeff * (state1 - state2);
        return state2 * scaleCents;
    }

private:
    double sr = 48000.0;
    double coeff = 1e-5;
    double scaleCents = 0.22;
    double target = 0.0;
    double state1 = 0.0;
    double state2 = 0.0;
    int stepCounter = 0;
    FastRng rng;
};

} // namespace as3100
