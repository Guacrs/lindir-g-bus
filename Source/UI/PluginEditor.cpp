// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PluginEditor.h"
#include "UiPalette.h"

#include <cmath>

namespace lindirg
{

//==============================================================================
float PeakBars::heightFor(float peak) noexcept
{
    if (! (peak > 0.0f))
        return 0.0f;

    const float db = 20.0f * std::log10(peak);
    return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

void PeakBars::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    const float captionHeight = std::max(14.0f, bounds.getWidth() * 0.32f);
    auto caption = bounds.removeFromBottom(captionHeight);
    g.setColour(palette::muted);
    g.setFont(juce::Font(captionHeight * 0.72f, juce::Font::bold));
    g.drawText(title, caption, juce::Justification::centred, false);

    g.setColour(palette::plot);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(palette::grid);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

    const int channels = std::max(1, std::min(reading.channels, LevelMeter::maxChannels));
    auto inner = bounds.reduced(4.0f);
    const float gap = 3.0f;
    const float barWidth = (inner.getWidth() - gap * static_cast<float>(channels - 1)) / static_cast<float>(channels);

    for (int channel = 0; channel < channels; ++channel)
    {
        auto bar = juce::Rectangle<float>(inner.getX() + static_cast<float>(channel) * (barWidth + gap), inner.getY(),
                                          barWidth, inner.getHeight());
        const float level = heightFor(reading.blockPeak[channel]);
        const float held = heightFor(reading.heldPeak[channel]);
        auto fill = bar.withTop(bar.getBottom() - bar.getHeight() * level);
        g.setGradientFill(juce::ColourGradient(palette::copper, bar.getX(), bar.getY(),
                                               palette::band(2), bar.getX(), bar.getBottom(), false));
        g.fillRect(fill);

        if (held > 0.0f)
        {
            const float y = bar.getBottom() - bar.getHeight() * held;
            g.setColour(reading.heldPeak[channel] >= 1.0f ? palette::danger : palette::ivory);
            g.fillRect(bar.getX(), y - 1.0f, bar.getWidth(), 2.0f);
        }
    }

    // -6, -12, -24, -48 dBFS marks.
    g.setColour(palette::gridStrong.withAlpha(0.7f));

    for (const float db : { -6.0f, -12.0f, -24.0f, -48.0f })
    {
        const float y = inner.getBottom() - inner.getHeight() * (db + 60.0f) / 60.0f;
        g.drawHorizontalLine(static_cast<int>(y), inner.getX(), inner.getRight());
    }
}

//==============================================================================
PluginEditor::PluginEditor(LindirGBusAudioProcessor& owner)
    : AudioProcessorEditor(owner), processor(owner)
{
    setLookAndFeel(&look);

    addKnob(ParameterIDs::threshold, "THRESHOLD", "Level above which the compressor starts to work, in dBFS.", " dB");
    addKnob(ParameterIDs::ratio, "RATIO", "2:1, 4:1, or 10:1. A soft 6 dB knee either side of the threshold.");
    addKnob(ParameterIDs::attack, "ATTACK", "How fast gain reduction rises. Slower attacks let transients through.");
    addKnob(ParameterIDs::release, "RELEASE", "How fast gain reduction recovers. Auto lets go quickly after a transient and slowly after sustained compression.");
    addKnob(ParameterIDs::makeup, "MAKE-UP", "Gain after the compressor, on the compressed signal only.", " dB");
    addKnob(ParameterIDs::mix, "MIX", "Blend of the dry input and the compressed signal. 0% is the dry input.", "%");
    addKnob(ParameterIDs::sidechainFilter, "SC HPF", "High-pass on the detector only, so low end drives the compressor less.");

    addAndMakeVisible(needle);
    needle.setTooltip("Gain reduction. Click to clear the peak hold.");
    addAndMakeVisible(inputBars);
    addAndMakeVisible(outputBars);
    inputBars.onClick = [this] { processor.resetPeakHolds(); };
    outputBars.onClick = [this] { processor.resetPeakHolds(); };

    externalKey.setClickingTogglesState(true);
    externalKey.setTooltip("Drive the detector from the Audio Unit sidechain instead of this track.");
    addAndMakeVisible(externalKey);
    keyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getState().apvts, ParameterIDs::sidechainSource, externalKey);

