#pragma once

#include "AnalogMath.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace as3100
{

// True 512-Stage Variable-Clock Matsushita MN3004 Bucket Brigade Line.
// Actually clocks a 512-bucket circular shift register at f_clk(t) = 256 / D(t)
// (~18 kHz .. ~58 kHz) with exact sub-sample clock crossing interpolation,
// realistic charge-transfer smearing (dynamic HF softening as delay lengthens),
// and subtle BBD bucket-stage nonlinearity + warm analog clock floor.
class Mn3004BucketLine
{
public:
    static constexpr int kNumBuckets = 512;
    static constexpr int kBucketMask = kNumBuckets - 1;

    void prepare(double sampleRate, uint32_t noiseSeed) noexcept
    {
        sr = std::max(8000.0, sampleRate);
        rng.seed(noiseSeed);
        reset();
    }

    void reset() noexcept
    {
        buckets.fill(0.0);
        writePos = 0;
        clkPhase = 0.0;
        prevIn = 0.0;
        prevOut = 0.0;
        curOut = 0.0;
        transferState = 0.0;
    }

    // delaySec: instantaneous BBD delay time (256 / f_clk)
    // Returns zero-order/linearly reconstructed bucket output ready for the Q405/Q410 LPF
    double processSample(double x, double delaySec) noexcept
    {
        // 512-stage BBD takes 256 full clock periods (512 half-clock transfers)
        const double safeDelay = std::clamp(delaySec, 0.0028, 0.022);
        const double fClk = std::clamp(256.0 / safeDelay, 11500.0, 92000.0);
        const double clkStep = fClk / sr;

        // Dynamic charge-transfer inefficiency: slightly darker & smokier at slower clocks
        // (characteristic 1977 MN3004 bucket loss across 512 transfers)
        const double lossAlpha = std::clamp(0.14 + (1.0 - (fClk / 65000.0)) * 0.24, 0.08, 0.42);

        clkPhase += clkStep;
        int ticks = 0;
        while (clkPhase >= 1.0 && ticks < 8)
        {
            clkPhase -= 1.0;
            ++ticks;

            // Exact sub-sample input interpolation at the true clock edge
            const double fracBack = std::clamp(clkPhase / std::max(1e-6, clkStep), 0.0, 1.0);
            const double xAtEdge = x - fracBack * (x - prevIn);

            // Authentic MN3004 charge-transfer nonlinearity + tiny bucket bias floor (-74 dB)
            const double z = xAtEdge * 1.28;
            const double bucketVal = fastTanh(z + 0.055 * (std::sqrt(1.0 + z * z) - 1.0)) * (1.0 / 1.28)
                                   + rng.nextBipolar() * 0.00018;

            // Apply cumulative 512-stage transfer smearing at bucket input
            transferState += (1.0 - lossAlpha) * (bucketVal - transferState);

            // Read oldest bucket (512 half-steps behind = 256 full clock ticks -> index -256)
            const int readPos = (writePos - 256) & kBucketMask;
            prevOut = curOut;
            curOut = buckets[static_cast<size_t>(readPos)];

            buckets[static_cast<size_t>(writePos)] = transferState;
            writePos = (writePos + 1) & kBucketMask;
        }
        if (clkPhase >= 1.0)
            clkPhase -= std::floor(clkPhase);

        prevIn = x;

        // Smooth sub-sample clock-edge reconstruction (eliminates digital host-rate beat noise
        // while preserving genuine BBD clock-rate aliasing & warm sample-and-hold character)
        const double t = std::clamp(clkPhase, 0.0, 1.0);
        return prevOut + t * (curOut - prevOut);
    }

private:
    double sr = 48000.0;
    std::array<double, kNumBuckets> buckets {};
    int writePos = 0;
    double clkPhase = 0.0;
    double prevIn = 0.0;
    double prevOut = 0.0;
    double curOut = 0.0;
    double transferState = 0.0;
    FastRng rng;
};

// Component-level model of Korg PS-3100 KLM-76 Dual MN3004 BBD Ensemble
// (Schematic DWG X-1206, Page 15):
//
//   1. Input 2nd-order Sallen-Key Anti-Aliasing LPF (IC-44a 4558):
//        R401 = R402 = 47k, C401 = 470 pF, C402 = 100 pF => fc = 15.62 kHz, Q = 1.084
//      Plus IC-44b warm drive into the dual MN3004 buckets.
//   2. Two Parallel True Variable-Clock 512-Stage MN3004 BBD Lines (IC-41 & IC-42):
//        Separated temporal planes (~6.4 ms +/- 1.9 ms and ~11.4 ms +/- 2.4 ms)
//        clocked from ~18.5 kHz to ~56 kHz so real bucket-rate warmth & subtle BBD
//        clock texture breathe dynamically with the modulation!
//   3. Exact CD4069 3-Stage RC Phase-Shift LFOs (IC-43, R = 1M, C = 0.039 / 0.047 uF):
//        LFO 1: ~2.36 Hz (+ slow 0.48 Hz organic drift)
//        LFO 2: ~1.96 Hz (0.83x asynchronous ratio + slow 0.37 Hz drift)
//   4. Output Reconstruction 2nd-order LPFs (Q405 / Q410: ~8.4 / 8.0 kHz) + 32 Hz wet HPF.
//   5. Authentic MONO Summing Stage (IC-32 4558) with click-free 12 ms crossfade.
class Klm76EnsembleBbd
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);

        bbdLine1.prepare(sr, 0x30040001u);
        bbdLine2.prepare(sr, 0x30040002u);

        inputLpf.prepare(sr, 14800.0, 1.084);
        outLpf1.prepare(sr, 8400.0, 1.060);
        outLpf2.prepare(sr, 7900.0, 1.060);
        wetHpf1.prepare(sr, 32.0);
        wetHpf2.prepare(sr, 32.0);

        // Exact KLM-76 IC-43 CD4069 RC phase-shift LFO speeds (2.36 Hz & 1.96 Hz) + slow drift
        lfoInc1 = 2.36 / sr;
        lfoInc2 = 1.96 / sr;
        slowInc1 = 0.48 / sr;
        slowInc2 = 0.37 / sr;
        lfoPhase1 = 0.0;
        lfoPhase2 = 0.37;
        slowPhase1 = 0.13;
        slowPhase2 = 0.61;

        fadeCoeff = 1.0 - std::exp(-1.0 / std::max(1.0, 0.012 * sr));
        wetBlend = 0.0;

        reset();
    }

    void reset() noexcept
    {
        bbdLine1.reset();
        bbdLine2.reset();
        inputLpf.reset();
        outLpf1.reset();
        outLpf2.reset();
        wetHpf1.reset();
        wetHpf2.reset();
    }

    void snapSwitch(bool enabled) noexcept
    {
        wetBlend = enabled ? 1.0 : 0.0;
    }

    double processSample(double x, bool enabled) noexcept
    {
        // Always feed BBD lines so toggling ENSEMBLE ON never clicks
        const double preIn = inputLpf.processLowPass(x);

        // Advance dual asynchronous CD4069 LFOs + slow drift
        lfoPhase1 += lfoInc1;   if (lfoPhase1 >= 1.0) lfoPhase1 -= 1.0;
        lfoPhase2 += lfoInc2;   if (lfoPhase2 >= 1.0) lfoPhase2 -= 1.0;
        slowPhase1 += slowInc1; if (slowPhase1 >= 1.0) slowPhase1 -= 1.0;
        slowPhase2 += slowInc2; if (slowPhase2 >= 1.0) slowPhase2 -= 1.0;

        const double mod1 = 0.80 * std::sin(kTwoPi * lfoPhase1)
                          + 0.06 * std::sin(3.0 * kTwoPi * lfoPhase1)
                          + 0.20 * std::sin(kTwoPi * slowPhase1);
        const double mod2 = 0.80 * std::sin(kTwoPi * lfoPhase2)
                          + 0.06 * std::sin(3.0 * kTwoPi * lfoPhase2)
                          + 0.20 * std::sin(kTwoPi * slowPhase2);

        // True variable-clock MN3004 bucket delays:
        // BBD 1: 4.5 ms .. 8.3 ms (f_clk ~31 kHz .. 57 kHz)
        // BBD 2: 9.0 ms .. 13.8 ms (f_clk ~18.5 kHz .. 28.4 kHz -> smoky darker voice!)
        const double raw1 = bbdLine1.processSample(preIn, 0.0064 + 0.0019 * mod1);
        const double raw2 = bbdLine2.processSample(preIn, 0.0114 + 0.0024 * mod2);

        // Q405/Q410 reconstruction LPFs + 32 Hz wet HPFs
        const double bbd1 = wetHpf1.process(outLpf1.processLowPass(raw1));
        const double bbd2 = wetHpf2.process(outLpf2.processLowPass(raw2));

        // Authentic KLM-76 IC-32 mono summing with warm 4558 headroom
        const double ensRaw = (0.70 * x + 0.98 * bbd1 + 0.98 * bbd2) * 0.62;
        const double ensMono = fastTanh(ensRaw * 0.88) * (1.0 / 0.88);

        const double targetBlend = enabled ? 1.0 : 0.0;
        wetBlend += fadeCoeff * (targetBlend - wetBlend);

        return x * (1.0 - wetBlend) + ensMono * wetBlend;
    }

private:
    double sr = 48000.0;
    Mn3004BucketLine bbdLine1;
    Mn3004BucketLine bbdLine2;

    StaticTptSvf inputLpf;
    StaticTptSvf outLpf1;
    StaticTptSvf outLpf2;
    OnePoleHighPass wetHpf1;
    OnePoleHighPass wetHpf2;

    double lfoPhase1 = 0.0, lfoPhase2 = 0.37;
    double slowPhase1 = 0.13, slowPhase2 = 0.61;
    double lfoInc1 = 0.0, lfoInc2 = 0.0;
    double slowInc1 = 0.0, slowInc2 = 0.0;
    double fadeCoeff = 0.002;
    double wetBlend = 0.0;
};

} // namespace as3100
