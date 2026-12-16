// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TestHelpers.h"
#include "UI/PluginEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using lindirg::NeedleMeter;
namespace ids = lindirg::ParameterIDs;

TEST_CASE("Needle rests left at 0 dB and swings right to full scale")
{
    CHECK(NeedleMeter::angleFor(0.0f) < 0.0f);
    CHECK(NeedleMeter::angleFor(NeedleMeter::fullScaleDb) == Approx(-NeedleMeter::angleFor(0.0f)));
    CHECK(NeedleMeter::angleFor(NeedleMeter::fullScaleDb * 0.5f) == Approx(0.0f).margin(1.0e-6));
    CHECK(NeedleMeter::angleFor(40.0f) == NeedleMeter::angleFor(NeedleMeter::fullScaleDb));
    CHECK(NeedleMeter::angleFor(-3.0f) == NeedleMeter::angleFor(0.0f));
}

TEST_CASE("Needle rises over its rise time and holds a peak")
{
    NeedleMeter needle;
    needle.update(0.0f, 0.0f, true);

    for (int frame = 0; frame < 30; ++frame)
        needle.update(10.0f, NeedleMeter::riseSeconds / 30.0f);

    CHECK(needle.needleDb() == Approx(10.0f * (1.0f - std::exp(-1.0f))).epsilon(0.01));

    for (int frame = 0; frame < 300; ++frame)
        needle.update(0.0f, 1.0f / 30.0f);

    CHECK(needle.needleDb() < 0.01f);
    CHECK(needle.peakHoldDb() == Approx(10.0f * (1.0f - std::exp(-1.0f))).epsilon(0.01));
    needle.clearPeak();
    CHECK(needle.peakHoldDb() < 0.01f);
    needle.update(std::numeric_limits<float>::quiet_NaN(), 0.1f);
    CHECK(std::isfinite(needle.needleDb()));
}

TEST_CASE("Editor builds every control, and switches step like the console")
{
    lindirg::LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> base(processor.createEditor());
    auto* editor = dynamic_cast<lindirg::PluginEditor*>(base.get());
    REQUIRE(editor != nullptr);
    CHECK(editor->getWidth() == lindirg::PluginEditor::baseWidth);
    CHECK(editor->getHeight() == lindirg::PluginEditor::baseHeight);

    const struct
    {
        const char* id;
        int steps;
    } expected[] = {
        { ids::threshold, 0 }, { ids::ratio, 3 },  { ids::attackTime, 0 },      { ids::releaseTime, 0 },
        { ids::makeup, 0 },    { ids::mix, 0 },    { ids::sidechainHighPass, 0 }, { ids::fadeRate, 0 },
        { ids::oversampling, 3 }, { ids::headroom, 8 },
    };

    for (const auto& control : expected)
    {
        INFO(control.id);
        auto* knob = editor->findKnob(control.id);
        REQUIRE(knob != nullptr);
        CHECK(lindirg::KnobLook::switchSteps(*knob) == control.steps);
    }

    // The ratio knob reads and writes the parameter.
    auto* ratio = editor->findKnob(ids::ratio);
    ratio->setValue(2.0, juce::sendNotificationSync);
    CHECK(processor.getState().getRatio() == 10.0f);
    CHECK(ratio->getTextFromValue(ratio->getValue()) == "10:1");

    auto* threshold = editor->findKnob(ids::threshold);
    CHECK(threshold->getTextFromValue(-12.0) == "-12.0 dB");

    testing::setParameter(processor, ids::releaseTime, lindirg::releaseTimeAuto);
    CHECK(editor->findKnob(ids::releaseTime)->getTextFromValue(editor->findKnob(ids::releaseTime)->getValue()) == "Auto");
}

TEST_CASE("Editor resizes at a fixed aspect and keeps its width in the session")
{
    lindirg::LindirGBusAudioProcessor processor;
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        editor->setSize(540, 540 * lindirg::PluginEditor::baseHeight / lindirg::PluginEditor::baseWidth);
        CHECK(static_cast<int>(processor.getState().apvts.state.getProperty("editorWidth")) == 540);
    }

    std::unique_ptr<juce::AudioProcessorEditor> reopened(processor.createEditor());
    CHECK(reopened->getWidth() == 540);
    CHECK(reopened->getHeight() == 540 * lindirg::PluginEditor::baseHeight / lindirg::PluginEditor::baseWidth);

    // A paint at an odd size must not throw or assert.
    reopened->setSize(281, 281 * lindirg::PluginEditor::baseHeight / lindirg::PluginEditor::baseWidth);
    auto image = reopened->createComponentSnapshot(reopened->getLocalBounds());
    CHECK(image.isValid());
}

TEST_CASE("IN lights while the compressor is in and drives bypass")
{
    lindirg::LindirGBusAudioProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> base(processor.createEditor());
    auto* editor = dynamic_cast<lindirg::PluginEditor*>(base.get());
    REQUIRE(editor != nullptr);
    auto& in = editor->getInButton();
    CHECK(in.getToggleState());
    CHECK_FALSE(processor.getState().isBypassed());

    // What a click does: the button toggles, then its handler runs.
    in.setToggleState(false, juce::dontSendNotification);
    in.onClick();
    CHECK_FALSE(in.getToggleState());
    CHECK(processor.getState().isBypassed());

    testing::setParameter(processor, ids::bypass, 0.0f);
    CHECK(in.getToggleState());
}
