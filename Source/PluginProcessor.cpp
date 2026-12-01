#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

const std::array<const char*, 12>& As3100AudioProcessor::getTemperamentParamIds() noexcept
{
    static const std::array<const char*, 12> ids = {
        "temp_c", "temp_cs", "temp_d", "temp_ds", "temp_e", "temp_f",
        "temp_fs", "temp_g", "temp_gs", "temp_a", "temp_as", "temp_b"
    };
    return ids;
}

juce::AudioProcessorValueTreeState::ParameterLayout As3100AudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.reserve(72);

    auto addFloat = [&](const char* id, const char* name, float minV, float maxV, float step, float defV)
    {
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID(id, 1), name,
            juce::NormalisableRange<float>(minV, maxV, step), defV));
    };

    auto addBool = [&](const char* id, const char* name, bool defV)
    {
        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID(id, 1), name, defV));
    };

    auto addChoice = [&](const char* id, const char* name, const juce::StringArray& choices, int defIdx)
    {
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID(id, 1), name, choices, defIdx));
    };

    // 1. 12-Note Temperament Adjust (-100..+100 cents)
    const char* noteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const auto& tempIds = getTemperamentParamIds();
    for (int i = 0; i < 12; ++i)
    {
        addFloat(tempIds[static_cast<size_t>(i)],
                 (juce::String("Temperament ") + noteNames[i]).toRawUTF8(),
                 -100.0f, 100.0f, 0.1f, 0.0f);
    }

    // 2. Signal Generators (SG)
    addChoice("sgWaveform", "SG Wave Form",
              { "Triangle", "Sawtooth", "Square 50%", "Pulse 25%", "Pulse 12%", "PWM" }, 1);
    addFloat("sgPwmInt", "SG PWM Intensity", 0.0f, 10.0f, 0.01f, 0.0f);
    addFloat("sgFine", "SG Fine Tune", -100.0f, 100.0f, 0.1f, 0.0f);
    addFloat("sgCoarse", "SG Coarse Tune", -12.0f, 12.0f, 0.01f, 0.0f);
    addChoice("sgScale", "SG Scale", { "16'", "8'", "4'", "2'" }, 1);
    addBool("sgModOn", "SG Mod Switch", false);
    addBool("sgModReverse", "SG Mod Reverse", false);
    addFloat("sgMg1Int", "SG MG-1 Intensity", 0.0f, 10.0f, 0.01f, 0.0f);
    addFloat("sgExtInt", "SG GEG/EXT Intensity", 0.0f, 10.0f, 0.01f, 0.0f);

    // 3. Dynamic Lowpass Filters (DLPF)
    addFloat("dlpfFc", "DLPF Cutoff (fc)", 0.0f, 10.0f, 0.01f, 10.0f);
    addFloat("dlpfPeak", "DLPF Peak", 0.0f, 10.0f, 0.01f, 0.0f);
    addFloat("dlpfKbdBal", "DLPF KBD Filter Balance", -5.0f, 5.0f, 0.01f, 0.0f);
    addFloat("dlpfExpand", "DLPF Expand", 0.0f, 10.0f, 0.01f, 0.0f);
    addBool("dlpfModOn", "DLPF Mod Switch", false);
    addFloat("dlpfMg1Int", "DLPF MG-1 Intensity", 0.0f, 10.0f, 0.01f, 0.0f);
    addFloat("dlpfExtInt", "DLPF GEG/EXT Intensity", 0.0f, 10.0f, 0.01f, 0.0f);

    // 4. Envelope Modifiers (EM)
    addFloat("emAttack", "EM Attack", 0.0f, 10.0f, 0.01f, 0.0f);
    addFloat("emDecay", "EM Decay", 0.0f, 10.0f, 0.01f, 0.0f);
    addFloat("emSustain", "EM Sustain", 0.0f, 10.0f, 0.01f, 10.0f);
    addChoice("emReleaseMode", "EM Release Switch", { "D (Damped)", "HD (Half-Damped)", "R (Release)" }, 0);
    addBool("emHold", "EM Hold Switch", false);

    // 5. Resonators (RESO)
    addFloat("resoInt", "Resonators Intensity", 0.0f, 10.0f, 0.01f, 0.0f);
    addFloat("reso1", "Resonator Peak 1", 0.0f, 10.0f, 0.01f, 2.5f);
    addFloat("reso2", "Resonator Peak 2", 0.0f, 10.0f, 0.01f, 5.0f);
    addFloat("reso3", "Resonator Peak 3", 0.0f, 10.0f, 0.01f, 7.5f);
    addBool("resoByMg2", "Resonators by MG-2", false);
    addFloat("resoExtInt", "Resonators Ext Mod Int", 0.0f, 10.0f, 0.01f, 0.0f);

    // 6. Total Signal Modifier
    addFloat("amInt", "AM Intensity", 0.0f, 10.0f, 0.01f, 0.0f);
    addBool("amOn", "AM Switch", false);
    addBool("ensembleOn", "Ensemble Switch", false);
    addBool("vca1On", "VCA 1 Switch", false);
    addBool("vca2On", "VCA 2 Switch", false);
    addFloat("kbdVolBal", "KBD Volume Balance", -5.0f, 5.0f, 0.01f, 0.0f);
    addFloat("finalVol", "Final Volume", 0.0f, 10.0f, 0.01f, 6.0f);
    addFloat("directVol", "Direct Volume", 0.0f, 10.0f, 0.01f, 0.0f);

    // 7. Sample & Hold (S/H)
    addFloat("shClock", "S/H Clock Freq", 0.0f, 10.0f, 0.01f, 5.0f);
    addBool("shSynchro", "S/H Synchro", false);

    // 8. Modulation Generators (MG 1 & MG 2)
    addChoice("mg1Waveform", "MG-1 Wave Form",
              { "Triangle", "Fall Saw", "Rise Saw", "Square", "White Noise", "Pink Noise" }, 0);
    addFloat("mg1Freq", "MG-1 Frequency", 0.0f, 10.0f, 0.01f, 3.0f);
    addFloat("mg2Freq", "MG-2 Frequency", 0.0f, 10.0f, 0.01f, 3.0f);

    // 9. General Envelope Generator (GEG)
    addBool("gegOn", "GEG Switch", true);
    addChoice("gegTrigSelect", "GEG KBD Trig Select", { "OFF", "1", "2", "3", "4", "5" }, 0);
    addFloat("gegDelay", "GEG Delay", 0.0f, 10.0f, 0.01f, 0.0f);
    addFloat("gegAttack", "GEG Attack", 0.0f, 10.0f, 0.01f, 0.0f);
    addFloat("gegRelease", "GEG Release", 0.0f, 10.0f, 0.01f, 0.0f);
    addBool("gegAuto", "GEG Auto Switch", false);
    addBool("gegReverse", "GEG Reverse Polarity", false);

    // 10. Voltage Processors (VP 1 & VP 2)
    addBool("vpOn", "VP Switch", true);
    addFloat("vp1A", "VP 1 Limiter A", -5.0f, 5.0f, 0.01f, 5.0f);
    addFloat("vp1B", "VP 1 Limiter B", -5.0f, 5.0f, 0.01f, 0.0f);
    addFloat("vp2A", "VP 2 Limiter A", -5.0f, 5.0f, 0.01f, 5.0f);
    addFloat("vp2B", "VP 2 Limiter B", -5.0f, 5.0f, 0.01f, -5.0f);

    // 11. Patchbay Switches & Control Wheel
    addBool("mvcaSourceSh", "MVCA Source (MG1/SH)", false);
    addBool("vp2SourceVp1", "VP2 Input Source", false);
    addFloat("controlWheel", "Control Wheel", -5.0f, 5.0f, 0.01f, 0.0f);

    return { params.begin(), params.end() };
}

