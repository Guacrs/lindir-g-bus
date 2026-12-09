// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "KnobLook.h"
#include "UiPalette.h"

#include <cmath>

namespace lindirg
{

KnobLook::KnobLook()
{
    setColour(juce::Slider::textBoxTextColourId, palette::ivory);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxHighlightColourId, palette::copper.withAlpha(0.4f));
    setColour(juce::Label::textColourId, palette::ivory);
    setColour(juce::TextEditor::textColourId, palette::ivory);
    setColour(juce::TextEditor::backgroundColourId, palette::card);
    setColour(juce::TextEditor::highlightColourId, palette::copper.withAlpha(0.4f));
    setColour(juce::CaretComponent::caretColourId, palette::copper);
    setColour(juce::TextButton::buttonColourId, palette::card);
    setColour(juce::TextButton::buttonOnColourId, palette::copper);
    setColour(juce::TextButton::textColourOffId, palette::muted);
    setColour(juce::TextButton::textColourOnId, palette::canvas);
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
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height));
    const float size = std::min(bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float outer = size * 0.5f - 2.0f;
    const float body = outer * 0.70f;
    const float angle = startAngle + position * (endAngle - startAngle);
    const int steps = switchSteps(slider);
    const bool enabled = slider.isEnabled();

    // Scale: dots for a switch, a track and a value arc for a continuous knob.
    if (steps > 0)
    {
        for (int step = 0; step < steps; ++step)
        {
            const float stepAngle = startAngle + (endAngle - startAngle) * static_cast<float>(step) / static_cast<float>(steps - 1);
            const auto point = centre.getPointOnCircumference(outer - 3.0f, stepAngle);
            const bool selected = std::abs(stepAngle - angle) < 1.0e-3f;
            const float radius = selected ? 3.0f : 2.0f;
            g.setColour(selected ? palette::copper : palette::gridStrong);
            g.fillEllipse(point.x - radius, point.y - radius, radius * 2.0f, radius * 2.0f);
        }
    }
    else
    {
        const float track = outer - 3.0f;
        juce::Path arc;
        arc.addCentredArc(centre.x, centre.y, track, track, 0.0f, startAngle, endAngle, true);
        g.setColour(palette::grid);
        g.strokePath(arc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path value;
        value.addCentredArc(centre.x, centre.y, track, track, 0.0f, startAngle, angle, true);
        g.setColour(enabled ? palette::copper : palette::muted);
        g.strokePath(value, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Body.
    const auto knob = juce::Rectangle<float>(body * 2.0f, body * 2.0f).withCentre(centre);
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillEllipse(knob.translated(0.0f, 2.0f));
    g.setGradientFill(juce::ColourGradient(palette::card.brighter(0.25f), knob.getX(), knob.getY(),
                                           palette::card.darker(0.35f), knob.getX(), knob.getBottom(), false));
    g.fillEllipse(knob);
    g.setColour(palette::gridStrong);
    g.drawEllipse(knob.reduced(0.5f), 1.0f);

    // Pointer.
    const auto tip = centre.getPointOnCircumference(body * 0.82f, angle);
    const auto tail = centre.getPointOnCircumference(body * 0.30f, angle);
    g.setColour(enabled ? palette::ivory : palette::muted);
    g.drawLine({ tail, tip }, 2.4f);
}

void KnobLook::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& background,
                                    bool highlighted, bool down)
{
    juce::ignoreUnused(background);
    const auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    const float corner = bounds.getHeight() * 0.5f;
    const bool on = button.getToggleState();
    auto fill = on ? button.findColour(juce::TextButton::buttonOnColourId) : palette::card;

    if (highlighted)
        fill = fill.brighter(0.08f);

    if (down)
        fill = fill.darker(0.1f);

    g.setColour(fill);
    g.fillRoundedRectangle(bounds, corner);
    g.setColour(on ? fill.brighter(0.2f) : palette::gridStrong);
    g.drawRoundedRectangle(bounds, corner, 1.0f);
}

void KnobLook::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool highlighted, bool down)
{
    juce::ignoreUnused(highlighted, down);
    const bool on = button.getToggleState();
    g.setColour(on ? palette::canvas : palette::muted);
    g.setFont(juce::Font(std::max(10.0f, button.getHeight() * 0.42f), juce::Font::bold));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(6, 0), juce::Justification::centred, 1);
}

juce::Label* KnobLook::createSliderTextBox(juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox(slider);
    label->setJustificationType(juce::Justification::centred);
    label->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    label->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    label->setColour(juce::Label::textColourId, palette::ivory);
    return label;
}

} // namespace lindirg
