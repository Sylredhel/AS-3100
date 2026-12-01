#pragma once

#include "../DSP/As3100Engine.h"
#include "../DSP/PatchMatrix.h"
#include <array>
#include <vector>

namespace as3100
{

struct FactoryPreset
{
    const char* name;
    SynthParams params;
    std::vector<PatchCable> cables;
};

inline SynthParams makeNormalSetting()
{
    SynthParams p;
    p.temperamentCents.fill(0.0);
    p.sgWaveform = 1;       // Sawtooth
    p.sgPwmInt = 0.0;
    p.sgFine = 0.0;
    p.sgCoarse = 0.0;
    p.sgScale = 1;          // 8'
    p.sgModOn = false;
    p.sgModReverse = false;
    p.sgMg1Int = 0.0;
    p.sgExtInt = 0.0;

    p.dlpfFc = 10.0;
    p.dlpfPeak = 0.0;
    p.dlpfKbdBal = 0.0;
    p.dlpfExpand = 0.0;
    p.dlpfModOn = false;
    p.dlpfMg1Int = 0.0;
    p.dlpfExtInt = 0.0;

    p.emAttack = 0.0;
    p.emDecay = 0.0;
    p.emSustain = 10.0;
    p.emReleaseMode = 0;    // D (Damped)
    p.emHold = false;

    p.resoInt = 0.0;
    p.reso1 = 2.5;
    p.reso2 = 5.0;
    p.reso3 = 7.5;
    p.resoByMg2 = false;
    p.resoExtInt = 0.0;

    p.amInt = 0.0;
    p.amOn = false;
    p.ensembleOn = false;
    p.vca1On = false;
    p.vca2On = false;
    p.kbdVolBal = 0.0;
    p.finalVol = 6.0;
    p.directVol = 0.0;

    p.shClock = 5.0;
    p.shSynchro = false;

    p.mg1Waveform = 0;
    p.mg1Freq = 3.0;
    p.mg2Freq = 3.0;

    p.gegOn = true;
    p.gegTrigSelect = 0;    // OFF
    p.gegDelay = 0.0;
    p.gegAttack = 0.0;
    p.gegRelease = 0.0;
    p.gegAuto = false;
    p.gegReverse = false;

    p.vpOn = true;
    p.vp1A = 5.0;
    p.vp1B = 0.0;
    p.vp2A = 5.0;
    p.vp2B = -5.0;

    p.mvcaSourceSh = false;
    p.vp2SourceVp1 = false;
    p.controlWheel = 0.0;
    p.momentarySwitch = false;
    return p;
}

inline std::vector<FactoryPreset> createFactoryPresets()
{
    std::vector<FactoryPreset> list;
    list.reserve(16);

    // 01. Normal Setting (Manual Fig. 2)
    {
        auto p = makeNormalSetting();
        list.push_back({ "01. Normal Setting (1977 Init)", p, {} });
    }

    // 02. Kiasmos - Looped Resonator Pad
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 1;       // Sawtooth
        p.sgScale = 1;          // 8'
        p.dlpfFc = 5.4;
        p.dlpfPeak = 3.8;
        p.dlpfKbdBal = 1.2;
        p.dlpfExpand = 2.6;
        p.emAttack = 4.2;
        p.emDecay = 6.8;
        p.emSustain = 7.4;
        p.emReleaseMode = 2;    // R (long analog release)
        p.resoInt = 6.8;
        p.reso1 = 2.3;          // ~290 Hz woody body
        p.reso2 = 4.9;          // ~950 Hz vocal warmth
        p.reso3 = 7.2;          // ~2750 Hz dusty air
        p.resoByMg2 = true;
        p.resoExtInt = 3.2;
        p.mg2Freq = 1.6;        // Slow breathing vactrol sweep
        p.ensembleOn = true;
        p.finalVol = 6.8;
        list.push_back({ "02. Kiasmos - Looped Resonator Pad", p, {} });
    }