As3100AudioProcessor::As3100AudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "AS3100State", createParameterLayout()),
      factoryPresets(as3100::createFactoryPresets())
{
    cacheParameterPointers();
    // Open immediately on the signature Kiasmos Resonator Pad while keeping Normal Setting as #01
    loadFactoryPreset(1);
}

void As3100AudioProcessor::cacheParameterPointers() noexcept
{
    const auto& tempIds = getTemperamentParamIds();
    for (int i = 0; i < 12; ++i)
        pTemp[static_cast<size_t>(i)] = apvts.getRawParameterValue(tempIds[static_cast<size_t>(i)]);

    pSgWaveform   = apvts.getRawParameterValue("sgWaveform");
    pSgPwmInt     = apvts.getRawParameterValue("sgPwmInt");
    pSgFine       = apvts.getRawParameterValue("sgFine");
    pSgCoarse     = apvts.getRawParameterValue("sgCoarse");
    pSgScale      = apvts.getRawParameterValue("sgScale");
    pSgModOn      = apvts.getRawParameterValue("sgModOn");
    pSgModReverse = apvts.getRawParameterValue("sgModReverse");
    pSgMg1Int     = apvts.getRawParameterValue("sgMg1Int");
    pSgExtInt     = apvts.getRawParameterValue("sgExtInt");

    pDlpfFc       = apvts.getRawParameterValue("dlpfFc");
    pDlpfPeak     = apvts.getRawParameterValue("dlpfPeak");
    pDlpfKbdBal   = apvts.getRawParameterValue("dlpfKbdBal");
    pDlpfExpand   = apvts.getRawParameterValue("dlpfExpand");
    pDlpfModOn    = apvts.getRawParameterValue("dlpfModOn");
    pDlpfMg1Int   = apvts.getRawParameterValue("dlpfMg1Int");
    pDlpfExtInt   = apvts.getRawParameterValue("dlpfExtInt");

    pEmAttack      = apvts.getRawParameterValue("emAttack");
    pEmDecay       = apvts.getRawParameterValue("emDecay");
    pEmSustain     = apvts.getRawParameterValue("emSustain");
    pEmReleaseMode = apvts.getRawParameterValue("emReleaseMode");
    pEmHold        = apvts.getRawParameterValue("emHold");

    pResoInt   = apvts.getRawParameterValue("resoInt");
    pReso1     = apvts.getRawParameterValue("reso1");
    pReso2     = apvts.getRawParameterValue("reso2");
    pReso3     = apvts.getRawParameterValue("reso3");
    pResoByMg2 = apvts.getRawParameterValue("resoByMg2");
    pResoExtInt = apvts.getRawParameterValue("resoExtInt");

    pAmInt      = apvts.getRawParameterValue("amInt");
    pAmOn       = apvts.getRawParameterValue("amOn");
    pEnsembleOn = apvts.getRawParameterValue("ensembleOn");
    pVca1On     = apvts.getRawParameterValue("vca1On");
    pVca2On     = apvts.getRawParameterValue("vca2On");
    pKbdVolBal  = apvts.getRawParameterValue("kbdVolBal");
    pFinalVol   = apvts.getRawParameterValue("finalVol");
    pDirectVol  = apvts.getRawParameterValue("directVol");

    pShClock   = apvts.getRawParameterValue("shClock");
    pShSynchro = apvts.getRawParameterValue("shSynchro");

    pMg1Waveform = apvts.getRawParameterValue("mg1Waveform");
    pMg1Freq     = apvts.getRawParameterValue("mg1Freq");
    pMg2Freq     = apvts.getRawParameterValue("mg2Freq");

    pGegOn         = apvts.getRawParameterValue("gegOn");
    pGegTrigSelect = apvts.getRawParameterValue("gegTrigSelect");
    pGegDelay      = apvts.getRawParameterValue("gegDelay");
    pGegAttack     = apvts.getRawParameterValue("gegAttack");
    pGegRelease    = apvts.getRawParameterValue("gegRelease");
    pGegAuto       = apvts.getRawParameterValue("gegAuto");
    pGegReverse    = apvts.getRawParameterValue("gegReverse");

    pVpOn = apvts.getRawParameterValue("vpOn");
    pVp1A = apvts.getRawParameterValue("vp1A");
    pVp1B = apvts.getRawParameterValue("vp1B");
    pVp2A = apvts.getRawParameterValue("vp2A");
    pVp2B = apvts.getRawParameterValue("vp2B");

    pMvcaSourceSh = apvts.getRawParameterValue("mvcaSourceSh");
    pVp2SourceVp1 = apvts.getRawParameterValue("vp2SourceVp1");
    pControlWheel = apvts.getRawParameterValue("controlWheel");
}

