#pragma once

#include "AnalogMath.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace as3100
{

// Exact component-level model of Korg PS-3100 KLM-62 Triple Vactrol Resonators
// (Schematics DWG X-1212 & X-1213, Pages 2 & 5):
//
//   1. Input 2nd-order Sallen-Key HPF (IC11a 4558):
//        C101 = C102 = 0.033 uF, R101 = 100k, R102 = 150k
//        => fc = 39.4 Hz, Q = 0.612
//   2. Input attenuation pad:
//        R105 = 1k, R106 = 27 ohm => -31.6 dB (gain = 0.02629)
//   3. Three parallel constant-Q MFB Bandpass Filters (F101, F102, F103):
//        Matched Hamamatsu HTV P873D dual-LDR vactrols + C1/C2 = 100
//        (Blue grade: 0.056 uF / 560 pF; all 5 color grades keep C1/C2 = 100!)
//        => Constant Q = 0.5 * sqrt(100) = 5.0 across 100 Hz .. 10 kHz
//        => Bandpass peak gain = C1 / (2 * C2) = 50.0 (+34.0 dB)
//        => Net peak gain per band with input pad = 50.0 * 0.02629 = 1.314 (+2.37 dB)
//        => Vactrol optical slew: ~8 ms rise, dual-stage 38 ms / 175 ms CdS decay
//   4. Unity inverting summing stage (IC13 4558, R107/108/109/110 = 10k):
//        Three inverting MFB stages + inverting sum = net non-inverting 0 deg at peaks!
//        Constructive overlap + natural formant notches between bands + 4558 warmth.
//   5. INT dual-pot dry/wet crossfade (RES OUT 1 / RES OUT 2).
class Klm62ResonatorBank
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);

        // Exact KLM-62 input Sallen-Key HPF: fc = 39.4 Hz, Q = 0.612
        inputHpf.prepare(sr, 39.4, 0.612);
        // Output coupling cap C111 (10 uF) + 5k pot -> ~3.2 Hz DC block
        outputDc.prepare(sr, 3.5);

        // Slight natural CdS cell variance across the 3 Hamamatsu HTV P873D vactrols
        constexpr double atkMs[3] = { 7.5, 8.8, 8.1 };
        constexpr double relFast[3] = { 34.0, 41.0, 37.0 };
        constexpr double relSlow[3] = { 165.0, 195.0, 178.0 };
        constexpr double qScale[3] = { 0.985, 1.015, 1.000 };

        for (int i = 0; i < 3; ++i)
        {
            vactrols[i].prepare(sr, atkMs[i], relFast[i], relSlow[i], 0.36);
            vactrols[i].reset(0.5);
            bandQ[i] = 5.0 * qScale[i];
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
    // modCv in [-1.0, +1.0] (represents -5V..+5V from MG2 or PEAK FREQ jack)
    // modIntNorm in [0.0, 1.0] (EXT MOD INT knob; scaled when byMG2 or patched)
    // intensityNorm in [0.0, 1.0] (RESO INT dry/wet crossfade)
    double processSample(double x,
                         double peak1Norm,
                         double peak2Norm,
                         double peak3Norm,
                         double modCv,
                         double modIntNorm,
                         double intensityNorm) noexcept
    {
        const double knobs[3] = { peak1Norm, peak2Norm, peak3Norm };

        // Run input HPF & vactrols continuously so turning INT up never clicks or jumps
        const double hpIn = inputHpf.processHighPass(x);

        // Exact KLM-62 pad (27 / 1027) * MFB peak gain (50.0) = 1.3145
        // Scaled mildly so 3 overlapping peaks saturate musically in IC13 (4558)
        constexpr double bandPeakGain = 1.3145;

        double sumBands = 0.0;

        for (int i = 0; i < 3; ++i)
        {
            // KLM-62 Page 5 exponential LED driver: knob sweeps 2 decades (100 Hz .. 10 kHz)
            // Modulation sweeps up to +/- 1.65 decades at full intensity
            const double targetLog = std::clamp(knobs[i] + modCv * modIntNorm * 0.72, -0.15, 1.15);
            const double opticalLog = vactrols[i].process(targetLog);

            // 100 Hz * 100^opticalLog = 100 Hz .. 10,000 Hz (clamped safely below Nyquist)
            const double fc = std::clamp(100.0 * std::pow(100.0, opticalLog), 60.0, sr * 0.43);

            // Constant-Q TPT Bandpass (exact continuous-time MFB equivalence, zero phase inversion
            // after IC13 summing stage: H(j*w0) = +bandPeakGain, phase = 0 deg at fc)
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

            // Normalized bandpass output (unit gain at peak = k * v1)
            const double bpUnit = k * v1;
            // Subtle 4558 per-band headroom limit
            sumBands += fastTanh(bpUnit * bandPeakGain * 0.42) * (1.0 / 0.42);
        }

        // IC13 summing op-amp (4558) gentle saturation + C111 DC block
        const double resWet = outputDc.process(fastTanh(sumBands * 0.36) * (1.0 / 0.36));

        // Dual 5k pot INT crossfade between direct signal and Resonator output
        const double wet = std::clamp(intensityNorm, 0.0, 1.0);
        return x * (1.0 - wet) + resWet * wet;
    }

private:
    double sr = 48000.0;
    StaticTptSvf inputHpf;
    OnePoleHighPass outputDc;
    std::array<VactrolSlew, 3> vactrols;
    std::array<double, 3> bandQ { 5.0, 5.0, 5.0 };
    std::array<double, 3> ic1eq { 0.0, 0.0, 0.0 };
    std::array<double, 3> ic2eq { 0.0, 0.0, 0.0 };
};

} // namespace as3100
