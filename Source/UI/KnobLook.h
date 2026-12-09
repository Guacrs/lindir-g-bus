// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace lindirg
{

// Console-module look: small knurled grey knobs with a black pointer, and
// square lamp buttons. The scale dots and legends around each knob are drawn
// by the editor, which knows the parameter's values.
class KnobLook : public juce::LookAndFeel_V4
{
public:
    // Button property: the lamp colour when lit.
    static constexpr const char* lampProperty = "lamp";

    KnobLook();

    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height, float position,
                          float startAngle, float endAngle, juce::Slider&) override;

    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour& background,
                              bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;

    static constexpr int maxSwitchSteps = 12;
    static int switchSteps(const juce::Slider&) noexcept;
};

} // namespace lindirg
