#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
constexpr int kEditorW = 1240;
constexpr int kEditorH = 704;
}

As3100AudioProcessorEditor::As3100AudioProcessorEditor(As3100AudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&vintageLnf);
    setSize(kEditorW, kEditorH);
    setResizable(false, false);

    currentGuide = kDefaultGuide;

    // --- Top Preset & Utility Bar ---
    addAndMakeVisible(prevPresetBtn);
    addAndMakeVisible(presetCombo);
    addAndMakeVisible(nextPresetBtn);
    addAndMakeVisible(savePresetBtn);
    addAndMakeVisible(loadPresetBtn);
    addAndMakeVisible(clearCablesBtn);
    addAndMakeVisible(ghostCablesBtn);

    for (int i = 0; i < audioProcessor.getNumFactoryPresets(); ++i)
        presetCombo.addItem(audioProcessor.getFactoryPresetName(i), i + 1);
    refreshPresetSelection();

    presetCombo.onChange = [this]
    {
        const int idx = presetCombo.getSelectedItemIndex();
        if (idx >= 0)
        {
            audioProcessor.loadFactoryPreset(idx);
            patchbay.repaint();
        }
    };

    prevPresetBtn.onClick = [this]
    {
        const int n = audioProcessor.getNumFactoryPresets();
        if (n <= 0) return;
        const int cur = std::max(0, presetCombo.getSelectedItemIndex());
        const int next = (cur + n - 1) % n;
        presetCombo.setSelectedItemIndex(next, juce::sendNotificationSync);
    };

    nextPresetBtn.onClick = [this]
    {
        const int n = audioProcessor.getNumFactoryPresets();
        if (n <= 0) return;
        const int cur = std::max(0, presetCombo.getSelectedItemIndex());
        const int next = (cur + 1) % n;
        presetCombo.setSelectedItemIndex(next, juce::sendNotificationSync);
    };

    savePresetBtn.onClick = [this]
    {
        auto dir = audioProcessor.getUserPresetDirectory();
        fileChooser = std::make_unique<juce::FileChooser>("Save AS 3100 Patch (.xml)", dir, "*.xml");
        juce::Component::SafePointer<As3100AudioProcessorEditor> safeThis(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& fc)
            {
                if (safeThis == nullptr) return;
                auto f = fc.getResult();
                if (f != juce::File())
                {
                    if (!f.hasFileExtension(".xml"))
                        f = f.withFileExtension(".xml");
                    if (safeThis->audioProcessor.saveUserPresetXml(f))
                        safeThis->setGuideText("Saved patch (knobs + patchbay cables) to " + f.getFileName());
                }
            });
    };

    loadPresetBtn.onClick = [this]
    {
        auto dir = audioProcessor.getUserPresetDirectory();
        fileChooser = std::make_unique<juce::FileChooser>("Load AS 3100 Patch (.xml)", dir, "*.xml");
        juce::Component::SafePointer<As3100AudioProcessorEditor> safeThis(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& fc)
            {
                if (safeThis == nullptr) return;
                auto f = fc.getResult();
                if (f.existsAsFile())
                {
                    if (safeThis->audioProcessor.loadUserPresetXml(f))
                    {
                        safeThis->patchbay.repaint();
                        safeThis->setGuideText("Loaded patch from " + f.getFileName());
                    }
                }
            });
    };

    clearCablesBtn.onClick = [this]
    {
        audioProcessor.clearAllCables();
        patchbay.repaint();
        setGuideText("Cleared all patchbay cables (restored internal normalled routing).");
    };

    ghostCablesBtn.setClickingTogglesState(true);
    ghostCablesBtn.onClick = [this]
    {
        patchbay.setCableOpacity(ghostCablesBtn.getToggleState() ? 0.30f : 0.88f);
    };

    // --- 1. 12-Note Temperament Adjust ---
    const char* noteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const auto& tempIds = As3100AudioProcessor::getTemperamentParamIds();
    for (int i = 0; i < 12; ++i)
    {
        auto tip = juce::String("TEMPERAMENT ") + noteNames[i]
                   + " (-100..+100 cents): Independent tuning for all octaves of " + noteNames[i]
                   + " (Just Intonation, Meantone, or microtonal detune). Double-click to zero.";
        configureKnob(tempKnobs[static_cast<size_t>(i)], tempIds[static_cast<size_t>(i)],
                      tip.toRawUTF8(), true, true, 0);
    }

    // --- 2. Signal Generators (SG) ---
    configureKnob(sgWaveformKnob, "sgWaveform",
                  "SG WAVE FORM: 1=Triangle, 2=Sawtooth (KLM-64E divider ramp), 3=Square 50%, 4=Pulse 25%, 5=Pulse 12%, 6=PWM.",
                  false, false, 6);
    configureKnob(sgPwmIntKnob, "sgPwmInt",
                  "SG PWM INT (0..10): Pulse Width Modulation depth when Wave Form is set to PWM (normalled to MG-2, or patch PWM jack).");
    configureKnob(sgFineKnob, "sgFine",
                  "SG FINE (-100..+100 cents): Master fine pitch tuning across all 12 master oscillators.", true, false, 0);
    configureKnob(sgCoarseKnob, "sgCoarse",
                  "SG COARSE (-12..+12 st): Master coarse pitch tuning across all 12 master oscillators.", true, false, 0);
    configureKnob(sgScaleKnob, "sgScale",
                  "SG SCALE (16' / 8' / 4' / 2'): Master octave register selector via MM5824 frequency dividers.",
                  false, false, 4);
    configureSwitch(sgModReverseBtn, "sgModReverse",
                    "SG MOD POLARITY (N / R): Normal or Reverse (inverted) pitch modulation direction.",
                    false, "N", "R");
    configureSwitch(sgModOnBtn, "sgModOn",
                    "SG MOD ON: Enables pitch modulation from MG1 INT and GEG/EXT INT.",
                    false, "ON", "");
    configureKnob(sgMg1IntKnob, "sgMg1Int",
                  "SG MG1 INT (0..10): Pitch modulation depth from MG-1 (or S/H via MVCA).");
    configureKnob(sgExtIntKnob, "sgExtInt",
                  "SG GEG/EXT INT (0..10): Pitch modulation depth from GEG OUT 1 (or external SG f patch jack).");

    // --- 3. Dynamic Lowpass Filters (DLPF) ---
    configureKnob(dlpfFcKnob, "dlpfFc",
                  "DLPF fc (0..10): Cutoff frequency for all 48 discrete per-key KORG35 12 dB/oct Sallen-Key lowpass filters.");
    configureKnob(dlpfPeakKnob, "dlpfPeak",
                  "DLPF PEAK (0..10): Resonance (Q) of all 48 KORG35 filters. Asymmetrical diode/BJT feedback self-oscillates near 9-10.");
    configureKnob(dlpfKbdBalKnob, "dlpfKbdBal",
                  "DLPF KBD F BAL (-5..+5): Tilts filter cutoff across the 48-key keyboard (+5 brighter highs, -5 brighter lows).",
                  true, false, 0);
    configureKnob(dlpfExpandKnob, "dlpfExpand",
                  "DLPF EXPAND (0..10): Per-key Envelope Modifier modulation depth opening each key's own KORG35 cutoff.");
    configureSwitch(dlpfModOnBtn, "dlpfModOn",
                    "DLPF MOD ON: Enables filter cutoff modulation from MG1 INT and GEG/EXT INT.",
                    false, "ON", "");
    configureKnob(dlpfMg1IntKnob, "dlpfMg1Int",
                  "DLPF MG1 INT (0..10): Filter cutoff modulation depth from MG-1 (or S/H via MVCA).");
    configureKnob(dlpfExtIntKnob, "dlpfExtInt",
                  "DLPF GEG/EXT INT (0..10): Filter cutoff modulation depth from GEG OUT 1 (or external DLPF fc patch jack).");

    // --- 4. Envelope Modifiers (EM) ---
    configureKnob(emAttackKnob, "emAttack",
                  "EM ATTACK (0..10): Per-key analog RC attack time (2 ms to 8 s). Modulated by EM ATK patch jack.");
    configureKnob(emDecayKnob, "emDecay",
                  "EM DECAY (0..10): Per-key analog RC decay time (6 ms to 10 s). Also determines release time in R mode.");
    configureKnob(emSustainKnob, "emSustain",
                  "EM SUSTAIN (0..10): Per-key sustain level while key is held.");

    if (auto* relParam = audioProcessor.apvts.getParameter("emReleaseMode"))
    {
        emReleaseSwitch = std::make_unique<as3100ui::ThreeWaySlideSwitch>(*relParam);
        addAndMakeVisible(*emReleaseSwitch);
        guideMap[emReleaseSwitch.get()] =
            "EM RELEASE (D / HD / R): D=Damped (fast cut), HD=Half-Damped (~280 ms), R=Full Release (follows Decay & Sustain).";
        emReleaseSwitch->addMouseListener(this, false);
    }

    configureSwitch(emHoldBtn, "emHold",
                    "EM HOLD ON: Latches played keys infinitely (press same key again to release). Disconnects Decay/Sustain per original manual.",
                    false, "HOLD", "ON");

    // --- 5. Resonators (RESO) & Sample & Hold (S/H) ---
    configureKnob(resoIntKnob, "resoInt",
                  "RESO INT (0..10): Crossfade from dry signal (0) to KLM-62 Triple Vactrol Bandpass Resonators (10).");
    configureKnob(reso1Knob, "reso1",
                  "RESO 1 (100 Hz..10 kHz): Peak frequency of Vactrol Bandpass Resonator 1 (HTV P873D, constant Q=5.0).");
    configureKnob(reso2Knob, "reso2",
                  "RESO 2 (100 Hz..10 kHz): Peak frequency of Vactrol Bandpass Resonator 2 (HTV P873D, constant Q=5.0).");
    configureKnob(reso3Knob, "reso3",
                  "RESO 3 (100 Hz..10 kHz): Peak frequency of Vactrol Bandpass Resonator 3 (HTV P873D, constant Q=5.0).");
    configureSwitch(resoByMg2Btn, "resoByMg2",
                    "RESO by MG2: Sweeps all 3 Vactrol Resonator bands organically using MG-2 triangle LFO (signature Kiasmos shimmer).",
                    false, "MG2", "ON");
    configureKnob(resoExtIntKnob, "resoExtInt",
                  "RESO EXT MOD INT (0..10): Modulation depth for RESO f external CV jack (or extra MG-2 sweep depth when unpatched).");

    configureKnob(shClockKnob, "shClock",
                  "S/H CLOCK f (0..10): Sample & Hold internal clock frequency (~0.06 Hz to 24 Hz, ~1.2 Hz at center).");
    configureSwitch(shSynchroBtn, "shSynchro",
                    "S/H SYNCHRO ON: Synchronizes Sample & Hold trigger to every new keyboard key press.",
                    false, "SYNC", "ON");

    // --- 6. Total Signal Modifier ---
    configureKnob(amIntKnob, "amInt",
                  "AM INT (0..10): 2SK30GR JFET Amplitude Modulator driven by MG-1. 5 = 100% AM Tremolo, 10 = 200% Ring Modulation.");
    configureSwitch(amOnBtn, "amOn",
                    "AM ON: Engages the Amplitude / Ring Modulator (try MG-1 at high frequency for metallic bells).",
                    true, "ON", "OFF");
    configureSwitch(ensembleOnBtn, "ensembleOn",
                    "ENSEMBLE ON: Engages KLM-76 Dual MN3004 512-stage BBD Ensemble with dual asynchronous CD4069 LFOs (authentic mono).",
                    true, "ON", "OFF");
    configureSwitch(vca1OnBtn, "vca1On",
                    "VCA 1 ON: Engages HTV P873 Vactrol Total VCA 1 (normalled to GEG OUT 2, or patch VCA 1 jack).",
                    true, "ON", "OFF");
    configureSwitch(vca2OnBtn, "vca2On",
                    "VCA 2 ON: Engages HTV P873 Vactrol Total VCA 2 (normalled to VP 1 OUT, or patch VCA 2 jack).",
                    true, "ON", "OFF");
    configureKnob(kbdVolBalKnob, "kbdVolBal",
                  "KBD BAL (-5..+5): KLM-62D Balance Mixer tilting volume between Lower 24 keys (F1-E3) and Upper 24 keys (F3-E5).",
                  true, false, 0);
    configureKnob(finalVolKnob, "finalVol",
                  "F VOL (0..10): Final Output master volume (post Resonators, AM, Ensemble, VCA 1 & 2, authentic Mono).");
    configureKnob(directVolKnob, "directVol",
                  "D VOL (0..10): Direct Output blend volume (dry pre-Resonators / pre-Ensemble tap; 0 for pure Final Out).");

    // --- 7. MG 1 & MG 2 ---
    configureKnob(mg1WaveformKnob, "mg1Waveform",
                  "MG-1 WAVE FORM: 1=Tri, 2=Fall Saw, 3=Rise Saw, 4=Square, 5=White Noise, 6=Pink Noise (2SC644).",
                  false, false, 6);
    configureKnob(mg1FreqKnob, "mg1Freq",
                  "MG-1 f (0..10): Wide-range frequency from <0.1 Hz (LFO) up to >1 kHz (audio rate for FM & Ring Mod).");
    configureKnob(mg2FreqKnob, "mg2Freq",
                  "MG-2 f (0..10): Triangle LFO frequency (0.25 Hz to 12 Hz), normalled to SG PWM and RESO by MG2.");

    // --- 8. GEG ---
    configureSwitch(gegOnBtn, "gegOn",
                    "GEG ON: Master enable for General Envelope Generator.",
                    true, "ON", "");
    configureKnob(gegTrigSelKnob, "gegTrigSelect",
                  "GEG KBD TRIG SELECT (OFF, 1..5): Triggers GEG automatically when at least N simultaneous keys are pressed.",
                  false, false, 6);
    configureKnob(gegDelayKnob, "gegDelay",
                  "GEG DELAY (0..10): Delay time before GEG Attack begins (0 to 10 seconds).");
    configureKnob(gegAttackKnob, "gegAttack",
                  "GEG ATTACK (0..10): GEG rise time to peak (2 ms to 10 seconds).");
    configureKnob(gegReleaseKnob, "gegRelease",
                  "GEG RELEASE (0..10): GEG release time back to zero (5 ms to 10 seconds).");
    configureSwitch(gegAutoBtn, "gegAuto",
                    "GEG AUTO: Completes full Delay -> Attack -> Release cycle automatically even if key is released early.",
                    false, "AUTO", "");
    configureSwitch(gegReverseBtn, "gegReverse",
                    "GEG POLARITY: Normal (+5V / 0V) vs Reverse (0V / -5V) on GEG OUT 1 (GEG OUT 2 is always 0..+5V).",
                    false, "-5V", "+5V");

    // --- 9. Voltage Processors ---
    configureSwitch(vpOnBtn, "vpOn",
                    "VP ON: Master enable for Voltage Processors 1 & 2.",
                    true, "ON", "");
    configureKnob(vp1AKnob, "vp1A",
                  "VP 1 LIMITER A (-5..+5V): Output voltage when VP1 IN = +5V (or fine DC adjust when unpatched).",
                  true, false, 0);
    configureKnob(vp1BKnob, "vp1B",
                  "VP 1 LIMITER B (-5..+5V): Output voltage when VP1 IN = -5V (or coarse DC adjust when unpatched). Set B > A to invert!",
                  true, false, 0);
    configureKnob(vp2AKnob, "vp2A",
                  "VP 2 LIMITER A (-5..+5V): Output voltage when VP2 IN = +5V (or fine DC adjust when unpatched).",
                  true, false, 0);
    configureKnob(vp2BKnob, "vp2B",
                  "VP 2 LIMITER B (-5..+5V): Output voltage when VP2 IN = -5V (or coarse DC adjust when unpatched).",
                  true, false, 0);

    // --- 10. Patchbay Switches & Interactive Patchbay ---
    configureSwitch(mvcaSourceBtn, "mvcaSourceSh",
                    "MVCA SOURCE (MG1 / S/H): Selects whether MG-1 or Sample & Hold feeds the Modulation VCA (and SG/DLPF MG1 INT).",
                    true, "S/H", "MG1");
    configureSwitch(vp2SourceBtn, "vp2SourceVp1",
                    "VP2 INPUT SELECT: Routes VP 1 OUT internally into VP 2 IN (broken if a cable is plugged into VP2 IN).",
                    true, "VP1", "EXT");

    patchbay.onGetPatchState = [this] { return audioProcessor.getPatchStateCopy(); };
    patchbay.onAddCable = [this](int s, int d) { audioProcessor.addPatchCable(s, d); };
    patchbay.onRemoveJackCables = [this](int j) { audioProcessor.removeCablesConnectedToJack(j); };
    patchbay.onHoverGuide = [this](const juce::String& txt)
    {
        activePatchGuide = txt;
        setGuideText(txt.isNotEmpty() ? txt : kDefaultGuide);
    };
    addAndMakeVisible(patchbay);

    // --- 11. Bottom Console: Manual Controller Pod + 48-Key Keyboard ---
    if (auto* wheelParam = audioProcessor.apvts.getParameter("controlWheel"))
    {
        manualPod = std::make_unique<as3100ui::ManualControllerPod>(*wheelParam);
        manualPod->onMomentaryChanged = [this](bool down) { audioProcessor.setUiMomentarySwitch(down); };
        manualPod->onHoverGuide = [this](const juce::String& txt)
        {
            setGuideText(txt.isNotEmpty() ? txt : kDefaultGuide);
        };
        addAndMakeVisible(*manualPod);
    }

    keyboard48.onNoteEvent = [this](int midiNote, bool isOn)
    {
        audioProcessor.pushUiNoteEvent(midiNote, isOn);
    };
    keyboard48.onHoverGuide = [this](const juce::String& txt)
    {
        setGuideText(txt.isNotEmpty() ? txt : kDefaultGuide);
    };
    addAndMakeVisible(keyboard48);

    // Hover guides for top bar buttons
    guideMap[&clearCablesBtn] = "CLEAR CABLES: Removes all user patch cords and restores factory internal normalled routing.";
    guideMap[&ghostCablesBtn] = "CABLES: Toggle semi-transparent ghost cables to inspect underlying patchbay silkscreen labels.";
    clearCablesBtn.addMouseListener(this, false);
    ghostCablesBtn.addMouseListener(this, false);

    resized();
    startTimerHz(30);
}

