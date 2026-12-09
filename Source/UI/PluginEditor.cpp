// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PluginEditor.h"

#include <cmath>

namespace lindirg
{
namespace
{
const juce::Colour panelTop { 0xff45464a };
const juce::Colour panelBottom { 0xff38393c };
const juce::Colour engrave { 0xffeeeeea };
constexpr float knobRadius = 23.0f; // base units
constexpr float startAngle = juce::MathConstants<float>::pi * 1.25f;
constexpr float endAngle = juce::MathConstants<float>::pi * 2.75f;

// Panel geometry in base units (360 x 830).
const juce::Rectangle<float> meterArea { 70.0f, 62.0f, 220.0f, 150.0f };
const juce::Rectangle<float> compressorFrame { 26.0f, 236.0f, 308.0f, 340.0f };
const juce::Rectangle<float> keyFrame { 26.0f, 596.0f, 308.0f, 98.0f };
const juce::Rectangle<float> fadeFrame { 26.0f, 712.0f, 308.0f, 102.0f };
} // namespace

PluginEditor::PluginEditor(LindirGBusAudioProcessor& owner)
    : AudioProcessorEditor(owner), processor(owner)
{
    setLookAndFeel(&look);

    const float left = 104.0f;
    const float right = 256.0f;

    addKnob(ParameterIDs::threshold, "THRESHOLD", { left, 290.0f },
            "Level where compression starts, in dBFS. Set for 10:1; 4:1 and 2:1 start lower, as on the console.",
            legendsAt(ParameterIDs::threshold, { { -40.0f, "-40" }, { -20.0f, "-20" }, { 0.0f, "0" } }), 11, " dB");
    addKnob(ParameterIDs::makeup, "MAKE-UP", { right, 290.0f },
            "Gain after the compressor. It goes to the audio VCAs only, so it never changes how hard the compressor works.",
            legendsAt(ParameterIDs::makeup, { { -10.0f, "-10" }, { 5.0f, "+5" }, { 20.0f, "+20" } }), 11, " dB");
    addKnob(ParameterIDs::attack, "ATTACK  ms", { left, 398.0f },
            "Attack time constant. In the feedback loop the effective attack is faster: about the setting divided by the ratio.",
            { { 0.0f, ".1" }, { 0.2f, ".3" }, { 0.4f, "1" }, { 0.6f, "3" }, { 0.8f, "10" }, { 1.0f, "30" } }, 6);
    addKnob(ParameterIDs::release, "RELEASE  s", { right, 398.0f },
            "Release time constant. Auto is the console's stacked network: 43 ms after short peaks, up to 5 s after sustained compression.",
            { { 0.0f, ".1" }, { 0.25f, ".3" }, { 0.5f, ".6" }, { 0.75f, "1.2" }, { 1.0f, "AUTO" } }, 5);
    addKnob(ParameterIDs::ratio, "RATIO", { left, 506.0f },
            "2:1, 4:1, or 10:1. Lower ratios lower the effective threshold and soften the knee, so loudness stays similar.",
            { { 0.0f, "2" }, { 0.5f, "4" }, { 1.0f, "10" } }, 3);
    addKnob(ParameterIDs::sidechainFilter, "SC HPF  Hz", { left, 636.0f },
            "High-pass on the detector only, so low end drives the compressor less.",
            { { 0.0f, "OFF" }, { 0.25f, "60" }, { 0.5f, "90" }, { 0.75f, "150" }, { 1.0f, "250" } }, 5);
    addKnob(ParameterIDs::mix, "MIX  %", { right, 636.0f },
            "Blend of the dry input and the compressed signal. 0% is the dry input.",
            legendsAt(ParameterIDs::mix, { { 0.0f, "0" }, { 50.0f, "50" }, { 100.0f, "100" } }), 11, "%");
    addKnob(ParameterIDs::fadeRate, "RATE  s", { left, 752.0f },
            "Auto-fade time, 1 to 60 s. The fade is linear in dB.",
            legendsAt(ParameterIDs::fadeRate, { { 1.0f, "1" }, { 3.0f, "3" }, { 10.0f, "10" }, { 30.0f, "30" }, { 60.0f, "60" } }), 11, " s");

    addAndMakeVisible(needle);
    needle.setTooltip("Gain reduction, 0 to 20 dB. The amber tick is the held peak; click to clear it.");

    // IN lights while the compressor is in. It drives the bypass parameter,
    // the same switch as the host's bypass.
    inButton.getProperties().set(KnobLook::lampProperty, "ffffe7a0");
    inButton.setTooltip("Compressor in. Off passes the input through untouched.");
    inButton.setClickingTogglesState(true);
    addAndMakeVisible(inButton);
    inAttachment = std::make_unique<juce::ParameterAttachment>(
        *processor.getState().apvts.getParameter(ParameterIDs::bypass),
        [this](float value) { inButton.setToggleState(value < 0.5f, juce::dontSendNotification); });
    inButton.onClick = [this] { inAttachment->setValueAsCompleteGesture(inButton.getToggleState() ? 0.0f : 1.0f); };
    inAttachment->sendInitialUpdate();

    externalKey.getProperties().set(KnobLook::lampProperty, "ff9fd0ff");
    externalKey.setClickingTogglesState(true);
    externalKey.setTooltip("Key the detector from the Audio Unit sidechain. With no sidechain routed it uses this track, and the dot below turns red.");
    addAndMakeVisible(externalKey);
    keyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getState().apvts, ParameterIDs::sidechainSource, externalKey);

