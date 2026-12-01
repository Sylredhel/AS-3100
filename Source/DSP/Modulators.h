#pragma once

#include "AnalogMath.h"
#include <algorithm>
#include <cmath>

namespace as3100
{

// KLM-63 Page 8: Modulation Generator 1 (MG 1)
// Wide-range oscillator (< 0.1 Hz .. > 1 kHz audio-rate!) + 2SC644 White/Pink Noise.
// 6 waveforms:
//   0 = Triangle
//   1 = Falling Sawtooth
//   2 = Rising Sawtooth
//   3 = Square
//   4 = White Noise
//   5 = Pink Noise
class ModulationGenerator1
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);
        noise.prepare(sr, 0x31006301u);
        phase = 0.0;
        lastOut = 0.0;
    }

    void reset() noexcept
    {
        phase = 0.0;
        noise.reset();
        lastOut = 0.0;
    }

    // knobNorm in [0, 1] -> 0.08 Hz .. 1200 Hz exponential
    // freqCv in [-1, +1] (-5V..+5V) -> +/- 3.5 octaves modulation
    // Returns signal in [-1.0, +1.0] (representing 5 Vp-p / -5V..+5V normalized)
    double processSample(int waveform, double knobNorm, double freqCv) noexcept
    {
        const double baseHz = 0.08 * std::pow(15000.0, std::clamp(knobNorm, 0.0, 1.0));
        const double hz = std::clamp(baseHz * std::pow(2.0, freqCv * 3.5), 0.04, std::min(2000.0, sr * 0.42));
        const double dt = hz / sr;

        phase += dt;
        if (phase >= 1.0)
            phase -= std::floor(phase);

        double white = 0.0, pink = 0.0;
        noise.processSample(white, pink);

        double out = 0.0;
        switch (waveform)
        {
            case 0: // Triangle
                out = (phase < 0.5) ? (4.0 * phase - 1.0) : (3.0 - 4.0 * phase);
                break;
            case 1: // Falling Sawtooth (PolyBLEP antialiased for audio-rate AM/FM)
                out = (1.0 - 2.0 * phase) + polyBlep(phase, dt);
                break;
            case 2: // Rising Sawtooth
                out = (2.0 * phase - 1.0) - polyBlep(phase, dt);
                break;
            case 3: // Square
            {
                const double p2 = (phase + 0.5 >= 1.0) ? (phase - 0.5) : (phase + 0.5);
                out = ((phase < 0.5) ? 1.0 : -1.0) + polyBlep(phase, dt) - polyBlep(p2, dt);
                break;
            }
            case 4: // White Noise
                out = white;
                break;
            case 5: // Pink Noise
            default:
                out = pink;
                break;
        }

        lastOut = out;
        return out;
    }

    double getLedBrightness() const noexcept
    {
        return std::clamp(0.5 * (lastOut + 1.0), 0.0, 1.0);
    }

private:
    double sr = 48000.0;
    double phase = 0.0;
    double lastOut = 0.0;
    AnalogNoiseGenerator noise;
};

// KLM-63 Page 9: Modulation Generator 2 (MG 2)
// Triangle oscillator, 0.25 Hz .. 12 Hz (Manual Page 26: "< 0.3 Hz to > 10 Hz").
// Internally normalled to SG PWM and RESO (by MG2).
class ModulationGenerator2
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);
        phase = 0.0;
        lastOut = 0.0;
    }

    void reset() noexcept
    {
        phase = 0.0;
        lastOut = 0.0;
    }

    double processSample(double knobNorm) noexcept
    {
        const double hz = 0.25 * std::pow(48.0, std::clamp(knobNorm, 0.0, 1.0));
        phase += hz / sr;
        if (phase >= 1.0)
            phase -= std::floor(phase);
        lastOut = (phase < 0.5) ? (4.0 * phase - 1.0) : (3.0 - 4.0 * phase);
        return lastOut;
    }

    double getLedBrightness() const noexcept
    {
        return std::clamp(0.5 * (lastOut + 1.0), 0.0, 1.0);
    }

private:
    double sr = 48000.0;
    double phase = 0.0;
    double lastOut = 0.0;
};