void As3100AudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    engine.prepare(sampleRate);
    as3100::SynthParams snap;
    readParamsSnapshot(snap);
    engine.snapToParams(snap);
    pendingSnap.store(false, std::memory_order_release);
}

void As3100AudioProcessor::releaseResources()
{
    engine.resetAudioState();
}

bool As3100AudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto outSet = layouts.getMainOutputChannelSet();
    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;
    return true;
}

void As3100AudioProcessor::readParamsSnapshot(as3100::SynthParams& p) const noexcept
{
    auto rd = [](const std::atomic<float>* ptr, float fallback) noexcept -> double
    {
        return ptr ? static_cast<double>(ptr->load(std::memory_order_relaxed)) : static_cast<double>(fallback);
    };

    for (int i = 0; i < 12; ++i)
        p.temperamentCents[static_cast<size_t>(i)] = rd(pTemp[static_cast<size_t>(i)], 0.0f);

    p.sgWaveform   = static_cast<int>(std::lround(rd(pSgWaveform, 1.0f)));
    p.sgPwmInt     = rd(pSgPwmInt, 0.0f);
    p.sgFine       = rd(pSgFine, 0.0f);
    p.sgCoarse     = rd(pSgCoarse, 0.0f);
    p.sgScale      = static_cast<int>(std::lround(rd(pSgScale, 1.0f)));
    p.sgModOn      = rd(pSgModOn, 0.0f) >= 0.5;
    p.sgModReverse = rd(pSgModReverse, 0.0f) >= 0.5;
    p.sgMg1Int     = rd(pSgMg1Int, 0.0f);
    p.sgExtInt     = rd(pSgExtInt, 0.0f);

    p.dlpfFc     = rd(pDlpfFc, 10.0f);
    p.dlpfPeak   = rd(pDlpfPeak, 0.0f);
    p.dlpfKbdBal = rd(pDlpfKbdBal, 0.0f);
    p.dlpfExpand = rd(pDlpfExpand, 0.0f);
    p.dlpfModOn  = rd(pDlpfModOn, 0.0f) >= 0.5;
    p.dlpfMg1Int = rd(pDlpfMg1Int, 0.0f);
    p.dlpfExtInt = rd(pDlpfExtInt, 0.0f);

    p.emAttack      = rd(pEmAttack, 0.0f);
    p.emDecay       = rd(pEmDecay, 0.0f);
    p.emSustain     = rd(pEmSustain, 10.0f);
    p.emReleaseMode = static_cast<int>(std::lround(rd(pEmReleaseMode, 0.0f)));
    p.emHold        = rd(pEmHold, 0.0f) >= 0.5;

    p.resoInt    = rd(pResoInt, 0.0f);
    p.reso1      = rd(pReso1, 2.5f);
    p.reso2      = rd(pReso2, 5.0f);
    p.reso3      = rd(pReso3, 7.5f);
    p.resoByMg2  = rd(pResoByMg2, 0.0f) >= 0.5;
    p.resoExtInt = rd(pResoExtInt, 0.0f);

    p.amInt      = rd(pAmInt, 0.0f);
    p.amOn       = rd(pAmOn, 0.0f) >= 0.5;
    p.ensembleOn = rd(pEnsembleOn, 0.0f) >= 0.5;
    p.vca1On     = rd(pVca1On, 0.0f) >= 0.5;
    p.vca2On     = rd(pVca2On, 0.0f) >= 0.5;
    p.kbdVolBal  = rd(pKbdVolBal, 0.0f);
    p.finalVol   = rd(pFinalVol, 6.0f);
    p.directVol  = rd(pDirectVol, 0.0f);

    p.shClock   = rd(pShClock, 5.0f);
    p.shSynchro = rd(pShSynchro, 0.0f) >= 0.5;

    p.mg1Waveform = static_cast<int>(std::lround(rd(pMg1Waveform, 0.0f)));
    p.mg1Freq     = rd(pMg1Freq, 3.0f);
    p.mg2Freq     = rd(pMg2Freq, 3.0f);

    p.gegOn         = rd(pGegOn, 1.0f) >= 0.5;
    p.gegTrigSelect = static_cast<int>(std::lround(rd(pGegTrigSelect, 0.0f)));
    p.gegDelay      = rd(pGegDelay, 0.0f);
    p.gegAttack     = rd(pGegAttack, 0.0f);
    p.gegRelease    = rd(pGegRelease, 0.0f);
    p.gegAuto       = rd(pGegAuto, 0.0f) >= 0.5;
    p.gegReverse    = rd(pGegReverse, 0.0f) >= 0.5;

    p.vpOn = rd(pVpOn, 1.0f) >= 0.5;
    p.vp1A = rd(pVp1A, 5.0f);
    p.vp1B = rd(pVp1B, 0.0f);
    p.vp2A = rd(pVp2A, 5.0f);
    p.vp2B = rd(pVp2B, -5.0f);

    p.mvcaSourceSh = rd(pMvcaSourceSh, 0.0f) >= 0.5;
    p.vp2SourceVp1 = rd(pVp2SourceVp1, 0.0f) >= 0.5;

    const double wheelVolts = midiWheelDirty.load(std::memory_order_acquire)
        ? static_cast<double>(midiWheelVolts.load(std::memory_order_acquire))
        : rd(pControlWheel, 0.0f);
    p.controlWheel = std::clamp(wheelVolts * 0.2, -1.0, 1.0); // -5V..+5V -> -1..+1
    p.momentarySwitch = uiMomentaryDown.load(std::memory_order_acquire);
}