    autoFade.getProperties().set(KnobLook::lampProperty, "ffffc070");
    autoFade.setClickingTogglesState(true);
    autoFade.setTooltip("Fade the output down over the rate; press again to fade back up.");
    addAndMakeVisible(autoFade);
    fadeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getState().apvts, ParameterIDs::autoFade, autoFade);

    legacy.getProperties().set(KnobLook::lampProperty, "ffd8d8d8");
    legacy.setClickingTogglesState(true);
    legacy.setTooltip("Lit: the v0.1 engine (feed-forward, 6 dB knee). Off: the console model. Sessions from v0.1 open lit.");
    addAndMakeVisible(legacy);
    legacyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getState().apvts, ParameterIDs::model, legacy);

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

    lastFrame = juce::Time::getMillisecondCounterHiRes();
    startTimerHz(frameRate);
}

PluginEditor::~PluginEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

std::vector<PluginEditor::Legend> PluginEditor::legendsAt(const char* parameterId,
                                                          std::initializer_list<std::pair<float, const char*>> values) const
{
    std::vector<Legend> result;

    if (auto* parameter = processor.getState().apvts.getParameter(parameterId))
        for (const auto& [value, text] : values)
            result.push_back({ parameter->convertTo0to1(value), text });

    return result;
}

void PluginEditor::addKnob(const char* parameterId, const juce::String& caption, juce::Point<float> centre,
                           const juce::String& tooltip, std::vector<Legend> legends, int dots, const juce::String& suffix)
{
    Knob knob;
    knob.parameterId = parameterId;
    knob.caption = caption;
    knob.centre = centre;
    knob.legends = std::move(legends);
    knob.dots = dots;
    knob.slider = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
    knob.slider->setRotaryParameters(startAngle, endAngle, true);
    knob.slider->setTooltip(tooltip);
    knob.slider->setName(caption);
    knob.slider->setTextValueSuffix(suffix);
    knob.slider->setPopupDisplayEnabled(true, true, this);
    addAndMakeVisible(*knob.slider);
    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getState().apvts, parameterId, *knob.slider);

    // Double-click returns to the default.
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

void PluginEditor::refreshMeters(bool snap)
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float elapsed = static_cast<float>((now - lastFrame) * 0.001);
    lastFrame = now;
    needle.update(processor.takeGainReductionPeakDb(), juce::jlimit(0.0f, 0.25f, elapsed), snap);
    needle.repaint();
}

