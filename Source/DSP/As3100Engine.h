#pragma once

#include "AnalogMath.h"
#include "EnsembleBbd.h"
#include "Korg35Filter.h"
#include "Modulators.h"
#include "PatchMatrix.h"
#include "ResonatorBank.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace as3100
{

constexpr int kLowestMidiNote = 29;   // F1 (Authentic 48-key PS-3100 keyboard: F1..E5)
constexpr int kNumKeys = 48;          // 4 octaves: F1 (29) .. E5 (76)
constexpr int kHighestMidiNote = kLowestMidiNote + kNumKeys - 1; // 76 = E5

// Snapshot of all front-panel controls consumed by the audio engine per sample/block.
struct SynthParams
{
    // 1. Temperament Adjust (12 notes: 0=C, 1=C#, ..., 11=B, range -100..+100 cents)
    std::array<double, 12> temperamentCents {};

    // 2. Signal Generators (SG)
    int sgWaveform = 1;       // 0=Tri, 1=Saw, 2=Sq50, 3=Pulse25, 4=Pulse12, 5=PWM
    double sgPwmInt = 0.0;    // 0..10
    double sgFine = 0.0;      // -100..+100 cents
    double sgCoarse = 0.0;    // -12..+12 semitones
    int sgScale = 1;          // 0=16', 1=8', 2=4', 3=2'
    bool sgModOn = false;
    bool sgModReverse = false; // N (false) / R (true)
    double sgMg1Int = 0.0;    // 0..10
    double sgExtInt = 0.0;    // 0..10

    // 3. Dynamic Lowpass Filters (DLPF)
    double dlpfFc = 10.0;     // 0..10
    double dlpfPeak = 0.0;    // 0..10
    double dlpfKbdBal = 0.0;  // -5..+5
    double dlpfExpand = 0.0;  // 0..10
    bool dlpfModOn = false;
    double dlpfMg1Int = 0.0;  // 0..10
    double dlpfExtInt = 0.0;  // 0..10

    // 4. Envelope Modifiers (EM)
    double emAttack = 0.0;    // 0..10
    double emDecay = 0.0;     // 0..10
    double emSustain = 10.0;  // 0..10
    int emReleaseMode = 0;    // 0=D (Damped), 1=HD (Half-Damped), 2=R (Release)
    bool emHold = false;

    // 5. Resonators (RESO)
    double resoInt = 0.0;     // 0..10
    double reso1 = 2.5;       // 0..10 (100 Hz .. 10 kHz)
    double reso2 = 5.0;       // 0..10
    double reso3 = 7.5;       // 0..10
    bool resoByMg2 = false;
    double resoExtInt = 0.0;  // 0..10

    // 6. Total Signal Modifier
    double amInt = 0.0;       // 0..10 (5 = 100% AM, 10 = 200% Ring Mod)
    bool amOn = false;
    bool ensembleOn = false;
    bool vca1On = false;
    bool vca2On = false;
    double kbdVolBal = 0.0;   // -5..+5
    double finalVol = 5.0;    // 0..10
    double directVol = 0.0;   // 0..10

    // 7. Sample & Hold
    double shClock = 5.0;     // 0..10 (~1.2 Hz at 5)
    bool shSynchro = false;

    // 8. Modulation Generators
    int mg1Waveform = 0;      // 0=Tri, 1=FallSaw, 2=RiseSaw, 3=Sq, 4=White, 5=Pink
    double mg1Freq = 3.0;     // 0..10 (< 0.1 Hz .. > 1 kHz)
    double mg2Freq = 3.5;     // 0..10 (0.25 Hz .. 12 Hz)

    // 9. General Envelope Generator (GEG)
    bool gegOn = true;
    int gegTrigSelect = 0;    // 0=OFF, 1..5 keys
    double gegDelay = 0.0;    // 0..10 (up to 10 s)
    double gegAttack = 0.0;   // 0..10 (up to 10 s)
    double gegRelease = 0.0;  // 0..10 (up to 10 s)
    bool gegAuto = false;
    bool gegReverse = false;  // false = +5V/0V, true = 0V/-5V

    // 10. Voltage Processors (VP 1 & VP 2)
    bool vpOn = true;
    double vp1A = 5.0;        // -5..+5 V
    double vp1B = -5.0;       // -5..+5 V
    double vp2A = 5.0;        // -5..+5 V
    double vp2B = -5.0;       // -5..+5 V

    // 11. Patchbay switches & Manual Controllers
    bool mvcaSourceSh = false; // false=MG1, true=S/H
    bool vp2SourceVp1 = false; // false=External/DC, true=VP1 OUT
    double controlWheel = 0.0; // -1..+1 (-5V..+5V)
    bool momentarySwitch = false;
};

// Complete 1977 Korg PS-3100 48-Voice Polyphonic Synthesizer Engine
class As3100Engine
{
public:
    struct VoiceCard
    {
        bool keyDown = false;
        bool heldLatch = false;
        bool inAttack = false;
        double env = 0.0;
        Korg35LowPassFilter vcf;

        // Deterministic 1977 discrete voice-card component tolerances
        double fcTol = 1.0;
        double qTol = 1.0;
        double egTol = 1.0;
        double vcaTol = 1.0;
        double ladderTol = 0.0; // +/- 3.5% KLM-64E resistor ladder / PW variance per card
    };

    void prepare(double sampleRate) noexcept
    {
        sr = std::max(8000.0, sampleRate);

        // Initialize 12 independent master VCOs + slow analog thermal drift
        FastRng calRng;
        calRng.seed(0x19773100u);

        for (int pc = 0; pc < 12; ++pc)
        {
            // Random initial oscillator phases (12 free-running top-octave master oscillators)
            masterPhase[static_cast<size_t>(pc)] = (0.5 * (calRng.nextBipolar() + 1.0)) * 8.0;
            // Natural 1977 VR11-16 trimmer calibration tolerance (+/- 1.8 cents fixed per pitch class)
            // plus +/- 0.75 cents independent slow thermal drift (octaves remain 100% phase-locked)
            masterCalCents[static_cast<size_t>(pc)] = calRng.nextBipolar() * 1.80;
            masterDrift[static_cast<size_t>(pc)].prepare(sr, 0x31000100u + static_cast<uint32_t>(pc * 97), 0.75);
        }

        // Initialize 48 discrete voice cards (KLM-69E x 4 boards) with authentic 1977
        // carbon-film resistor & tantalum capacitor tolerances (bold, tangible organic variation!)
        for (int k = 0; k < kNumKeys; ++k)
        {
            auto& v = voices[static_cast<size_t>(k)];
            v.keyDown = false;
            v.heldLatch = false;
            v.inAttack = false;
            v.env = 0.0;
            v.fcTol = 1.0 + calRng.nextBipolar() * 0.055;     // +/- 5.5% cutoff spread per key
            v.qTol  = 1.0 + calRng.nextBipolar() * 0.045;     // +/- 4.5% KORG35 peak spread
            v.egTol = 1.0 + calRng.nextBipolar() * 0.070;     // +/- 7.0% C201 tantalum RC spread
            v.vcaTol = 1.0 + calRng.nextBipolar() * 0.085;    // +/- 0.75 dB BJT VCA spread
            v.ladderTol = calRng.nextBipolar() * 0.032;       // +/- 3.2% KLM-64E ladder/PW spread
            v.vcf.prepare(sr, v.fcTol, v.qTol);
        }

        // KLM-65B linear power supply rail sag & subtle 1977 analog circuit noise floor
        psuAtkCoeff = 1.0 - std::exp(-1.0 / std::max(1.0, 0.018 * sr));
        psuRelCoeff = 1.0 - std::exp(-1.0 / std::max(1.0, 0.140 * sr));
        psuSag = 0.0;
        analogFloorRng.seed(0x1977650Bu);
        analogFloorLpf.prepare(sr, 4200.0, 0.707);
        humPhase = 0.0;
        humInc = 60.0 / sr;
        activityHoldCoeff = std::exp(-1.0 / std::max(1.0, 0.65 * sr));
        analogActivityEnv = 0.0;

        resonators.prepare(sr);
        ensemble.prepare(sr);
        amMod.prepare(sr);
        mg1.prepare(sr);
        mg2.prepare(sr);
        sh.prepare(sr);
        geg.prepare(sr);

        // HTV P873-G35-201B vactrols for MVCA, VCA 1, VCA 2
        mvcaVactrol.prepare(sr, 5.0, 26.0, 95.0, 0.25);
        mvcaVactrol.reset(1.0);
        vca1Vactrol.prepare(sr, 5.0, 28.0, 105.0, 0.25);
        vca1Vactrol.reset(1.0);
        vca2Vactrol.prepare(sr, 5.0, 28.0, 105.0, 0.25);
        vca2Vactrol.reset(1.0);

        // Final output coupling cap DC blocker
        finalDcBlocker.prepare(sr, 4.0);

        // Parameter smoothers (~6 ms) for click-free knob sweeps
        smCoeff = 1.0 - std::exp(-1.0 / std::max(1.0, 0.006 * sr));
        smFc = 10.0;
        smPeak = 0.0;
        smExpand = 0.0;
        smResoInt = 0.0;
        smFinalVol = 0.5;
        smDirectVol = 0.0;
        smWheel = 0.0;
        smVca1Bypass = 1.0;
        smVca2Bypass = 1.0;

        // Multi-trigger pulse width (~4 ms pulse)
        multiTrigPulseSamples = std::max(8, static_cast<int>(sr * 0.004));
        multiTrigCounter = 0;

        prevHoldSwitch = false;
        prevOuts.fill(0.0);
        prevOuts[outputIndex(JackId::OutTrigSingle)] = 1.0; // S-Trigger idle (+5V)
        prevOuts[outputIndex(JackId::OutTrigMulti)] = 1.0;
        prevOuts[outputIndex(JackId::OutMomentary)] = 1.0;

        resetAudioState();
    }

    void resetAudioState() noexcept
    {
        for (auto& v : voices)
        {
            v.keyDown = false;
            v.heldLatch = false;
            v.inAttack = false;
            v.env = 0.0;
            v.vcf.reset();
        }
        resonators.reset();
        ensemble.reset();
        amMod.reset();
        mg1.reset();
        mg2.reset();
        sh.reset();
        geg.reset();
        finalDcBlocker.reset();
        analogFloorLpf.reset();
        psuSag = 0.0;
        analogActivityEnv = 0.0;
        multiTrigCounter = 0;
        sustainPedalDown = false;
        sustainedByPedal.fill(false);
    }

    void snapToParams(const SynthParams& p) noexcept
    {
        smFc = p.dlpfFc;
        smPeak = p.dlpfPeak;
        smExpand = p.dlpfExpand;
        smResoInt = p.resoInt;
        smFinalVol = p.finalVol * 0.1;
        smDirectVol = p.directVol * 0.1;
        smWheel = p.controlWheel;
        smVca1Bypass = p.vca1On ? 0.0 : 1.0;
        smVca2Bypass = p.vca2On ? 0.0 : 1.0;
        ensemble.snapSwitch(p.ensembleOn);
    }

    // Authentic 48-key keyboard event (MIDI 29 = F1 .. MIDI 76 = E5; notes outside ignored)
    void noteOn(int midiNote, bool holdSwitchOn) noexcept
    {
        const int idx = midiNote - kLowestMidiNote;
        if (idx < 0 || idx >= kNumKeys)
            return;

        auto& v = voices[static_cast<size_t>(idx)];
        v.keyDown = true;
        sustainedByPedal[static_cast<size_t>(idx)] = false;

        if (holdSwitchOn)
        {
            // Authentic Manual Page 14 behavior: pressing an already-held key releases it!
            v.heldLatch = !v.heldLatch;
            if (v.heldLatch)
            {
                v.inAttack = true;
                multiTrigCounter = multiTrigPulseSamples;
            }
        }
        else
        {
            v.inAttack = true;
            multiTrigCounter = multiTrigPulseSamples;
        }
    }

    void noteOff(int midiNote) noexcept
    {
        const int idx = midiNote - kLowestMidiNote;
        if (idx < 0 || idx >= kNumKeys)
            return;

        if (sustainPedalDown)
        {
            sustainedByPedal[static_cast<size_t>(idx)] = true;
            return;
        }

        voices[static_cast<size_t>(idx)].keyDown = false;
    }

    void setSustainPedal(bool down) noexcept
    {
        sustainPedalDown = down;
        if (!down)
        {
            for (int k = 0; k < kNumKeys; ++k)
            {
                if (sustainedByPedal[static_cast<size_t>(k)])
                {
                    voices[static_cast<size_t>(k)].keyDown = false;
                    sustainedByPedal[static_cast<size_t>(k)] = false;
                }
            }
        }
    }

    void allNotesOff() noexcept
    {
        sustainPedalDown = false;
        sustainedByPedal.fill(false);
        for (auto& v : voices)
        {
            v.keyDown = false;
            v.heldLatch = false;
        }
    }

    // Compute bitmask of currently sounding/latched keys (for UI 48-key display)
    uint64_t getActiveKeyBitmask(bool holdSwitchOn) const noexcept
    {
        uint64_t mask = 0ull;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const auto& v = voices[static_cast<size_t>(k)];
            const bool active = holdSwitchOn ? (v.keyDown || v.heldLatch) : v.keyDown;
            if (active)
                mask |= (1ull << k);
        }
        return mask;
    }

    float getMg1Led() const noexcept { return static_cast<float>(mg1.getLedBrightness()); }
    float getMg2Led() const noexcept { return static_cast<float>(mg2.getLedBrightness()); }
    float getShLed() const noexcept  { return static_cast<float>(sh.getLedBrightness()); }

    // Process one mono sample of the entire 48-voice PS-3100 hardware circuit
    float processSample(const SynthParams& p, const CompiledPatchState& patch) noexcept
    {
        // Detect HOLD switch turning OFF -> release all latched notes not physically held
        if (prevHoldSwitch && !p.emHold)
        {
            for (auto& v : voices)
                v.heldLatch = false;
        }
        prevHoldSwitch = p.emHold;

        // Smooth key continuous panel parameters
        smFc += smCoeff * (p.dlpfFc - smFc);
        smPeak += smCoeff * (p.dlpfPeak - smPeak);
        smExpand += smCoeff * (p.dlpfExpand - smExpand);
        smResoInt += smCoeff * (p.resoInt - smResoInt);
        smFinalVol += smCoeff * (p.finalVol * 0.1 - smFinalVol);
        smDirectVol += smCoeff * (p.directVol * 0.1 - smDirectVol);
        smWheel += smCoeff * (p.controlWheel - smWheel);
        smVca1Bypass += smCoeff * ((p.vca1On ? 0.0 : 1.0) - smVca1Bypass);
        smVca2Bypass += smCoeff * ((p.vca2On ? 0.0 : 1.0) - smVca2Bypass);

        // --- 1. Count active keys & keyboard trigger pulses ---
        int activeKeyCount = 0;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const auto& v = voices[static_cast<size_t>(k)];
            const bool g = p.emHold ? v.heldLatch : v.keyDown;
            if (g)
                ++activeKeyCount;
        }

        const bool kbdTrigPulse = (multiTrigCounter > 0);
        if (multiTrigCounter > 0)
            --multiTrigCounter;

        // Korg S-Trigger convention (Schematic Page 24):
        //   Idle = +5V (+1.0), Active/GND = -0.05 (< 0.05 triggers digital inputs)
        const double trigSingleOut = (activeKeyCount > 0) ? -0.05 : 1.0;
        const double trigMultiOut  = kbdTrigPulse ? -0.05 : 1.0;
        const double momentOut     = p.momentarySwitch ? -0.05 : 1.0;

        // Compute passive JUNCTION bus from previous-sample outputs (breaks any algebraic loop)
        const double prevJunc = patch.computeJunctionBus(prevOuts);

        // --- 2. Update Modulation Generators, S/H, GEG, VP1/VP2, MVCA ---
        const double mg1FreqCv = patch.resolveInput(JackId::InMg1Freq, prevOuts, prevJunc, 0.0);
        const double mg1Val = mg1.processSample(p.mg1Waveform, p.mg1Freq * 0.1, mg1FreqCv);
        const double mg2Val = mg2.processSample(p.mg2Freq * 0.1);

        const double shInVal = patch.resolveInput(JackId::InShIn, prevOuts, prevJunc, mg1Val);
        const double shVal = sh.processSample(shInVal, p.shClock * 0.1, p.shSynchro, kbdTrigPulse);

        // GEG Trigger: external patch jack (S-Trigger GND ON) overrides KBD TRIG SELECT
        bool gegGate = false;
        if (patch.isPatched[static_cast<size_t>(inputIndex(JackId::InGegTrig))])
        {
            const double extTrigV = patch.resolveInput(JackId::InGegTrig, prevOuts, prevJunc, 1.0);
            gegGate = (extTrigV < 0.05);
        }
        else if (p.gegTrigSelect >= 1)
        {
            gegGate = (activeKeyCount >= p.gegTrigSelect);
        }

        double gegOut1 = 0.0, gegOut2 = 0.0;
        geg.processSample(p.gegOn, gegGate,
                          p.gegDelay * 0.1, p.gegAttack * 0.1, p.gegRelease * 0.1,
                          p.gegAuto, p.gegReverse, gegOut1, gegOut2);

        // Voltage Processors 1 & 2 (Manual Pages 30-31 & KLM-76 Page 20)
        const bool vp1Patched = patch.isPatched[static_cast<size_t>(inputIndex(JackId::InVp1In))];
        const double vp1In = patch.resolveInput(JackId::InVp1In, prevOuts, prevJunc, 0.0);
        const double vp1Val = processVoltageProcessor(p.vpOn, vp1Patched, vp1In, p.vp1A * 0.2, p.vp1B * 0.2);

        const bool vp2Patched = patch.isPatched[static_cast<size_t>(inputIndex(JackId::InVp2In))];
        const bool vp2HasIn = vp2Patched || p.vp2SourceVp1;
        const double vp2In = vp2Patched
            ? patch.resolveInput(JackId::InVp2In, prevOuts, prevJunc, 0.0)
            : (p.vp2SourceVp1 ? vp1Val : 0.0);
        const double vp2Val = processVoltageProcessor(p.vpOn, vp2HasIn, vp2In, p.vp2A * 0.2, p.vp2B * 0.2);

        // Publish current sample's 11 CV outputs
        std::array<double, kNumOutputs> curOuts {};
        curOuts[outputIndex(JackId::OutMg1)]        = mg1Val;
        curOuts[outputIndex(JackId::OutSh)]         = shVal;
        curOuts[outputIndex(JackId::OutMg2)]        = mg2Val;
        curOuts[outputIndex(JackId::OutGeg1)]       = gegOut1;
        curOuts[outputIndex(JackId::OutGeg2)]       = gegOut2;
        curOuts[outputIndex(JackId::OutVp1)]        = vp1Val;
        curOuts[outputIndex(JackId::OutVp2)]        = vp2Val;
        curOuts[outputIndex(JackId::OutTrigSingle)] = trigSingleOut;
        curOuts[outputIndex(JackId::OutTrigMulti)]  = trigMultiOut;
        curOuts[outputIndex(JackId::OutWheel)]      = smWheel;
        curOuts[outputIndex(JackId::OutMomentary)]  = momentOut;

        const double curJunc = patch.computeJunctionBus(curOuts);

        // MVCA (KLM-63 Page 9): controls level of MG1 or S/H sent to SG & DLPF MG1 INT
        const double mvcaRawSrc = p.mvcaSourceSh ? shVal : mg1Val;
        const bool mvcaPatched = patch.isPatched[static_cast<size_t>(inputIndex(JackId::InMvca))];
        const double mvcaCv = mvcaPatched
            ? std::clamp(patch.resolveInput(JackId::InMvca, curOuts, curJunc, 1.0), 0.0, 1.0)
            : 1.0;
        const double mvcaGain = mvcaVactrol.process(mvcaCv);
        const double modBusVal = mvcaRawSrc * mvcaGain;

        // --- 3. Resolve Patchbay CV Inputs for SG, DLPF, EM, RESO, VCA1/2 ---
        const double sgExtCv   = patch.resolveInput(JackId::InSgFreq, curOuts, curJunc, gegOut1);
        const double sgPwmCv   = patch.resolveInput(JackId::InSgPwm, curOuts, curJunc, mg2Val);
        const double dlpfExtCv = patch.resolveInput(JackId::InDlpfFc, curOuts, curJunc, gegOut1);
        const double emAtkCv   = patch.resolveInput(JackId::InEmAttack, curOuts, curJunc, 0.0);

        int effectiveRelMode = p.emReleaseMode;
        if (patch.isPatched[static_cast<size_t>(inputIndex(JackId::InEmRelease))])
        {
            const double relJackV = patch.resolveInput(JackId::InEmRelease, curOuts, curJunc, 1.0);
            effectiveRelMode = (relJackV < 0.05) ? 2 : 0; // GND -> Release, +5V -> Damped
        }

        // --- 4. Advance 12 Master Divide-Down VCOs (KLM-64E) ---
        // Scale: 0=16' (-12 st), 1=8' (0 st), 2=4' (+12 st), 3=2' (+24 st)
        // KLM-65B linear rail sag slightly pulls master VCO pitch (-4.5 cents at heavy polyphony)
        const double scaleSemis = static_cast<double>(p.sgScale - 1) * 12.0;
        double sgModSemis = 0.0;
        if (p.sgModOn)
        {
            const double rawMod = modBusVal * (p.sgMg1Int * 0.1) + sgExtCv * (p.sgExtInt * 0.1);
            const double signedMod = p.sgModReverse ? -rawMod : rawMod;
            // Full modulation sweeps +/- 12 semitones (1 octave) per full knob
            sgModSemis = signedMod * 12.0;
        }
        const double psuPitchDroopSemis = -0.045 * psuSag; // up to -4.5 cents on big chord strike
        const double globalPitchSemis = scaleSemis + p.sgCoarse + (p.sgFine * 0.01) + sgModSemis + psuPitchDroopSemis;

        std::array<double, 12> masterDt {};
        for (int pc = 0; pc < 12; ++pc)
        {
            // Top octave note for key index offset pc (0=F4..11=E5 -> MIDI 65..76)
            const int topMidi = kLowestMidiNote + 36 + pc;
            const int noteClass = topMidi % 12; // 0=C .. 11=B
            const double tempSemis = p.temperamentCents[static_cast<size_t>(noteClass)] * 0.01;
            const double driftSemis = (masterCalCents[static_cast<size_t>(pc)]
                                       + masterDrift[static_cast<size_t>(pc)].processCents()) * 0.01;
            const double totalMidi = static_cast<double>(topMidi) + globalPitchSemis + tempSemis + driftSemis;
            const double freqHz = std::clamp(440.0 * std::pow(2.0, (totalMidi - 69.0) / 12.0), 8.0, sr * 0.44);
            const double dt = freqHz / sr;
            masterDt[static_cast<size_t>(pc)] = dt;

            double ph = masterPhase[static_cast<size_t>(pc)] + dt;
            if (ph >= 8.0)
                ph -= 8.0 * std::floor(ph * 0.125);
            masterPhase[static_cast<size_t>(pc)] = ph;
        }

        // PWM duty cycle
        const double pwmWidth = std::clamp(0.50 + 0.42 * sgPwmCv * (p.sgPwmInt * 0.1), 0.06, 0.94);

        // --- 5. Precompute shared DLPF & EM coefficients ---
        // Cutoff base: 24 Hz (fc=0) to 18000 Hz (fc=10)
        const double baseFcHz = 24.0 * std::pow(750.0, std::clamp(smFc * 0.1, 0.0, 1.0));
        double dlpfModOct = 0.0;
        if (p.dlpfModOn)
        {
            dlpfModOct = (modBusVal * (p.dlpfMg1Int * 0.1) + dlpfExtCv * (p.dlpfExtInt * 0.1)) * 4.5;
        }
        const double peakNorm = std::clamp(smPeak * 0.1, 0.0, 1.0);
        const double expandOct = std::clamp(smExpand * 0.1, 0.0, 1.0) * 7.2;

        // EM time constants (exponential RC curves on C201 = 1 uF tantalum cap)
        const double atkScaleCv = std::pow(2.0, -emAtkCv * 2.5);
        const double atkSecBase = std::clamp(0.0018 * std::pow(4400.0, std::clamp(p.emAttack * 0.1, 0.0, 1.0)) * atkScaleCv,
                                             0.0012, 12.0);
        const double decSecBase = 0.006 * std::pow(1600.0, std::clamp(p.emDecay * 0.1, 0.0, 1.0));
        const double sustainLvl = std::clamp(p.emSustain * 0.1, 0.0, 1.0);

        double relSecBase = 0.018; // D (Damped)
        if (effectiveRelMode == 1)
            relSecBase = 0.280;    // HD (Half-Damped)
        else if (effectiveRelMode == 2)
            relSecBase = std::max(0.035, decSecBase * 1.15); // R (follows Decay/Sustain)

        // --- 6. Evaluate All 48 Discrete Voice Cards (KLM-69E x 4) ---
        double lowerBus = 0.0;
        double upperBus = 0.0;
        double totalCurrentLoad = 0.0;

        for (int k = 0; k < kNumKeys; ++k)
        {
            auto& v = voices[static_cast<size_t>(k)];
            const bool gate = p.emHold ? v.heldLatch : v.keyDown;

            // Update per-key RC Envelope Generator
            if (gate)
            {
                if (v.inAttack)
                {
                    const double cAtk = 1.0 - std::exp(-1.0 / std::max(1.0, atkSecBase * v.egTol * sr));
                    v.env += cAtk * (1.16 - v.env);
                    if (v.env >= 1.0)
                    {
                        v.env = 1.0;
                        v.inAttack = false;
                    }
                }
                else
                {
                    // Manual Page 13: HOLD disconnects Decay/Sustain -> holds at full level
                    if (p.emHold)
                    {
                        v.env = 1.0;
                    }
                    else
                    {
                        const double cDec = 1.0 - std::exp(-1.0 / std::max(1.0, decSecBase * v.egTol * sr));
                        v.env += cDec * (sustainLvl - v.env);
                    }
                }
            }
            else
            {
                v.inAttack = false;
                if (v.env > 1e-6)
                {
                    const double cRel = 1.0 - std::exp(-1.0 / std::max(1.0, relSecBase * v.egTol * sr));
                    v.env -= cRel * v.env;
                    if (v.env < 1e-6)
                    {
                        v.env = 0.0;
                        v.vcf.reset();
                    }
                }
            }

            // Skip silent voices cleanly (zero wasted CPU, zero self-osc bleed when VCA is shut)
            if (v.env <= 1e-6)
                continue;

            totalCurrentLoad += v.env;

            // Divide-down phase from master VCO pc = k % 12, oct = k / 12
            const int pc = k % 12;
            const int oct = k / 12; // 0..3
            const double div = static_cast<double>(8 >> oct); // 8, 4, 2, 1
            double ph = masterPhase[static_cast<size_t>(pc)] / div;
            ph -= std::floor(ph);
            const double dt = masterDt[static_cast<size_t>(pc)] / div;

            // Authentic KLM-64E 4-bit weighted-resistor staircase + JFET waveshaper
            const double oscOut = synthesizeWaveform(p.sgWaveform, ph, dt, pwmWidth, oct, v.ladderTol) * 1.24;

            // Per-key KORG35 cutoff: base fc + KBD F BAL + EXPAND + DLPF mod + KLM-65B rail sag
            const double keyNorm = (static_cast<double>(k) - 23.5) * (1.0 / 23.5); // -1..+1
            const double kbdBalOct = keyNorm * (p.dlpfKbdBal * 0.5);               // +/- 2.5 oct
            const double psuFcDroopOct = -0.09 * psuSag;                           // ~-6% cutoff sag under chord load
            const double totalOct = kbdBalOct + dlpfModOct + (v.env * expandOct) + psuFcDroopOct;
            const double voiceFc = baseFcHz * std::pow(2.0, totalOct);

            const double filtered = v.vcf.processSample(oscOut, voiceFc, peakNorm);
            const double voiceSig = filtered * v.env * v.vcaTol;

            if (k < 24)
                lowerBus += voiceSig;
            else
                upperBus += voiceSig;
        }

        // Update KLM-65B power supply rail sag envelope (bounded [0..1] across 1..10+ voices)
        const double targetSag = std::clamp((totalCurrentLoad - 1.0) * 0.14, 0.0, 1.0);
        const double psuCoeff = (targetSag > psuSag) ? psuAtkCoeff : psuRelCoeff;
        psuSag += psuCoeff * (targetSag - psuSag);

        // Update subtle 1977 analog circuit floor gate (alive during playback, pure silence when idle)
        if (totalCurrentLoad > 1e-4)
            analogActivityEnv = 1.0;
        else
            analogActivityEnv *= activityHoldCoeff;

        // --- 7. KLM-62D Balance Mixer (Upper / Lower KBD VOL BAL) ---
        // At 0: both 1.0; at +5: upper emphasized, lower attenuated; at -5: opposite
        const double balNorm = std::clamp(p.kbdVolBal * 0.2, -1.0, 1.0);
        const double lowerGain = std::pow(10.0, (-balNorm * 6.0) / 20.0);
        const double upperGain = std::pow(10.0, (+balNorm * 6.0) / 20.0);

        // Subtle warm 1977 analog noise floor (~ -78 dBFS hiss + faint 60/120 Hz transformer hum)
        humPhase += humInc;
        if (humPhase >= 1.0) humPhase -= 1.0;
        const double warmHiss = analogFloorLpf.processLowPass(analogFloorRng.nextBipolar()) * 0.00014;
        const double faintHum = (std::sin(kTwoPi * humPhase) * 0.6 + std::sin(2.0 * kTwoPi * humPhase) * 0.4) * 0.000045;
        const double analogFloor = (warmHiss + faintHum) * analogActivityEnv;

        // Authentic KLM-62D 4558 polyphonic summing bus: warm asymmetrical analog glue
        // Slight rail-sag compression under heavy polyphonic chords
        const double railScale = 1.0 - 0.045 * psuSag;
        const double mixRaw = (lowerBus * lowerGain + upperBus * upperGain) * 0.42 * railScale + analogFloor;
        constexpr double busDrive = 1.12;
        constexpr double busAsym = 0.06;
        const double zb = busDrive * mixRaw;
        const double directBus = fastTanh(zb + busAsym * (std::sqrt(1.0 + zb * zb) - 1.0)) * (1.0 / busDrive);

        // --- 8. KLM-62 Triple Vactrol Bandpass Resonators ---
        // Exact Page 5 wiring:
        //   by MG2 feeds RES MOD 1 directly (musical depth ~0.48)
        //   PEAK FREQ jack feeds RES MOD 2 scaled by EXT MOD INT (and if unpatched + byMG2,
        //   EXT MOD INT also deepens the MG2 resonator sweep smoothly!)
        const bool resoPatched = patch.isPatched[static_cast<size_t>(inputIndex(JackId::InResoPeak))];
        double resoModVal = 0.0;
        double resoModDepth = 0.0;
        if (resoPatched)
        {
            const double extR = patch.resolveInput(JackId::InResoPeak, curOuts, curJunc, 0.0);
            const double mg2Part = p.resoByMg2 ? (mg2Val * 0.42) : 0.0;
            resoModVal = std::clamp(mg2Part + extR * (p.resoExtInt * 0.1), -1.0, 1.0);
            resoModDepth = 1.0;
        }
        else if (p.resoByMg2)
        {
            resoModVal = mg2Val;
            resoModDepth = 0.35 + 0.65 * (p.resoExtInt * 0.1);
        }

        const double postReso = resonators.processSample(directBus,
                                                         p.reso1 * 0.1,
                                                         p.reso2 * 0.1,
                                                         p.reso3 * 0.1,
                                                         resoModVal,
                                                         resoModDepth,
                                                         smResoInt * 0.1);

        // --- 9. KLM-62D Amplitude / Ring Modulator (modulated by MG 1) ---
        const double postAm = amMod.processSample(postReso, mg1Val, p.amOn, p.amInt);

        // --- 10. KLM-76 Dual MN3004 BBD Ensemble (Authentic Mono) ---
        const double postEns = ensemble.processSample(postAm, p.ensembleOn);

        // --- 11. KLM-76 Total VCA 1 & VCA 2 (HTV P873-G35-201B Vactrols) ---
        const double vca1Cv = std::clamp(patch.resolveInput(JackId::InVca1, curOuts, curJunc, gegOut2), 0.0, 1.0);
        const double vca1Gain = vca1Vactrol.process(vca1Cv);
        const double postVca1 = postEns * (smVca1Bypass + (1.0 - smVca1Bypass) * vca1Gain);

        const double vca2Cv = std::clamp(patch.resolveInput(JackId::InVca2, curOuts, curJunc, vp1Val), 0.0, 1.0);
        const double vca2Gain = vca2Vactrol.process(vca2Cv);
        const double postVca2 = postVca1 * (smVca2Bypass + (1.0 - smVca2Bypass) * vca2Gain);

        // --- 12. Final Out (F VOL) + Direct Out (D VOL) Mono Bus ---
        // Studio-calibrated audio taper (F VOL = 6 delivers weighty -10..-6 dBFS chords)
        const double fGain = std::pow(std::max(0.0, smFinalVol), 1.5) * 1.55;
        const double dGain = std::pow(std::max(0.0, smDirectVol), 1.5) * 1.55;
        const double outMono = finalDcBlocker.process(postVca2 * fGain + directBus * dGain);

        // Store outputs for next sample's feedback-safe patch evaluation
        prevOuts = curOuts;

        // Smooth analog output stage limiting (warm compression on huge chords, zero NaN)
        return sanitizeFloat(static_cast<float>(fastTanh(outMono * 0.90) * (1.0 / 0.90)));
    }

