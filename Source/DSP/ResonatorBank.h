#pragma once

#include "AnalogMath.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace as3100
{

// Component-level model of Korg PS-3100 KLM-62 Triple Vactrol Resonators
// (Schematics DWG X-1212 & X-1213, Pages 2 & 5):
//
//   1. Input 2nd-order Sallen-Key HPF on Resonator path (IC11a 4558):
//        C101 = C102 = 0.033 uF, R101 = 100k, R102 = 150k => fc = 39.4 Hz, Q = 0.612
//   2. Three parallel MFB Bandpass Filters (F101, F102, F103):
//        Hamamatsu HTV P873D dual-LDR vactrols (100 Hz .. 10 kHz)
//        Dramatic resonant formant peak (Q ~= 4.1, +9.4 dB into warm asymmetrical
//        4558 op-amp overdrive) with realistic per-LDR optical lag spread so the
//        three peaks breathe slightly asynchronously during MG-2 / S&H sweeps.
//   3. Unity non-inverting summing stage (IC13 4558) with warm analog compression.
//   4. Body-preserving equal-power INT crossfade (RES OUT 1 / RES OUT 2).
class Klm62ResonatorBank
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);

        // Exact KLM-62 input Sallen-Key HPF (39.4 Hz, Q = 0.612) on wet resonator feed
        inputHpf.prepare(sr, 39.4, 0.612);
        outputDc.prepare(sr, 3.5);

        // Distinct per-vactrol CdS optical curves (causes organic asynchronous breath!)
        constexpr double atkMs[3]   = { 6.5,  11.5,  8.8 };
        constexpr double relFast[3] = { 30.0, 48.0,  39.0 };
        constexpr double relSlow[3] = { 150.0, 230.0, 185.0 };
        constexpr double qLoaded[3] = { 3.95, 4.30,  4.12 };

        for (int i = 0; i < 3; ++i)
        {
            vactrols[i].prepare(sr, atkMs[i], relFast[i], relSlow[i], 0.42);
            vactrols[i].reset(0.5);
            bandQ[i] = qLoaded[i];
            ic1eq[i] = 0.0;
            ic2eq[i] = 0.0;
        }
    }

    void reset() noexcept
    {
        inputHpf.reset();
        outputDc.reset();
        for (int i = 0; i < 3; ++i)
        {
            ic1eq[i] = 0.0;
            ic2eq[i] = 0.0;
        }
    }

    // peakKnobNorm[0..2] in [0.0, 1.0] (RESO 1/2/3 knobs: 100 Hz .. 10 kHz)
    // modCv in [-1.0, +1.0] (-5V..+5V from MG2 or PEAK FREQ jack)
    // modIntNorm in [0.0, 1.0]
    // intensityNorm in [0.0, 1.0] (RESO INT knob 0..10)
    double processSample(double x,
                         double peak1Norm,
                         double peak2Norm,
                         double peak3Norm,
                         double modCv,
                         double modIntNorm,
                         double intensityNorm) noexcept
    {
        const double knobs[3] = { peak1Norm, peak2Norm, peak3Norm };

        // Per-vactrol LED/LDR tracking knee variance (slightly unique sweep per band)
        constexpr double modTrackScale[3] = { 0.94, 1.06, 1.00 };

        // Always update input HPF & vactrols so turning INT up never clicks
        const double hpIn = inputHpf.processHighPass(x);

        // Bold 1977 resonant formant gain (+9.4 dB per band) pushing into warm 4558 grit
        constexpr double bandPeakGain = 2.95;

        double sumBands = 0.0;

        for (int i = 0; i < 3; ++i)
        {
            const double targetLog = std::clamp(
                knobs[i] + modCv * modIntNorm * 0.74 * modTrackScale[i], -0.15, 1.15);
            const double opticalLog = vactrols[i].process(targetLog);

            // 100 Hz .. 10,000 Hz exponential sweep
            const double fc = std::clamp(100.0 * std::pow(100.0, opticalLog), 60.0, sr * 0.43);

            const double g = std::tan(kPi * fc / sr);
            const double k = 1.0 / bandQ[i];
            const double a1 = 1.0 / (1.0 + g * (g + k));
            const double a2 = g * a1;
            const double a3 = g * a2;

            const double v3 = hpIn - ic2eq[i];
            const double v1 = a1 * ic1eq[i] + a2 * v3;
            const double v2 = ic2eq[i] + a2 * ic1eq[i] + a3 * v3;
            ic1eq[i] = 2.0 * v1 - ic1eq[i];
            ic2eq[i] = 2.0 * v2 - ic2eq[i];

            const double bpUnit = k * v1;
            // Asymmetrical 4558 per-band warm formant overdrive
            const double z = bpUnit * bandPeakGain * 0.78;
            const double bandSat = fastTanh(z + 0.075 * (std::sqrt(1.0 + z * z) - 1.0)) * (1.0 / 0.78);
            sumBands += bandSat;
        }

        // IC13 summing stage (4558) warm glue + C111 DC block
        const double zs = sumBands * 0.62;
        const double resClipped = fastTanh(zs + 0.05 * (std::sqrt(1.0 + zs * zs) - 1.0)) * (1.0 / 0.62);
        const double resWet = outputDc.process(resClipped);

        // Equal-power / body-preserving crossfade:
        // Retains full bass weight through INT 0..8, reaches 100% pure formant choir at INT = 10
        const double wet = std::clamp(intensityNorm, 0.0, 1.0);
        const double dryGain = std::cos(wet * (kPi * 0.5));
        const double wetGain = std::sin(wet * (kPi * 0.5)) * 1.08;
        return x * dryGain + resWet * wetGain;
    }

private:
    double sr = 48000.0;
    StaticTptSvf inputHpf;
    OnePoleHighPass outputDc;
    std::array<VactrolSlew, 3> vactrols;
    std::array<double, 3> bandQ { 3.95, 4.30, 4.12 };
    std::array<double, 3> ic1eq { 0.0, 0.0, 0.0 };
    std::array<double, 3> ic2eq { 0.0, 0.0, 0.0 };
};

} // namespace as3100
