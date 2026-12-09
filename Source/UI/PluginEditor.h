// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "KnobLook.h"
#include "NeedleMeter.h"
#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace lindirg
{

// Vertical peak bars for one meter reading, with a held peak.
class PeakBars : public juce::Component
{
public:
    explicit PeakBars(juce::String caption) : title(std::move(caption)) {}
    void setReading(const LevelMeter::Reading& value) { reading = value; repaint(); }
    void paint(juce::Graphics&) override;
    std::function<void()> onClick;
    void mouseDown(const juce::MouseEvent&) override { if (onClick) onClick(); }

    // 0..1 bar height for a linear peak. -60 dBFS is the floor.
    static float heightFor(float peak) noexcept;

private:
    juce::String title;
    LevelMeter::Reading reading;
};

class PluginEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int baseWidth = 780;
    static constexpr int baseHeight = 420;
    static constexpr int frameRate = 30;

    explicit PluginEditor(LindirGBusAudioProcessor&);
    ~PluginEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    // Pull the latest meter readings. snap moves the needle straight to the
    // reading; the screenshot tool uses that.
    void refreshMeters(bool snap = false);

    NeedleMeter& getNeedle() noexcept { return needle; }
    juce::Slider* findKnob(const juce::String& parameterId) noexcept;

private:
    struct Knob
    {
        juce::String parameterId;
        juce::String caption;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void timerCallback() override;
    void addKnob(const char* parameterId, const juce::String& caption, const juce::String& tooltip,
                 const juce::String& suffix = {});
    void updateKeyStatus();

    LindirGBusAudioProcessor& processor;
    KnobLook look;
    juce::TooltipWindow tooltips { this, 600 };
    std::vector<Knob> knobs;
    NeedleMeter needle;
    PeakBars inputBars { "IN" };
    PeakBars outputBars { "OUT" };
    juce::TextButton externalKey { "EXT KEY" };
    juce::TextButton bypass { "BYPASS" };
    juce::Label keyStatus;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keyAttachment;
    double lastFrame = 0.0;
    bool sizeReady = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};

} // namespace lindirg
