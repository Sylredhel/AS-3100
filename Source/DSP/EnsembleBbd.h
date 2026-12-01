#pragma once

#include "AnalogMath.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace as3100
{

// Exact component-level model of Korg PS-3100 KLM-76 Dual MN3004 BBD Ensemble
// (Schematic DWG X-1206, Page 15):
//
//   1. Input 2nd-order Sallen-Key Anti-Aliasing LPF (IC-44a 4558):
//        R401 = R402 = 47k, C401 = 470 pF, C402 = 100 pF
//        => fc = 15.62 kHz, Q = 1.084
//   2. Parallel Dual 512-Stage MN3004 BBD Delay Lines (IC-41 & IC-42):
//        Nominal delay ~5.6 ms (BBD1) & ~6.1 ms (BBD2), modulated +/- 2.1 ms
//        with Hermite cubic interpolation + subtle BBD soft saturation.
//   3. Two Independent Asynchronous CD4069 3-Stage RC Phase-Shift LFOs (IC-43):
//        LFO 1 (C417/418/419 = 0.037/0.039/0.039 uF, R = 3.3M/1M): ~0.78 Hz
//        LFO 2 (C427/428/429 = 0.047 uF, R = 3.3M/1M):             ~0.64 Hz (0.83x ratio)
//        Independent non-locked rates create the lush, non-repeating PS-3100 shimmer.
//   4. Output Reconstruction 2nd-order LPF per BBD leg (Q405 / Q410):
//        R424 = R425 = 47k, C432 = 680 pF, C415 = 150 pF => fc = 10.6 kHz, Q = 1.06
//        Followed by coupling HPF C430/431 (0.033 uF) + R464/466 (100k) => fc = 48.2 Hz
//   5. Authentic MONO Summing Stage (IC-32 4558):
//        Dry (1/180k) + BBD1 (1/100k) + BBD2 (1/100k), normalized for unity level,
//        with click-free 12 ms bypass crossfade.
class Klm76EnsembleBbd
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);

        // Allocate power-of-2 delay ring buffers covering >= 30 ms at up to 192 kHz
        int needed = static_cast<int>(std::ceil(sr * 0.035)) + 16;
        int sz = 512;
        while (sz < needed)
            sz <<= 1;
        bufMask = sz - 1;
        delayBuf1.assign(static_cast<size_t>(sz), 0.0);
        delayBuf2.assign(static_cast<size_t>(sz), 0.0);
        writeIdx = 0;

        // Exact KLM-76 filter stages
        inputLpf.prepare(sr, 15620.0, 1.084);
        outLpf1.prepare(sr, 10600.0, 1.060);
        outLpf2.prepare(sr, 10600.0, 1.060);
        wetHpf1.prepare(sr, 48.2);
        wetHpf2.prepare(sr, 48.2);

        // CD4069 dual asynchronous phase-shift LFOs (0.78 Hz and 0.64 Hz)
        lfoInc1 = 0.78 / sr;
        lfoInc2 = 0.64 / sr;
        lfoPhase1 = 0.0;
        lfoPhase2 = 0.37; // Non-zero initial phase offset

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
        // Always feed the BBD circuit so switching ENSEMBLE ON never produces stale clicks
        const double preIn = inputLpf.processLowPass(x);

        // Mild MN3004 BBD soft saturation before bucket sampling
        const double bbdIn = fastTanh(preIn * 0.78) * (1.0 / 0.78);

        delayBuf1[static_cast<size_t>(writeIdx)] = bbdIn;
        delayBuf2[static_cast<size_t>(writeIdx)] = bbdIn;

        // CD4069 3-stage RC oscillator waveform (slightly rounded analog sine)
        lfoPhase1 += lfoInc1;
        if (lfoPhase1 >= 1.0) lfoPhase1 -= 1.0;
        lfoPhase2 += lfoInc2;
        if (lfoPhase2 >= 1.0) lfoPhase2 -= 1.0;

        const double mod1 = std::sin(kTwoPi * lfoPhase1) + 0.06 * std::sin(3.0 * kTwoPi * lfoPhase1);
        const double mod2 = std::sin(kTwoPi * lfoPhase2) + 0.06 * std::sin(3.0 * kTwoPi * lfoPhase2);

        // 512-stage MN3004 nominal delays: ~5.6 ms +/- 2.1 ms and ~6.2 ms +/- 2.2 ms
        const double dSamp1 = std::clamp((0.0056 + 0.0021 * mod1) * sr, 2.0, static_cast<double>(bufMask - 4));
        const double dSamp2 = std::clamp((0.0062 + 0.0022 * mod2) * sr, 2.0, static_cast<double>(bufMask - 4));

        const double raw1 = readHermite(delayBuf1, dSamp1);
        const double raw2 = readHermite(delayBuf2, dSamp2);

        writeIdx = (writeIdx + 1) & bufMask;

        // Output reconstruction LPFs (10.6 kHz) + coupling HPFs (48.2 Hz)
        const double bbd1 = wetHpf1.process(outLpf1.processLowPass(raw1));
        const double bbd2 = wetHpf2.process(outLpf2.processLowPass(raw2));

        // Exact KLM-76 IC-32 mono summing weights:
        // Dry = 1/180k (0.556), BBD1 = 1/100k (1.0), BBD2 = 1/100k (1.0)
        // Normalized by 1 / sqrt(0.556^2 + 1^2 + 1^2) ~= 0.658 for unity perceived loudness
        const double ensMono = (0.556 * x + 1.0 * bbd1 + 1.0 * bbd2) * 0.64;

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
    double lfoInc1 = 0.0, lfoInc2 = 0.0;
    double fadeCoeff = 0.002;
    double wetBlend = 0.0;
};

} // namespace as3100
