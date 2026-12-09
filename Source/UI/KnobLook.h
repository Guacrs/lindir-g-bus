// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace lindirg
{

// Knobs, buttons, and text boxes in the Lindir palette. A slider whose range
// has a whole-number interval and few steps is drawn as a switch, with a dot
// at every position.
class KnobLook : public juce::LookAndFeel_V4
{
public:
    KnobLook();

    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height, float position,
                          float startAngle, float endAngle, juce::Slider&) override;

    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour& background,
                              bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;

    juce::Label* createSliderTextBox(juce::Slider&) override;

    static constexpr int maxSwitchSteps = 12;
    static int switchSteps(const juce::Slider&) noexcept;
};

} // namespace lindirg