void As3100AudioProcessor::pushUiNoteEvent(int midiNote, bool isNoteOn) noexcept
{
    const uint32_t w = uiMidiWrite.load(std::memory_order_relaxed);
    const uint32_t r = uiMidiRead.load(std::memory_order_acquire);
    if ((w - r) >= static_cast<uint32_t>(kUiMidiQueueSize))
        return;

    const uint32_t packed = (static_cast<uint32_t>(midiNote & 0x7F))
                          | (isNoteOn ? 0x100u : 0x000u);
    uiMidiQueue[w & (kUiMidiQueueSize - 1)] = packed;
    uiMidiWrite.store(w + 1u, std::memory_order_release);
}

void As3100AudioProcessor::drainUiMidiQueue(bool holdOn) noexcept
{
    uint32_t r = uiMidiRead.load(std::memory_order_relaxed);
    const uint32_t w = uiMidiWrite.load(std::memory_order_acquire);
    while (r != w)
    {
        const uint32_t packed = uiMidiQueue[r & (kUiMidiQueueSize - 1)];
        const int note = static_cast<int>(packed & 0x7Fu);
        const bool isOn = (packed & 0x100u) != 0u;
        if (isOn)
            engine.noteOn(note, holdOn);
        else
            engine.noteOff(note);
        ++r;
    }
    uiMidiRead.store(r, std::memory_order_release);
}