private:
    static inline double bandLimitedSquare(double ph, double dt) noexcept
    {
        double p2 = ph + 0.5;
        if (p2 >= 1.0) p2 -= 1.0;
        return ((ph < 0.5) ? 1.0 : -1.0) + polyBlep(ph, dt) - polyBlep(p2, dt);
    }

    // Authentic KLM-64E binary-divider weighted-resistor staircase (100k / 200k / 390k)
    // combined with top-octave analog ramp & K30 JFET waveshaper.
    // Lower octaves (oct 0..2) carry the true 1977 PS-3100 divide-down staircase texture
    // (100% PolyBLEP band-limited -- zero digital aliasing!).
    static inline double synthesizeKlm64Saw(double ph, double dt, int oct, double ladderTol) noexcept
    {
        const double pureRamp = (2.0 * ph - 1.0) - polyBlep(ph, dt);

        // Build band-limited weighted binary divider sum (shifted to align rising saw polarity)
        auto stepSq = [](double phase, double d) noexcept -> double
        {
            double p = phase - std::floor(phase);
            return -bandLimitedSquare(p, d);
        };

        // Exact KLM-64E resistor ladder weights: 100k (1.0), 200k (0.50), 390k (0.2564), 390k/2 (0.1282)
        // with per-card 1977 carbon-film resistor variance (ladderTol)
        const double s0 = stepSq(ph, dt);
        const double s1 = (dt * 2.0 < 0.46) ? stepSq(ph * 2.0, dt * 2.0) : 0.0;
        const double s2 = (dt * 4.0 < 0.46) ? stepSq(ph * 4.0, dt * 4.0) : 0.0;
        const double s3 = (dt * 8.0 < 0.46) ? stepSq(ph * 8.0, dt * 8.0) : 0.0;

        // Weighted resistor sum (has distinctive subtle octave-harmonic emphasis & 1977 woodiness!)
        const double ladder4Bit = (0.53 * s0
                                 + (0.268 + 0.35 * ladderTol) * s1
                                 + (0.142 - 0.25 * ladderTol) * s2
                                 + (0.072 + 0.20 * ladderTol) * s3);

        // Octave-dependent blend matching KLM-64E Page 12:
        // Low octaves (F1..E3) lean heavily into the 4-bit resistor ladder; top octave is pure analog ramp
        const double ladderMix = (oct == 0) ? 0.62 : ((oct == 1) ? 0.48 : ((oct == 2) ? 0.30 : 0.12));
        const double saw = pureRamp * (1.0 - ladderMix) + ladder4Bit * ladderMix;

        // Capacitor ramp sag (warm 2nd harmonic, exact zero DC)
        return (saw + 0.18 * (saw * saw - (1.0 / 3.0))) * 0.92;
    }

    static inline double synthesizeWaveform(int wf, double ph, double dt,
                                            double pwmWidth, int oct, double ladderTol) noexcept
    {
        switch (wf)
        {
            case 0: // Triangle (folded from KLM-64E staircase ramp -> subtle woody harmonic character)
            {
                const double tri = (ph < 0.5) ? (4.0 * ph - 1.0) : (3.0 - 4.0 * ph);
                const double subWood = 0.07 * std::sin(2.0 * kTwoPi * ph) * (oct < 2 ? 1.0 : 0.45);
                return tri * 0.86 + 0.18 * std::sin(kTwoPi * ph) + subWood;
            }
            case 1: // Sawtooth (authentic KLM-64E 4-bit weighted divider ladder + analog ramp)
            {
                return synthesizeKlm64Saw(ph, dt, oct, ladderTol);
            }
            case 2: // Square 50% (with subtle per-card comparator duty variance)
            {
                const double w = std::clamp(0.50 + ladderTol * 0.45, 0.44, 0.56);
                double p2 = ph - w;
                if (p2 < 0.0) p2 += 1.0;
                const double sq = ((ph < w) ? 1.0 : -1.0) + polyBlep(ph, dt) - polyBlep(p2, dt) + (1.0 - 2.0 * w);
                return sq * 0.85;
            }
            case 3: // Medium Pulse 25%
            {
                const double w = std::clamp(0.25 + ladderTol * 0.50, 0.20, 0.30);
                double p2 = ph - w;
                if (p2 < 0.0) p2 += 1.0;
                const double pl = ((ph < w) ? 1.0 : -1.0) + polyBlep(ph, dt) - polyBlep(p2, dt) + (1.0 - 2.0 * w);
                return pl * 0.89;
            }
            case 4: // Narrow Pulse 12.5%
            {
                const double w = std::clamp(0.125 + ladderTol * 0.35, 0.09, 0.16);
                double p2 = ph - w;
                if (p2 < 0.0) p2 += 1.0;
                const double pl = ((ph < w) ? 1.0 : -1.0) + polyBlep(ph, dt) - polyBlep(p2, dt) + (1.0 - 2.0 * w);
                return pl * 0.95;
            }
            case 5: // PWM (with per-card analog comparator offset spread)
            default:
            {
                const double w = std::clamp(pwmWidth + ladderTol * 0.65, 0.06, 0.94);
                double p2 = ph - w;
                if (p2 < 0.0) p2 += 1.0;
                const double pl = ((ph < w) ? 1.0 : -1.0)
                                + polyBlep(ph, dt) - polyBlep(p2, dt)
                                + (1.0 - 2.0 * w);
                return pl * 0.87;
            }
        }
    }

    double sr = 48000.0;
    std::array<double, 12> masterPhase {};
    std::array<double, 12> masterCalCents {};
    std::array<ThermalDrift, 12> masterDrift {};
    std::array<VoiceCard, kNumKeys> voices {};

    // KLM-65B power rail sag & 1977 analog circuit noise floor
    double psuAtkCoeff = 0.001, psuRelCoeff = 0.00015, psuSag = 0.0;
    FastRng analogFloorRng;
    StaticTptSvf analogFloorLpf;
    double humPhase = 0.0, humInc = 0.00125;
    double activityHoldCoeff = 0.9999, analogActivityEnv = 0.0;

    Klm62ResonatorBank resonators;
    Klm76EnsembleBbd ensemble;
    AmplitudeModulator amMod;
    ModulationGenerator1 mg1;
    ModulationGenerator2 mg2;
    SampleAndHold sh;
    GeneralEnvelopeGenerator geg;

    VactrolSlew mvcaVactrol;
    VactrolSlew vca1Vactrol;
    VactrolSlew vca2Vactrol;
    OnePoleHighPass finalDcBlocker;

    double smCoeff = 0.003;
    double smFc = 10.0, smPeak = 0.0, smExpand = 0.0;
    double smResoInt = 0.0, smFinalVol = 0.5, smDirectVol = 0.0;
    double smWheel = 0.0, smVca1Bypass = 1.0, smVca2Bypass = 1.0;

    int multiTrigPulseSamples = 192;
    int multiTrigCounter = 0;
    bool prevHoldSwitch = false;
    bool sustainPedalDown = false;
    std::array<bool, kNumKeys> sustainedByPedal {};
    std::array<double, kNumOutputs> prevOuts {};
};

} // namespace as3100
