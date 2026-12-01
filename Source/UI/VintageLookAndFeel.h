#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>

namespace as3100ui
{

// Authentic 1977 Korg PS-3100 Hardware Palette
namespace Palette
{
    inline const juce::Colour panelBgTop    { 0xff222428 };
    inline const juce::Colour panelBgBot    { 0xff17191d };
    inline const juce::Colour headerBar     { 0xff121316 };
    inline const juce::Colour silkscreen    { 0xffe4e0d3 };
    inline const juce::Colour silkMuted     { 0xff9f9a8e };
    inline const juce::Colour silkDim       { 0xff5a574f };
    inline const juce::Colour dividerLine   { 0xffcfcabd };
    inline const juce::Colour knobBlack     { 0xff161719 };
    inline const juce::Colour knobHighlight { 0xff3b3e44 };
    inline const juce::Colour silverSkirt   { 0xffb9bcc2 };
    inline const juce::Colour pointerIvory  { 0xfff5f1e4 };
    inline const juce::Colour ledAmber      { 0xffff9e2c };
    inline const juce::Colour ledRed        { 0xffe83a2e };
    inline const juce::Colour woodLight     { 0xff5c3a21 };
    inline const juce::Colour woodDark      { 0xff2f1b0d };
    inline const juce::Colour woodGrain     { 0xff3d2412 };
    inline const juce::Colour ivoryKey      { 0xfff3ecd9 };
    inline const juce::Colour ebonyKey      { 0xff1b1b1e };
}

inline void drawWalnutWoodCheek(juce::Graphics& g, juce::Rectangle<float> bounds, bool isLeft)
{
    juce::ColourGradient baseGrad(Palette::woodLight, bounds.getX(), bounds.getY(),
                                  Palette::woodDark, bounds.getRight(), bounds.getY(), false);
    if (!isLeft)
    {
        baseGrad = juce::ColourGradient(Palette::woodDark, bounds.getX(), bounds.getY(),
                                        Palette::woodLight, bounds.getRight(), bounds.getY(), false);
    }
    g.setGradientFill(baseGrad);
    g.fillRect(bounds);

    // Subtle organic vertical walnut grain lines
    g.setColour(Palette::woodGrain.withAlpha(0.45f));
    for (float x = bounds.getX() + 2.5f; x < bounds.getRight() - 1.5f; x += 3.2f)
    {
        juce::Path grain;
        grain.startNewSubPath(x, bounds.getY());
        const float wob = std::sin(x * 0.7f) * 1.4f;
        grain.cubicTo(x + wob, bounds.getY() + bounds.getHeight() * 0.33f,
                      x - wob, bounds.getY() + bounds.getHeight() * 0.66f,
                      x + wob * 0.5f, bounds.getBottom());
        g.strokePath(grain, juce::PathStrokeType(0.9f));
    }

    // Inner bevel shadow against anodized aluminum front panel
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    if (isLeft)
        g.drawVerticalLine(static_cast<int>(bounds.getRight()) - 1, bounds.getY(), bounds.getBottom());
    else
        g.drawVerticalLine(static_cast<int>(bounds.getX()), bounds.getY(), bounds.getBottom());

    g.setColour(juce::Colours::white.withAlpha(0.10f));
    if (isLeft)
        g.drawVerticalLine(static_cast<int>(bounds.getX()) + 1, bounds.getY(), bounds.getBottom());
    else
        g.drawVerticalLine(static_cast<int>(bounds.getRight()) - 2, bounds.getY(), bounds.getBottom());
}

inline void drawLed(juce::Graphics& g, juce::Point<float> centre, float radius,
                    juce::Colour col, float brightness)
{
    const float b = std::clamp(brightness, 0.0f, 1.0f);
    // Chrome bezel ring
    g.setColour(juce::Colour(0xff6b6e75));
    g.fillEllipse(centre.x - radius - 1.5f, centre.y - radius - 1.5f,
                  (radius + 1.5f) * 2.0f, (radius + 1.5f) * 2.0f);
    g.setColour(juce::Colour(0xff231814));
    g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

    if (b > 0.02f)
    {
        // Soft radial halo
        juce::ColourGradient glow(col.withAlpha(0.55f * b), centre.x, centre.y,
                                  col.withAlpha(0.0f), centre.x + radius * 3.0f, centre.y, true);
        g.setGradientFill(glow);
        g.fillEllipse(centre.x - radius * 3.0f, centre.y - radius * 3.0f,
                      radius * 6.0f, radius * 6.0f);

        // Bright LED core
        g.setColour(col.interpolatedWith(juce::Colours::white, 0.35f * b).withAlpha(0.25f + 0.75f * b));
        g.fillEllipse(centre.x - radius * 0.85f, centre.y - radius * 0.85f,
                      radius * 1.7f, radius * 1.7f);
    }
    else
    {
        g.setColour(col.darker(2.2f).withAlpha(0.75f));
        g.fillEllipse(centre.x - radius * 0.8f, centre.y - radius * 0.8f,
                      radius * 1.6f, radius * 1.6f);
    }

    // Glass specular glint
    g.setColour(juce::Colours::white.withAlpha(0.45f));
    g.fillEllipse(centre.x - radius * 0.45f, centre.y - radius * 0.55f,
                  radius * 0.45f, radius * 0.35f);
}

// Authentic 1977 Korg PS-3100 LookAndFeel
class VintagePs3100LookAndFeel : public juce::LookAndFeel_V4
{
public:
    VintagePs3100LookAndFeel()
    {
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff181a1f));
        setColour(juce::ComboBox::textColourId, Palette::silkscreen);
        setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff4c4e52));
        setColour(juce::ComboBox::arrowColourId, Palette::silkscreen);
        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff1c1e23));
        setColour(juce::PopupMenu::textColourId, Palette::silkscreen);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff383b42));
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour(juce::TextButton::buttonColourId, juce::Colour(0xff26292f));
        setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff464a52));
        setColour(juce::TextButton::textColourOffId, Palette::silkscreen);
        setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
        const float minDim = static_cast<float>(std::min(width, height));

        const bool isMini = (minDim <= 30.0f) || slider.getProperties().contains("miniKnob");
        const bool isBipolar = slider.getProperties().contains("bipolar");
        const int numSteps = static_cast<int>(slider.getProperties().getWithDefault("numSteps", 0));

        const float outerR = minDim * (isMini ? 0.44f : 0.40f);
        const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        // Draw crisp silkscreen tick marks around knob
        if (numSteps > 1)
        {
            g.setColour(Palette::silkscreen.withAlpha(0.85f));
            for (int i = 0; i < numSteps; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(numSteps - 1);
                const float a = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle) - juce::MathConstants<float>::halfPi;
                const float r0 = outerR + 1.5f;
                const float r1 = outerR + 4.8f;
                g.drawLine(cx + std::cos(a) * r0, cy + std::sin(a) * r0,
                           cx + std::cos(a) * r1, cy + std::sin(a) * r1, 1.3f);
            }
        }
        else if (!isMini)
        {
            const int ticks = 11;
            for (int i = 0; i < ticks; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(ticks - 1);
                const float a = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle) - juce::MathConstants<float>::halfPi;
                const bool major = (i == 0 || i == 5 || i == 10);
                g.setColour(major ? Palette::silkscreen.withAlpha(0.85f) : Palette::silkMuted.withAlpha(0.55f));
                const float r0 = outerR + 1.5f;
                const float r1 = outerR + (major ? 4.4f : 2.8f);
                g.drawLine(cx + std::cos(a) * r0, cy + std::sin(a) * r0,
                           cx + std::cos(a) * r1, cy + std::sin(a) * r1, major ? 1.2f : 0.85f);
            }
        }
        else
        {
            // Mini temperament knob: crisp 12 o'clock zero mark + endpoints
            for (float t : { 0.0f, 0.5f, 1.0f })
            {
                const float a = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle) - juce::MathConstants<float>::halfPi;
                g.setColour(t == 0.5f ? Palette::silkscreen : Palette::silkMuted.withAlpha(0.65f));
                const float r0 = outerR + 1.0f;
                const float r1 = outerR + (t == 0.5f ? 3.8f : 2.4f);
                g.drawLine(cx + std::cos(a) * r0, cy + std::sin(a) * r0,
                           cx + std::cos(a) * r1, cy + std::sin(a) * r1, t == 0.5f ? 1.2f : 0.85f);
            }
        }

        // Drop shadow under bakelite skirt
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillEllipse(cx - outerR + 1.2f, cy - outerR + 2.0f, outerR * 2.0f, outerR * 2.0f);

        // Brushed silver skirt ring (authentic 1977 Korg PS-series metal trim)
        if (!isMini)
        {
            juce::ColourGradient skirtGrad(Palette::silverSkirt.brighter(0.15f), cx - outerR, cy - outerR,
                                           Palette::silverSkirt.darker(0.55f), cx + outerR, cy + outerR, false);
            g.setGradientFill(skirtGrad);
            g.fillEllipse(cx - outerR, cy - outerR, outerR * 2.0f, outerR * 2.0f);
        }

        // Fluted black bakelite body
        const float bodyR = outerR * (isMini ? 0.94f : 0.84f);
        juce::ColourGradient bodyGrad(Palette::knobHighlight, cx - bodyR * 0.6f, cy - bodyR * 0.7f,
                                      Palette::knobBlack, cx + bodyR * 0.7f, cy + bodyR * 0.7f, false);
        g.setGradientFill(bodyGrad);
        g.fillEllipse(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);

        // Subtle scalloped knurling around main knobs
        if (!isMini)
        {
            g.setColour(juce::Colours::black.withAlpha(0.35f));
            for (int k = 0; k < 10; ++k)
            {
                const float ka = angle + static_cast<float>(k) * (juce::MathConstants<float>::twoPi / 10.0f);
                const float kx = cx + std::cos(ka) * (bodyR * 0.90f);
                const float ky = cy + std::sin(ka) * (bodyR * 0.90f);
                g.fillEllipse(kx - 1.3f, ky - 1.3f, 2.6f, 2.6f);
            }
        }

        // Top silver/charcoal cap
        const float capR = bodyR * (isMini ? 0.72f : 0.68f);
        juce::ColourGradient capGrad(juce::Colour(0xff2c2f34), cx - capR, cy - capR,
                                     juce::Colour(0xff141518), cx + capR, cy + capR, false);
        g.setGradientFill(capGrad);
        g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.14f));
        g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 0.8f);

        // Crisp ivory pointer line (rotates with knob)
        const float pa = angle - juce::MathConstants<float>::halfPi;
        const float p0 = isMini ? (capR * 0.15f) : (capR * 0.25f);
        const float p1 = bodyR * 0.94f;
        const bool centered = isBipolar && std::abs(sliderPos - 0.5f) < 0.015f;
        g.setColour(centered ? Palette::ledAmber : Palette::pointerIvory);
        g.drawLine(cx + std::cos(pa) * p0, cy + std::sin(pa) * p0,
                   cx + std::cos(pa) * p1, cy + std::sin(pa) * p1, isMini ? 1.8f : 2.2f);
    }

    // Authentic 1977 mechanical 2-position slide switch (vertical or horizontal)
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                          bool /*shouldDrawButtonAsHighlighted*/, bool /*shouldDrawButtonAsDown*/) override
    {
        const auto r = button.getLocalBounds().toFloat().reduced(1.0f);
        const bool isOn = button.getToggleState();
        const bool horiz = button.getProperties().contains("horizontal");
        const juce::String topTxt = button.getProperties().getWithDefault("topLabel", "").toString();
        const juce::String botTxt = button.getProperties().getWithDefault("botLabel", "").toString();

        // Optional compact labels beside/above switch
        auto slot = r;
        if (horiz)
        {
            slot = juce::Rectangle<float>(r.getCentreX() - 12.0f, r.getCentreY() - 5.5f, 24.0f, 11.0f);
        }
        else
        {
            slot = juce::Rectangle<float>(r.getCentreX() - 5.5f, r.getCentreY() - 10.5f, 11.0f, 21.0f);
        }

        // Recessed black switch slot + chrome bezel
        g.setColour(juce::Colour(0xff0b0c0e));
        g.fillRoundedRectangle(slot, 2.0f);
        g.setColour(Palette::silkMuted.withAlpha(0.75f));
        g.drawRoundedRectangle(slot, 2.0f, 1.0f);

        // Sliding actuator cap (ivory-white when ON / top, dark silver when OFF / bottom)
        juce::Rectangle<float> cap;
        if (horiz)
        {
            const float cw = slot.getWidth() * 0.48f;
            cap = juce::Rectangle<float>(isOn ? (slot.getRight() - cw - 1.5f) : (slot.getX() + 1.5f),
                                         slot.getY() + 1.5f, cw, slot.getHeight() - 3.0f);
        }
        else
        {
            const float ch = slot.getHeight() * 0.48f;
            cap = juce::Rectangle<float>(slot.getX() + 1.5f,
                                         isOn ? (slot.getY() + 1.5f) : (slot.getBottom() - ch - 1.5f),
                                         slot.getWidth() - 3.0f, ch);
        }

        g.setColour(isOn ? Palette::pointerIvory : juce::Colour(0xff62666e));
        g.fillRoundedRectangle(cap, 1.5f);
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.drawRoundedRectangle(cap, 1.5f, 0.8f);

        // Grip ribs on actuator
        g.setColour(juce::Colours::black.withAlpha(0.28f));
        if (horiz)
            g.drawVerticalLine(static_cast<int>(cap.getCentreX()), cap.getY() + 1.5f, cap.getBottom() - 1.5f);
        else
            g.drawHorizontalLine(static_cast<int>(cap.getCentreY()), cap.getX() + 1.5f, cap.getRight() - 1.5f);

        if (topTxt.isNotEmpty() || botTxt.isNotEmpty())
        {
            g.setFont(juce::Font(juce::FontOptions(8.5f, juce::Font::bold)));
            g.setColour(Palette::silkscreen);
            if (horiz)
            {
                g.drawText(botTxt, juce::Rectangle<float>(r.getX(), r.getY(), slot.getX() - r.getX() - 2.0f, r.getHeight()),
                           juce::Justification::centredRight, false);
                g.drawText(topTxt, juce::Rectangle<float>(slot.getRight() + 2.0f, r.getY(), r.getRight() - slot.getRight() - 2.0f, r.getHeight()),
                           juce::Justification::centredLeft, false);
            }
            else
            {
                g.drawText(topTxt, juce::Rectangle<float>(r.getX(), r.getY(), r.getWidth(), slot.getY() - r.getY()),
                           juce::Justification::centredBottom, false);
                g.drawText(botTxt, juce::Rectangle<float>(r.getX(), slot.getBottom(), r.getWidth(), r.getBottom() - slot.getBottom()),
                           juce::Justification::centredTop, false);
            }
        }
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool isHighlighted, bool isDown) override
    {
        auto r = button.getLocalBounds().toFloat().reduced(0.5f);
        auto c = isDown ? backgroundColour.brighter(0.18f)
                        : (isHighlighted ? backgroundColour.brighter(0.08f) : backgroundColour);
        g.setColour(c);
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(Palette::silkMuted.withAlpha(0.55f));
        g.drawRoundedRectangle(r, 3.0f, 0.9f);
    }
};

