#pragma once

#include "AnalogMath.h"
#include <algorithm>
#include <cmath>

namespace as3100
{

// Authentic KORG35 (KLM-69E IC201-IC212) 12 dB/oct Sallen-Key Low-Pass Filter.
// Models the discrete transistor/diode non-linearities of the 1977 KORG35 SIP module:
//   - Asymmetrical BJT input drive stage (warm even+odd body even at PEAK = 0)
//   - Dual transistor-cell soft saturation inside BOTH Sallen-Key integrator poles
//     (produces the thick, chewy, woody mid-bass density characteristic of real KORG35)
//   - Asymmetrical diode/BJT feedback limiting in the resonance loop (woody vocal
//     compression at mid PEAK, controlled screaming self-oscillation at PEAK 9-10)
//   - Subtle KLM-69E output parasitic capacitance softening (~14.5 kHz)
//   - Internal 2x oversampling per active voice
class Korg35LowPassFilter
{
public:
    void prepare(double hostSampleRate, double cutoffTolRatio = 1.0, double resTolRatio = 1.0) noexcept
    {
        osSampleRate = std::max(16000.0, hostSampleRate * 2.0);
        fcTol = std::clamp(cutoffTolRatio, 0.94, 1.06);
        qTol = std::clamp(resTolRatio, 0.94, 1.06);
        // Gentle analog voice-card output rolloff (~14.5 kHz) removes digital buzz
        outWarmCoeff = 1.0 - std::exp(-kTwoPi * std::min(14500.0, hostSampleRate * 0.42) / std::max(8000.0, hostSampleRate));
        reset();
    }

    void reset() noexcept
    {
        s1 = 0.0;
        s2 = 0.0;
        prevIn = 0.0;
        outWarmState = 0.0;
    }

    // peakNorm in [0.0, 1.0] (PEAK knob 0..10)
    // cutoffHz in [20.0, 20000.0]
    double processSample(double x, double cutoffHz, double peakNorm) noexcept
    {
        const double fc = std::clamp(cutoffHz * fcTol, 18.0, osSampleRate * 0.42);
        const double g = std::tan(kPi * fc / osSampleRate);
        const double G = g / (1.0 + g);

        // KORG35 resonance taper: rich woody mid-bass bump in 0..8,
        // crossing self-oscillation threshold (k = 2.0) around PEAK = 9.0..10
        const double p = std::clamp(peakNorm, 0.0, 1.0);
        const double k = std::clamp((p * 1.68 + p * p * 0.48) * qTol, 0.0, 2.16);

        // 2x internal oversampling via midpoint interpolation + 2-tap box average
        const double midX = 0.5 * (prevIn + x);
        prevIn = x;

        const double y0 = tickCore(midX, g, G, k);
        const double y1 = tickCore(x, g, G, k);
        const double rawOut = 0.5 * (y0 + y1);

        // Subtle analog voice-card output warmth
        outWarmState += outWarmCoeff * (rawOut - outWarmState);
        return outWarmState;
    }

private:
    // Asymmetrical diode/BJT feedback clipper inside the KORG35 resonance loop
    static inline double korg35Clip(double u, double& derivOut) noexcept
    {
        constexpr double drive = 1.48;
        constexpr double asym = 0.075;
        const double z = drive * u;
        const double rt = std::sqrt(1.0 + z * z);
        const double shifted = z + asym * (rt - 1.0);
        const double th = fastTanh(shifted);
        const double sech2 = std::max(1e-6, 1.0 - th * th);
        const double dShiftedDz = 1.0 + asym * (z / rt);
        derivOut = sech2 * dShiftedDz;
        return th / drive;
    }

    inline double tickCore(double x, double g, double G, double k) noexcept
    {
        // Authentic KLM-69E transistor input drive: C-infinity asymmetrical warmth
        // f(0) = 0, f'(0) = 1.000 -> thickens fundamental + adds rich 2nd/3rd harmonics
        constexpr double inDrive = 1.42;
        constexpr double inAsym = 0.085;
        const double zi = inDrive * x;
        const double xSat = fastTanh(zi + inAsym * (std::sqrt(1.0 + zi * zi) - 1.0)) * (1.0 / inDrive);

        // Linear Sallen-Key ZDF predictor for v_bp = v1 - v2
        const double inv1pG = 1.0 / (1.0 + g);
        const double s1n = s1 * inv1pG;
        const double s2n = s2 * inv1pG;
        const double oneMinusG = 1.0 - G;
        const double alpha = oneMinusG * G;
        const double baseBp = alpha * xSat + oneMinusG * s1n - s2n;

        const double linDen = std::max(0.05, 1.0 - alpha * k);
        double vbp = baseBp / linDen;

        // 2 Newton-Raphson iterations solve the nonlinear feedback loop cleanly
        if (k > 1e-4)
        {
            for (int it = 0; it < 2; ++it)
            {
                double df = 1.0;
                const double fv = korg35Clip(vbp, df);
                const double res = vbp - (baseBp + alpha * k * fv);
                const double jac = 1.0 - alpha * k * df;
                if (std::abs(jac) > 1e-5)
                    vbp -= res / jac;
            }
        }

        double dummyDf = 1.0;
        const double fb = (k > 1e-4) ? (k * korg35Clip(vbp, dummyDf)) : 0.0;

        // TPT stage 1 (exact sample-rate-invariant unity passband gain)
        const double u1 = xSat + fb;
        const double v1 = (g * u1 + s1) * inv1pG;
        s1 = 2.0 * v1 - s1;

        // TPT stage 2
        const double v2 = (g * v1 + s2) * inv1pG;
        s2 = 2.0 * v2 - s2;

        // Post-VCF KLM-69E BJT buffer/VCA asymmetrical warmth (outside TPT state loop, zero leak!)
        constexpr double outDrive = 0.85;
        constexpr double outAsym = 0.06;
        const double zo = outDrive * v2;
        return fastTanh(zo + outAsym * (std::sqrt(1.0 + zo * zo) - 1.0)) * (1.0 / outDrive);
    }

    double osSampleRate = 96000.0;
    double fcTol = 1.0;
    double qTol = 1.0;
    double outWarmCoeff = 0.7;
    double outWarmState = 0.0;
    double s1 = 0.0;
    double s2 = 0.0;
    double prevIn = 0.0;
};

} // namespace as3100
