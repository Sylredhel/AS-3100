#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../DSP/As3100Engine.h"
#include "VintageLookAndFeel.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

namespace as3100ui
{

// Authentic 1977 PS-3100 Manual Controller Pod (Manual Page 33 Fig. 29):
//   - Vertical fluted Control Wheel (-5V toward user .. +5V toward panel)
//   - Red-capped Momentary Switch push-button (pulls MOMENTARY OUT to GND)
class ManualControllerPod : public juce::Component
{
public:
    explicit ManualControllerPod(juce::RangedAudioParameter& wheelParam)
        : wheelAttachment(wheelParam, [this](float v) { wheelVolts = std::clamp(v, -5.0f, 5.0f); repaint(); }, nullptr)
    {
        wheelAttachment.sendInitialUpdate();
    }

    std::function<void(bool)> onMomentaryChanged;
    std::function<void(const juce::String&)> onHoverGuide;

    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced(2.0f);

        // Dark recessed wooden/metal pod
        g.setColour(juce::Colour(0xff141518));
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(Palette::silkDim);
        g.drawRoundedRectangle(r, 4.0f, 1.0f);

        // --- Left: Control Wheel (-5V .. +5V) ---
        wheelRect = juce::Rectangle<float>(r.getX() + 14.0f, r.getY() + 16.0f, 36.0f, r.getHeight() - 32.0f);
        g.setFont(juce::Font(juce::FontOptions(8.0f, juce::Font::bold)));
        g.setColour(Palette::silkscreen);
        g.drawText("CONTROL WHEEL", juce::Rectangle<float>(r.getX() + 2.0f, r.getY() + 2.0f, 68.0f, 12.0f),
                   juce::Justification::centred, false);

        // Wheel recessed slot
        g.setColour(juce::Colour(0xff07080a));
        g.fillRoundedRectangle(wheelRect, 4.0f);
        g.setColour(Palette::silkMuted.withAlpha(0.55f));
        g.drawRoundedRectangle(wheelRect, 4.0f, 1.0f);

        // Brushed wheel drum inside slot
        const auto drum = wheelRect.reduced(4.0f, 3.0f);
        juce::ColourGradient drumGrad(juce::Colour(0xff23252a), drum.getX(), drum.getY(),
                                      juce::Colour(0xff23252a), drum.getX(), drum.getBottom(), false);
        drumGrad.addColour(0.5, juce::Colour(0xff52565f));
        g.setGradientFill(drumGrad);
        g.fillRoundedRectangle(drum, 3.0f);

        // Fluted horizontal ribs on drum
        const float norm = (wheelVolts + 5.0f) * 0.1f; // 0 (bottom -5V) .. 1 (top +5V)
        const float indY = drum.getBottom() - 6.0f - norm * (drum.getHeight() - 12.0f);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        for (float ry = drum.getY() + 4.0f; ry < drum.getBottom() - 3.0f; ry += 4.5f)
            g.drawHorizontalLine(static_cast<int>(ry), drum.getX() + 1.5f, drum.getRight() - 1.5f);

        // Bright ivory notch indicator on wheel
        g.setColour(Palette::pointerIvory);
        g.fillRoundedRectangle(drum.getX() + 2.0f, indY - 2.5f, drum.getWidth() - 4.0f, 5.0f, 1.5f);

        // Voltage readout below wheel
        g.setFont(juce::Font(juce::FontOptions(8.2f)));
        g.setColour(Palette::ledAmber);
        g.drawText(juce::String(wheelVolts >= 0.0f ? "+" : "") + juce::String(wheelVolts, 1) + "V",
                   juce::Rectangle<float>(wheelRect.getX() - 6.0f, wheelRect.getBottom() + 1.0f, wheelRect.getWidth() + 12.0f, 13.0f),
                   juce::Justification::centred, false);

        // --- Right: Momentary Switch Push-Button ---
        const float bx = r.getRight() - 34.0f;
        const float by = r.getCentreY() + 4.0f;
        momentCentre = { bx, by };