bool As3100AudioProcessor::consumeMidiWheelUpdate(float& outVolts) noexcept
{
    if (midiWheelDirty.exchange(false, std::memory_order_acq_rel))
    {
        outVolts = midiWheelVolts.load(std::memory_order_acquire);
        return true;
    }
    return false;
}

void As3100AudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    as3100::SynthParams params;
    readParamsSnapshot(params);

    if (pendingSnap.exchange(false, std::memory_order_acq_rel))
        engine.snapToParams(params);

    // Drain any UI 48-key keyboard clicks
    drainUiMidiQueue(params.emHold);

    const auto& patch = patchMatrix.getAudioState();

    float* ch0 = buffer.getWritePointer(0);
    float* ch1 = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;

    // Sample-accurate MIDI dispatch
    auto midiIt = midiMessages.cbegin();
    const auto midiEnd = midiMessages.cend();

    float blockPeak = 0.0f;

    for (int s = 0; s < numSamples; ++s)
    {
        while (midiIt != midiEnd && (*midiIt).samplePosition <= s)
        {
            const auto msg = (*midiIt).getMessage();
            if (msg.isNoteOn())
            {
                engine.noteOn(msg.getNoteNumber(), params.emHold);
            }
            else if (msg.isNoteOff())
            {
                engine.noteOff(msg.getNoteNumber());
            }
            else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            {
                engine.allNotesOff();
            }
            else if (msg.isSustainPedalOn())
            {
                engine.setSustainPedal(true);
            }
            else if (msg.isSustainPedalOff())
            {
                engine.setSustainPedal(false);
            }
            else if (msg.isController() && msg.getControllerNumber() == 1)
            {
                // MIDI CC#1 Mod Wheel maps directly to PS-3100 Control Wheel (-5V .. +5V)
                const float volts = (static_cast<float>(msg.getControllerValue()) / 127.0f) * 10.0f - 5.0f;
                midiWheelVolts.store(volts, std::memory_order_release);
                midiWheelDirty.store(true, std::memory_order_release);
                params.controlWheel = static_cast<double>(volts * 0.2f);
            }
            ++midiIt;
        }

        // Authentic MONO PS-3100 output written identically to L & R
        const float y = engine.processSample(params, patch);
        ch0[s] = y;
        if (ch1 != nullptr)
            ch1[s] = y;

        const float ay = std::abs(y);
        if (ay > blockPeak)
            blockPeak = ay;
    }

    // Silence any extra output channels beyond stereo
    for (int ch = 2; ch < numChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    // Publish live LED & 48-key UI telemetry
    ledMg1.store(engine.getMg1Led(), std::memory_order_relaxed);
    ledMg2.store(engine.getMg2Led(), std::memory_order_relaxed);
    ledSh.store(engine.getShLed(), std::memory_order_relaxed);
    activeKeyMask.store(engine.getActiveKeyBitmask(params.emHold), std::memory_order_relaxed);

    const float prevPeak = outPeakMeter.load(std::memory_order_relaxed);
    const float decay = std::exp(-static_cast<float>(numSamples) / static_cast<float>(std::max(8000.0, getSampleRate()) * 0.14));
    outPeakMeter.store(std::max(blockPeak, prevPeak * decay), std::memory_order_relaxed);
}