    bypass.setClickingTogglesState(true);
    bypass.setColour(juce::TextButton::buttonOnColourId, palette::danger);
    bypass.setTooltip("Pass the input through untouched. The same switch as the host's bypass.");
    addAndMakeVisible(bypass);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getState().apvts, ParameterIDs::bypass, bypass);

    keyStatus.setJustificationType(juce::Justification::centredRight);
    keyStatus.setColour(juce::Label::textColourId, palette::muted);
    addAndMakeVisible(keyStatus);

    // Read the saved width first: setting the limits resizes the editor, and
    // resized() writes the width back to the session.
    const auto& session = processor.getState().apvts.state;
    const int savedWidth = juce::jlimit(baseWidth * 3 / 4, baseWidth * 2,
                                        static_cast<int>(session.getProperty("editorWidth", baseWidth)));

    setResizable(true, true);
    setResizeLimits(baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);

    if (auto* sizeLimits = getConstrainer())
        sizeLimits->setFixedAspectRatio(static_cast<double>(baseWidth) / static_cast<double>(baseHeight));

    sizeReady = true;
    setSize(savedWidth, juce::roundToInt(savedWidth * static_cast<double>(baseHeight) / baseWidth));

    updateKeyStatus();
    lastFrame = juce::Time::getMillisecondCounterHiRes();
    startTimerHz(frameRate);
}

PluginEditor::~PluginEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void PluginEditor::addKnob(const char* parameterId, const juce::String& caption, const juce::String& tooltip,
                           const juce::String& suffix)
{
    Knob knob;
    knob.parameterId = parameterId;
    knob.caption = caption;
    knob.slider = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
    knob.slider->setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    knob.slider->setTooltip(tooltip);
    knob.slider->setName(caption);
    knob.slider->setTextValueSuffix(suffix);
    knob.label = std::make_unique<juce::Label>(juce::String(), caption);
    knob.label->setJustificationType(juce::Justification::centred);
    knob.label->setColour(juce::Label::textColourId, palette::muted);
    knob.label->setInterceptsMouseClicks(false, false);
    addAndMakeVisible(*knob.slider);
    addAndMakeVisible(*knob.label);
    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getState().apvts, parameterId, *knob.slider);

    // Option-click or double-click returns to the default.
    if (auto* parameter = processor.getState().apvts.getParameter(parameterId))
        knob.slider->setDoubleClickReturnValue(
            true, static_cast<double>(parameter->convertFrom0to1(parameter->getDefaultValue())));

    knobs.push_back(std::move(knob));
}

juce::Slider* PluginEditor::findKnob(const juce::String& parameterId) noexcept
{
    for (auto& knob : knobs)
        if (knob.parameterId == parameterId)
            return knob.slider.get();

    return nullptr;
}

void PluginEditor::updateKeyStatus()
{
    const bool external = processor.getState().getSidechainSource() == SidechainSource::external;
    const bool connected = processor.isSidechainConnected();
    juce::String text;

    if (external)
        text = connected ? "keyed from sidechain" : "no sidechain: keyed from this track";

    keyStatus.setText(text, juce::dontSendNotification);
    keyStatus.setColour(juce::Label::textColourId, external && ! connected ? palette::danger : palette::muted);
}

void PluginEditor::refreshMeters(bool snap)
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float elapsed = static_cast<float>((now - lastFrame) * 0.001);
    lastFrame = now;

    needle.update(processor.getGainReductionDb(), juce::jlimit(0.0f, 0.25f, elapsed), snap);
    needle.repaint();
    inputBars.setReading(processor.getInputMeter());
    outputBars.setReading(processor.getOutputMeter());
}

void PluginEditor::timerCallback()
{
    refreshMeters();
    updateKeyStatus();
}