void PluginEditor::timerCallback()
{
    refreshMeters();

    const bool missing = processor.getState().getSidechainSource() == SidechainSource::external
                         && ! processor.isSidechainConnected();

    if (missing != keyMissing)
    {
        keyMissing = missing;
        repaint();
    }
}

void PluginEditor::buildTexture()
{
    const int width = std::max(1, getWidth());
    const int height = std::max(1, getHeight());
    texture = juce::Image(juce::Image::ARGB, width, height, true);
    juce::Graphics g(texture);
    g.setGradientFill(juce::ColourGradient(panelTop, 0.0f, 0.0f, panelBottom, 0.0f, static_cast<float>(height), false));
    g.fillAll();

    // A fine powder-coat grain, deterministic so renders repeat.
    juce::Random random(1991);
    juce::Image::BitmapData pixels(texture, juce::Image::BitmapData::readWrite);

    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const auto colour = pixels.getPixelColour(x, y);
            const float grain = (random.nextFloat() - 0.5f) * 0.06f;
            pixels.setPixelColour(x, y, grain > 0.0f ? colour.brighter(grain) : colour.darker(-grain));
        }
}

void PluginEditor::paintSection(juce::Graphics& g, juce::Rectangle<float> frame, const juce::String& title, float scale) const
{
    // Engraved bracket: the two sides, short hooks at the top, and the bottom
    // line broken for the title.
    const auto r = juce::Rectangle<float>(frame.getX() * scale, frame.getY() * scale, frame.getWidth() * scale, frame.getHeight() * scale);
    const float line = std::max(1.0f, 1.3f * scale);
    const float hook = 10.0f * scale;
    g.setColour(engrave.withAlpha(0.85f));
    g.drawLine(r.getX(), r.getY(), r.getX(), r.getBottom(), line);
    g.drawLine(r.getRight(), r.getY(), r.getRight(), r.getBottom(), line);
    g.drawLine(r.getX(), r.getY(), r.getX() + hook, r.getY(), line);
    g.drawLine(r.getRight() - hook, r.getY(), r.getRight(), r.getY(), line);

    const juce::Font font(11.5f * scale, juce::Font::bold);
    const float textWidth = font.getStringWidthFloat(title) + 12.0f * scale;
    g.drawLine(r.getX(), r.getBottom(), r.getCentreX() - textWidth * 0.5f, r.getBottom(), line);
    g.drawLine(r.getCentreX() + textWidth * 0.5f, r.getBottom(), r.getRight(), r.getBottom(), line);
    g.setFont(font);
    g.drawText(title, juce::Rectangle<float>(textWidth, 16.0f * scale).withCentre({ r.getCentreX(), r.getBottom() }),
               juce::Justification::centred, false);
}

void PluginEditor::paintKnobScale(juce::Graphics& g, const Knob& knob, float scale) const
{
    const juce::Point<float> centre { knob.centre.x * scale, knob.centre.y * scale };
    const float dotRadius = (knobRadius + 7.0f) * scale;
    const float legendRadius = (knobRadius + 17.0f) * scale;
    const float dot = std::max(1.2f, 1.6f * scale);
    g.setColour(engrave);

    for (int index = 0; index < knob.dots; ++index)
    {
        const float position = knob.dots > 1 ? static_cast<float>(index) / static_cast<float>(knob.dots - 1) : 0.0f;
        const auto point = centre.getPointOnCircumference(dotRadius, startAngle + position * (endAngle - startAngle));
        g.fillEllipse(point.x - dot, point.y - dot, dot * 2.0f, dot * 2.0f);
    }

    g.setFont(juce::Font(10.5f * scale, juce::Font::bold));

    for (const auto& legend : knob.legends)
    {
        const auto point = centre.getPointOnCircumference(legendRadius, startAngle + legend.position * (endAngle - startAngle));
        g.drawText(legend.text, juce::Rectangle<float>(40.0f * scale, 13.0f * scale).withCentre(point),
                   juce::Justification::centred, false);
    }

    g.setFont(juce::Font(11.5f * scale, juce::Font::bold));
    g.drawText(knob.caption, juce::Rectangle<float>(120.0f * scale, 14.0f * scale).withCentre({ centre.x, centre.y + (knobRadius + 24.0f) * scale }),
               juce::Justification::centred, false);
}