// KLM-76 Page 18: Sample & Hold (S/H)
// Clock frequency ~0.1 Hz .. ~50 Hz ("C1.2Hz AT CENTER POSITION").
// SYNCHRO switch syncs sample trigger to keyboard new-note trigger.
class SampleAndHold
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);
        phase = 0.0;
        heldValue = 0.0;
        ledPulse = 0.0;
        ledDecay = std::exp(-1.0 / std::max(1.0, 0.065 * sr));
    }

    void reset() noexcept
    {
        phase = 0.0;
        heldValue = 0.0;
        ledPulse = 0.0;
    }

    double processSample(double inputSignal, double clockKnobNorm,
                         bool synchroOn, bool kbdTrigPulse) noexcept
    {
        // Exponential clock curve passing through ~1.2 Hz at center (0.5):
        // 0.08 * (225 ^ knob) -> at 0.0: 0.08 Hz, at 0.5: 1.20 Hz, at 1.0: 18.0 Hz
        // Or 0.06 * 400^knob -> at 0.5: 1.20 Hz, at 1.0: 24.0 Hz!
        const double hz = 0.06 * std::pow(400.0, std::clamp(clockKnobNorm, 0.0, 1.0));

        bool takeSample = false;
        if (synchroOn && kbdTrigPulse)
        {
            phase = 0.0;
            takeSample = true;
        }
        else
        {
            phase += hz / sr;
            if (phase >= 1.0)
            {
                phase -= std::floor(phase);
                takeSample = true;
            }
        }

        if (takeSample)
        {
            heldValue = std::clamp(inputSignal, -1.0, 1.0);
            ledPulse = 1.0;
        }
        else
        {
            ledPulse *= ledDecay;
        }

        return heldValue;
    }

    double getLedBrightness() const noexcept
    {
        return std::clamp(ledPulse, 0.0, 1.0);
    }

private:
    double sr = 48000.0;
    double phase = 0.0;
    double heldValue = 0.0;
    double ledPulse = 0.0;
    double ledDecay = 0.999;
};

// KLM-76 Pages 16-17: General Envelope Generator (GEG)
// Delay (0..10 s) -> Attack (2 ms..10 s) -> Hold while gated -> Release (5 ms..10 s)
// - KBD TRIG SELECT: 0=OFF, 1..5 = minimum simultaneous keys required to trigger
// - AUTO switch: completes full Delay -> Attack -> Release even if trigger drops early
// - Polarity switch: Normal (+5V / 0V -> [0..+1]) vs Reverse (0V / -5V -> [0..-1]) on OUT 1
// - OUT 2 is always positive [0..+1] (0..+5V, normalled to VCA 1)
class GeneralEnvelopeGenerator
{
public:
    enum class Stage { Idle, Delay, Attack, Sustain, Release };

    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() noexcept
    {
        stage = Stage::Idle;
        delayElapsedSec = 0.0;
        envValue = 0.0;
        prevGate = false;
    }