As3100AudioProcessorEditor::~As3100AudioProcessorEditor()
{
    stopTimer();
    audioProcessor.setUiMomentarySwitch(false);
    setLookAndFeel(nullptr);
}

void As3100AudioProcessorEditor::configureKnob(juce::Slider& s, const char* paramId,
                                               const char* guideText, bool isBipolar,
                                               bool isMini, int numSteps)
{
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters(juce::MathConstants<float>::pi * 1.22f,
                          juce::MathConstants<float>::pi * 2.78f, true);
    if (auto* prm = audioProcessor.apvts.getParameter(paramId))
        s.setDoubleClickReturnValue(true, static_cast<double>(prm->convertFrom0to1(prm->getDefaultValue())));
    else
        s.setDoubleClickReturnValue(true, 0.0);
    if (isBipolar) s.getProperties().set("bipolar", true);
    if (isMini)    s.getProperties().set("miniKnob", true);
    if (numSteps > 0) s.getProperties().set("numSteps", numSteps);

    addAndMakeVisible(s);
    sliderAttachments.push_back(std::make_unique<SliderAttachment>(audioProcessor.apvts, paramId, s));
    guideMap[&s] = guideText;
    s.addMouseListener(this, false);
}

void As3100AudioProcessorEditor::configureSwitch(juce::ToggleButton& b, const char* paramId,
                                                 const char* guideText, bool horizontal,
                                                 const char* topLbl, const char* botLbl)
{
    b.setButtonText({});
    if (horizontal)
        b.getProperties().set("horizontal", true);
    b.getProperties().set("topLabel", juce::String(topLbl));
    b.getProperties().set("botLabel", juce::String(botLbl));

    addAndMakeVisible(b);
    buttonAttachments.push_back(std::make_unique<ButtonAttachment>(audioProcessor.apvts, paramId, b));
    guideMap[&b] = guideText;
    b.addMouseListener(this, false);
}

