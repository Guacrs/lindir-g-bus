// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "KnobLook.h"

#include <cmath>

namespace lindirg
{

KnobLook::KnobLook()
{
    setColour(juce::BubbleComponent::backgroundColourId, juce::Colour(0xf0181818));
    setColour(juce::BubbleComponent::outlineColourId, juce::Colour(0xff5a5a5a));
    setColour(juce::TooltipWindow::backgroundColourId, juce::Colour(0xf0181818));
    setColour(juce::TooltipWindow::textColourId, juce::Colour(0xffe9e6df));
    setColour(juce::TooltipWindow::outlineColourId, juce::Colour(0xff5a5a5a));
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xff222222));
    setColour(juce::TextButton::textColourOnId, juce::Colour(0xff222222));
}

int KnobLook::switchSteps(const juce::Slider& slider) noexcept
{
    const double interval = slider.getInterval();

    if (interval < 1.0)
        return 0;

    const int steps = static_cast<int>(std::lround((slider.getMaximum() - slider.getMinimum()) / interval)) + 1;
    return steps >= 2 && steps <= maxSwitchSteps ? steps : 0;
}

void KnobLook::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position,
                                float startAngle, float endAngle, juce::Slider& slider)
{
    juce::ignoreUnused(slider);
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height));
    const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.0f;
    const auto centre = bounds.getCentre();
    const float angle = startAngle + position * (endAngle - startAngle);
    const auto disc = [&centre](float r) { return juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(centre); };

    // Drop shadow on the panel.
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillEllipse(disc(radius).translated(radius * 0.06f, radius * 0.12f));

    // Knurled skirt.
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff8a8a8a), centre.x, centre.y - radius,
                                           juce::Colour(0xff3c3c3c), centre.x, centre.y + radius, false));
    g.fillEllipse(disc(radius));
    g.setColour(juce::Colours::black.withAlpha(0.35f));

    for (int ridge = 0; ridge < 40; ++ridge)
    {
        const float a = juce::MathConstants<float>::twoPi * static_cast<float>(ridge) / 40.0f;
        g.drawLine({ centre.getPointOnCircumference(radius * 0.80f, a), centre.getPointOnCircumference(radius, a) },
                   std::max(0.6f, radius * 0.035f));
    }

    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawEllipse(disc(radius), 1.0f);

    // Cap.
    const float cap = radius * 0.78f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffb9b9b9), centre.x - cap * 0.4f, centre.y - cap * 0.5f,
                                           juce::Colour(0xff6e6e6e), centre.x + cap * 0.5f, centre.y + cap * 0.8f, true));
    g.fillEllipse(disc(cap));
    g.setColour(juce::Colours::black.withAlpha(0.3f));
    g.drawEllipse(disc(cap), 0.8f);

    // Pointer line from near the centre to the edge of the skirt.
    g.setColour(juce::Colour(0xff111111));
    g.drawLine({ centre.getPointOnCircumference(radius * 0.08f, angle), centre.getPointOnCircumference(radius * 0.98f, angle) },
               std::max(1.5f, radius * 0.11f));
}

void KnobLook::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& background,
                                    bool highlighted, bool down)
{
    juce::ignoreUnused(background);
    const auto bounds = button.getLocalBounds().toFloat();
    const float unit = bounds.getWidth() / 20.0f;
    const auto lamp = juce::Colour::fromString(button.getProperties().getWithDefault(lampProperty, "ffffe9a8").toString());
    const bool lit = button.getToggleState();

    // Black bezel, then the square cap.
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(bounds.translated(0.0f, unit * 0.6f), unit);
    g.setColour(juce::Colour(0xff141414));
    g.fillRoundedRectangle(bounds, unit);

    auto cap = bounds.reduced(unit * 2.2f);

    if (down)
        cap = cap.translated(0.0f, unit * 0.3f);

    if (lit)
    {
        g.setGradientFill(juce::ColourGradient(juce::Colours::white, cap.getCentreX(), cap.getCentreY(),
                                               lamp.darker(0.15f), cap.getX(), cap.getY(), true));
        g.fillRoundedRectangle(cap, unit * 0.6f);
        // Glow spilling onto the bezel.
        g.setColour(lamp.withAlpha(0.25f));
        g.drawRoundedRectangle(cap.expanded(unit * 0.8f), unit, unit * 0.9f);
    }
    else
    {
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xffc9c9c6), cap.getX(), cap.getY(),
                                               juce::Colour(0xff8c8c89), cap.getX(), cap.getBottom(), false));
        g.fillRoundedRectangle(cap, unit * 0.6f);
    }

    if (highlighted && ! lit)
    {
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.fillRoundedRectangle(cap, unit * 0.6f);
    }

    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawRoundedRectangle(cap, unit * 0.6f, 0.8f);
}

void KnobLook::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool highlighted, bool down)
{
    juce::ignoreUnused(highlighted, down);
    const auto area = button.getLocalBounds().toFloat().reduced(button.getWidth() * 0.14f);
    juce::StringArray lines;
    lines.addTokens(button.getButtonText(), "\n", "");
    const float size = std::max(7.0f, button.getWidth() * 0.13f);
    g.setColour(juce::Colour(0xff222222));
    g.setFont(juce::Font(size, juce::Font::bold));
    const float total = size * 1.15f * static_cast<float>(lines.size());
    float top = area.getCentreY() - total * 0.5f;

    for (const auto& line : lines)
    {
        g.drawText(line, juce::Rectangle<float>(area.getX(), top, area.getWidth(), size * 1.15f), juce::Justification::centred, false);
        top += size * 1.15f;
    }
}

} // namespace lindirg