void PluginEditor::paint(juce::Graphics& g)
{
    if (texture.getWidth() != getWidth() || texture.getHeight() != getHeight())
        buildTexture();

    g.drawImageAt(texture, 0, 0);
    const float scale = static_cast<float>(getWidth()) / static_cast<float>(baseWidth);

    // Wordmark.
    g.setColour(engrave);
    g.setFont(juce::Font(13.0f * scale, juce::Font::bold).withExtraKerningFactor(0.35f));
    g.drawText("LINDIR", juce::Rectangle<float>(0.0f, 14.0f * scale, static_cast<float>(getWidth()), 16.0f * scale),
               juce::Justification::centred, false);
    g.setFont(juce::Font(22.0f * scale, juce::Font::bold).withExtraKerningFactor(0.08f));
    g.drawText("G  BUS", juce::Rectangle<float>(0.0f, 28.0f * scale, static_cast<float>(getWidth()), 26.0f * scale),
               juce::Justification::centred, false);

    paintSection(g, compressorFrame, "STEREO COMPRESSOR", scale);
    paintSection(g, keyFrame, "KEY  /  MIX", scale);
    paintSection(g, fadeFrame, "FADE", scale);

    for (const auto& knob : knobs)
        paintKnobScale(g, knob, scale);

    // Legend under the model switch.
    g.setFont(juce::Font(9.5f * scale, juce::Font::bold));
    g.setColour(engrave.withAlpha(0.85f));
    const auto legacyBounds = legacy.getBounds().toFloat();
    g.drawText("MODEL", juce::Rectangle<float>(60.0f * scale, 12.0f * scale).withCentre({ legacyBounds.getCentreX(), legacyBounds.getBottom() + 9.0f * scale }),
               juce::Justification::centred, false);

    // Sidechain status dot under EXT KEY.
    const auto key = externalKey.getBounds().toFloat();
    const float dot = 3.0f * scale;
    const juce::Point<float> at { key.getCentreX(), key.getBottom() + 9.0f * scale };
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillEllipse(juce::Rectangle<float>(dot * 2.6f, dot * 2.6f).withCentre(at));
    g.setColour(keyMissing ? juce::Colour(0xffff4a3a) : juce::Colour(0xff2a2a2a));
    g.fillEllipse(juce::Rectangle<float>(dot * 2.0f, dot * 2.0f).withCentre(at));
}

void PluginEditor::resized()
{
    const float scale = static_cast<float>(getWidth()) / static_cast<float>(baseWidth);
    const auto scaled = [scale](juce::Rectangle<float> r)
    {
        return juce::Rectangle<float>(r.getX() * scale, r.getY() * scale, r.getWidth() * scale, r.getHeight() * scale).toNearestInt();
    };

    if (sizeReady)
        processor.getState().apvts.state.setProperty("editorWidth", getWidth(), nullptr);

    needle.setBounds(scaled(meterArea));

    for (auto& knob : knobs)
    {
        const float size = knobRadius * 2.0f;
        knob.slider->setBounds(scaled(juce::Rectangle<float>(size, size).withCentre(knob.centre)));
    }

    inButton.setBounds(scaled(juce::Rectangle<float>(58.0f, 58.0f).withCentre({ 256.0f, 506.0f })));
    externalKey.setBounds(scaled(juce::Rectangle<float>(34.0f, 34.0f).withCentre({ 180.0f, 630.0f })));
    autoFade.setBounds(scaled(juce::Rectangle<float>(50.0f, 50.0f).withCentre({ 256.0f, 752.0f })));
    legacy.setBounds(scaled(juce::Rectangle<float>(28.0f, 28.0f).withCentre({ 180.0f, 744.0f })));
    texture = {};
}

} // namespace lindirg
