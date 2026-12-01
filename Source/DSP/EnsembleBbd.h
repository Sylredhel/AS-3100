#pragma once

#include "AnalogMath.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace as3100
{

// Component-level model of Korg PS-3100 KLM-76 Dual MN3004 BBD Ensemble
// (Schematic DWG X-1206, Page 15):
//
//   1. Input 2nd-order Sallen-Key Anti-Aliasing LPF (IC-44a 4558):
//        R401 = R402 = 47k, C401 = 470 pF, C402 = 100 pF => fc = 15.62 kHz, Q = 1.084
//      Plus IC-44b warm pre-BBD drive into the MN3004 bucket stages.
//   2. Two Parallel 512-Stage MN3004 BBD Delay Lines (IC-41 & IC-42):
//        Separated temporal planes (~6.2 ms +/- 1.85 ms and ~11.2 ms +/- 2.25 ms)
//        eliminate thin mono comb-filter cancellation and yield thick multi-voice motion.
//   3. Exact CD4069 3-Stage RC Phase-Shift LFO Rates (IC-43, R = 1M, C = 0.039/0.047 uF):
//        LFO 1: ~2.36 Hz (+ slow 0.48 Hz organic drift)
//        LFO 2: ~1.96 Hz (0.83x asynchronous ratio + slow 0.37 Hz drift)
//        Produces rich +/- 40-50 cents chorused analog ensemble shimmer!
//   4. Warm BBD Output Reconstruction LPFs (~8.8 kHz, Q = 1.05) + gentle 32 Hz wet HPF
//      to preserve massive low-end foundation.
//   5. Authentic MONO Summing Stage (IC-32 4558) with click-free 12 ms crossfade.
class Klm76EnsembleBbd
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);

        // Allocate power-of-2 delay ring buffers covering >= 40 ms at up to 192 kHz
        int needed = static_cast<int>(std::ceil(sr * 0.045)) + 16;
        int sz = 512;
        while (sz < needed)
            sz <<= 1;
        bufMask = sz - 1;
        delayBuf1.assign(static_cast<size_t>(sz), 0.0);
        delayBuf2.assign(static_cast<size_t>(sz), 0.0);
        writeIdx = 0;

        // KLM-76 input LPF + warm MN3004 output reconstruction LPFs + low-end preserving wet HPFs
        inputLpf.prepare(sr, 15620.0, 1.084);
        outLpf1.prepare(sr, 8800.0, 1.050);
        outLpf2.prepare(sr, 8400.0, 1.050);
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

        // 12 ms click-free Ensemble switch crossfade
        fadeCoeff = 1.0 - std::exp(-1.0 / std::max(1.0, 0.012 * sr));
        wetBlend = 0.0;

        reset();
    }

    void reset() noexcept
    {
        std::fill(delayBuf1.begin(), delayBuf1.end(), 0.0);
        std::fill(delayBuf2.begin(), delayBuf2.end(), 0.0);
        writeIdx = 0;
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
        // Always feed the BBD circuit so switching ENSEMBLE ON never clicks
        const double preIn = inputLpf.processLowPass(x);

        // Authentic IC-44 + MN3004 warm asymmetrical bucket-stage saturation
        constexpr double bbdDrive = 1.35;
        constexpr double bbdAsym = 0.06;
        const double zb = bbdDrive * preIn;
        const double bbdIn = fastTanh(zb + bbdAsym * (std::sqrt(1.0 + zb * zb) - 1.0)) * (1.0 / bbdDrive);

        delayBuf1[static_cast<size_t>(writeIdx)] = bbdIn;
        delayBuf2[static_cast<size_t>(writeIdx)] = bbdIn;

        // Advance dual asynchronous CD4069 LFOs + subtle slow drift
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

        // Two separated 512-stage MN3004 temporal planes (~6.2 ms & ~11.2 ms)
        const double dSamp1 = std::clamp((0.0062 + 0.00185 * mod1) * sr, 2.0, static_cast<double>(bufMask - 4));
        const double dSamp2 = std::clamp((0.0112 + 0.00225 * mod2) * sr, 2.0, static_cast<double>(bufMask - 4));

        const double raw1 = readHermite(delayBuf1, dSamp1);
        const double raw2 = readHermite(delayBuf2, dSamp2);

        writeIdx = (writeIdx + 1) & bufMask;

        // Warm BBD output reconstruction LPFs (~8.8 kHz / 8.4 kHz) + 32 Hz wet HPF
        const double bbd1 = wetHpf1.process(outLpf1.processLowPass(raw1));
        const double bbd2 = wetHpf2.process(outLpf2.processLowPass(raw2));

        // Authentic KLM-76 IC-32 mono summing: strong dry anchor + 2 lush chorused BBDs
        const double ensRaw = (0.72 * x + 0.96 * bbd1 + 0.96 * bbd2) * 0.62;
        const double ensMono = fastTanh(ensRaw * 0.85) * (1.0 / 0.85);

        const double targetBlend = enabled ? 1.0 : 0.0;
        wetBlend += fadeCoeff * (targetBlend - wetBlend);

        return x * (1.0 - wetBlend) + ensMono * wetBlend;
    }

private:
    inline double readHermite(const std::vector<double>& buf, double delaySamples) const noexcept
    {
        const double readPos = static_cast<double>(writeIdx) - delaySamples;
        const int idx0 = static_cast<int>(std::floor(readPos));
        const double frac = readPos - static_cast<double>(idx0);

        const double ym1 = buf[static_cast<size_t>((idx0 - 1) & bufMask)];
        const double y0  = buf[static_cast<size_t>(idx0 & bufMask)];
        const double y1  = buf[static_cast<size_t>((idx0 + 1) & bufMask)];
        const double y2  = buf[static_cast<size_t>((idx0 + 2) & bufMask)];

        const double c0 = y0;
        const double c1 = 0.5 * (y1 - ym1);
        const double c2 = ym1 - 2.5 * y0 + 2.0 * y1 - 0.5 * y2;
        const double c3 = 0.5 * (y2 - ym1) + 1.5 * (y0 - y1);
        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    double sr = 48000.0;
    std::vector<double> delayBuf1;
    std::vector<double> delayBuf2;
    int bufMask = 2047;
    int writeIdx = 0;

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
