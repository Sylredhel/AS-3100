# ASIMORPH — AS 3100

Component-level C++20 / JUCE 8 emulation of the 1977 **Korg PS-3100** 48-voice fully polyphonic semi-modular analog synthesizer (VST3 / AU, authentic mono signal path).

## Highlights
- **12 Master VCOs + `MM5824` Divide-Down (`KLM-64E`)**: 48-key (`F1–E5`) octave phase-locked oscillators with 12-knob **Temperament Adjust** (`±100 cents` per pitch class) and 6 waveforms (`Tri / Saw / Sq 50% / Pulse 25% / Pulse 12% / PWM`).
- **48 Discrete Voice Cards (`KLM-69E`)**: Individual `KORG 35` 12 dB/oct non-linear Sallen-Key lowpass filters, RC envelope modifiers (`D / HD / R` + `HOLD`), and VCAs with 1977 per-card tolerances.
- **Triple Vactrol Bandpass Resonators (`KLM-62`)**: 39.4 Hz Sallen-Key HPF, 3 parallel constant-$Q$ ($Q=5$) MFB bandpass filters with Hamamatsu `HTV P873D` optical slew (`100 Hz – 10 kHz`) and `by MG2` modulation.
- **Dual `MN3004` BBD Ensemble (`KLM-76`)**: 15.6 kHz anti-aliasing LPF, 2 parallel 512-stage BBD lines driven by independent asynchronous `CD4069` RC phase-shift LFOs, 10.6 kHz reconstruction LPFs, authentic mono summing.
- **Full Semi-Modular Patching Panel**: 29 interactive 1/4" jacks (11 CV Outputs, 14 CV Inputs, 4-way `JUNCTION`), `MG 1` (`<0.1 Hz – >1 kHz` + White/Pink Noise), `MG 2`, `S/H`, `MVCA`, `GEG` (`KBD TRIG 1..5`, `AUTO`), `VP 1 & 2`, `AM` (Tremolo / Ring Mod), `Control Wheel` (MIDI CC#1), and `Momentary Switch`.

## Installation
See bundled [`readme.txt`](readme.txt) for Windows VST3 and macOS Universal (VST3 / AU) install paths and Gatekeeper commands.
