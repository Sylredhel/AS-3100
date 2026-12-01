#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../DSP/PatchMatrix.h"
#include "VintageLookAndFeel.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>

namespace as3100ui
{

struct JackVisual
{
    as3100::JackId id;
    const char* shortLabel;
    const char* voltageSpec;
    const char* guideText;
    juce::Point<float> pos; // Relative to PatchbayOverlay bounds
};

// Interactive 1977 Korg PS-3100 Semi-Modular Patching Panel
// Exact layout from Schematic Page 24 & Manual Page 8:
//   - 29 chrome-nut 1/4" phone jacks (11 CV Outputs, 14 CV Inputs, 4 passive JUNCTION jacks)
//   - Silkscreened normalled signal routing lines
//   - Drag from any jack to any compatible jack (or click-source then click-dest)
//   - Right-click any jack to unplug cables attached to it
//   - Realistic drooping braided vintage patch cords with selectable opacity
class PatchbayOverlay : public juce::Component
{
public:
    PatchbayOverlay()
    {
        setupJackMetadata();
    }

    std::function<as3100::CompiledPatchState()> onGetPatchState;
    std::function<void(int, int)> onAddCable;
    std::function<void(int)> onRemoveJackCables;
    std::function<void(const juce::String&)> onHoverGuide;

    void setCableOpacity(float alpha) noexcept
    {
        cableOpacity = std::clamp(alpha, 0.15f, 1.0f);
        repaint();
    }

    float getCableOpacity() const noexcept { return cableOpacity; }