        g.setFont(juce::Font(juce::FontOptions(8.0f, juce::Font::bold)));
        g.setColour(Palette::silkscreen);
        g.drawText("MOMENTARY", juce::Rectangle<float>(bx - 28.0f, r.getY() + 14.0f, 56.0f, 12.0f),
                   juce::Justification::centred, false);
        g.setFont(juce::Font(juce::FontOptions(7.4f)));
        g.setColour(Palette::silkMuted);
        g.drawText("SWITCH", juce::Rectangle<float>(bx - 26.0f, r.getY() + 24.0f, 52.0f, 10.0f),
                   juce::Justification::centred, false);

        // Chrome collar
        g.setColour(juce::Colour(0xff9da1a8));
        g.fillEllipse(bx - 16.0f, by - 16.0f, 32.0f, 32.0f);
        g.setColour(juce::Colour(0xff1b1d21));
        g.fillEllipse(bx - 13.5f, by - 13.5f, 27.0f, 27.0f);

        // Red-capped tactile push button
        const float capR = momentaryPressed ? 10.2f : 11.4f;
        const juce::Colour capCol = momentaryPressed ? Palette::ledRed.brighter(0.25f) : Palette::ledRed.darker(0.15f);
        g.setColour(capCol);
        g.fillEllipse(bx - capR, by - capR, capR * 2.0f, capR * 2.0f);
        g.setColour(juce::Colours::white.withAlpha(momentaryPressed ? 0.35f : 0.20f));
        g.drawEllipse(bx - capR + 1.0f, by - capR + 1.0f, (capR - 1.0f) * 2.0f, (capR - 1.0f) * 2.0f, 1.0f);

        g.setFont(juce::Font(juce::FontOptions(7.5f)));
        g.setColour(momentaryPressed ? Palette::ledAmber : Palette::silkMuted);
        g.drawText(momentaryPressed ? "GND ON" : "TRIG",
                   juce::Rectangle<float>(bx - 24.0f, by + 18.0f, 48.0f, 12.0f),
                   juce::Justification::centred, false);
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        if (!onHoverGuide) return;
        if (wheelRect.expanded(6.0f).contains(e.position))
            onHoverGuide("CONTROL WHEEL (-5V to +5V, synced with MIDI CC#1): Unpatched by default. Patch WHEEL OUT to any CV input or VP.");
        else if (e.position.getDistanceFrom(momentCentre) <= 18.0f)
            onHoverGuide("MOMENTARY SWITCH (GND Trigger): Press & hold to fire a manual trigger via MOMENT OUT (e.g. to GEG TRIG IN or EM REL).");
        else
            onHoverGuide({});
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (onHoverGuide) onHoverGuide({});
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.position.getDistanceFrom(momentCentre) <= 18.0f)
        {
            momentaryPressed = true;
            if (onMomentaryChanged) onMomentaryChanged(true);
            repaint();
            return;
        }

        if (wheelRect.expanded(6.0f).contains(e.position))
        {
            draggingWheel = true;
            wheelAttachment.beginGesture();
            updateWheelFromY(e.position.y);
        }
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (wheelRect.expanded(6.0f).contains(e.position))
        {
            wheelVolts = 0.0f;
            wheelAttachment.setValueAsCompleteGesture(0.0f);
            repaint();
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (draggingWheel)
            updateWheelFromY(e.position.y);
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (draggingWheel)
        {
            draggingWheel = false;
            wheelAttachment.endGesture();
        }
        if (momentaryPressed)
        {
            momentaryPressed = false;
            if (onMomentaryChanged) onMomentaryChanged(false);
            repaint();
        }
    }

private:
    void updateWheelFromY(float y)
    {
        const float top = wheelRect.getY() + 6.0f;
        const float bot = wheelRect.getBottom() - 6.0f;
        const float norm = std::clamp((bot - y) / std::max(1.0f, bot - top), 0.0f, 1.0f);
        wheelVolts = norm * 10.0f - 5.0f;
        wheelAttachment.setValueAsPartOfGesture(wheelVolts);
        repaint();
    }

