// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace lindirg
{

// Moving-needle gain-reduction meter, 0 to 20 dB on a linear scale, as on the
// console (a 1 mA coil driven by the control voltage at about 50 uA/dB). The
// needle rests on the left at 0 and swings right as the compressor works. The
// editor feeds it the block's largest reduction at its own frame rate; the
// needle has its own ballistics so it reads like a moving coil rather than a
// peak meter.
class NeedleMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr float fullScaleDb = 20.0f;
    static constexpr float riseSeconds = 0.03f;
    static constexpr float fallSeconds = 0.18f;

    // Advance the needle toward a reading. snap jumps straight there.
    void update(float reductionDb, float elapsedSeconds, bool snap = false) noexcept;
    void clearPeak() noexcept { peakDb = displayDb; }

    float needleDb() const noexcept { return displayDb; }
    float peakHoldDb() const noexcept { return peakDb; }

    // Angle in radians from straight up for a reading. Public for tests.
    static float angleFor(float reductionDb) noexcept;

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override { clearPeak(); repaint(); }

private:
    float displayDb = 0.0f;
    float peakDb = 0.0f;
};

} // namespace lindirg
