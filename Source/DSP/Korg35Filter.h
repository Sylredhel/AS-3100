#pragma once

#include "AnalogMath.h"
#include <algorithm>
#include <cmath>

namespace as3100
{

// Authentic KORG35 (KLM-69E IC201-IC212) 12 dB/oct Sallen-Key Low-Pass Filter.
// Models the discrete transistor/diode non-linear resonance feedback path:
//   - Two cascaded TPT 1-pole low-pass stages with Sallen-Key bandpass feedback
//   - Asymmetrical diode/BJT soft clipping in the feedback loop produces the
//     signature woody, vocal, slightly gritty KORG35 self-oscillation and
//     natural bass compression at high PEAK settings.
//   - Internal 2x oversampling per voice keeps high-cutoff resonance accurate
//     and stable without Nyquist warping artifacts.
class Korg35LowPassFilter
{
public:
    void prepare(double hostSampleRate, double cutoffTolRatio = 1.0, double resTolRatio = 1.0) noexcept
    {
        osSampleRate = std::max(16000.0, hostSampleRate * 2.0);
        fcTol = std::clamp(cutoffTolRatio, 0.94, 1.06);
        qTol = std::clamp(resTolRatio, 0.94, 1.06);
        reset();
    }

    void reset() noexcept
    {
        s1 = 0.0;
        s2 = 0.0;
        prevIn = 0.0;
    }

    // peakNorm in [0.0, 1.0] (PEAK knob 0..10)
    // cutoffHz in [20.0, 20000.0]
    double processSample(double x, double cutoffHz, double peakNorm) noexcept
    {
        const double fc = std::clamp(cutoffHz * fcTol, 18.0, osSampleRate * 0.42);
        const double g = std::tan(kPi * fc / osSampleRate);
        const double G = g / (1.0 + g);

        // KORG35 resonance taper: gentle woody vocal bump in 0..8,
        // crossing self-oscillation threshold (k = 2.0) around PEAK = 9.0..10
        const double p = std::clamp(peakNorm, 0.0, 1.0);
        const double k = std::clamp((p * 1.68 + p * p * 0.50) * qTol, 0.0, 2.18);

        // 2x internal oversampling via midpoint linear interpolation + 2-tap box avg
        const double midX = 0.5 * (prevIn + x);
        prevIn = x;

        const double y0 = tickCore(midX, g, G, k);
        const double y1 = tickCore(x, g, G, k);
        return 0.5 * (y0 + y1);
    }

private:
    // Asymmetrical diode/BJT soft-clipping characteristic of KORG35 feedback loop
    static inline double korg35Clip(double u, double& derivOut) noexcept
    {
        // Slight asymmetry (0.065) adds warm 2nd harmonic characteristic of single-ended
        // BJT/diode limiting inside the KORG35 hybrid module; bias offset removed at u=0.
        constexpr double drive = 1.55;
        constexpr double asym = 0.065;
        const double z = drive * u;
        const double shifted = z + asym * (std::sqrt(1.0 + z * z) - 1.0);
        const double th = fastTanh(shifted);
        const double sech2 = std::max(1e-6, 1.0 - th * th);
        const double dShiftedDz = 1.0 + asym * (z / std::sqrt(1.0 + z * z));
        derivOut = sech2 * dShiftedDz;
        return th / drive;
    }

    inline double tickCore(double x, double g, double G, double k) noexcept
    {
        // Gentle input stage BJT headroom (characteristic KLM-69E transistor input)
        const double xSat = fastTanh(x * 0.88) * (1.0 / 0.88);

        // Linear Sallen-Key predictor for v_bp = v1 - v2
        // v1 = G * (xSat + k * f(v_bp)) + s1 / (1 + g)
        // v2 = G * v1 + s2 / (1 + g)
        // => v_bp = (1 - G) * v1 - s2 / (1 + g)
        //         = (1 - G) * G * (xSat + k * f(v_bp)) + (1 - G) * (s1 / (1 + g)) - s2 / (1 + g)
        const double inv1pG = 1.0 / (1.0 + g);
        const double s1n = s1 * inv1pG;
        const double s2n = s2 * inv1pG;
        const double oneMinusG = 1.0 - G;
        const double alpha = oneMinusG * G;
        const double baseBp = alpha * xSat + oneMinusG * s1n - s2n;

        // Initial linear estimate
        const double linDen = std::max(0.05, 1.0 - alpha * k);
        double vbp = baseBp / linDen;

        // 2 Newton-Raphson iterations solve the non-linear ZDF loop accurately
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

        // TPT stage 1
        const double u1 = xSat + fb;
        const double v1 = (g * u1 + s1) * inv1pG;
        s1 = 2.0 * v1 - s1;

        // TPT stage 2
        const double v2 = (g * v1 + s2) * inv1pG;
        s2 = 2.0 * v2 - s2;

        // Subtle output safety clamp (prevents runaway even at extreme self-oscillation)
        return fastTanh(v2 * 0.45) * (1.0 / 0.45);
    }

    double osSampleRate = 96000.0;
    double fcTol = 1.0;
    double qTol = 1.0;
    double s1 = 0.0;
    double s2 = 0.0;
    double prevIn = 0.0;
};

} // namespace as3100
