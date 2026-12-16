// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "KnobLook.h"
#include "NeedleMeter.h"
#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace lindirg
{

// A vertical console-module panel: the gain-reduction meter on top, then the
// compressor section (threshold, make-up, attack, release, ratio, IN), the
// key and mix section, the auto-fade section, and the analog section
// (headroom and oversampling), and a bar for undo, redo, A/B compare, and
// presets along the bottom. The panel is drawn in
// vector graphics and scales with the window; the artwork and wordmark are
// original.
class PluginEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int baseWidth = 360;
    static constexpr int baseHeight = 1110;
    static constexpr int frameRate = 30;

    explicit PluginEditor(LindirGBusAudioProcessor&);
    ~PluginEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    // Pull the latest meter reading. snap moves the needle straight to it; the
    // screenshot tool uses that.
    void refreshMeters(bool snap = false);

    NeedleMeter& getNeedle() noexcept { return needle; }
    juce::Slider* findKnob(const juce::String& parameterId) noexcept;
    juce::Button& getInButton() noexcept { return inButton; }
    juce::Button& getParallelButton() noexcept { return parallel; }
    juce::Button& getExtendedButton() noexcept { return extendedButton; }
    juce::Button& getNoiseButton() noexcept { return noiseButton; }
    juce::Button& getUndoButton() noexcept { return undoButton; }
    juce::Button& getRedoButton() noexcept { return redoButton; }
    juce::Button& getCompareButton() noexcept { return compareButton; }
    juce::Button& getCompareCopyButton() noexcept { return compareCopyButton; }
    juce::Button& getPresetButton() noexcept { return presetButton; }

    // Cmd+Z undoes and Shift+Cmd+Z redoes.
    bool keyPressed(const juce::KeyPress&) override;
    bool undo();
    bool redo();

private:
    // A flat dark key with engraved text, for the bar along the bottom.
    class BarButton : public juce::TextButton
    {
    public:
        using juce::TextButton::TextButton;
        void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    };

    class ActivityListener;

    struct Legend
    {
        float position; // 0..1 along the knob's travel
        juce::String text;
    };

    struct Knob
    {
        juce::String parameterId;
        juce::String caption;
        juce::Point<float> centre; // base units
        std::vector<Legend> legends;
        int dots = 11; // evenly spaced
        std::vector<float> marks; // further dots, 0..1 along the travel
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void timerCallback() override;
    void addKnob(const char* parameterId, const juce::String& caption, juce::Point<float> centre,
                 const juce::String& tooltip, std::vector<Legend> legends = {}, int dots = 11,
                 const juce::String& suffix = {}, std::vector<float> marks = {});
    std::vector<Legend> legendsAt(const char* parameterId, std::initializer_list<std::pair<float, const char*>> values) const;
    std::vector<float> marksAt(const char* parameterId, std::initializer_list<float> values) const;
    void paintKnobScale(juce::Graphics&, const Knob&, float scale) const;
    void paintSection(juce::Graphics&, juce::Rectangle<float> frame, const juce::String& title, float scale) const;
    void buildTexture();
    void showExtended(bool on);
    void refreshBar();
    void showPresetMenu();
    void askPresetName();

    LindirGBusAudioProcessor& processor;
    KnobLook look;
    juce::TooltipWindow tooltips { this, 700 };
    std::vector<Knob> knobs;
    NeedleMeter needle;
    juce::TextButton inButton { "IN" };
    juce::TextButton externalKey { "EXT\nKEY" };
    juce::TextButton autoFade { "AUTO\nFADE" };
    juce::TextButton legacy { "V0.1" };
    juce::TextButton parallel { "PAR" };
    juce::TextButton extendedButton { "EXT" };
    juce::TextButton noiseButton { "NOISE" };
    std::unique_ptr<juce::ParameterAttachment> inAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keyAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fadeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> legacyAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> parallelAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> noiseAttachment;
    std::unique_ptr<juce::ParameterAttachment> extendedAttachment;
    BarButton undoButton { "UNDO" };
    BarButton redoButton { "REDO" };
    BarButton compareButton { "A" };
    BarButton compareCopyButton { "A>B" };
    BarButton presetButton { "PRESETS" };
    std::unique_ptr<ActivityListener> activity;
    juce::Image texture;
    double lastFrame = 0.0;
    bool sizeReady = false;
    bool keyMissing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};

} // namespace lindirg