void PluginEditor::paint(juce::Graphics& g)
{
    g.fillAll(palette::canvas);

    const float scale = static_cast<float>(getWidth()) / static_cast<float>(baseWidth);
    auto header = getLocalBounds().removeFromTop(juce::roundToInt(44.0f * scale)).toFloat();

    g.setColour(palette::card);
    g.fillRect(header);
    g.setColour(palette::grid);
    g.drawHorizontalLine(static_cast<int>(header.getBottom()) - 1, 0.0f, static_cast<float>(getWidth()));

    auto titleArea = header.reduced(16.0f * scale, 0.0f);
    g.setFont(juce::Font(18.0f * scale, juce::Font::bold));
    g.setColour(palette::muted);
    const juce::String brand = "LINDIR";
    g.drawText(brand, titleArea, juce::Justification::centredLeft, false);
    const float brandWidth = juce::Font(18.0f * scale, juce::Font::bold).getStringWidthFloat(brand + " ");
    g.setColour(palette::ivory);
    g.drawText("G BUS", titleArea.withTrimmedLeft(brandWidth), juce::Justification::centredLeft, false);
    g.setColour(palette::copper);
    g.setFont(juce::Font(11.0f * scale));
    g.drawText("stereo bus compressor", titleArea.withTrimmedLeft(brandWidth + 64.0f * scale),
               juce::Justification::centredLeft, false);

    // Knob row card.
    if (! knobs.empty())
    {
        auto first = knobs.front().label->getBounds();
        auto last = knobs.back().slider->getBounds();
        auto row = first.getUnion(last).toFloat().expanded(8.0f * scale, 6.0f * scale);
        g.setColour(palette::plot);
        g.fillRoundedRectangle(row, 8.0f * scale);
        g.setColour(palette::grid);
        g.drawRoundedRectangle(row, 8.0f * scale, 1.0f);
    }
}

void PluginEditor::resized()
{
    const float scale = static_cast<float>(getWidth()) / static_cast<float>(baseWidth);
    const auto px = [scale](float value) { return juce::roundToInt(value * scale); };

    if (sizeReady)
        processor.getState().apvts.state.setProperty("editorWidth", getWidth(), nullptr);

    auto area = getLocalBounds();
    auto header = area.removeFromTop(px(44.0f));
    header.reduce(px(14.0f), px(9.0f));
    bypass.setBounds(header.removeFromRight(px(86.0f)));
    header.removeFromRight(px(8.0f));
    externalKey.setBounds(header.removeFromRight(px(86.0f)));
    header.removeFromRight(px(8.0f));
    keyStatus.setFont(juce::Font(11.0f * scale));
    keyStatus.setBounds(header.removeFromRight(px(230.0f)));

    area.reduce(px(16.0f), px(14.0f));
    auto knobRow = area.removeFromBottom(px(150.0f));
    area.removeFromBottom(px(16.0f));

    // Meter row: input bars, needle, output bars.
    const int barsWidth = px(42.0f);
    inputBars.setBounds(area.removeFromLeft(barsWidth));
    outputBars.setBounds(area.removeFromRight(barsWidth));
    area.reduce(px(18.0f), 0);
    needle.setBounds(area);

    // Knob row.
    knobRow.reduce(px(8.0f), px(6.0f));
    const int count = static_cast<int>(knobs.size());
    const int cell = count > 0 ? knobRow.getWidth() / count : 0;

    for (int index = 0; index < count; ++index)
    {
        auto column = knobRow.withX(knobRow.getX() + index * cell).withWidth(cell);
        auto& knob = knobs[static_cast<size_t>(index)];
        knob.label->setFont(juce::Font(11.0f * scale, juce::Font::bold));
        knob.label->setBounds(column.removeFromTop(px(20.0f)));
        knob.slider->setTextBoxStyle(juce::Slider::TextBoxBelow, false, cell - px(8.0f), px(22.0f));
        knob.slider->setBounds(column.reduced(px(4.0f), 0));
    }
}

} // namespace lindirg