// --- Patchbay Thread-Safe UI Methods ---

as3100::CompiledPatchState As3100AudioProcessor::getPatchStateCopy() const noexcept
{
    return uiPatchShadow;
}

void As3100AudioProcessor::setPatchState(const as3100::CompiledPatchState& nextState) noexcept
{
    uiPatchShadow = nextState;
    uiPatchShadow.compile();
    patchMatrix.publish(uiPatchShadow);
}

bool As3100AudioProcessor::addPatchCable(int srcJack, int dstJack) noexcept
{
    if (srcJack < 0 || srcJack >= as3100::kNumJacks || dstJack < 0 || dstJack >= as3100::kNumJacks || srcJack == dstJack)
        return false;

    const auto ja = static_cast<as3100::JackId>(srcJack);
    const auto jb = static_cast<as3100::JackId>(dstJack);

    // Only allow valid electrical connections: Out <-> In, Out <-> Junction, Junction <-> In
    const bool valid =
        (as3100::isOutputJack(ja) && as3100::isInputJack(jb)) ||
        (as3100::isOutputJack(jb) && as3100::isInputJack(ja)) ||
        (as3100::isOutputJack(ja) && as3100::isJunctionJack(jb)) ||
        (as3100::isOutputJack(jb) && as3100::isJunctionJack(ja)) ||
        (as3100::isJunctionJack(ja) && as3100::isInputJack(jb)) ||
        (as3100::isJunctionJack(jb) && as3100::isInputJack(ja));

    if (!valid)
        return false;

    // Prevent exact duplicate cable
    for (int i = 0; i < uiPatchShadow.numCables; ++i)
    {
        const auto& c = uiPatchShadow.cables[static_cast<size_t>(i)];
        if ((c.srcJack == srcJack && c.dstJack == dstJack) ||
            (c.srcJack == dstJack && c.dstJack == srcJack))
            return false;
    }

    if (uiPatchShadow.numCables >= as3100::kMaxPatchCables)
        return false;

    auto& slot = uiPatchShadow.cables[static_cast<size_t>(uiPatchShadow.numCables++)];
    slot.srcJack = srcJack;
    slot.dstJack = dstJack;
    slot.colorIdx = nextCableColor;
    nextCableColor = (nextCableColor + 1) % 6;

    uiPatchShadow.compile();
    patchMatrix.publish(uiPatchShadow);
    return true;
}

void As3100AudioProcessor::removeCableAtIndex(int cableIdx) noexcept
{
    if (cableIdx < 0 || cableIdx >= uiPatchShadow.numCables)
        return;

    for (int i = cableIdx; i < uiPatchShadow.numCables - 1; ++i)
        uiPatchShadow.cables[static_cast<size_t>(i)] = uiPatchShadow.cables[static_cast<size_t>(i + 1)];
    --uiPatchShadow.numCables;

    uiPatchShadow.compile();
    patchMatrix.publish(uiPatchShadow);
}

void As3100AudioProcessor::removeCablesConnectedToJack(int jackId) noexcept
{
    int writeIdx = 0;
    for (int i = 0; i < uiPatchShadow.numCables; ++i)
    {
        const auto& c = uiPatchShadow.cables[static_cast<size_t>(i)];
        if (c.srcJack != jackId && c.dstJack != jackId)
            uiPatchShadow.cables[static_cast<size_t>(writeIdx++)] = c;
    }
    uiPatchShadow.numCables = writeIdx;
    uiPatchShadow.compile();
    patchMatrix.publish(uiPatchShadow);
}

void As3100AudioProcessor::clearAllCables() noexcept
{
    uiPatchShadow.numCables = 0;
    uiPatchShadow.compile();
    patchMatrix.publish(uiPatchShadow);
}

// --- Presets & State Persistence ---