void As3100AudioProcessorEditor::setGuideText(const juce::String& text)
{
    if (currentGuide != text)
    {
        currentGuide = text;
        repaint(20, kEditorH - 26, kEditorW - 40, 26);
    }
}

void As3100AudioProcessorEditor::refreshPresetSelection()
{
    presetCombo.setSelectedItemIndex(audioProcessor.getCurrentProgram(), juce::dontSendNotification);
}

void As3100AudioProcessorEditor::mouseEnter(const juce::MouseEvent& event)
{
    auto it = guideMap.find(event.eventComponent);
    if (it != guideMap.end())
        setGuideText(it->second);
}

void As3100AudioProcessorEditor::mouseExit(const juce::MouseEvent& event)
{
    auto it = guideMap.find(event.eventComponent);
    if (it != guideMap.end() && currentGuide == it->second)
        setGuideText(activePatchGuide.isNotEmpty() ? activePatchGuide : kDefaultGuide);
}

void As3100AudioProcessorEditor::timerCallback()
{
    // Sync MIDI CC#1 Mod Wheel back into APVTS safely on message thread
    float midiWheelV = 0.0f;
    if (audioProcessor.consumeMidiWheelUpdate(midiWheelV))
    {
        if (auto* param = audioProcessor.apvts.getParameter("controlWheel"))
            param->setValueNotifyingHost(param->convertTo0to1(midiWheelV));
    }

    // Sync active 48-key highlight bitmask
    keyboard48.setActiveKeyMask(audioProcessor.getActiveKeyBitmask());

    // Repaint patchbay if presets or state load changed cables
    const uint32_t pv = audioProcessor.getPatchVersion();
    if (pv != lastPatchVersion)
    {
        lastPatchVersion = pv;
        patchbay.repaint();
    }

    // Repaint hardware LEDs when brightness changes
    const float m1 = audioProcessor.getMg1Led();
    const float m2 = audioProcessor.getMg2Led();
    const float sh = audioProcessor.getShLed();
    const float pk = audioProcessor.getOutputPeak();
    if (std::abs(m1 - cachedMg1Led) > 0.02f ||
        std::abs(m2 - cachedMg2Led) > 0.02f ||
        std::abs(sh - cachedShLed) > 0.02f ||
        std::abs(pk - cachedPeak) > 0.015f)
    {
        cachedMg1Led = m1;
        cachedMg2Led = m2;
        cachedShLed = sh;
        cachedPeak = pk;
        repaint(480, 38, 740, 440);
    }
}

