#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "UI/KeyboardConsole.h"
#include "UI/PatchbayOverlay.h"
#include "UI/VintageLookAndFeel.h"
#include <array>
#include <memory>
#include <unordered_map>

class As3100AudioProcessorEditor : public juce::AudioProcessorEditor,
                                   private juce::Timer
{
public:
    explicit As3100AudioProcessorEditor(As3100AudioProcessor&);
    ~As3100AudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    void mouseEnter(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void configureKnob(juce::Slider& s, const char* paramId,
                       const char* guideText, bool isBipolar = false,
                       bool isMini = false, int numSteps = 0);
    void configureSwitch(juce::ToggleButton& b, const char* paramId,
                         const char* guideText, bool horizontal,
                         const char* topLbl, const char* botLbl);
    void setGuideText(const juce::String& text);
    void refreshPresetSelection();

    void drawPanelChrome(juce::Graphics& g);
    void drawModuleFramesAndLabels(juce::Graphics& g);
    void drawSteppedDialLegends(juce::Graphics& g);
    void drawTotalModifierDiagram(juce::Graphics& g);
    void drawLiveLeds(juce::Graphics& g);

    As3100AudioProcessor& audioProcessor;
    as3100ui::VintagePs3100LookAndFeel vintageLnf;

    // Top Preset & Utility Bar
    juce::TextButton prevPresetBtn { "<" };
    juce::ComboBox presetCombo;
    juce::TextButton nextPresetBtn { ">" };
    juce::TextButton savePresetBtn { "SAVE" };
    juce::TextButton loadPresetBtn { "LOAD" };
    juce::TextButton clearCablesBtn { "CLEAR CABLES" };
    juce::TextButton ghostCablesBtn { "CABLES" };
    std::unique_ptr<juce::FileChooser> fileChooser;

    // 1. Temperament Adjust (12 mini knobs, indexed 0=C .. 11=B)
    std::array<juce::Slider, 12> tempKnobs;

    // 2. Signal Generators (SG)
    juce::Slider sgWaveformKnob, sgPwmIntKnob, sgFineKnob, sgCoarseKnob, sgScaleKnob;
    juce::ToggleButton sgModReverseBtn, sgModOnBtn;
    juce::Slider sgMg1IntKnob, sgExtIntKnob;

    // 3. Dynamic Lowpass Filters (DLPF)
    juce::Slider dlpfFcKnob, dlpfPeakKnob, dlpfKbdBalKnob, dlpfExpandKnob;
    juce::ToggleButton dlpfModOnBtn;
    juce::Slider dlpfMg1IntKnob, dlpfExtIntKnob;

    // 4. Envelope Modifiers (EM)
    juce::Slider emAttackKnob, emDecayKnob, emSustainKnob;
    std::unique_ptr<as3100ui::ThreeWaySlideSwitch> emReleaseSwitch;
    juce::ToggleButton emHoldBtn;

    // 5. Resonators (RESO) & Sample & Hold (S/H)
    juce::Slider resoIntKnob, reso1Knob, reso2Knob, reso3Knob, resoExtIntKnob;
    juce::ToggleButton resoByMg2Btn;
    juce::Slider shClockKnob;
    juce::ToggleButton shSynchroBtn;

    // 6. Total Signal Modifier
    juce::Slider amIntKnob, kbdVolBalKnob, finalVolKnob, directVolKnob;
    juce::ToggleButton amOnBtn, ensembleOnBtn, vca1OnBtn, vca2OnBtn;

    // 7. MG 1 & MG 2
    juce::Slider mg1WaveformKnob, mg1FreqKnob, mg2FreqKnob;

    // 8. GEG
    juce::ToggleButton gegOnBtn, gegAutoBtn, gegReverseBtn;
    juce::Slider gegTrigSelKnob, gegDelayKnob, gegAttackKnob, gegReleaseKnob;

    // 9. Voltage Processors (VP 1 & VP 2)
    juce::ToggleButton vpOnBtn;
    juce::Slider vp1AKnob, vp1BKnob, vp2AKnob, vp2BKnob;

    // 10. Patchbay Switches + Interactive Patchbay Overlay
    juce::ToggleButton mvcaSourceBtn, vp2SourceBtn;
    as3100ui::PatchbayOverlay patchbay;

    // 11. Bottom Console: Control Wheel + Momentary Switch + 48-Key Keyboard
    std::unique_ptr<as3100ui::ManualControllerPod> manualPod;
    as3100ui::Authentic48KeyKeyboard keyboard48;

    // Hover GUIDE map & text
    std::unordered_map<const juce::Component*, juce::String> guideMap;
    juce::String currentGuide;
    juce::String activePatchGuide;
    static constexpr const char* kDefaultGuide =
        "ASIMORPH AS 3100 (1977 PS-3100 Emulation) | 48-Voice KORG35 + KLM-62 Vactrol Resonators + Dual MN3004 Ensemble (Mono). Hover any control or jack.";

    // Cached live telemetry for repainting LEDs smoothly
    float cachedMg1Led = 0.0f;
    float cachedMg2Led = 0.0f;
    float cachedShLed = 0.0f;
    float cachedPeak = 0.0f;
    uint32_t lastPatchVersion = 0xffffffffu;

    // APVTS attachments declared LAST so they destroy BEFORE controls!
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(As3100AudioProcessorEditor)
};
