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

// Panel geometry in base units. Each section's controls are placed from the
// section's top, so a section can move without touching its contents.
constexpr float compressorTop = 236.0f;
constexpr float keyTop = 596.0f;
constexpr float outputTop = 712.0f;
constexpr float fadeTop = 832.0f;
constexpr float analogTop = 952.0f;
constexpr float leftColumn = 104.0f;
constexpr float rightColumn = 256.0f;
constexpr float centreColumn = 180.0f;
const juce::Rectangle<float> meterArea { 70.0f, 62.0f, 220.0f, 150.0f };
const juce::Rectangle<float> compressorFrame { 26.0f, compressorTop, 308.0f, 340.0f };
const juce::Rectangle<float> keyFrame { 26.0f, keyTop, 308.0f, 98.0f };
const juce::Rectangle<float> outputFrame { 26.0f, outputTop, 308.0f, 102.0f };
const juce::Rectangle<float> fadeFrame { 26.0f, fadeTop, 308.0f, 102.0f };
const juce::Rectangle<float> analogFrame { 26.0f, analogTop, 308.0f, 102.0f };
constexpr float barTop = 1070.0f;
constexpr float barHeight = 24.0f;

double nowMs()
{
    return juce::Time::getMillisecondCounterHiRes();
}
} // namespace

// Tells the history when the user touches the editor, so the edits that
// follow count as theirs and not as host automation.
class PluginEditor::ActivityListener : public juce::MouseListener
{
public:
    explicit ActivityListener(ParameterHistory& historyIn) : history(historyIn) {}

    void mouseDown(const juce::MouseEvent&) override { history.noteUserActivity(nowMs()); }
    void mouseDrag(const juce::MouseEvent&) override { history.noteUserActivity(nowMs()); }
    void mouseUp(const juce::MouseEvent&) override { history.noteUserActivity(nowMs()); }
    void mouseDoubleClick(const juce::MouseEvent&) override { history.noteUserActivity(nowMs()); }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override { history.noteUserActivity(nowMs()); }

private:
    ParameterHistory& history;
};

void PluginEditor::BarButton::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    const auto bounds = getLocalBounds().toFloat();
    const float radius = bounds.getHeight() * 0.18f;
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(bounds.translated(0.0f, 1.0f), radius);
    g.setColour(down ? juce::Colour(0xff1b1b1c) : (highlighted ? juce::Colour(0xff2e2f31) : juce::Colour(0xff252627)));
    g.fillRoundedRectangle(bounds.reduced(0.5f), radius);
    g.setColour(engrave.withAlpha(isEnabled() ? 0.92f : 0.3f));
    g.setFont(juce::Font(bounds.getHeight() * 0.46f, juce::Font::bold));
    g.drawFittedText(getButtonText(), getLocalBounds().reduced(juce::roundToInt(bounds.getHeight() * 0.25f), 0),
                     juce::Justification::centred, 1, 0.8f);
}