    void resized() override
    {
        layoutJackPositions();
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();

        // Patch panel silkscreen framing & subtle technical diagram
        g.setColour(Palette::silkMuted.withAlpha(0.28f));
        g.drawHorizontalLine(static_cast<int>(bounds.getHeight() * 0.25f), 8.0f, bounds.getWidth() - 8.0f);

        // Draw authentic normalled internal connection lines (dashed silkscreen)
        drawNormalledLines(g);

        // Section labels
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour(Palette::silkMuted);
        g.drawText("CV INPUTS (BREAKS NORMALLED)", 8, 2, 230, 12, juce::Justification::centredLeft);
        g.drawText("CV OUTPUTS", 8, static_cast<int>(bounds.getHeight() * 0.27f), 120, 12, juce::Justification::centredLeft);
        g.drawText("MOD / PROCESSOR IN", 8, static_cast<int>(bounds.getHeight() * 0.52f), 160, 12, juce::Justification::centredLeft);
        g.drawText("JUNCTION (4-WAY MULT)", 8, static_cast<int>(bounds.getHeight() * 0.77f), 140, 12, juce::Justification::centredLeft);
        g.drawText("TRIG / MANUAL OUT", 195, static_cast<int>(bounds.getHeight() * 0.77f), 160, 12, juce::Justification::centredLeft);

        const auto state = onGetPatchState ? onGetPatchState() : as3100::CompiledPatchState {};

        // Build occupancy count per jack
        std::array<int, as3100::kNumJacks> plugCount {};
        for (int i = 0; i < state.numCables; ++i)
        {
            const auto& c = state.cables[static_cast<size_t>(i)];
            if (c.srcJack >= 0 && c.srcJack < as3100::kNumJacks) ++plugCount[static_cast<size_t>(c.srcJack)];
            if (c.dstJack >= 0 && c.dstJack < as3100::kNumJacks) ++plugCount[static_cast<size_t>(c.dstJack)];
        }

        // Draw all 29 1/4" phone jacks
        for (int i = 0; i < as3100::kNumJacks; ++i)
        {
            const auto& j = jacks[static_cast<size_t>(i)];
            const bool isHovered = (i == hoveredJack);
            const bool isSelected = (i == selectedSourceJack) || (isDragging && i == dragStartJack);
            const bool isCompatibleTarget =
                (selectedSourceJack >= 0 && canConnect(selectedSourceJack, i)) ||
                (isDragging && dragStartJack >= 0 && canConnect(dragStartJack, i));

            drawJackSocket(g, j, plugCount[static_cast<size_t>(i)] > 0,
                           isHovered, isSelected, isCompatibleTarget);
        }

        // Draw plugged-in braided vintage patch cables with catenary sag
        for (int i = 0; i < state.numCables; ++i)
        {
            const auto& c = state.cables[static_cast<size_t>(i)];
            if (c.srcJack >= 0 && c.srcJack < as3100::kNumJacks &&
                c.dstJack >= 0 && c.dstJack < as3100::kNumJacks)
            {
                drawPatchCable(g,
                               jacks[static_cast<size_t>(c.srcJack)].pos,
                               jacks[static_cast<size_t>(c.dstJack)].pos,
                               getCableColour(c.colorIdx),
                               cableOpacity);
            }
        }

        // Draw live drag preview cable
        if (isDragging && dragStartJack >= 0 && dragStartJack < as3100::kNumJacks)
        {
            drawPatchCable(g, jacks[static_cast<size_t>(dragStartJack)].pos,
                           dragMousePos, Palette::ledAmber, 0.90f);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const int hit = findJackAt(e.position);
        if (hit != hoveredJack)
        {
            hoveredJack = hit;
            if (onHoverGuide)
            {
                if (hit >= 0)
                {
                    const auto& j = jacks[static_cast<size_t>(hit)];
                    onHoverGuide(juce::String("PATCH JACK [") + j.shortLabel + " | " + j.voltageSpec
                                 + "]: " + j.guideText + "  (Drag to patch, Right-click to unplug)");
                }
                else
                {
                    onHoverGuide({});
                }
            }
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoveredJack >= 0)
        {
            hoveredJack = -1;
            if (onHoverGuide)
                onHoverGuide({});
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const int hit = findJackAt(e.position);
        if (hit < 0)
        {
            selectedSourceJack = -1;
            repaint();
            return;
        }

        if (e.mods.isRightButtonDown())
        {
            selectedSourceJack = -1;
            if (onRemoveJackCables)
                onRemoveJackCables(hit);
            repaint();
            return;
        }

        // Start potential drag AND support click-source -> click-dest workflow
        dragStartJack = hit;
        dragMousePos = e.position;
        isDragging = false;
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (dragStartJack < 0)
            return;

        if (e.getDistanceFromDragStart() > 6)
            isDragging = true;

        dragMousePos = e.position;
        hoveredJack = findJackAt(e.position);
        repaint();
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (dragStartJack < 0)
            return;

        const int hit = findJackAt(e.position);
        if (isDragging)
        {
            if (hit >= 0 && hit != dragStartJack && canConnect(dragStartJack, hit))
            {
                if (onAddCable)
                    onAddCable(dragStartJack, hit);
            }
            selectedSourceJack = -1;
        }
        else if (hit == dragStartJack)
        {
            // Click-to-patch mode
            if (selectedSourceJack < 0)
            {
                selectedSourceJack = hit;
            }
            else if (selectedSourceJack == hit)
            {
                selectedSourceJack = -1;
            }
            else if (canConnect(selectedSourceJack, hit))
            {
                if (onAddCable)
                    onAddCable(selectedSourceJack, hit);
                selectedSourceJack = -1;
            }
            else
            {
                selectedSourceJack = hit;
            }
        }

        isDragging = false;
        dragStartJack = -1;
        repaint();
    }

private:
    static bool canConnect(int a, int b) noexcept
    {
        if (a < 0 || a >= as3100::kNumJacks || b < 0 || b >= as3100::kNumJacks || a == b)
            return false;
        const auto ja = static_cast<as3100::JackId>(a);
        const auto jb = static_cast<as3100::JackId>(b);
        return (as3100::isOutputJack(ja) && as3100::isInputJack(jb)) ||
               (as3100::isOutputJack(jb) && as3100::isInputJack(ja)) ||
               (as3100::isOutputJack(ja) && as3100::isJunctionJack(jb)) ||
               (as3100::isOutputJack(jb) && as3100::isJunctionJack(ja)) ||
               (as3100::isJunctionJack(ja) && as3100::isInputJack(jb)) ||
               (as3100::isJunctionJack(jb) && as3100::isInputJack(ja));
    }

    static juce::Colour getCableColour(int idx) noexcept
    {
        static const juce::Colour palette[6] = {
            juce::Colour(0xffd46a38), // Vintage Terracotta Orange
            juce::Colour(0xffd6a63a), // Mustard Gold
            juce::Colour(0xff4f9478), // Studio Sage Green
            juce::Colour(0xff5289b5), // Analog Slate Blue
            juce::Colour(0xffc94c4c), // Crimson Red
            juce::Colour(0xffd8cfbc)  // Braided Cream
        };
        return palette[static_cast<size_t>(std::abs(idx) % 6)];
    }

    int findJackAt(juce::Point<float> p) const noexcept
    {
        constexpr float hitRadiusSq = 15.0f * 15.0f;
        int best = -1;
        float bestDistSq = hitRadiusSq;
        for (int i = 0; i < as3100::kNumJacks; ++i)
        {
            const float dSq = jacks[static_cast<size_t>(i)].pos.getDistanceSquaredFrom(p);
            if (dSq < bestDistSq)
            {
                bestDistSq = dSq;
                best = i;
            }
        }
        return best;
    }

    void setupJackMetadata()
    {
        auto set = [&](as3100::JackId id, const char* lbl, const char* spec, const char* guide)
        {
            auto& j = jacks[static_cast<size_t>(id)];
            j.id = id;
            j.shortLabel = lbl;
            j.voltageSpec = spec;
            j.guideText = guide;
        };

        // Outputs (0..10)
        set(as3100::JackId::OutMg1,        "MG1 OUT",  "5Vp-p",   "Modulation Generator 1 raw output (<0.1 Hz to >1 kHz + Noise).");
        set(as3100::JackId::OutSh,         "S/H OUT",  "-5..+5V", "Sample & Hold stepped voltage output.");
        set(as3100::JackId::OutMg2,        "MG2 OUT",  "5Vp-p",   "Modulation Generator 2 triangle output (0.3-10 Hz).");
        set(as3100::JackId::OutGeg1,       "GEG 1",    "+5/0/-5V","GEG Output 1 (polarity switched by GEG reverse switch).");
        set(as3100::JackId::OutGeg2,       "GEG 2",    "0..+5V",  "GEG Output 2 (unipolar positive, normalled to VCA 1).");
        set(as3100::JackId::OutVp1,        "VP1 OUT",  "-5..+5V", "Voltage Processor 1 output (normalled to VCA 2).");
        set(as3100::JackId::OutVp2,        "VP2 OUT",  "-5..+5V", "Voltage Processor 2 output.");
        set(as3100::JackId::OutTrigSingle, "TRIG SIN", "GND ON",  "Single keyboard trigger (GND while any key held).");
        set(as3100::JackId::OutTrigMulti,  "TRIG MUL", "GND ON",  "Multiple keyboard trigger (GND pulse on every new key).");
        set(as3100::JackId::OutWheel,      "WHEEL",    "-5..+5V", "Manual Control Wheel / MIDI CC#1 output (-5V to +5V).");
        set(as3100::JackId::OutMomentary,  "MOMENT",   "GND ON",  "Momentary push-button trigger output (GND when pressed).");

        // Inputs (11..24)
        set(as3100::JackId::InSgFreq,    "SG f",    "-3..+3V", "External VCO pitch mod input (breaks GEG1 normal into SG EXT INT).");
        set(as3100::JackId::InSgPwm,     "PWM",     "-5..+5V", "External PWM CV input (breaks MG2 normal into SG PWM INT).");
        set(as3100::JackId::InDlpfFc,    "DLPF fc", "-5..+5V", "External filter cutoff CV input (breaks GEG1 normal into DLPF EXT INT).");
        set(as3100::JackId::InEmAttack,  "EM ATK",  "-5..+5V", "External Envelope Attack time modulation CV.");
        set(as3100::JackId::InEmRelease, "EM REL",  "GND ON",  "External Release switch input (<0V / GND enables Release mode).");
        set(as3100::JackId::InResoPeak,  "RESO f",  "-5..+5V", "External Resonators 1-3 peak frequency CV (via EXT MOD INT).");
        set(as3100::JackId::InVca1,      "VCA 1",   "0..+5V",  "External VCA 1 control input (breaks GEG 2 normal).");
        set(as3100::JackId::InVca2,      "VCA 2",   "0..+5V",  "External VCA 2 control input (breaks VP 1 normal).");
        set(as3100::JackId::InMvca,      "MVCA",    "0..+5V",  "Modulation VCA control input (scales MG1/S&H; patch GEG2 for delayed vib).");
        set(as3100::JackId::InShIn,      "S/H IN",  "-5..+5V", "Sample & Hold signal input (breaks MG1 normal; patch WHEEL for glissando).");
        set(as3100::JackId::InMg1Freq,   "MG1 f",   "-5..+5V", "Modulation Generator 1 external frequency CV.");
        set(as3100::JackId::InGegTrig,   "TRIG IN", "GND ON",  "External GEG trigger input (GND triggers GEG; overrides KBD TRIG).");
        set(as3100::JackId::InVp1In,     "VP1 IN",  "-5..+5V", "Voltage Processor 1 input (unpatched = manual DC generator).");
        set(as3100::JackId::InVp2In,     "VP2 IN",  "-5..+5V", "Voltage Processor 2 input (breaks VP1 internal link if enabled).");

        // 4-Jack Passive Multiple (JUNCTION)
        set(as3100::JackId::Junction0, "J1", "MULT", "Passive 4-way Junction multiple (ties any 1 output to up to 3 inputs).");
        set(as3100::JackId::Junction1, "J2", "MULT", "Passive 4-way Junction multiple (ties any 1 output to up to 3 inputs).");
        set(as3100::JackId::Junction2, "J3", "MULT", "Passive 4-way Junction multiple (ties any 1 output to up to 3 inputs).");
        set(as3100::JackId::Junction3, "J4", "MULT", "Passive 4-way Junction multiple (ties any 1 output to up to 3 inputs).");
    }

    void layoutJackPositions()
    {
        const float w = static_cast<float>(getWidth());
        const float h = static_cast<float>(getHeight());
        if (w <= 10.0f || h <= 10.0f)
            return;

        // Row 1 (y = 0.14 h): 8 Top Audio-Path CV Inputs
        // f, PWM, fc, ATK, REL, PEAK, VCA1, VCA2
        const float yRow1 = h * 0.145f;
        const as3100::JackId row1[8] = {
            as3100::JackId::InSgFreq,   as3100::JackId::InSgPwm,
            as3100::JackId::InDlpfFc,   as3100::JackId::InEmAttack,
            as3100::JackId::InEmRelease, as3100::JackId::InResoPeak,
            as3100::JackId::InVca1,     as3100::JackId::InVca2
        };
        for (int i = 0; i < 8; ++i)
        {
            const float x = 28.0f + static_cast<float>(i) * ((w - 56.0f) / 7.0f);
            jacks[static_cast<size_t>(row1[i])].pos = { x, yRow1 };
        }

        // Row 2 (y = 0.40 h): 7 Modulator & Processor CV Outputs
        // MG1 OUT, S/H OUT, MG2 OUT, GEG 1, GEG 2, VP1 OUT, VP2 OUT
        const float yRow2 = h * 0.40f;
        const as3100::JackId row2[7] = {
            as3100::JackId::OutMg1,  as3100::JackId::OutSh,
            as3100::JackId::OutMg2,  as3100::JackId::OutGeg1,
            as3100::JackId::OutGeg2, as3100::JackId::OutVp1,
            as3100::JackId::OutVp2
        };
        for (int i = 0; i < 7; ++i)
        {
            const float x = 32.0f + static_cast<float>(i) * ((w - 64.0f) / 6.0f);
            jacks[static_cast<size_t>(row2[i])].pos = { x, yRow2 };
        }

        // Row 3 (y = 0.65 h): 6 Modulator & VP CV Inputs
        // MVCA, S/H IN, MG1 f, TRIG IN, VP1 IN, VP2 IN
        const float yRow3 = h * 0.65f;
        const as3100::JackId row3[6] = {
            as3100::JackId::InMvca,   as3100::JackId::InShIn,
            as3100::JackId::InMg1Freq, as3100::JackId::InGegTrig,
            as3100::JackId::InVp1In,  as3100::JackId::InVp2In
        };
        for (int i = 0; i < 6; ++i)
        {
            const float x = 38.0f + static_cast<float>(i) * ((w - 76.0f) / 5.0f);
            jacks[static_cast<size_t>(row3[i])].pos = { x, yRow3 };
        }

        // Row 4 (y = 0.89 h): 4 JUNCTION jacks (left) + 4 KBD TRIG / MANUAL OUT jacks (right)
        const float yRow4 = h * 0.895f;
        const as3100::JackId junc[4] = {
            as3100::JackId::Junction0, as3100::JackId::Junction1,
            as3100::JackId::Junction2, as3100::JackId::Junction3
        };
        for (int i = 0; i < 4; ++i)
        {
            const float x = 28.0f + static_cast<float>(i) * 40.0f;
            jacks[static_cast<size_t>(junc[i])].pos = { x, yRow4 };
        }

        const as3100::JackId rightOut[4] = {
            as3100::JackId::OutTrigSingle, as3100::JackId::OutTrigMulti,
            as3100::JackId::OutWheel,      as3100::JackId::OutMomentary
        };
        for (int i = 0; i < 4; ++i)
        {
            const float x = w - 180.0f + static_cast<float>(i) * 51.0f;
            jacks[static_cast<size_t>(rightOut[i])].pos = { x, yRow4 };
        }
    }

    void drawNormalledLines(juce::Graphics& g) const
    {
        // Subtle dashed lines tying the 4 passive JUNCTION jacks together
        g.setColour(Palette::silkMuted.withAlpha(0.55f));
        const auto p0 = jacks[static_cast<size_t>(as3100::JackId::Junction0)].pos;
        const auto p3 = jacks[static_cast<size_t>(as3100::JackId::Junction3)].pos;
        g.drawLine(p0.x, p0.y, p3.x, p3.y, 1.4f);

        // Subtle dashed hints for internal normalled connections
        const float dash[2] = { 3.0f, 3.0f };
        auto drawDash = [&](as3100::JackId a, as3100::JackId b)
        {
            juce::Path path;
            path.startNewSubPath(jacks[static_cast<size_t>(a)].pos);
            path.lineTo(jacks[static_cast<size_t>(b)].pos);
            juce::PathStrokeType stroke(0.9f);
            juce::Path dashed;
            stroke.createDashedStroke(dashed, path, dash, 2);
            g.setColour(Palette::silkDim.withAlpha(0.55f));
            g.fillPath(dashed);
        };

        drawDash(as3100::JackId::OutGeg2, as3100::JackId::InVca1);
        drawDash(as3100::JackId::OutVp1, as3100::JackId::InVca2);
        drawDash(as3100::JackId::OutMg1, as3100::JackId::InShIn);
    }

    void drawJackSocket(juce::Graphics& g, const JackVisual& j,
                        bool hasCable, bool isHovered, bool isSelected, bool isCompatible) const
    {
        const float cx = j.pos.x;
        const float cy = j.pos.y;
        const bool isOut = as3100::isOutputJack(j.id);
        const bool isJunc = as3100::isJunctionJack(j.id);

        // Compatibility / selection halo
        if (isSelected || isHovered || isCompatible)
        {
            const juce::Colour ring = isSelected ? Palette::ledAmber
                                                 : (isHovered ? juce::Colours::white
                                                              : juce::Colour(0xff6ac29f));
            g.setColour(ring.withAlpha(isSelected ? 0.90f : 0.55f));
            g.drawEllipse(cx - 12.5f, cy - 12.5f, 25.0f, 25.0f, isSelected ? 2.0f : 1.3f);
        }

        // Hexagonal chrome nut
        juce::Path hex;
        constexpr float nutR = 9.5f;
        for (int k = 0; k < 6; ++k)
        {
            const float a = static_cast<float>(k) * (juce::MathConstants<float>::pi / 3.0f) + 0.5236f;
            const float hx = cx + std::cos(a) * nutR;
            const float hy = cy + std::sin(a) * nutR;
            if (k == 0) hex.startNewSubPath(hx, hy);
            else        hex.lineTo(hx, hy);
        }
        hex.closeSubPath();

        juce::ColourGradient nutGrad(juce::Colour(0xffd0d3d8), cx - nutR, cy - nutR,
                                     juce::Colour(0xff64676e), cx + nutR, cy + nutR, false);
        g.setGradientFill(nutGrad);
        g.fillPath(hex);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.strokePath(hex, juce::PathStrokeType(0.9f));

        // Inner collar (output jacks get subtle cream-outlined ring per vintage convention)
        g.setColour(isOut ? juce::Colour(0xffb59b6d) : (isJunc ? juce::Colour(0xff778899) : juce::Colour(0xff92969d)));
        g.fillEllipse(cx - 6.2f, cy - 6.2f, 12.4f, 12.4f);

        // Dark 1/4" jack hole
        g.setColour(hasCable ? juce::Colour(0xff202226) : juce::Colour(0xff090a0c));
        g.fillEllipse(cx - 4.3f, cy - 4.3f, 8.6f, 8.6f);

        // Crisp silkscreen label above jack
        g.setFont(juce::Font(juce::FontOptions(8.2f, juce::Font::bold)));
        g.setColour(isOut ? Palette::silkscreen : Palette::silkscreen.withAlpha(0.92f));
        g.drawText(j.shortLabel, juce::Rectangle<float>(cx - 26.0f, cy - 23.0f, 52.0f, 12.0f),
                   juce::Justification::centred, false);

        // Voltage spec below jack
        g.setFont(juce::Font(juce::FontOptions(7.2f)));
        g.setColour(Palette::silkMuted);
        g.drawText(j.voltageSpec, juce::Rectangle<float>(cx - 25.0f, cy + 10.5f, 50.0f, 10.0f),
                   juce::Justification::centred, false);
    }

    static void drawPatchCable(juce::Graphics& g, juce::Point<float> p1, juce::Point<float> p2,
                               juce::Colour col, float alpha)
    {
        const float dist = p1.getDistanceFrom(p2);
        const float sag = std::clamp(22.0f + dist * 0.24f, 24.0f, 92.0f);
        const juce::Point<float> ctrl((p1.x + p2.x) * 0.5f, std::max(p1.y, p2.y) + sag);

        juce::Path cable;
        cable.startNewSubPath(p1);
        cable.quadraticTo(ctrl, p2);

        // Drop shadow
        juce::Path shadow = cable;
        shadow.applyTransform(juce::AffineTransform::translation(2.0f, 5.0f));
        g.setColour(juce::Colours::black.withAlpha(0.38f * alpha));
        g.strokePath(shadow, juce::PathStrokeType(4.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Cable dark outline
        g.setColour(col.darker(0.75f).withAlpha(alpha));
        g.strokePath(cable, juce::PathStrokeType(4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Main braided body
        g.setColour(col.withAlpha(alpha));
        g.strokePath(cable, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Subtle highlight sheen
        g.setColour(col.brighter(0.45f).withAlpha(0.45f * alpha));
        g.strokePath(cable, juce::PathStrokeType(1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Plug heads at both ends
        for (const auto& pt : { p1, p2 })
        {
            g.setColour(juce::Colour(0xff141518).withAlpha(alpha));
            g.fillEllipse(pt.x - 5.5f, pt.y - 5.5f, 11.0f, 11.0f);
            g.setColour(col.withAlpha(alpha));
            g.fillEllipse(pt.x - 3.6f, pt.y - 3.6f, 7.2f, 7.2f);
            g.setColour(juce::Colours::white.withAlpha(0.35f * alpha));
            g.fillEllipse(pt.x - 1.8f, pt.y - 2.2f, 2.2f, 2.2f);
        }
    }

    std::array<JackVisual, as3100::kNumJacks> jacks {};
    float cableOpacity = 0.88f;
    int hoveredJack = -1;
    int selectedSourceJack = -1;
    int dragStartJack = -1;
    bool isDragging = false;
    juce::Point<float> dragMousePos {};
};

} // namespace as3100ui