void As3100AudioProcessorEditor::resized()
{
    // --- Top Preset & Utility Strip (y = 4..30) ---
    prevPresetBtn.setBounds(500, 5, 24, 24);
    presetCombo.setBounds(528, 5, 310, 24);
    nextPresetBtn.setBounds(842, 5, 24, 24);
    savePresetBtn.setBounds(878, 5, 56, 24);
    loadPresetBtn.setBounds(938, 5, 56, 24);
    clearCablesBtn.setBounds(1010, 5, 114, 24);
    ghostCablesBtn.setBounds(1128, 5, 82, 24);

    // --- 1. Temperament Column (x = 26..92, 12 mini knobs B top -> C bottom) ---
    // Index 11 = B at row 0, Index 0 = C at row 11
    for (int row = 0; row < 12; ++row)
    {
        const int noteIdx = 11 - row;
        const int y = 59 + row * 41;
        tempKnobs[static_cast<size_t>(noteIdx)].setBounds(54, y, 30, 30);
    }

    // --- 2. Signal Generators (SG: x = 96..210, cx = 153) ---
    sgWaveformKnob.setBounds(126, 70, 54, 54);
    sgPwmIntKnob.setBounds(130, 146, 46, 46);
    sgFineKnob.setBounds(104, 212, 42, 42);
    sgCoarseKnob.setBounds(160, 212, 42, 42);
    sgScaleKnob.setBounds(129, 276, 48, 48);
    sgModReverseBtn.setBounds(102, 344, 34, 42);
    sgModOnBtn.setBounds(170, 344, 34, 42);
    sgMg1IntKnob.setBounds(129, 404, 48, 48);
    sgExtIntKnob.setBounds(129, 484, 48, 48);

    // --- 3. Dynamic Lowpass Filters (DLPF: x = 214..314, cx = 264) ---
    dlpfFcKnob.setBounds(239, 72, 50, 50);
    dlpfPeakKnob.setBounds(240, 145, 48, 48);
    dlpfKbdBalKnob.setBounds(240, 210, 48, 48);
    dlpfExpandKnob.setBounds(240, 276, 48, 48);
    dlpfModOnBtn.setBounds(272, 344, 34, 42);
    dlpfMg1IntKnob.setBounds(240, 404, 48, 48);
    dlpfExtIntKnob.setBounds(240, 484, 48, 48);

    // --- 4. Envelope Modifiers (EM: x = 318..410, cx = 364) ---
    emAttackKnob.setBounds(339, 74, 50, 50);
    emDecayKnob.setBounds(339, 162, 50, 50);
    emSustainKnob.setBounds(339, 250, 50, 50);
    if (emReleaseSwitch != nullptr)
        emReleaseSwitch->setBounds(322, 360, 40, 56);
    emHoldBtn.setBounds(368, 358, 38, 56);

    // --- 5. Resonators (RESO) & S/H (x = 414..518) ---
    resoIntKnob.setBounds(441, 70, 50, 50);
    reso1Knob.setBounds(420, 148, 44, 44);
    reso2Knob.setBounds(420, 218, 44, 44);
    reso3Knob.setBounds(420, 288, 44, 44);
    resoByMg2Btn.setBounds(474, 168, 38, 52);
    resoExtIntKnob.setBounds(470, 260, 44, 44);

    shClockKnob.setBounds(422, 480, 46, 46);
    shSynchroBtn.setBounds(474, 474, 38, 54);

    // --- 6. Total Signal Modifier (x = 522..1214, y = 38..140) ---
    amIntKnob.setBounds(538, 66, 44, 44);
    amOnBtn.setBounds(528, 115, 64, 20);
    ensembleOnBtn.setBounds(624, 115, 66, 20);
    vca1OnBtn.setBounds(716, 115, 66, 20);
    vca2OnBtn.setBounds(790, 115, 66, 20);
    kbdVolBalKnob.setBounds(878, 72, 46, 46);
    finalVolKnob.setBounds(960, 71, 48, 48);
    directVolKnob.setBounds(1042, 73, 44, 44);

    // --- 7. MG 1 (x = 522..594) & MG 2 (x = 598..656) ---
    mg1WaveformKnob.setBounds(533, 196, 50, 50);
    mg1FreqKnob.setBounds(533, 396, 50, 50);
    mg2FreqKnob.setBounds(604, 398, 46, 46);

    // --- 8. GEG (x = 660..742) ---
    gegOnBtn.setBounds(696, 148, 44, 20);
    gegTrigSelKnob.setBounds(678, 198, 46, 46);
    gegDelayKnob.setBounds(679, 268, 44, 44);
    gegAttackKnob.setBounds(679, 336, 44, 44);
    gegReleaseKnob.setBounds(679, 404, 44, 44);
    gegAutoBtn.setBounds(663, 476, 36, 54);
    gegReverseBtn.setBounds(703, 476, 36, 54);

    // --- 9. Voltage Processors (VP: x = 746..814) ---
    vpOnBtn.setBounds(770, 148, 42, 20);
    vp1AKnob.setBounds(758, 206, 44, 44);
    vp1BKnob.setBounds(758, 276, 44, 44);
    vp2AKnob.setBounds(758, 368, 44, 44);
    vp2BKnob.setBounds(758, 438, 44, 44);

    // --- 10. Patching Panel (x = 818..1214, y = 144..556) ---
    patchbay.setBounds(820, 162, 392, 364);
    mvcaSourceBtn.setBounds(864, 531, 96, 20);
    vp2SourceBtn.setBounds(1058, 531, 96, 20);

    // --- 11. Bottom Console (y = 562..674) ---
    if (manualPod != nullptr)
        manualPod->setBounds(26, 566, 136, 106);
    keyboard48.setBounds(170, 566, 1044, 106);
}