PluginEditor::PluginEditor(LindirGBusAudioProcessor& owner)
    : AudioProcessorEditor(owner), processor(owner)
{
    setLookAndFeel(&look);

    const float left = leftColumn;
    const float right = rightColumn;

    addKnob(ParameterIDs::threshold, "THRESHOLD", { left, compressorTop + 54.0f },
            "Level where compression starts, in dBFS. Set for 10:1; 4:1 and 2:1 start lower, as on the console.",
            legendsAt(ParameterIDs::threshold, { { -40.0f, "-40" }, { -20.0f, "-20" }, { 0.0f, "0" } }), 11, " dB");
    addKnob(ParameterIDs::makeup, "MAKE-UP", { right, compressorTop + 54.0f },
            "Gain after the compressor. It goes to the audio VCAs only, so it never changes how hard the compressor works.",
            legendsAt(ParameterIDs::makeup, { { -10.0f, "-10" }, { 5.0f, "+5" }, { 20.0f, "+20" } }), 11, " dB");
    // Attack and release turn freely. The marks are the console's switch
    // positions, and the extended ones, on a logarithmic scale.
    addKnob(ParameterIDs::attackTime, "ATTACK  ms", { left, compressorTop + 162.0f },
            "Attack time constant, anywhere from 0.1 to 30 ms. The marks are the console's six positions. In the feedback loop the effective attack is faster: about the setting divided by the ratio.",
            legendsAt(ParameterIDs::attackTime, { { 0.1f, ".1" }, { 0.3f, ".3" }, { 1.0f, "1" }, { 3.0f, "3" }, { 10.0f, "10" }, { 30.0f, "30" } }),
            0, "", marksAt(ParameterIDs::attackTime, { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 20.0f, 30.0f }));
    addKnob(ParameterIDs::releaseTime, "RELEASE  s", { right, compressorTop + 162.0f },
            "Release time constant, anywhere from 0.1 to 1.2 s. At the top, Auto: the console's stacked network, 43 ms after short peaks, up to 5 s after sustained compression.",
            legendsAt(ParameterIDs::releaseTime, { { 0.1f, ".1" }, { 0.3f, ".3" }, { 0.6f, ".6" }, { 1.2f, "1.2" }, { lindirg::releaseTimeAuto, "AUTO" } }),
            0, "", marksAt(ParameterIDs::releaseTime, { 0.1f, 0.3f, 0.4f, 0.6f, 0.8f, 1.2f, lindirg::releaseTimeAuto }));
    addKnob(ParameterIDs::ratio, "RATIO", { left, compressorTop + 270.0f },
            "2:1, 4:1, or 10:1. Lower ratios lower the effective threshold and soften the knee, so loudness stays similar.",
            { { 0.0f, "2" }, { 0.5f, "4" }, { 1.0f, "10" } }, 3);
    // Extended: its own ratio knob in the same place, shown instead of the
    // console's while EXT is lit, and Range.
    addKnob(ParameterIDs::extendedRatio, "RATIO", { left - 20.0f, compressorTop + 270.0f },
            "Extended ratio: 1.5:1, 2:1, 3:1, 4:1, 10:1, 20:1, and Limit (50:1). The extra ratios are not measured on a console; their threshold and knee follow the measured ones.",
            { { 0.0f, "1.5" }, { 1.0f / 6.0f, "2" }, { 2.0f / 6.0f, "3" }, { 3.0f / 6.0f, "4" }, { 4.0f / 6.0f, "10" }, { 5.0f / 6.0f, "20" }, { 1.0f, "LIM" } }, 7);
    addKnob(ParameterIDs::range, "RANGE  dB", { centreColumn - 6.0f, compressorTop + 270.0f },
            "Most reduction the compressor applies, 1 to 20 dB. At the top, Off.",
            legendsAt(ParameterIDs::range, { { 1.0f, "1" }, { 10.0f, "10" }, { 20.0f, "20" }, { lindirg::rangeOff, "OFF" } }), 11, "");

    addKnob(ParameterIDs::sidechainHighPass, "SC HPF  Hz", { left, keyTop + 40.0f },
            "High-pass on the detector only, so low end drives the compressor less. Off, or 20 to 500 Hz.",
            legendsAt(ParameterIDs::sidechainHighPass,
                      { { sidechainHighPassOff, "OFF" }, { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" } }),
            11, "");
    addKnob(ParameterIDs::stereoMode, "STEREO", { right, keyTop + 40.0f },
            "How a stereo key drives the gain. LINK: the louder channel sets one gain for both, as on the console. SUM: the detector hears left plus right. DUAL: each channel has its own detector and gain. M/S: mid and side are compressed separately.",
            { { 0.0f, "LINK" }, { 1.0f / 3.0f, "SUM" }, { 2.0f / 3.0f, "DUAL" }, { 1.0f, "M/S" } }, 4);
    addKnob(ParameterIDs::mix, "MIX  %", { left, outputTop + 40.0f },
            "Blend of the dry input and the compressed signal. 0% is the dry input. With PAR lit, the dry input stays at full level and Mix adds the compressed signal to it.",
            legendsAt(ParameterIDs::mix, { { 0.0f, "0" }, { 50.0f, "50" }, { 100.0f, "100" } }), 11, "%");
    addKnob(ParameterIDs::outputTrim, "TRIM  dB", { right, outputTop + 40.0f },
            "Output level after everything else, -18 to +18 dB, for matching the level with IN off. Bypassed with the compressor.",
            legendsAt(ParameterIDs::outputTrim, { { -18.0f, "-18" }, { 0.0f, "0" }, { 18.0f, "+18" } }), 11, " dB");
    addKnob(ParameterIDs::fadeRate, "RATE  s", { left, fadeTop + 40.0f },
            "Auto-fade time, 1 to 60 s. The fade is linear in dB.",
            legendsAt(ParameterIDs::fadeRate, { { 1.0f, "1" }, { 3.0f, "3" }, { 10.0f, "10" }, { 30.0f, "30" }, { 60.0f, "60" } }), 11, " s");
    addKnob(ParameterIDs::headroom, "HEADROOM  dB", { left, analogTop + 40.0f },
            "The console's input stage, VCA, and output stage. The number is how far above 0 dBu (-18 dBFS) they clip, so less headroom is more colour. Clean leaves them out.",
            { { 0.0f, "CLEAN" }, { 1.0f / 7.0f, "28" }, { 4.0f / 7.0f, "16" }, { 1.0f, "4" } }, 8);
    addKnob(ParameterIDs::oversampling, "OVERSAMPLE", { right, analogTop + 40.0f },
            "Runs the detector and the gain stage at 2 or 4 times the host rate, so fast peaks are read in full and fast gain moves do not alias. Adds a few samples of latency, which Logic compensates.",
            { { 0.0f, "OFF" }, { 0.5f, "2x" }, { 1.0f, "4x" } }, 3);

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

    extendedButton.getProperties().set(KnobLook::lampProperty, "ffd8d8d8");
    extendedButton.setTooltip("Lit: Extended. Ratio gains the positions SSL added in later versions, and Range caps the reduction. Off: the console's ratio switch. Attack and release turn freely either way.");
    addAndMakeVisible(extendedButton);
    extendedAttachment = std::make_unique<juce::ParameterAttachment>(
        *processor.getState().apvts.getParameter(ParameterIDs::extended),
        [this](float value) { showExtended(value >= 0.5f); });
    extendedButton.onClick = [this] { processor.setExtended(! processor.getState().isExtended()); };
    extendedAttachment->sendInitialUpdate();

    parallel.getProperties().set(KnobLook::lampProperty, "ffd8d8d8");
    parallel.setClickingTogglesState(true);
    parallel.setTooltip("Lit: parallel mix. The dry input stays at full level and Mix adds the compressed signal. Off: Mix blends the two.");
    addAndMakeVisible(parallel);
    parallelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getState().apvts, ParameterIDs::mixMode, parallel);

    noiseButton.getProperties().set(KnobLook::lampProperty, "ffd8d8d8");
    noiseButton.setClickingTogglesState(true);
    noiseButton.setTooltip("Lit: adds a very low console noise floor, about -106 dBFS on each side. It is faded with Auto Fade and left out when IN is off.");
    addAndMakeVisible(noiseButton);
    noiseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getState().apvts, ParameterIDs::noise, noiseButton);

    legacy.getProperties().set(KnobLook::lampProperty, "ffd8d8d8");
    legacy.setClickingTogglesState(true);
    legacy.setTooltip("Lit: the v0.1 engine (feed-forward, 6 dB knee). Off: the console model. Sessions from v0.1 open lit.");
    addAndMakeVisible(legacy);
    legacyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getState().apvts, ParameterIDs::model, legacy);

    // Undo, redo, A/B, and presets along the bottom.
    undoButton.setTooltip("Undo the last change (Cmd+Z).");
    redoButton.setTooltip("Redo (Shift+Cmd+Z).");
    compareButton.setTooltip("Switch between two settings, A and B. Each is kept with the session.");
    presetButton.setTooltip("Load, save, or delete a preset.");
    undoButton.onClick = [this] { undo(); };
    redoButton.onClick = [this] { redo(); };
    compareButton.onClick = [this]
    {
        processor.getCompare().toggle();
        refreshBar();
    };
    compareCopyButton.onClick = [this]
    {
        processor.getCompare().copyActiveToOther();
        refreshBar();
    };
    presetButton.onClick = [this] { showPresetMenu(); };

    for (auto* button : { &undoButton, &redoButton, &compareButton, &compareCopyButton, &presetButton })
        addAndMakeVisible(*button);

    activity = std::make_unique<ActivityListener>(processor.getHistory());
    addMouseListener(activity.get(), true);
    setWantsKeyboardFocus(true);
    refreshBar();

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
    removeMouseListener(activity.get());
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

std::vector<float> PluginEditor::marksAt(const char* parameterId, std::initializer_list<float> values) const
{
    std::vector<float> result;

    if (auto* parameter = processor.getState().apvts.getParameter(parameterId))
        for (const float value : values)
            result.push_back(parameter->convertTo0to1(value));

    return result;
}

void PluginEditor::addKnob(const char* parameterId, const juce::String& caption, juce::Point<float> centre,
                           const juce::String& tooltip, std::vector<Legend> legends, int dots, const juce::String& suffix,
                           std::vector<float> marks)
{
    Knob knob;
    knob.parameterId = parameterId;
    knob.caption = caption;
    knob.centre = centre;
    knob.legends = std::move(legends);
    knob.dots = dots;
    knob.marks = std::move(marks);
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
    processor.getHistory().poll(nowMs(), processor.isHostPlaying());
    refreshBar();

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

    std::vector<float> positions = knob.marks;

    for (int index = 0; index < knob.dots; ++index)
        positions.push_back(knob.dots > 1 ? static_cast<float>(index) / static_cast<float>(knob.dots - 1) : 0.0f);

    for (const float position : positions)
    {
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
    paintSection(g, keyFrame, "KEY", scale);
    paintSection(g, outputFrame, "OUTPUT", scale);
    paintSection(g, fadeFrame, "FADE", scale);
    paintSection(g, analogFrame, "ANALOG", scale);

    for (const auto& knob : knobs)
        if (knob.slider->isVisible())
            paintKnobScale(g, knob, scale);

    // Legends under the small switches.
    g.setFont(juce::Font(9.5f * scale, juce::Font::bold));
    g.setColour(engrave.withAlpha(0.85f));
    const auto legendUnder = [&](const juce::Component& button, const juce::String& text)
    {
        const auto bounds = button.getBounds().toFloat();
        g.drawText(text, juce::Rectangle<float>(70.0f * scale, 12.0f * scale).withCentre({ bounds.getCentreX(), bounds.getBottom() + 9.0f * scale }),
                   juce::Justification::centred, false);
    };
    legendUnder(legacy, "MODEL");
    legendUnder(parallel, "MIX MODE");
    legendUnder(noiseButton, "NOISE");
    legendUnder(extendedButton, "EXTENDED");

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

    inButton.setBounds(scaled(juce::Rectangle<float>(58.0f, 58.0f).withCentre({ rightColumn, compressorTop + 270.0f })));
    externalKey.setBounds(scaled(juce::Rectangle<float>(34.0f, 34.0f).withCentre({ centreColumn, keyTop + 34.0f })));
    autoFade.setBounds(scaled(juce::Rectangle<float>(50.0f, 50.0f).withCentre({ rightColumn, fadeTop + 40.0f })));
    legacy.setBounds(scaled(juce::Rectangle<float>(28.0f, 28.0f).withCentre({ centreColumn, fadeTop + 32.0f })));
    extendedButton.setBounds(scaled(juce::Rectangle<float>(26.0f, 26.0f).withCentre({ centreColumn, compressorTop + 150.0f })));
    parallel.setBounds(scaled(juce::Rectangle<float>(28.0f, 28.0f).withCentre({ centreColumn, outputTop + 32.0f })));
    noiseButton.setBounds(scaled(juce::Rectangle<float>(34.0f, 28.0f).withCentre({ centreColumn, analogTop + 32.0f })));

    // The bar: undo and redo, the A/B pair, then presets in what is left.
    float x = 26.0f;
    const auto place = [&](juce::Button& button, float width, float gapAfter)
    {
        button.setBounds(scaled({ x, barTop, width, barHeight }));
        x += width + gapAfter;
    };
    place(undoButton, 46.0f, 4.0f);
    place(redoButton, 46.0f, 12.0f);
    place(compareButton, 28.0f, 4.0f);
    place(compareCopyButton, 40.0f, 12.0f);
    place(presetButton, 334.0f - x, 0.0f);
    texture = {};
}

void PluginEditor::showExtended(bool on)
{
    extendedButton.setToggleState(on, juce::dontSendNotification);

    for (auto& knob : knobs)
    {
        const bool console = knob.parameterId == ParameterIDs::ratio;
        const bool extra = knob.parameterId == ParameterIDs::extendedRatio || knob.parameterId == ParameterIDs::range;

        if (console)
            knob.slider->setVisible(! on);
        else if (extra)
            knob.slider->setVisible(on);
    }

    repaint();
}

void PluginEditor::refreshBar()
{
    auto& history = processor.getHistory();

    if (undoButton.isEnabled() != history.canUndo())
        undoButton.setEnabled(history.canUndo());

    if (redoButton.isEnabled() != history.canRedo())
        redoButton.setEnabled(history.canRedo());

    const auto slot = processor.getCompare().active();
    const juce::String from = CompareSlots::name(slot);
    const juce::String to = CompareSlots::name(CompareSlots::other(slot));

    if (compareButton.getButtonText() != from)
    {
        compareButton.setButtonText(from);
        compareCopyButton.setButtonText(from + ">" + to);
        compareCopyButton.setTooltip("Copy " + from + " to " + to + ".");
    }

    const auto name = processor.getPresetName();
    const juce::String text = name.isNotEmpty() ? name : juce::String("PRESETS");

    if (presetButton.getButtonText() != text)
        presetButton.setButtonText(text);
}

bool PluginEditor::undo()
{
    const bool moved = processor.getHistory().undo(nowMs());
    refreshBar();
    return moved;
}

bool PluginEditor::redo()
{
    const bool moved = processor.getHistory().redo(nowMs());
    refreshBar();
    return moved;
}

bool PluginEditor::keyPressed(const juce::KeyPress& key)
{
    processor.getHistory().noteUserActivity(nowMs());
    const auto modifiers = key.getModifiers();
    const bool z = key.getKeyCode() == 'z' || key.getKeyCode() == 'Z';

    if (z && modifiers.isCommandDown() && ! modifiers.isAltDown())
    {
        if (modifiers.isShiftDown())
            redo();
        else
            undo();

        return true;
    }

    return false;
}

void PluginEditor::showPresetMenu()
{
    auto& library = processor.getPresets();
    const auto current = processor.getPresetName();
    const auto names = library.names();
    juce::PopupMenu menu;

    if (names.isEmpty())
        menu.addItem("No saved presets", false, false, [] {});

    for (const auto& name : names)
        menu.addItem(name, true, name == current, [this, name]
                     {
                         processor.loadPreset(name);
                         refreshBar();
                     });

    menu.addSeparator();

    if (current.isNotEmpty())
        menu.addItem("Save \"" + current + "\"", [this, current] { processor.savePreset(current); });

    menu.addItem("Save As...", [this] { askPresetName(); });

    if (current.isNotEmpty() && library.exists(current))
        menu.addItem("Delete \"" + current + "\"", [this, current]
                     {
                         processor.getPresets().remove(current);
                         refreshBar();
                     });

    menu.addSeparator();
    menu.addItem("Default Settings", [this]
                 {
                     processor.loadDefaultState();
                     refreshBar();
                 });
    menu.addItem("Show Preset Folder", [this]
                 {
                     auto folder = processor.getPresets().folder();
                     folder.createDirectory();
                     folder.revealToUser();
                 });

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetButton));
}

void PluginEditor::askPresetName()
{
    auto* window = new juce::AlertWindow("Save Preset", "Name for this preset:", juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor("name", processor.getPresetName());
    window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<PluginEditor> safe(this);
    window->enterModalState(true, juce::ModalCallbackFunction::create([safe, window](int result)
                                                                      {
                                                                          if (result == 1 && safe != nullptr)
                                                                          {
                                                                              const auto name = window->getTextEditorContents("name").trim();

                                                                              if (name.isNotEmpty() && ! safe->processor.savePreset(name))
                                                                                  juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                                                                                         "Save Preset",
                                                                                                                         "The preset could not be written to "
                                                                                                                             + safe->processor.getPresets().folder().getFullPathName());

                                                                              safe->refreshBar();
                                                                          }
                                                                      }),
                            true);
}

} // namespace lindirg