    // Returns out1 (polarity-switched [-1..+1]) and out2 (always [0..+1])
    void processSample(bool gegOn,
                       bool gateActive,
                       double delayNorm,
                       double attackNorm,
                       double releaseNorm,
                       bool autoMode,
                       bool reversePolarity,
                       double& out1,
                       double& out2) noexcept
    {
        if (!gegOn)
        {
            stage = Stage::Idle;
            envValue = 0.0;
            prevGate = gateActive;
            out1 = 0.0;
            out2 = 0.0;
            return;
        }

        const bool risingEdge = gateActive && !prevGate;
        prevGate = gateActive;

        // Schematic Page 16: MAX 10 SEC on DELAY, ATTACK, RELEASE
        const double delaySec = (delayNorm < 0.005) ? 0.0 : (0.005 * std::pow(2000.0, delayNorm));
        const double atkSec   = 0.002 * std::pow(5000.0, std::clamp(attackNorm, 0.0, 1.0));
        const double relSec   = 0.005 * std::pow(2000.0, std::clamp(releaseNorm, 0.0, 1.0));

        if (risingEdge)
        {
            delayElapsedSec = 0.0;
            stage = (delaySec > 1e-4) ? Stage::Delay : Stage::Attack;
        }

        switch (stage)
        {
            case Stage::Idle:
                envValue = 0.0;
                break;

            case Stage::Delay:
                if (!gateActive && !autoMode)
                {
                    stage = Stage::Release;
                }
                else
                {
                    delayElapsedSec += 1.0 / sr;
                    if (delayElapsedSec >= delaySec)
                        stage = Stage::Attack;
                }
                break;

            case Stage::Attack:
                if (!gateActive && !autoMode)
                {
                    stage = Stage::Release;
                }
                else
                {
                    // Analog linear/gentle-RC ramp (Manual Fig. 25 shows crisp ramp to peak)
                    envValue += 1.0 / std::max(1.0, atkSec * sr);
                    if (envValue >= 1.0)
                    {
                        envValue = 1.0;
                        stage = (gateActive) ? Stage::Sustain : Stage::Release;
                    }
                }
                break;

            case Stage::Sustain:
                envValue = 1.0;
                if (!gateActive)
                    stage = Stage::Release;
                break;

            case Stage::Release:
            {
                // Analog discharge
                envValue -= 1.0 / std::max(1.0, relSec * sr);
                if (envValue <= 0.0)
                {
                    envValue = 0.0;
                    stage = Stage::Idle;
                }
                break;
            }
        }

        out2 = envValue; // 0..+5V normalized to [0..+1]
        out1 = reversePolarity ? (-envValue) : envValue;
    }

private:
    double sr = 48000.0;
    Stage stage = Stage::Idle;
    double delayElapsedSec = 0.0;
    double envValue = 0.0;
    bool prevGate = false;
};

// KLM-76 Page 20 & Manual Pages 30-31: Voltage Processor (VP 1 / VP 2)
// Exact formula from Manual Fig. 27:
//   When patched (input in [-1..+1] representing -5V..+5V):
//     out = B + ((in + 1) / 2) * (A - B)
//   When unpatched (open jack, R234=1M / R236=3M):
//     Acts as a manual DC generator with B as coarse (0.75) and A as fine (0.25)
//     (matching Manual Page 31: "coarse with Limiter B, fine with Limiter A").
inline double processVoltageProcessor(bool vpOn,
                                      bool hasInput,
                                      double inputNorm,
                                      double limANorm,
                                      double limBNorm) noexcept
{
    if (!vpOn)
        return 0.0;

    if (!hasInput)
    {
        return std::clamp(0.75 * limBNorm + 0.25 * limANorm, -1.0, 1.0);
    }

    const double t = 0.5 * (std::clamp(inputNorm, -1.0, 1.0) + 1.0);
    return std::clamp(limBNorm + t * (limANorm - limBNorm), -1.0, 1.0);
}

// KLM-62D Page 6 & Manual Page 16: 2SK30GR JFET Amplitude / Ring Modulator
// AM knob 0..10:
//   0  -> bypass (clean signal)
//   5  -> 100% AM (Tremolo): x * (0.5 + 0.5 * m)
//   10 -> 200% AM (Ring Modulator): x * m
class AmplitudeModulator
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);
        smoothCoeff = 1.0 - std::exp(-1.0 / std::max(1.0, 0.008 * sr));
        depthState = 0.0;
    }

    void reset() noexcept
    {
        depthState = 0.0;
    }

    double processSample(double x, double modSignal, bool amOn, double amKnob0to10) noexcept
    {
        const double targetDepth = amOn ? std::clamp(amKnob0to10 * 0.2, 0.0, 2.0) : 0.0;
        depthState += smoothCoeff * (targetDepth - depthState);

        if (depthState < 1e-5)
            return x;

        const double carrierGain = 1.0 - 0.5 * depthState;
        const double modGain = 0.5 * depthState;
        // Subtle 2SK30GR JFET nonlinearity
        const double mSat = fastTanh(modSignal * 1.12) * (1.0 / 1.12);
        return x * (carrierGain + modGain * mSat);
    }

private:
    double sr = 48000.0;
    double smoothCoeff = 0.0025;
    double depthState = 0.0;
};

} // namespace as3100