void As3100AudioProcessorEditor::paint(juce::Graphics& g)
{
    drawPanelChrome(g);
    drawModuleFramesAndLabels(g);
    drawSteppedDialLegends(g);
    drawTotalModifierDiagram(g);
    drawLiveLeds(g);

    // Bottom 1-line GUIDE bar
    const juce::Rectangle<float> guideBar(20.0f, static_cast<float>(kEditorH - 26),
                                          static_cast<float>(kEditorW - 40), 26.0f);
    g.setColour(as3100ui::Palette::headerBar);
    g.fillRect(guideBar);
    g.setColour(as3100ui::Palette::silkDim);
    g.drawHorizontalLine(kEditorH - 26, 20.0f, static_cast<float>(kEditorW - 20));
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.setColour(as3100ui::Palette::ledAmber.interpolatedWith(as3100ui::Palette::silkscreen, 0.55f));
    g.drawText("GUIDE: " + currentGuide, guideBar.reduced(10.0f, 0.0f), juce::Justification::centredLeft, true);
}

void As3100AudioProcessorEditor::drawPanelChrome(juce::Graphics& g)
{
    using namespace as3100ui;

    // Main matte anodized dark charcoal front panel
    juce::ColourGradient bg(Palette::panelBgTop, 0.0f, 34.0f,
                            Palette::panelBgBot, 0.0f, static_cast<float>(kEditorH), false);
    g.setGradientFill(bg);
    g.fillRect(20, 34, kEditorW - 40, kEditorH - 34);

    // Top dark brushed utility bar
    g.setColour(Palette::headerBar);
    g.fillRect(20, 0, kEditorW - 40, 34);
    g.setColour(Palette::silkDim);
    g.drawHorizontalLine(34, 20.0f, static_cast<float>(kEditorW - 20));

    // Top-left ASIMORPH AS 3100 header title
    g.setFont(juce::Font(juce::FontOptions(14.5f, juce::Font::bold)));
    g.setColour(Palette::silkscreen);
    g.drawText("ASIMORPH", 30, 6, 98, 22, juce::Justification::centredLeft);
    g.setColour(Palette::ledAmber);
    g.drawText("AS 3100", 122, 6, 76, 22, juce::Justification::centredLeft);
    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    g.setColour(Palette::silkMuted);
    g.drawText("POLYPHONIC SYNTHESIZER  |  48-VOICE KORG35  |  MONO", 198, 8, 296, 20, juce::Justification::centredLeft);

    // Subtle console bezel divider above keyboard
    g.setColour(juce::Colour(0xff0d0e10));
    g.fillRect(20, 560, kEditorW - 40, 118);
    g.setColour(Palette::silkDim);
    g.drawHorizontalLine(560, 20.0f, static_cast<float>(kEditorW - 20));

    // Oiled walnut side cheeks (authentic 1977 cabinet)
    drawWalnutWoodCheek(g, { 0.0f, 0.0f, 20.0f, static_cast<float>(kEditorH) }, true);
    drawWalnutWoodCheek(g, { static_cast<float>(kEditorW - 20), 0.0f, 20.0f, static_cast<float>(kEditorH) }, false);
}

