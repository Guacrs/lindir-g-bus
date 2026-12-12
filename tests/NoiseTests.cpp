// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// v0.3.4: the optional console noise floor.

#include "TestHelpers.h"
#include "UI/PluginEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using Catch::Approx;
using lindirg::ConsoleNoise;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
constexpr int blockSize = 512;

struct Stereo
{
    std::vector<float> left, right;
};

// Feeds silence and returns what comes out.
Stereo renderSilence(LindirGBusAudioProcessor& processor, int blocks)
{
    Stereo out;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, blockSize);

    for (int block = 0; block < blocks; ++block)
    {
        buffer.clear();
        processor.processBlock(buffer, midi);

        for (int sample = 0; sample < blockSize; ++sample)
        {
            out.left.push_back(buffer.getSample(0, sample));
            out.right.push_back(buffer.getSample(1, sample));
        }
    }

    return out;
}

double rmsDb(const std::vector<float>& signal, size_t from, size_t to)
{
    double sum = 0.0;

    for (size_t index = from; index < to; ++index)
        sum += static_cast<double>(signal[index]) * signal[index];

    return 10.0 * std::log10(sum / static_cast<double>(to - from));
}
} // namespace

TEST_CASE("Noise is off by default, also in older sessions")
{
    LindirGBusAudioProcessor processor;
    auto& state = processor.getState();
    CHECK_FALSE(state.isNoiseOn());

    testing::setParameter(processor, ids::noise, 1.0f);
    auto older = state.copyState();
    older.removeChild(older.getChildWithProperty("id", ids::noise), nullptr);
    older.setProperty("schemaVersion", 8, nullptr);
    LindirGBusAudioProcessor opened;
    opened.getState().replaceState(older);
    CHECK_FALSE(opened.getState().isNoiseOn());
    CHECK(static_cast<int>(opened.getState().copyState().getProperty("schemaVersion")) == lindirg::schemaVersion);

    // Off, silence stays exactly silent.
    LindirGBusAudioProcessor quiet;
    testing::prepare(quiet, 2, 48000.0, blockSize);
    const auto out = renderSilence(quiet, 20);

    for (size_t index = 0; index < out.left.size(); ++index)
    {
        REQUIRE(out.left[index] == 0.0f);
        REQUIRE(out.right[index] == 0.0f);
    }
}

TEST_CASE("Noise sits at its level on each side, uncorrelated, at any rate and oversampling")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
    {
        for (const float oversampling : { 0.0f, 1.0f, 2.0f })
        {
            LindirGBusAudioProcessor processor;
            testing::setParameter(processor, ids::noise, 1.0f);
            testing::setParameter(processor, ids::oversampling, oversampling);
            testing::prepare(processor, 2, rate, blockSize);
            const auto out = renderSilence(processor, 200);
            const size_t from = out.left.size() / 4;
            const size_t to = out.left.size();

            double cross = 0.0, left = 0.0, right = 0.0, mean = 0.0;

            for (size_t index = from; index < to; ++index)
            {
                cross += static_cast<double>(out.left[index]) * out.right[index];
                left += static_cast<double>(out.left[index]) * out.left[index];
                right += static_cast<double>(out.right[index]) * out.right[index];
                mean += out.left[index];
            }

            INFO("rate " << rate << " oversampling " << oversampling);
            CHECK(rmsDb(out.left, from, to) == Approx(ConsoleNoise::levelDbfs).margin(0.2));
            CHECK(rmsDb(out.right, from, to) == Approx(ConsoleNoise::levelDbfs).margin(0.2));
            CHECK(std::abs(cross / std::sqrt(left * right)) < 0.02);
            CHECK(std::abs(mean / static_cast<double>(to - from)) < 1.0e-7);
        }
    }
}

TEST_CASE("Noise is left out with IN off and faded down by Auto Fade")
{
    {
        LindirGBusAudioProcessor processor;
        testing::setParameter(processor, ids::noise, 1.0f);
        testing::setParameter(processor, ids::bypass, 1.0f);
        testing::prepare(processor, 2, 48000.0, blockSize);
        const auto out = renderSilence(processor, 20);

        for (const float value : out.left)
            REQUIRE(value == 0.0f);
    }

    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::noise, 1.0f);
    testing::setParameter(processor, ids::fadeRate, 1.0f);
    testing::prepare(processor, 2, 48000.0, blockSize);
    renderSilence(processor, 20);
    testing::setParameter(processor, ids::autoFade, 1.0f);
    const auto out = renderSilence(processor, 120); // past the 1 s fade

    for (size_t index = out.left.size() - 2000; index < out.left.size(); ++index)
        REQUIRE(out.left[index] == 0.0f);
}

TEST_CASE("Noise ramps in and out, and is the same on every render")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, blockSize);
    renderSilence(processor, 4);
    testing::setParameter(processor, ids::noise, 1.0f);
    const auto in = renderSilence(processor, 40);
    const float scale = std::sqrt(3.0f) * testing::fromDb(ConsoleNoise::levelDbfs);

    // Inside the first millisecond the ramp holds it far below full scale.
    for (size_t index = 0; index < 48; ++index)
        REQUIRE(std::abs(in.left[index]) <= scale * 0.06f);

    testing::setParameter(processor, ids::noise, 0.0f);
    const auto out = renderSilence(processor, 10);

    for (size_t index = 1000; index < out.left.size(); ++index)
        REQUIRE(out.left[index] == 0.0f);

    // Two fresh instances give the same samples.
    LindirGBusAudioProcessor first;
    LindirGBusAudioProcessor second;

    for (auto* each : { &first, &second })
    {
        testing::setParameter(*each, ids::noise, 1.0f);
        testing::prepare(*each, 2, 48000.0, blockSize);
    }

    CHECK(renderSilence(first, 4).left == renderSilence(second, 4).left);
}

TEST_CASE("The NOISE lamp switches the noise and goes with A/B")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, blockSize);
    std::unique_ptr<juce::AudioProcessorEditor> base(processor.createEditor());
    auto* editor = dynamic_cast<lindirg::PluginEditor*>(base.get());
    REQUIRE(editor != nullptr);
    auto& lamp = editor->getNoiseButton();
    CHECK_FALSE(lamp.getToggleState());
    lamp.setToggleState(true, juce::sendNotificationSync);
    CHECK(processor.getState().isNoiseOn());

    auto& compare = processor.getCompare();
    compare.toggle();
    testing::setParameter(processor, ids::noise, 0.0f);
    compare.toggle();
    CHECK(processor.getState().isNoiseOn());
}