    juce::ParameterAttachment wheelAttachment;
    float wheelVolts = 0.0f;
    bool draggingWheel = false;
    bool momentaryPressed = false;
    juce::Rectangle<float> wheelRect;
    juce::Point<float> momentCentre;
};

// Authentic 48-Key Playable Piano Keyboard (F1 MIDI 29 .. E5 MIDI 76 -- 4 Octaves)
class Authentic48KeyKeyboard : public juce::Component
{
public:
    std::function<void(int midiNote, bool isNoteOn)> onNoteEvent;
    std::function<void(const juce::String&)> onHoverGuide;

    void setActiveKeyMask(uint64_t mask) noexcept
    {
        if (mask != activeMask)
        {
            activeMask = mask;
            repaint();
        }
    }

    void resized() override
    {
        buildKeyRects();
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff0d0e10));
        g.fillRoundedRectangle(bounds, 3.0f);

        // Red felt keybed strip along top edge (authentic 1970s Korg detail)
        g.setColour(juce::Colour(0xff6b1d1b));
        g.fillRect(bounds.getX() + 2.0f, bounds.getY() + 1.0f, bounds.getWidth() - 4.0f, 4.5f);

        // Draw 28 white keys first
        for (int k = 0; k < as3100::kNumKeys; ++k)
        {
            if (isBlackKey(as3100::kLowestMidiNote + k))
                continue;

            const auto& r = keyRects[static_cast<size_t>(k)];
            const bool active = ((activeMask & (1ull << k)) != 0ull) || (k == mouseHeldKey);

            juce::ColourGradient kg(active ? juce::Colour(0xffdfd3b4) : Palette::ivoryKey,
                                    r.getX(), r.getY(),
                                    active ? juce::Colour(0xffc9b88e) : juce::Colour(0xffe1d7bf),
                                    r.getX(), r.getBottom(), false);
            g.setGradientFill(kg);
            g.fillRoundedRectangle(r.reduced(0.6f, 0.0f), 2.0f);

            g.setColour(juce::Colour(0xff302e2a));
            g.drawRoundedRectangle(r.reduced(0.6f, 0.0f), 2.0f, 0.9f);

            // Octave C markers (C2, C3, C4, C5)
            const int midi = as3100::kLowestMidiNote + k;
            if ((midi % 12) == 0)
            {
                const int oct = (midi / 12) - 1;
                g.setFont(juce::Font(juce::FontOptions(8.5f, juce::Font::bold)));
                g.setColour(juce::Colour(0xff6d675c));
                g.drawText("C" + juce::String(oct),
                           juce::Rectangle<float>(r.getX(), r.getBottom() - 16.0f, r.getWidth(), 13.0f),
                           juce::Justification::centred, false);
            }

            if (active)
            {
                g.setColour(Palette::ledAmber);
                g.fillEllipse(r.getCentreX() - 3.0f, r.getBottom() - 24.0f, 6.0f, 6.0f);
            }
        }

        // Draw 20 ebony black keys on top
        for (int k = 0; k < as3100::kNumKeys; ++k)
        {
            if (!isBlackKey(as3100::kLowestMidiNote + k))
                continue;

            const auto& r = keyRects[static_cast<size_t>(k)];
            const bool active = ((activeMask & (1ull << k)) != 0ull) || (k == mouseHeldKey);

            juce::ColourGradient bg(active ? juce::Colour(0xff3d3b38) : juce::Colour(0xff2c2d31),
                                    r.getX(), r.getY(),
                                    active ? juce::Colour(0xff252422) : Palette::ebonyKey,
                                    r.getX(), r.getBottom(), false);
            g.setGradientFill(bg);
            g.fillRoundedRectangle(r, 2.0f);

            g.setColour(juce::Colours::black);
            g.drawRoundedRectangle(r, 2.0f, 0.9f);

            g.setColour(juce::Colours::white.withAlpha(0.10f));
            g.fillRect(r.getX() + 2.5f, r.getY() + 2.0f, r.getWidth() - 5.0f, r.getHeight() - 12.0f);

            if (active)
            {
                g.setColour(Palette::ledAmber);
                g.fillEllipse(r.getCentreX() - 2.6f, r.getBottom() - 11.0f, 5.2f, 5.2f);
            }
        }
    }

    void mouseEnter(const juce::MouseEvent&) override
    {
        if (onHoverGuide)
            onHoverGuide("48-KEY POLYPHONIC KEYBOARD (F1 to E5): Every single key has its own discrete KORG35 VCF, RC EG, and VCA.");
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (onHoverGuide)
            onHoverGuide({});
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const int k = findKeyAt(e.position);
        if (k >= 0)
        {
            mouseHeldKey = k;
            if (onNoteEvent)
                onNoteEvent(as3100::kLowestMidiNote + k, true);
            repaint();
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        const int k = findKeyAt(e.position);
        if (k != mouseHeldKey)
        {
            if (mouseHeldKey >= 0 && onNoteEvent)
                onNoteEvent(as3100::kLowestMidiNote + mouseHeldKey, false);
            mouseHeldKey = k;
            if (mouseHeldKey >= 0 && onNoteEvent)
                onNoteEvent(as3100::kLowestMidiNote + mouseHeldKey, true);
            repaint();
        }
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (mouseHeldKey >= 0)
        {
            if (onNoteEvent)
                onNoteEvent(as3100::kLowestMidiNote + mouseHeldKey, false);
            mouseHeldKey = -1;
            repaint();
        }
    }

private:
    static bool isBlackKey(int midiNote) noexcept
    {
        const int pc = midiNote % 12;
        return (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
    }

    void buildKeyRects()
    {
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f, 0.0f);
        const float topY = bounds.getY() + 5.0f;
        const float whiteH = bounds.getHeight() - 7.0f;
        const float blackH = whiteH * 0.62f;

        // 48 keys (F1..E5) contain exactly 28 white keys
        const float whiteW = bounds.getWidth() / 28.0f;
        const float blackW = whiteW * 0.62f;

        int whiteIdx = 0;
        for (int k = 0; k < as3100::kNumKeys; ++k)
        {
            const int midi = as3100::kLowestMidiNote + k;
            if (!isBlackKey(midi))
            {
                keyRects[static_cast<size_t>(k)] = {
                    bounds.getX() + static_cast<float>(whiteIdx) * whiteW,
                    topY, whiteW, whiteH
                };
                ++whiteIdx;
            }
        }

        // Place black keys centered on boundary between surrounding white keys
        whiteIdx = 0;
        for (int k = 0; k < as3100::kNumKeys; ++k)
        {
            const int midi = as3100::kLowestMidiNote + k;
            if (!isBlackKey(midi))
            {
                ++whiteIdx;
            }
            else
            {
                const float borderX = bounds.getX() + static_cast<float>(whiteIdx) * whiteW;
                keyRects[static_cast<size_t>(k)] = {
                    borderX - blackW * 0.5f, topY, blackW, blackH
                };
            }
        }
    }

    int findKeyAt(juce::Point<float> p) const noexcept
    {
        // Check black keys first (they sit on top of white keys)
        for (int k = 0; k < as3100::kNumKeys; ++k)
        {
            if (isBlackKey(as3100::kLowestMidiNote + k) && keyRects[static_cast<size_t>(k)].contains(p))
                return k;
        }
        for (int k = 0; k < as3100::kNumKeys; ++k)
        {
            if (!isBlackKey(as3100::kLowestMidiNote + k) && keyRects[static_cast<size_t>(k)].contains(p))
                return k;
        }
        return -1;
    }

    std::array<juce::Rectangle<float>, as3100::kNumKeys> keyRects {};
    uint64_t activeMask = 0ull;
    int mouseHeldKey = -1;
};

} // namespace as3100ui