void As3100AudioProcessor::applySynthParamsToApvts(const as3100::SynthParams& p)
{
    auto setVal = [this](const char* id, float val)
    {
        if (auto* param = apvts.getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(val));
    };

    const auto& tempIds = getTemperamentParamIds();
    for (int i = 0; i < 12; ++i)
        setVal(tempIds[static_cast<size_t>(i)], static_cast<float>(p.temperamentCents[static_cast<size_t>(i)]));

    setVal("sgWaveform", static_cast<float>(p.sgWaveform));
    setVal("sgPwmInt", static_cast<float>(p.sgPwmInt));
    setVal("sgFine", static_cast<float>(p.sgFine));
    setVal("sgCoarse", static_cast<float>(p.sgCoarse));
    setVal("sgScale", static_cast<float>(p.sgScale));
    setVal("sgModOn", p.sgModOn ? 1.0f : 0.0f);
    setVal("sgModReverse", p.sgModReverse ? 1.0f : 0.0f);
    setVal("sgMg1Int", static_cast<float>(p.sgMg1Int));
    setVal("sgExtInt", static_cast<float>(p.sgExtInt));

    setVal("dlpfFc", static_cast<float>(p.dlpfFc));
    setVal("dlpfPeak", static_cast<float>(p.dlpfPeak));
    setVal("dlpfKbdBal", static_cast<float>(p.dlpfKbdBal));
    setVal("dlpfExpand", static_cast<float>(p.dlpfExpand));
    setVal("dlpfModOn", p.dlpfModOn ? 1.0f : 0.0f);
    setVal("dlpfMg1Int", static_cast<float>(p.dlpfMg1Int));
    setVal("dlpfExtInt", static_cast<float>(p.dlpfExtInt));

    setVal("emAttack", static_cast<float>(p.emAttack));
    setVal("emDecay", static_cast<float>(p.emDecay));
    setVal("emSustain", static_cast<float>(p.emSustain));
    setVal("emReleaseMode", static_cast<float>(p.emReleaseMode));
    setVal("emHold", p.emHold ? 1.0f : 0.0f);

    setVal("resoInt", static_cast<float>(p.resoInt));
    setVal("reso1", static_cast<float>(p.reso1));
    setVal("reso2", static_cast<float>(p.reso2));
    setVal("reso3", static_cast<float>(p.reso3));
    setVal("resoByMg2", p.resoByMg2 ? 1.0f : 0.0f);
    setVal("resoExtInt", static_cast<float>(p.resoExtInt));

    setVal("amInt", static_cast<float>(p.amInt));
    setVal("amOn", p.amOn ? 1.0f : 0.0f);
    setVal("ensembleOn", p.ensembleOn ? 1.0f : 0.0f);
    setVal("vca1On", p.vca1On ? 1.0f : 0.0f);
    setVal("vca2On", p.vca2On ? 1.0f : 0.0f);
    setVal("kbdVolBal", static_cast<float>(p.kbdVolBal));
    setVal("finalVol", static_cast<float>(p.finalVol));
    setVal("directVol", static_cast<float>(p.directVol));

    setVal("shClock", static_cast<float>(p.shClock));
    setVal("shSynchro", p.shSynchro ? 1.0f : 0.0f);

    setVal("mg1Waveform", static_cast<float>(p.mg1Waveform));
    setVal("mg1Freq", static_cast<float>(p.mg1Freq));
    setVal("mg2Freq", static_cast<float>(p.mg2Freq));

    setVal("gegOn", p.gegOn ? 1.0f : 0.0f);
    setVal("gegTrigSelect", static_cast<float>(p.gegTrigSelect));
    setVal("gegDelay", static_cast<float>(p.gegDelay));
    setVal("gegAttack", static_cast<float>(p.gegAttack));
    setVal("gegRelease", static_cast<float>(p.gegRelease));
    setVal("gegAuto", p.gegAuto ? 1.0f : 0.0f);
    setVal("gegReverse", p.gegReverse ? 1.0f : 0.0f);

    setVal("vpOn", p.vpOn ? 1.0f : 0.0f);
    setVal("vp1A", static_cast<float>(p.vp1A));
    setVal("vp1B", static_cast<float>(p.vp1B));
    setVal("vp2A", static_cast<float>(p.vp2A));
    setVal("vp2B", static_cast<float>(p.vp2B));

    setVal("mvcaSourceSh", p.mvcaSourceSh ? 1.0f : 0.0f);
    setVal("vp2SourceVp1", p.vp2SourceVp1 ? 1.0f : 0.0f);
    setVal("controlWheel", static_cast<float>(p.controlWheel * 5.0));
}

