// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "NeedleMeter.h"
#include "UiPalette.h"

#include <cmath>

namespace lindirg
{
namespace
{
constexpr float sweep = 0.95f; // radians either side of vertical
}

float NeedleMeter::angleFor(float reductionDb) noexcept
{
    const float clamped = juce::jlimit(0.0f, fullScaleDb, reductionDb);
    return sweep - 2.0f * sweep * clamped / fullScaleDb;
}

void NeedleMeter::update(float reductionDb, float elapsedSeconds, bool snap) noexcept
{
    const float target = std::isfinite(reductionDb) ? juce::jlimit(0.0f, fullScaleDb * 1.1f, reductionDb) : 0.0f;

    if (snap || elapsedSeconds <= 0.0f)
    {
        displayDb = target;
    }
    else
    {
        const float tau = target > displayDb ? riseSeconds : fallSeconds;
        const float coef = std::exp(-elapsedSeconds / tau);
        displayDb = target + coef * (displayDb - target);
    }

    peakDb = std::max(peakDb, displayDb);
}

void NeedleMeter::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const float corner = 10.0f;

    // Face.
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2c2620), bounds.getX(), bounds.getY(),
                                           juce::Colour(0xff1b1814), bounds.getX(), bounds.getBottom(), false));
    g.fillRoundedRectangle(bounds, corner);
    g.setColour(palette::gridStrong);
    g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);

    const float width = bounds.getWidth();
    const float height = bounds.getHeight();
    const juce::Point<float> pivot { bounds.getCentreX(), bounds.getY() + height * 0.92f };
    const float radius = std::min(width * 0.46f, height * 0.78f);
    const float labelSize = std::max(10.0f, radius * 0.085f);

    // Scale arc, with the last quarter warmed to mark heavy reduction.
    juce::Path arc;
    arc.addCentredArc(pivot.x, pivot.y, radius, radius, 0.0f, angleFor(0.0f), angleFor(fullScaleDb), true);
    g.setColour(palette::muted);
    g.strokePath(arc, juce::PathStrokeType(1.4f));

    juce::Path hot;
    hot.addCentredArc(pivot.x, pivot.y, radius, radius, 0.0f, angleFor(12.0f), angleFor(fullScaleDb), true);
    g.setColour(palette::danger);
    g.strokePath(hot, juce::PathStrokeType(3.0f));

    g.setFont(juce::Font(labelSize));

    for (int db = 0; db <= static_cast<int>(fullScaleDb); ++db)
    {
        const float angle = angleFor(static_cast<float>(db));
        const bool major = db % 4 == 0;
        const float inner = radius - (major ? radius * 0.09f : radius * 0.05f);
        const auto a = pivot.getPointOnCircumference(inner, angle);
        const auto b = pivot.getPointOnCircumference(radius, angle);
        g.setColour(db >= 12 ? palette::danger : palette::ivory.withAlpha(major ? 0.9f : 0.5f));
        g.drawLine({ a, b }, major ? 1.6f : 1.0f);

        if (major)
        {
            const auto label = pivot.getPointOnCircumference(radius + labelSize * 1.1f, angle);
            g.setColour(palette::ivory.withAlpha(0.85f));
            g.drawText(juce::String(db), juce::Rectangle<float>(labelSize * 3.0f, labelSize * 1.4f).withCentre(label),
                       juce::Justification::centred, false);
        }
    }

    g.setColour(palette::muted);
    g.setFont(juce::Font(labelSize * 0.9f, juce::Font::bold));
    g.drawText("GAIN REDUCTION  dB",
               juce::Rectangle<float>(width * 0.45f, labelSize * 1.6f)
                   .withX(bounds.getX() + 12.0f)
                   .withBottomY(bounds.getBottom() - 6.0f),
               juce::Justification::centredLeft, false);

    // Peak-hold tick on the arc.
    if (peakDb > 0.05f)
    {
        const float angle = angleFor(peakDb);
        g.setColour(palette::solo);
        g.drawLine({ pivot.getPointOnCircumference(radius - radius * 0.12f, angle),
                     pivot.getPointOnCircumference(radius + 2.0f, angle) },
                   2.0f);
    }

    // Needle and its shadow.
    const float angle = angleFor(displayDb);
    const auto tip = pivot.getPointOnCircumference(radius * 1.02f, angle);
    const auto base = pivot.getPointOnCircumference(radius * 0.12f, angle);
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.drawLine({ base.translated(2.0f, 3.0f), tip.translated(2.0f, 3.0f) }, 2.2f);
    g.setColour(palette::copper);
    g.drawLine({ base, tip }, 2.2f);

    // Pivot cap, clipped by the face edge.
    const float cap = radius * 0.13f;
    g.setColour(palette::card.brighter(0.15f));
    g.fillEllipse(juce::Rectangle<float>(cap * 2.0f, cap * 2.0f).withCentre(pivot));
    g.setColour(palette::gridStrong);
    g.drawEllipse(juce::Rectangle<float>(cap * 2.0f, cap * 2.0f).withCentre(pivot), 1.0f);

    // Numeric readout of the held peak.
    g.setColour(palette::ivory);
    g.setFont(juce::Font(labelSize * 1.15f, juce::Font::bold));
    g.drawText(juce::String(peakDb, 1) + " dB peak",
               juce::Rectangle<float>(width * 0.3f, labelSize * 1.6f)
                   .withRightX(bounds.getRight() - 10.0f)
                   .withBottomY(bounds.getBottom() - 6.0f),
               juce::Justification::centredRight, false);
}

} // namespace lindirg