void As3100AudioProcessorEditor::drawModuleFramesAndLabels(juce::Graphics& g)
{
    using namespace as3100ui;

    auto drawBox = [&](int x, int y, int w, int h, const char* title)
    {
        g.setColour(Palette::dividerLine.withAlpha(0.75f));
        g.drawRoundedRectangle(static_cast<float>(x), static_cast<float>(y),
                               static_cast<float>(w), static_cast<float>(h), 3.0f, 1.15f);
        if (title != nullptr && title[0] != '\0')
        {
            g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
            g.setColour(Palette::silkscreen);
            g.drawText(title, x + 2, y + 3, w - 4, 15, juce::Justification::centred);
        }
    };

    auto lbl = [&](const char* text, int cx, int y, int w = 78, float sz = 8.6f)
    {
        g.setFont(juce::Font(juce::FontOptions(sz, juce::Font::bold)));
        g.setColour(Palette::silkscreen);
        g.drawText(text, cx - w / 2, y, w, 12, juce::Justification::centred);
    };

    auto subLbl = [&](const char* text, int cx, int y, int w = 88)
    {
        g.setFont(juce::Font(juce::FontOptions(7.6f)));
        g.setColour(Palette::silkMuted);
        g.drawText(text, cx - w / 2, y, w, 11, juce::Justification::centred);
    };

    // Module borders matching exact 1977 PS-3100 layout
    drawBox(26, 38, 66, 518, "TEMP");
    drawBox(96, 38, 114, 518, "S G");
    drawBox(214, 38, 100, 518, "D L P F");
    drawBox(318, 38, 92, 518, "E M");
    drawBox(414, 38, 104, 400, "RESO");
    drawBox(414, 442, 104, 114, "S / H");
    drawBox(522, 38, 692, 102, "");
    drawBox(522, 144, 72, 412, "MG 1");
    drawBox(598, 144, 58, 412, "MG 2");
    drawBox(660, 144, 82, 412, "G E G");
    drawBox(746, 144, 68, 412, "V P");
    drawBox(818, 144, 396, 412, "PATCHING PANEL");

    // 1. Temperament note labels (B top -> C bottom)
    const char* noteLabels[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
    for (int row = 0; row < 12; ++row)
    {
        const int noteIdx = 11 - row;
        const int y = 66 + row * 41;
        const bool isSharp = (noteIdx == 1 || noteIdx == 3 || noteIdx == 6 || noteIdx == 8 || noteIdx == 10);
        g.setColour(isSharp ? Palette::silkMuted : Palette::silkscreen);
        g.drawText(noteLabels[noteIdx], 29, y, 22, 16, juce::Justification::centredRight);
    }

    // 2. SG Labels & mod section divider
    lbl("WAVE FORM", 153, 55, 86);
    lbl("PWM INT", 153, 132, 70);
    lbl("FINE", 125, 199, 44);
    lbl("COARSE", 181, 199, 50);
    lbl("SCALE", 153, 261, 60);
    g.setColour(Palette::dividerLine.withAlpha(0.65f));
    g.drawHorizontalLine(338, 100.0f, 206.0f);
    lbl("MG1 INT", 153, 391, 70);
    lbl("GEG / EXT", 153, 471, 74);

    // 3. DLPF Labels & mod section divider
    lbl("fc", 264, 58, 40);
    lbl("PEAK", 264, 132, 50);
    lbl("KBD F BAL", 264, 197, 74);
    lbl("EXPAND", 264, 263, 60);
    g.setColour(Palette::dividerLine.withAlpha(0.65f));
    g.drawHorizontalLine(338, 218.0f, 310.0f);
    lbl("MG1 INT", 264, 391, 70);
    lbl("GEG / EXT", 264, 471, 74);

    // 4. EM Labels
    lbl("ATTACK", 364, 60, 64);
    lbl("DECAY", 364, 148, 64);
    lbl("SUSTAIN", 364, 236, 64);
    lbl("RELEASE", 342, 344, 52, 8.0f);
    subLbl("KLM-69E", 364, 466, 70);
    subLbl("48 CARDS", 364, 479, 70);

    // 5. RESO & S/H Labels
    lbl("INT", 466, 56, 40);
    lbl("RESO 1", 442, 135, 50);
    lbl("RESO 2", 442, 205, 50);
    lbl("RESO 3", 442, 275, 50);
    lbl("EXT MOD", 492, 247, 50, 7.6f);
    subLbl("100Hz - 10kHz", 466, 352, 92);
    subLbl("KLM-62 VACTROL", 466, 366, 94);
    subLbl("CONSTANT Q = 5", 466, 380, 92);
    lbl("CLOCK f", 445, 466, 54);

    // 6. MG 1 & MG 2 Labels
    lbl("WAVE", 558, 178, 52);
    lbl("f", 558, 382, 30);
    subLbl("0.1Hz-1kHz", 558, 452, 66);
    lbl("f", 627, 384, 30);
    subLbl("0.3-10Hz", 627, 452, 54);

    // Small triangle glyph in MG 2
    g.setColour(Palette::silkMuted);
    juce::Path tri;
    tri.startNewSubPath(616.0f, 224.0f);
    tri.lineTo(627.0f, 208.0f);
    tri.lineTo(638.0f, 224.0f);
    g.strokePath(tri, juce::PathStrokeType(1.3f));

    // 7. GEG Labels
    lbl("TRIG SEL", 701, 180, 64, 8.0f);
    lbl("DELAY", 701, 254, 54);
    lbl("ATTACK", 701, 322, 54);
    lbl("RELEASE", 701, 390, 58);

    // 8. VP Labels
    lbl("VP 1  A", 780, 192, 54);
    lbl("VP 1  B", 780, 262, 54);
    g.setColour(Palette::dividerLine.withAlpha(0.55f));
    g.drawHorizontalLine(340, 750.0f, 810.0f);
    lbl("VP 2  A", 780, 354, 54);
    lbl("VP 2  B", 780, 424, 54);

    // 9. Patchbay bottom switch strip labels
    g.setColour(Palette::silkDim.withAlpha(0.6f));
    g.drawHorizontalLine(528, 824.0f, 1208.0f);
    g.setFont(juce::Font(juce::FontOptions(8.2f, juce::Font::bold)));
    g.setColour(Palette::silkMuted);
    g.drawText("MVCA:", 824, 534, 40, 14, juce::Justification::centredLeft);
    g.drawText("VP2 IN:", 1012, 534, 46, 14, juce::Justification::centredLeft);
}

void As3100AudioProcessorEditor::drawSteppedDialLegends(juce::Graphics& g)
{
    using namespace as3100ui;
    g.setColour(Palette::silkMuted);
    g.setFont(juce::Font(juce::FontOptions(7.6f, juce::Font::bold)));

    auto drawRadialLabels = [&](juce::Slider& knob, const std::vector<const char*>& names, float radiusOffset)
    {
        const auto c = knob.getBounds().toFloat().getCentre();
        const float r = knob.getWidth() * 0.5f + radiusOffset;
        const float a0 = juce::MathConstants<float>::pi * 1.22f;
        const float a1 = juce::MathConstants<float>::pi * 2.78f;
        const int n = static_cast<int>(names.size());
        for (int i = 0; i < n; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(std::max(1, n - 1));
            const float a = a0 + t * (a1 - a0) - juce::MathConstants<float>::halfPi;
            const float x = c.x + std::cos(a) * r;
            const float y = c.y + std::sin(a) * r;
            g.drawText(names[static_cast<size_t>(i)],
                       juce::Rectangle<float>(x - 12.0f, y - 6.0f, 24.0f, 12.0f),
                       juce::Justification::centred, false);
        }
    };

    drawRadialLabels(sgWaveformKnob, { "TR", "SW", "SQ", "P1", "P2", "PW" }, 7.0f);
    drawRadialLabels(sgScaleKnob,    { "16'", "8'", "4'", "2'" }, 7.5f);
    drawRadialLabels(mg1WaveformKnob,{ "TR", "FS", "RS", "SQ", "WN", "PN" }, 6.5f);
    drawRadialLabels(gegTrigSelKnob, { "OF", "1", "2", "3", "4", "5" }, 6.5f);
}

void As3100AudioProcessorEditor::drawTotalModifierDiagram(juce::Graphics& g)
{
    using namespace as3100ui;

    // Top Header Banner matching Manual Page 8 ("TOTAL SIGNAL MODIFIER  KORG  POLYPHONIC SYNTHESIZER")
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.setColour(Palette::silkscreen);
    g.drawText("TOTAL SIGNAL MODIFIER", 530, 42, 160, 15, juce::Justification::centredLeft);

    g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
    g.setColour(Palette::silkscreen);
    g.drawText("ASIMORPH", 726, 40, 108, 18, juce::Justification::centredRight);
    g.setColour(Palette::ledAmber);
    g.drawText("AS 3100", 840, 40, 80, 18, juce::Justification::centredLeft);

    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.setColour(Palette::silkMuted);
    g.drawText("POLYPHONIC SYNTHESIZER", 930, 43, 180, 15, juce::Justification::centredLeft);

    // Silkscreen horizontal audio bus connecting AM -> ENSEMBLE -> VCA1 -> VCA2 -> KBD BAL -> F VOL
    const float busY = 89.0f;
    g.setColour(Palette::silkscreen.withAlpha(0.8f));
    g.drawLine(522.0f, busY, 538.0f, busY, 1.3f);
    g.drawLine(582.0f, busY, 610.0f, busY, 1.3f);
    g.drawLine(704.0f, busY, 726.0f, busY, 1.3f);
    g.drawLine(774.0f, busY, 800.0f, busY, 1.3f);
    g.drawLine(848.0f, busY, 878.0f, busY, 1.3f);
    g.drawLine(924.0f, busY, 960.0f, busY, 1.3f);
    g.drawLine(1008.0f, busY, 1030.0f, busY, 1.3f);

    // AM label
    g.setFont(juce::Font(juce::FontOptions(8.5f, juce::Font::bold)));
    g.setColour(Palette::silkscreen);
    g.drawText("AM", 542, 55, 36, 12, juce::Justification::centred);

    // ENSEMBLE silkscreen block (KLM-76 Dual MN3004)
    const juce::Rectangle<float> ensBox(610.0f, 75.0f, 94.0f, 28.0f);
    g.setColour(juce::Colour(0xff141619));
    g.fillRoundedRectangle(ensBox, 2.5f);
    g.setColour(Palette::silkscreen);
    g.drawRoundedRectangle(ensBox, 2.5f, 1.2f);
    g.drawText("ENSEMBLE", ensBox, juce::Justification::centred);

    // VCA 1 & VCA 2 triangle amplifier symbols (authentic Schematic Page 24)
    auto drawVcaTri = [&](float x, const char* txt)
    {
        juce::Path tri;
        tri.startNewSubPath(x, 73.0f);
        tri.lineTo(x + 48.0f, busY);
        tri.lineTo(x, 105.0f);
        tri.closeSubPath();
        g.setColour(juce::Colour(0xff141619));
        g.fillPath(tri);
        g.setColour(Palette::silkscreen);
        g.strokePath(tri, juce::PathStrokeType(1.2f));
        g.setFont(juce::Font(juce::FontOptions(8.0f, juce::Font::bold)));
        g.drawText(txt, juce::Rectangle<float>(x + 2.0f, 82.0f, 32.0f, 14.0f), juce::Justification::centredLeft);
    };

    drawVcaTri(726.0f, "VCA1");
    drawVcaTri(800.0f, "VCA2");

    // KBD BAL, F VOL, D VOL labels
    g.setFont(juce::Font(juce::FontOptions(8.4f, juce::Font::bold)));
    g.setColour(Palette::silkscreen);
    g.drawText("KBD BAL", 872, 121, 58, 12, juce::Justification::centred);
    g.drawText("F VOL", 954, 121, 60, 12, juce::Justification::centred);
    g.drawText("D VOL", 1036, 121, 56, 12, juce::Justification::centred);

    // Divider before POWER indicator
    g.setColour(Palette::dividerLine.withAlpha(0.55f));
    g.drawVerticalLine(1114, 42.0f, 136.0f);
    g.setFont(juce::Font(juce::FontOptions(8.2f, juce::Font::bold)));
    g.setColour(Palette::silkscreen);
    g.drawText("POWER", 1126, 56, 76, 12, juce::Justification::centred);
    g.setFont(juce::Font(juce::FontOptions(7.6f)));
    g.setColour(Palette::silkMuted);
    g.drawText("SIGNAL", 1126, 105, 76, 12, juce::Justification::centred);
}

void As3100AudioProcessorEditor::drawLiveLeds(juce::Graphics& g)
{
    using namespace as3100ui;

    // Power Jewel Lamp (always warmly lit red)
    drawLed(g, { 1164.0f, 82.0f }, 6.5f, Palette::ledRed, 0.95f);

    // Signal Activity LED (glows amber with mono output level)
    drawLed(g, { 1164.0f, 124.0f }, 4.0f, Palette::ledAmber, std::clamp(cachedPeak * 1.8f, 0.05f, 1.0f));

    // MG 1, MG 2, S/H live hardware LEDs
    drawLed(g, { 558.0f, 306.0f }, 4.5f, Palette::ledAmber, cachedMg1Led);
    drawLed(g, { 627.0f, 306.0f }, 4.5f, Palette::ledAmber, cachedMg2Led);
    drawLed(g, { 502.0f, 452.0f }, 4.0f, Palette::ledAmber, cachedShLed);
}