    // 03. Kiasmos - Reykjavik Wooden Strings
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 5;       // PWM
        p.sgPwmInt = 6.4;
        p.dlpfFc = 6.2;
        p.dlpfPeak = 2.4;
        p.dlpfKbdBal = 0.8;
        p.dlpfExpand = 1.8;
        p.emAttack = 5.2;
        p.emDecay = 7.4;
        p.emSustain = 8.6;
        p.emReleaseMode = 2;
        p.resoInt = 5.4;
        p.reso1 = 1.9;
        p.reso2 = 4.4;
        p.reso3 = 6.6;
        p.resoByMg2 = true;
        p.resoExtInt = 2.0;
        p.mg2Freq = 2.2;
        p.ensembleOn = true;
        p.finalVol = 6.6;
        list.push_back({ "03. Kiasmos - Reykjavik Wooden Strings", p, {} });
    }

    // 04. Kiasmos - Felt Pulse & Chord Swell
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 3;       // Medium Pulse 25%
        p.dlpfFc = 3.8;
        p.dlpfPeak = 4.5;
        p.dlpfExpand = 2.2;
        p.dlpfModOn = true;
        p.dlpfExtInt = 4.4;     // GEG swells the chord!
        p.gegTrigSelect = 2;    // Triggers when >= 2 notes held
        p.gegDelay = 1.2;
        p.gegAttack = 5.8;
        p.gegRelease = 5.5;
        p.emAttack = 2.8;
        p.emDecay = 6.2;
        p.emSustain = 6.8;
        p.emReleaseMode = 2;
        p.resoInt = 5.8;
        p.reso1 = 2.8;
        p.reso2 = 5.3;
        p.reso3 = 7.6;
        p.resoByMg2 = true;
        p.resoExtInt = 2.5;
        p.mg2Freq = 1.2;
        p.ensembleOn = true;
        p.finalVol = 6.8;
        list.push_back({ "04. Kiasmos - Felt Pulse Chord Swell", p, {} });
    }

    // 05. Kiasmos - Microtonal Mist
    {
        auto p = makeNormalSetting();
        // Subtle organic micro-detuning per pitch class (gives delicate harmonic beating)
        p.temperamentCents = { 0.0, -6.0, +4.0, -5.0, -11.0, +3.0, -8.0, +2.0, -7.0, -9.0, +5.0, -10.0 };
        p.sgWaveform = 0;       // Triangle
        p.sgScale = 1;
        p.dlpfFc = 6.8;
        p.dlpfPeak = 3.2;
        p.emAttack = 5.6;
        p.emDecay = 7.6;
        p.emSustain = 8.2;
        p.emReleaseMode = 2;
        p.resoInt = 7.2;
        p.reso1 = 2.6;
        p.reso2 = 5.5;
        p.reso3 = 8.0;
        p.resoByMg2 = true;
        p.resoExtInt = 4.2;
        p.mg2Freq = 0.9;
        p.ensembleOn = true;
        p.finalVol = 7.2;
        list.push_back({ "05. Kiasmos - Microtonal Mist", p, {} });
    }

    // 06. 1977 Warm Poly Brass
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 1;       // Sawtooth
        p.dlpfFc = 3.4;
        p.dlpfPeak = 3.6;
        p.dlpfKbdBal = 1.4;
        p.dlpfExpand = 5.8;
        p.emAttack = 2.6;
        p.emDecay = 5.4;
        p.emSustain = 6.4;
        p.emReleaseMode = 1;    // HD
        p.resoInt = 2.2;
        p.reso1 = 3.2;
        p.reso2 = 5.4;
        p.reso3 = 7.1;
        p.ensembleOn = true;
        p.finalVol = 6.4;
        list.push_back({ "06. 1977 Warm Poly Brass", p, {} });
    }

    // 07. Just Intonation Cathedral (Manual Page 10 Ex. 2)
    {
        auto p = makeNormalSetting();
        p.temperamentCents = { 0.0, 0.0, +4.0, 0.0, -14.0, -2.0, 0.0, +2.0, 0.0, -16.0, 0.0, -12.0 };
        p.sgWaveform = 5;       // PWM
        p.sgPwmInt = 4.5;
        p.dlpfFc = 6.0;
        p.dlpfPeak = 2.0;
        p.emAttack = 4.5;
        p.emDecay = 7.0;
        p.emSustain = 9.0;
        p.emReleaseMode = 2;
        p.resoInt = 6.0;
        p.reso1 = 2.1;
        p.reso2 = 4.6;
        p.reso3 = 7.4;
        p.resoByMg2 = true;
        p.mg2Freq = 1.5;
        p.ensembleOn = true;
        p.finalVol = 6.6;
        list.push_back({ "07. Just Intonation Cathedral", p, {} });
    }

    // 08. Meantone Baroque Organ (Manual Page 10 Ex. 1)
    {
        auto p = makeNormalSetting();
        p.temperamentCents = { 0.0, -24.0, -7.0, +10.0, -14.0, +3.0, -21.0, -3.0, -27.0, -10.0, +7.0, -17.0 };
        p.sgWaveform = 4;       // Narrow Pulse
        p.dlpfFc = 6.4;
        p.dlpfPeak = 2.5;
        p.emAttack = 0.6;
        p.emDecay = 3.0;
        p.emSustain = 10.0;
        p.emReleaseMode = 1;
        p.resoInt = 6.5;
        p.reso1 = 2.9;
        p.reso2 = 5.8;
        p.reso3 = 8.2;
        p.ensembleOn = false;
        p.finalVol = 6.4;
        list.push_back({ "08. Meantone Baroque Organ", p, {} });
    }

    // 09. Delayed Vibrato (Manual Fig. 45: GEG OUT 2 -> MVCA)
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 1;
        p.sgModOn = true;
        p.sgMg1Int = 1.2;
        p.mg1Waveform = 0;      // Triangle
        p.mg1Freq = 4.4;        // ~5.5 Hz vibrato
        p.dlpfFc = 6.6;
        p.dlpfPeak = 2.2;
        p.emAttack = 2.2;
        p.emDecay = 6.0;
        p.emSustain = 8.5;
        p.emReleaseMode = 1;
        p.gegTrigSelect = 1;
        p.gegDelay = 4.6;
        p.gegAttack = 4.8;
        p.gegRelease = 3.0;
        p.ensembleOn = true;
        p.finalVol = 6.4;
        std::vector<PatchCable> cables = {
            { static_cast<int>(JackId::OutGeg2), static_cast<int>(JackId::InMvca), 0 }
        };
        list.push_back({ "09. Delayed Vibrato (Patched)", p, cables });
    }

    // 10. Wheel Filter & Vib (Manual Fig. 46: WHEEL -> JUNCTION -> MVCA & DLPF fc)
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 1;
        p.sgModOn = true;
        p.sgMg1Int = 1.5;
        p.mg1Waveform = 0;
        p.mg1Freq = 4.5;
        p.dlpfFc = 5.0;
        p.dlpfPeak = 4.8;
        p.dlpfModOn = true;
        p.dlpfExtInt = 5.5;
        p.emAttack = 1.8;
        p.emDecay = 5.5;
        p.emSustain = 8.0;
        p.emReleaseMode = 2;
        p.ensembleOn = true;
        p.controlWheel = 0.25;
        p.finalVol = 6.4;
        std::vector<PatchCable> cables = {
            { static_cast<int>(JackId::OutWheel), static_cast<int>(JackId::Junction0), 1 },
            { static_cast<int>(JackId::Junction1), static_cast<int>(JackId::InMvca), 2 },
            { static_cast<int>(JackId::Junction2), static_cast<int>(JackId::InDlpfFc), 3 }
        };
        list.push_back({ "10. Wheel Filter & Vib (Patched)", p, cables });
    }

    // 11. Metallic Ring Mod Bell (Manual Fig. 11)
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 0;       // Pure Triangle carrier
        p.sgScale = 2;          // 4'
        p.dlpfFc = 8.5;
        p.dlpfPeak = 1.5;
        p.emAttack = 0.0;
        p.emDecay = 5.6;
        p.emSustain = 0.0;
        p.emReleaseMode = 2;    // Rings out!
        p.amOn = true;
        p.amInt = 10.0;         // 200% Ring Modulation
        p.mg1Waveform = 0;      // Audio-rate Triangle
        p.mg1Freq = 8.2;        // ~215 Hz metallic sidebands
        p.resoInt = 3.5;
        p.reso1 = 4.0;
        p.reso2 = 6.8;
        p.reso3 = 8.8;
        p.finalVol = 6.8;
        list.push_back({ "11. Metallic Ring Mod Bell", p, {} });
    }

    // 12. Poly S&H Glissando (Manual Fig. 50: WHEEL -> S/H IN)
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 2;       // Square
        p.sgModOn = true;
        p.sgMg1Int = 5.0;       // S/H through MVCA modulates pitch
        p.mvcaSourceSh = true;
        p.shClock = 6.6;
        p.dlpfFc = 6.0;
        p.dlpfPeak = 4.2;
        p.emAttack = 1.2;
        p.emDecay = 5.0;
        p.emSustain = 8.5;
        p.emReleaseMode = 1;
        p.ensembleOn = true;
        p.finalVol = 6.4;
        std::vector<PatchCable> cables = {
            { static_cast<int>(JackId::OutWheel), static_cast<int>(JackId::InShIn), 4 }
        };
        list.push_back({ "12. Poly S&H Glissando (Patched)", p, cables });
    }

    // 13. KORG35 Screaming Self-Osc
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 1;
        p.dlpfFc = 3.2;
        p.dlpfPeak = 9.4;       // Right on the KORG35 screaming threshold
        p.dlpfKbdBal = 3.0;
        p.dlpfExpand = 6.5;
        p.emAttack = 0.4;
        p.emDecay = 4.6;
        p.emSustain = 3.5;
        p.emReleaseMode = 1;
        p.resoInt = 2.5;
        p.reso1 = 3.5;
        p.reso2 = 6.0;
        p.reso3 = 8.0;
        p.finalVol = 5.8;
        list.push_back({ "13. KORG35 Screaming Self-Osc", p, {} });
    }

    // 14. Slow Hold Drone Chord
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 5;
        p.sgPwmInt = 7.0;
        p.dlpfFc = 4.6;
        p.dlpfPeak = 3.4;
        p.emAttack = 7.4;
        p.emDecay = 8.0;
        p.emSustain = 10.0;
        p.emReleaseMode = 2;
        p.emHold = true;
        p.resoInt = 8.2;
        p.reso1 = 1.8;
        p.reso2 = 4.7;
        p.reso3 = 7.4;
        p.resoByMg2 = true;
        p.resoExtInt = 5.5;
        p.mg2Freq = 0.8;
        p.ensembleOn = true;
        p.finalVol = 6.8;
        list.push_back({ "14. Slow Hold Drone Chord", p, {} });
    }

    // 15. Formant Vowel Choir
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 1;
        p.dlpfFc = 7.8;
        p.dlpfPeak = 1.8;
        p.emAttack = 4.8;
        p.emDecay = 7.2;
        p.emSustain = 8.5;
        p.emReleaseMode = 2;
        p.resoInt = 9.2;        // Almost pure KLM-62 triple vocal formants
        p.reso1 = 3.6;          // ~520 Hz (F1)
        p.reso2 = 5.5;          // ~1250 Hz (F2)
        p.reso3 = 7.2;          // ~2750 Hz (F3)
        p.resoByMg2 = true;
        p.resoExtInt = 2.4;
        p.mg2Freq = 1.8;
        p.ensembleOn = true;
        p.finalVol = 7.2;
        list.push_back({ "15. Formant Vowel Choir", p, {} });
    }

    // 16. Dark Tape Pluck (Damped)
    {
        auto p = makeNormalSetting();
        p.sgWaveform = 3;
        p.dlpfFc = 2.6;
        p.dlpfPeak = 5.2;
        p.dlpfKbdBal = 2.0;
        p.dlpfExpand = 6.4;
        p.emAttack = 0.0;
        p.emDecay = 3.6;
        p.emSustain = 0.0;
        p.emReleaseMode = 0;    // Damped
        p.resoInt = 4.8;
        p.reso1 = 2.4;
        p.reso2 = 4.9;
        p.reso3 = 6.9;
        p.ensembleOn = true;
        p.finalVol = 6.8;
        list.push_back({ "16. Dark Tape Pluck (Damped)", p, {} });
    }

    return list;
}

} // namespace as3100