// Authentic 3-position vertical slide switch (for EM Release: D / HD / R)
class ThreeWaySlideSwitch : public juce::Component
{
public:
    explicit ThreeWaySlideSwitch(juce::RangedAudioParameter& param)
        : attachment(param, [this](float v) { updateFromParam(v); }, nullptr)
    {
        attachment.sendInitialUpdate();
    }

    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float slotW = 12.0f;
        const float slotH = 34.0f;
        const float sx = r.getRight() - slotW - 3.0f;
        const float sy = r.getCentreY() - slotH * 0.5f;
        const juce::Rectangle<float> slot(sx, sy, slotW, slotH);

        // Labels on left: D (top), HD (mid), R (bottom) -- matches Manual Fig. 7!
        const char* labels[3] = { "D", "HD", "R" };
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        for (int i = 0; i < 3; ++i)
        {
            const float ly = sy + static_cast<float>(i) * (slotH / 3.0f);
            g.setColour(currentPos == i ? Palette::ledAmber : Palette::silkscreen);
            g.drawText(labels[i], juce::Rectangle<float>(r.getX(), ly - 1.0f, sx - r.getX() - 3.0f, slotH / 3.0f + 2.0f),
                       juce::Justification::centredRight, false);
        }

        g.setColour(juce::Colour(0xff0b0c0e));
        g.fillRoundedRectangle(slot, 2.0f);
        g.setColour(Palette::silkMuted.withAlpha(0.8f));
        g.drawRoundedRectangle(slot, 2.0f, 1.0f);

        const float capH = 10.0f;
        const float capY = sy + 1.5f + static_cast<float>(currentPos) * ((slotH - capH - 3.0f) * 0.5f);
        const juce::Rectangle<float> cap(sx + 1.5f, capY, slotW - 3.0f, capH);
        g.setColour(Palette::pointerIvory);
        g.fillRoundedRectangle(cap, 1.5f);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.drawHorizontalLine(static_cast<int>(cap.getCentreY()), cap.getX() + 1.5f, cap.getRight() - 1.5f);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        setPosFromY(e.position.y);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        setPosFromY(e.position.y);
    }

private:
    void setPosFromY(float y)
    {
        const float h = static_cast<float>(std::max(1, getHeight()));
        int next = 1;
        if (y < h * 0.35f) next = 0;
        else if (y > h * 0.65f) next = 2;

        if (next != currentPos)
        {
            currentPos = next;
            attachment.setValueAsCompleteGesture(static_cast<float>(currentPos));
            repaint();
        }
    }

    void updateFromParam(float v)
    {
        currentPos = std::clamp(static_cast<int>(std::lround(v)), 0, 2);
        repaint();
    }

    juce::ParameterAttachment attachment;
    int currentPos = 0;
};

} // namespace as3100ui