void As3100AudioProcessor::loadFactoryPreset(int idx)
{
    if (idx < 0 || idx >= static_cast<int>(factoryPresets.size()))
        return;

    currentProgramIdx = idx;
    const auto& preset = factoryPresets[static_cast<size_t>(idx)];
    applySynthParamsToApvts(preset.params);

    as3100::CompiledPatchState st {};
    for (const auto& c : preset.cables)
    {
        if (st.numCables < as3100::kMaxPatchCables)
            st.cables[static_cast<size_t>(st.numCables++)] = c;
    }
    setPatchState(st);
    pendingSnap.store(true, std::memory_order_release);
}

void As3100AudioProcessor::setCurrentProgram(int index)
{
    loadFactoryPreset(index);
}

const juce::String As3100AudioProcessor::getProgramName(int index)
{
    return getFactoryPresetName(index);
}

juce::String As3100AudioProcessor::getFactoryPresetName(int idx) const
{
    if (idx >= 0 && idx < static_cast<int>(factoryPresets.size()))
        return factoryPresets[static_cast<size_t>(idx)].name;
    return {};
}

juce::File As3100AudioProcessor::getUserPresetDirectory() const
{
    auto dir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                   .getChildFile("ASIMORPH")
                   .getChildFile("AS 3100")
                   .getChildFile("Presets");
    dir.createDirectory();
    return dir;
}

void As3100AudioProcessor::appendPatchXml(juce::XmlElement& parent, const as3100::CompiledPatchState& state)
{
    if (auto* existing = parent.getChildByName("PatchCables"))
        parent.removeChildElement(existing, true);

    auto* cablesElem = parent.createNewChildElement("PatchCables");
    for (int i = 0; i < state.numCables; ++i)
    {
        const auto& c = state.cables[static_cast<size_t>(i)];
        auto* e = cablesElem->createNewChildElement("Cable");
        e->setAttribute("src", c.srcJack);
        e->setAttribute("dst", c.dstJack);
        e->setAttribute("color", c.colorIdx);
    }
}

as3100::CompiledPatchState As3100AudioProcessor::parsePatchXml(const juce::XmlElement& parent)
{
    as3100::CompiledPatchState st {};
    if (auto* cablesElem = parent.getChildByName("PatchCables"))
    {
        for (auto* e = cablesElem->getFirstChildElement(); e != nullptr; e = e->getNextElement())
        {
            if (e->hasTagName("Cable") && st.numCables < as3100::kMaxPatchCables)
            {
                auto& c = st.cables[static_cast<size_t>(st.numCables++)];
                c.srcJack = e->getIntAttribute("src", -1);
                c.dstJack = e->getIntAttribute("dst", -1);
                c.colorIdx = e->getIntAttribute("color", 0);
            }
        }
    }
    st.compile();
    return st;
}

bool As3100AudioProcessor::saveUserPresetXml(const juce::File& file)
{
    auto state = apvts.copyState();
    auto xml = state.createXml();
    if (!xml)
        return false;
    appendPatchXml(*xml, uiPatchShadow);
    return xml->writeTo(file);
}

bool As3100AudioProcessor::loadUserPresetXml(const juce::File& file)
{
    auto xml = juce::XmlDocument::parse(file);
    if (!xml || !xml->hasTagName(apvts.state.getType()))
        return false;

    auto loadedPatch = parsePatchXml(*xml);
    if (auto* patchChild = xml->getChildByName("PatchCables"))
        xml->removeChildElement(patchChild, true);

    apvts.replaceState(juce::ValueTree::fromXml(*xml));
    setPatchState(loadedPatch);
    pendingSnap.store(true, std::memory_order_release);
    return true;
}

void As3100AudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    auto xml = state.createXml();
    if (xml)
    {
        appendPatchXml(*xml, uiPatchShadow);
        copyXmlToBinary(*xml, destData);
    }
}

void As3100AudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml && xml->hasTagName(apvts.state.getType()))
    {
        auto loadedPatch = parsePatchXml(*xml);
        if (auto* patchChild = xml->getChildByName("PatchCables"))
            xml->removeChildElement(patchChild, true);

        apvts.replaceState(juce::ValueTree::fromXml(*xml));
        setPatchState(loadedPatch);
        pendingSnap.store(true, std::memory_order_release);
    }
}

juce::AudioProcessorEditor* As3100AudioProcessor::createEditor()
{
    return new As3100AudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new As3100AudioProcessor();
}
