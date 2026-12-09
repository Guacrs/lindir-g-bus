// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "NeedleMeter.h"

#include <cmath>

namespace lindirg
{
namespace
{
constexpr float sweep = 0.78f; // radians either side of vertical
const juce::Colour face { 0xff121212 };
const juce::Colour ink { 0xffe9e6df };
}

float NeedleMeter::angleFor(float reductionDb) noexcept
{
    const float clamped = juce::jlimit(0.0f, fullScaleDb, reductionDb);
    return -sweep + 2.0f * sweep * clamped / fullScaleDb;
}

void NeedleMeter::update(float reductionDb, float elapsedSeconds, bool snap) noexcept
{
    const float target = std::isfinite(reductionDb) ? juce::jlimit(0.0f, fullScaleDb * 1.05f, reductionDb) : 0.0f;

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
    const float unit = bounds.getWidth() / 100.0f;

    // Bezel: a raised black frame around a recessed face.
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(bounds.translated(0.0f, 2.0f * unit), 2.5f * unit);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2a2a), bounds.getX(), bounds.getY(),
                                           juce::Colour(0xff0b0b0b), bounds.getX(), bounds.getBottom(), false));
    g.fillRoundedRectangle(bounds, 2.5f * unit);

    const auto window = bounds.reduced(5.0f * unit);
    g.setColour(face);
    g.fillRect(window);
    g.setColour(juce::Colours::black);
    g.drawRect(window, 1.0f);

    g.saveState();
    g.reduceClipRegion(window.toNearestInt());

    const juce::Point<float> pivot { window.getCentreX(), window.getBottom() + window.getHeight() * 0.30f };
    const float radius = window.getHeight() * 0.92f;
    const float labelSize = std::max(8.0f, window.getHeight() * 0.11f);

    // Scale: a thin arc, a tick per dB, numbers every 4 dB.
    juce::Path arc;
    arc.addCentredArc(pivot.x, pivot.y, radius, radius, 0.0f, angleFor(0.0f), angleFor(fullScaleDb), true);
    g.setColour(ink);
    g.strokePath(arc, juce::PathStrokeType(std::max(1.0f, 0.35f * unit)));

    g.setFont(juce::Font(labelSize));

    for (int db = 0; db <= static_cast<int>(fullScaleDb); ++db)
    {
        const float angle = angleFor(static_cast<float>(db));
        const bool major = db % 4 == 0;
        const float inner = radius - (major ? 0.10f : 0.055f) * radius;
        g.setColour(ink.withAlpha(major ? 1.0f : 0.75f));
        g.drawLine({ pivot.getPointOnCircumference(inner, angle), pivot.getPointOnCircumference(radius, angle) },
                   major ? std::max(1.2f, 0.4f * unit) : std::max(0.8f, 0.25f * unit));

        if (major)
        {
            const auto at = pivot.getPointOnCircumference(radius + 0.09f * radius, angle);
            g.drawText(juce::String(db), juce::Rectangle<float>(labelSize * 2.4f, labelSize * 1.3f).withCentre(at),
                       juce::Justification::centred, false);
        }
    }

    g.setColour(ink);
    g.setFont(juce::Font(labelSize * 0.9f));
    g.drawText("dB", juce::Rectangle<float>(window.getWidth(), labelSize).withCentre({ pivot.x, window.getY() + window.getHeight() * 0.60f }),
               juce::Justification::centred, false);
    g.drawText("GAIN REDUCTION", juce::Rectangle<float>(window.getWidth(), labelSize).withCentre({ pivot.x, window.getY() + window.getHeight() * 0.74f }),
               juce::Justification::centred, false);

    // Peak-hold tick just outside the arc.
    if (peakDb > 0.05f)
    {
        const float angle = angleFor(peakDb);
        g.setColour(juce::Colour(0xffe0a040));
        g.drawLine({ pivot.getPointOnCircumference(radius + 1.0f * unit, angle),
                     pivot.getPointOnCircumference(radius + 3.5f * unit, angle) },
                   std::max(1.5f, 0.5f * unit));
    }

    // Needle with a soft shadow on the face.
    const float angle = angleFor(displayDb);
    const auto tip = pivot.getPointOnCircumference(radius * 1.03f, angle);
    const auto base = pivot.getPointOnCircumference(radius * 0.25f, angle);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.drawLine({ base.translated(1.2f * unit, 1.2f * unit), tip.translated(1.2f * unit, 1.2f * unit) }, std::max(1.4f, 0.45f * unit));
    g.setColour(ink);
    g.drawLine({ base, tip }, std::max(1.4f, 0.45f * unit));

    // Glass: a faint highlight across the top of the face.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.07f), window.getX(), window.getY(),
                                           juce::Colours::transparentWhite, window.getX(), window.getCentreY(), false));
    g.fillRect(window.withHeight(window.getHeight() * 0.5f));
    g.restoreState();
}

} // namespace lindirg
