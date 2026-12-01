#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/As3100Engine.h"
#include "Presets/FactoryPresets.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

class As3100AudioProcessor : public juce::AudioProcessor
{
public:
    As3100AudioProcessor();
    ~As3100AudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return static_cast<int>(factoryPresets.size()); }
    int getCurrentProgram() override { return currentProgramIdx; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // --- UI Thread <-> Audio Thread Bridges (Zero Locks) ---
    void pushUiNoteEvent(int midiNote, bool isNoteOn) noexcept;
    void setUiMomentarySwitch(bool pressed) noexcept { uiMomentaryDown.store(pressed, std::memory_order_release); }
    bool getUiMomentarySwitch() const noexcept { return uiMomentaryDown.load(std::memory_order_acquire); }

    // Sync MIDI CC#1 Mod Wheel back to APVTS on UI thread
    bool consumeMidiWheelUpdate(float& outVolts) noexcept;

    // Live hardware LED & 48-key telemetry
    float getMg1Led() const noexcept { return ledMg1.load(std::memory_order_relaxed); }
    float getMg2Led() const noexcept { return ledMg2.load(std::memory_order_relaxed); }
    float getShLed() const noexcept  { return ledSh.load(std::memory_order_relaxed); }
    float getOutputPeak() const noexcept { return outPeakMeter.load(std::memory_order_relaxed); }
    uint64_t getActiveKeyBitmask() const noexcept { return activeKeyMask.load(std::memory_order_relaxed); }

    // --- Patchbay Management (UI / Message Thread) ---
    as3100::CompiledPatchState getPatchStateCopy() const noexcept;
    void setPatchState(const as3100::CompiledPatchState& nextState) noexcept;
    bool addPatchCable(int srcJack, int dstJack) noexcept;
    void removeCableAtIndex(int cableIdx) noexcept;
    void removeCablesConnectedToJack(int jackId) noexcept;
    void clearAllCables() noexcept;
    uint32_t getPatchVersion() const noexcept { return patchMatrix.getVersion(); }

    // --- Presets & XML Save/Load ---
    int getNumFactoryPresets() const noexcept { return static_cast<int>(factoryPresets.size()); }
    juce::String getFactoryPresetName(int idx) const;
    void loadFactoryPreset(int idx);
    juce::File getUserPresetDirectory() const;
    bool saveUserPresetXml(const juce::File& file);
    bool loadUserPresetXml(const juce::File& file);

    static const std::array<const char*, 12>& getTemperamentParamIds() noexcept;

private:
    void cacheParameterPointers() noexcept;
    void readParamsSnapshot(as3100::SynthParams& out) const noexcept;
    void applySynthParamsToApvts(const as3100::SynthParams& p);
    void drainUiMidiQueue(bool holdOn) noexcept;

    static void appendPatchXml(juce::XmlElement& parent, const as3100::CompiledPatchState& state);
    static as3100::CompiledPatchState parsePatchXml(const juce::XmlElement& parent);

    as3100::As3100Engine engine;
    as3100::LockFreePatchMatrix patchMatrix;
    as3100::CompiledPatchState uiPatchShadow {}; // UI thread authoritative copy
    int nextCableColor = 0;

    std::vector<as3100::FactoryPreset> factoryPresets;
    int currentProgramIdx = 1;

    // Lock-free SPSC queue for on-screen 48-key piano events
    static constexpr int kUiMidiQueueSize = 128;
    std::array<uint32_t, kUiMidiQueueSize> uiMidiQueue {};
    std::atomic<uint32_t> uiMidiWrite { 0u };
    std::atomic<uint32_t> uiMidiRead  { 0u };

    std::atomic<bool> uiMomentaryDown { false };
    std::atomic<bool> pendingSnap { false };
    std::atomic<bool> midiWheelDirty { false };
    std::atomic<float> midiWheelVolts { 0.0f };

    std::atomic<float> ledMg1 { 0.0f };
    std::atomic<float> ledMg2 { 0.0f };
    std::atomic<float> ledSh  { 0.0f };
    std::atomic<float> outPeakMeter { 0.0f };
    std::atomic<uint64_t> activeKeyMask { 0ull };

    // Cached atomic parameter pointers (zero string lookups in processBlock)
    std::array<std::atomic<float>*, 12> pTemp {};

    std::atomic<float>* pSgWaveform = nullptr;
    std::atomic<float>* pSgPwmInt = nullptr;
    std::atomic<float>* pSgFine = nullptr;
    std::atomic<float>* pSgCoarse = nullptr;
    std::atomic<float>* pSgScale = nullptr;
    std::atomic<float>* pSgModOn = nullptr;
    std::atomic<float>* pSgModReverse = nullptr;
    std::atomic<float>* pSgMg1Int = nullptr;
    std::atomic<float>* pSgExtInt = nullptr;

    std::atomic<float>* pDlpfFc = nullptr;
    std::atomic<float>* pDlpfPeak = nullptr;
    std::atomic<float>* pDlpfKbdBal = nullptr;
    std::atomic<float>* pDlpfExpand = nullptr;
    std::atomic<float>* pDlpfModOn = nullptr;
    std::atomic<float>* pDlpfMg1Int = nullptr;
    std::atomic<float>* pDlpfExtInt = nullptr;

    std::atomic<float>* pEmAttack = nullptr;
    std::atomic<float>* pEmDecay = nullptr;
    std::atomic<float>* pEmSustain = nullptr;
    std::atomic<float>* pEmReleaseMode = nullptr;
    std::atomic<float>* pEmHold = nullptr;

    std::atomic<float>* pResoInt = nullptr;
    std::atomic<float>* pReso1 = nullptr;
    std::atomic<float>* pReso2 = nullptr;
    std::atomic<float>* pReso3 = nullptr;
    std::atomic<float>* pResoByMg2 = nullptr;
    std::atomic<float>* pResoExtInt = nullptr;

    std::atomic<float>* pAmInt = nullptr;
    std::atomic<float>* pAmOn = nullptr;
    std::atomic<float>* pEnsembleOn = nullptr;
    std::atomic<float>* pVca1On = nullptr;
    std::atomic<float>* pVca2On = nullptr;
    std::atomic<float>* pKbdVolBal = nullptr;
    std::atomic<float>* pFinalVol = nullptr;
    std::atomic<float>* pDirectVol = nullptr;

    std::atomic<float>* pShClock = nullptr;
    std::atomic<float>* pShSynchro = nullptr;

    std::atomic<float>* pMg1Waveform = nullptr;
    std::atomic<float>* pMg1Freq = nullptr;
    std::atomic<float>* pMg2Freq = nullptr;

    std::atomic<float>* pGegOn = nullptr;
    std::atomic<float>* pGegTrigSelect = nullptr;
    std::atomic<float>* pGegDelay = nullptr;
    std::atomic<float>* pGegAttack = nullptr;
    std::atomic<float>* pGegRelease = nullptr;
    std::atomic<float>* pGegAuto = nullptr;
    std::atomic<float>* pGegReverse = nullptr;

    std::atomic<float>* pVpOn = nullptr;
    std::atomic<float>* pVp1A = nullptr;
    std::atomic<float>* pVp1B = nullptr;
    std::atomic<float>* pVp2A = nullptr;
    std::atomic<float>* pVp2B = nullptr;

    std::atomic<float>* pMvcaSourceSh = nullptr;
    std::atomic<float>* pVp2SourceVp1 = nullptr;
    std::atomic<float>* pControlWheel = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(As3100AudioProcessor)
};
