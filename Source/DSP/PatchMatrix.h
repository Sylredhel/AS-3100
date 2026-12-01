#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace as3100
{

// Complete 1977 Korg PS-3100 Patching Panel (Schematic Page 24 & Manual Pages 7, 44-45)
// Every real output jack, input jack, and the 4-jack passive JUNCTION multiple.

enum class JackId : int
{
    // --- CV Outputs (0..10) ---
    OutMg1 = 0,
    OutSh,
    OutMg2,
    OutGeg1,       // +5V/0V or 0V/-5V (polarity switched)
    OutGeg2,       // 0..+5V (normalled to VCA 1)
    OutVp1,        // -5V..+5V (normalled to VCA 2)
    OutVp2,        // -5V..+5V
    OutTrigSingle, // +5V while any key held
    OutTrigMulti,  // +5V trigger pulse on every new key press
    OutWheel,      // Control Wheel (-5V..+5V)
    OutMomentary,  // Momentary Switch (GND = -1 when pressed, +5V = +1 idle)

    // --- CV Inputs (11..24) ---
    InSgFreq,      // SG FREQ (-3V..+3V), breaks GEG1 normal
    InSgPwm,       // SG PWM (-5V..+5V), breaks MG2 normal
    InDlpfFc,      // DLPF fc (-5V..+5V), breaks GEG1 normal
    InEmAttack,    // EM ATTACK (-5V..+5V)
    InEmRelease,   // EM RELEASE (GND ON -> forces Release when < 0V)
    InResoPeak,    // RESO PEAK FREQ (-5V..+5V)
    InVca1,        // VCA 1 (0..+5V), breaks GEG2 normal
    InVca2,        // VCA 2 (0..+5V), breaks VP1 normal
    InMvca,        // MVCA (0..+5V), unpatched = full open
    InShIn,        // S/H IN (-5V..+5V), breaks MG1 normal
    InMg1Freq,     // MG1 f (-5V..+5V)
    InGegTrig,     // GEG TRIG IN (GND ON), breaks KBD TRIG normal
    InVp1In,       // VP1 IN (-5V..+5V)
    InVp2In,       // VP2 IN (-5V..+5V)

    // --- 4-Jack Passive Multiple (JUNCTION, 25..28) ---
    Junction0,
    Junction1,
    Junction2,
    Junction3,

    Count
};

constexpr int kNumOutputs = 11;
constexpr int kFirstInput = static_cast<int>(JackId::InSgFreq);
constexpr int kNumInputs = 14;
constexpr int kFirstJunction = static_cast<int>(JackId::Junction0);
constexpr int kNumJunctions = 4;
constexpr int kNumJacks = static_cast<int>(JackId::Count);
constexpr int kMaxPatchCables = 24;

inline bool isOutputJack(JackId id) noexcept
{
    const int i = static_cast<int>(id);
    return i >= 0 && i < kNumOutputs;
}

inline bool isInputJack(JackId id) noexcept
{
    const int i = static_cast<int>(id);
    return i >= kFirstInput && i < kFirstInput + kNumInputs;
}

inline bool isJunctionJack(JackId id) noexcept
{
    const int i = static_cast<int>(id);
    return i >= kFirstJunction && i < kFirstJunction + kNumJunctions;
}

inline int inputIndex(JackId id) noexcept
{
    return static_cast<int>(id) - kFirstInput;
}

inline int outputIndex(JackId id) noexcept
{
    return static_cast<int>(id);
}

struct PatchCable
{
    int srcJack = -1;   // JackId
    int dstJack = -1;   // JackId
    int colorIdx = 0;   // 0..5 vintage braided cable colors
};

// Pre-compiled routing snapshot consumed lock-free on the audio thread.
// For each input jack: stores bitmask of direct source outputs + whether fed by junction.
struct CompiledPatchState
{
    int numCables = 0;
    std::array<PatchCable, kMaxPatchCables> cables {};

    // Per-input resolved routing:
    // directOutMask[inIdx]: bitmask of Output jacks (0..10) driving this input
    // fromJunction[inIdx]: true if connected to any JUNCTION jack
    // isPatched[inIdx]: true if ANY cable plugs into this input jack (breaks normalled line!)
    std::array<uint32_t, kNumInputs> directOutMask {};
    std::array<bool, kNumInputs> fromJunction {};
    std::array<bool, kNumInputs> isPatched {};

    // Bitmask of Output jacks driving the passive JUNCTION bus
    uint32_t junctionOutMask = 0u;
    bool junctionHasSource = false;

    void compile() noexcept
    {
        directOutMask.fill(0u);
        fromJunction.fill(false);
        isPatched.fill(false);
        junctionOutMask = 0u;
        junctionHasSource = false;

        for (int c = 0; c < numCables; ++c)
        {
            const int a = cables[static_cast<size_t>(c)].srcJack;
            const int b = cables[static_cast<size_t>(c)].dstJack;
            if (a < 0 || a >= kNumJacks || b < 0 || b >= kNumJacks || a == b)
                continue;

            const auto ja = static_cast<JackId>(a);
            const auto jb = static_cast<JackId>(b);

            // Normalize direction regardless of which end the user dragged from
            if (isOutputJack(ja) && isInputJack(jb))
            {
                const int ii = inputIndex(jb);
                directOutMask[static_cast<size_t>(ii)] |= (1u << outputIndex(ja));
                isPatched[static_cast<size_t>(ii)] = true;
            }
            else if (isOutputJack(jb) && isInputJack(ja))
            {
                const int ii = inputIndex(ja);
                directOutMask[static_cast<size_t>(ii)] |= (1u << outputIndex(jb));
                isPatched[static_cast<size_t>(ii)] = true;
            }
            else if (isOutputJack(ja) && isJunctionJack(jb))
            {
                junctionOutMask |= (1u << outputIndex(ja));
                junctionHasSource = true;
            }
            else if (isOutputJack(jb) && isJunctionJack(ja))
            {
                junctionOutMask |= (1u << outputIndex(jb));
                junctionHasSource = true;
            }
            else if (isJunctionJack(ja) && isInputJack(jb))
            {
                const int ii = inputIndex(jb);
                fromJunction[static_cast<size_t>(ii)] = true;
                isPatched[static_cast<size_t>(ii)] = true;
            }
            else if (isJunctionJack(jb) && isInputJack(ja))
            {
                const int ii = inputIndex(ja);
                fromJunction[static_cast<size_t>(ii)] = true;
                isPatched[static_cast<size_t>(ii)] = true;
            }
        }
    }

    // Evaluate resolved CV voltage (in normalized [-1..+1]) for an input jack.
    // Returns normalledVal if the jack is unpatched.
    inline double resolveInput(JackId inJack,
                               const std::array<double, kNumOutputs>& outs,
                               double junctionBusVal,
                               double normalledVal) const noexcept
    {
        const int ii = inputIndex(inJack);
        if (!isPatched[static_cast<size_t>(ii)])
            return normalledVal;

        double sum = 0.0;
        const uint32_t mask = directOutMask[static_cast<size_t>(ii)];
        if (mask != 0u)
        {
            for (int o = 0; o < kNumOutputs; ++o)
            {
                if ((mask & (1u << o)) != 0u)
                    sum += outs[static_cast<size_t>(o)];
            }
        }
        if (fromJunction[static_cast<size_t>(ii)] && junctionHasSource)
            sum += junctionBusVal;

        return std::clamp(sum, -1.0, 1.0);
    }

    inline double computeJunctionBus(const std::array<double, kNumOutputs>& outs) const noexcept
    {
        if (!junctionHasSource)
            return 0.0;
        double sum = 0.0;
        for (int o = 0; o < kNumOutputs; ++o)
        {
            if ((junctionOutMask & (1u << o)) != 0u)
                sum += outs[static_cast<size_t>(o)];
        }
        return std::clamp(sum, -1.0, 1.0);
    }
};

// Lock-free 4-slot ring patchbay mailbox (UI thread writes, Audio thread reads).
class LockFreePatchMatrix
{
public:
    LockFreePatchMatrix() noexcept
    {
        for (auto& b : buffers)
            b.compile();
        activeIndex.store(0, std::memory_order_relaxed);
    }

    // UI/Message thread ONLY: publish a new cable list atomically
    void publish(const CompiledPatchState& nextState) noexcept
    {
        const int cur = activeIndex.load(std::memory_order_relaxed);
        const int next = (cur + 1) & 3;
        buffers[static_cast<size_t>(next)] = nextState;
        buffers[static_cast<size_t>(next)].compile();
        activeIndex.store(next, std::memory_order_release);
        version.fetch_add(1u, std::memory_order_release);
    }

    // Audio thread: zero-lock read of current active routing table
    const CompiledPatchState& getAudioState() const noexcept
    {
        return buffers[static_cast<size_t>(activeIndex.load(std::memory_order_acquire))];
    }

    uint32_t getVersion() const noexcept
    {
        return version.load(std::memory_order_acquire);
    }

private:
    std::array<CompiledPatchState, 4> buffers {};
    std::atomic<int> activeIndex { 0 };
    std::atomic<uint32_t> version { 0u };
};

} // namespace as3100
