// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
constexpr double rate = 48000.0;
constexpr int block = 480;

// Runs the processor over a whole buffer in host-sized blocks.
void run(LindirGBusAudioProcessor& processor, juce::AudioBuffer<float>& buffer)
{
    juce::MidiBuffer midi;

    for (int start = 0; start < buffer.getNumSamples(); start += block)
    {
        const int count = std::min(block, buffer.getNumSamples() - start);
        juce::AudioBuffer<float> view(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, count);
        processor.processBlock(view, midi);
    }
}

void compressHard(LindirGBusAudioProcessor& processor)
{
    testing::setParameter(processor, ids::threshold, -20.0f);
    testing::setParameter(processor, ids::ratio, 1.0f);  // 4:1
    testing::setParameter(processor, ids::attackTime, 1.0f); // 1 ms
    testing::setParameter(processor, ids::releaseTime, 0.3f); // 0.3 s
}
} // namespace

TEST_CASE("Stereo link applies the louder channel's reduction to both")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, rate, block);
    compressHard(processor);

    juce::AudioBuffer<float> buffer(2, 48000);
    testing::fillSquare(buffer, 0, 1.0f);
    testing::fillSquare(buffer, 1, 0.01f); // -40 dBFS, far below threshold on its own
    run(processor, buffer);

    const float expected = -testing::consoleReduction(0.0f, -20.0f, 1);
    const float left = testing::toDb(std::abs(buffer.getSample(0, 47999)));
    const float right = testing::toDb(std::abs(buffer.getSample(1, 47999))) - testing::toDb(0.01f);
    CHECK(left == Approx(expected).margin(0.05));
    CHECK(right == Approx(expected).margin(0.05));
}

TEST_CASE("An external key ducks the track and the internal key ignores it")
{
    for (const bool external : { true, false })
    {
        LindirGBusAudioProcessor processor;
        testing::prepare(processor, 2, rate, block, true);
        REQUIRE(processor.isSidechainConnected());
        compressHard(processor);
        testing::setParameter(processor, ids::sidechainSource, external ? 1.0f : 0.0f);

        // Main bus: channels 0-1 at -30 dBFS. Sidechain: channels 2-3 at 0 dBFS.
        juce::AudioBuffer<float> buffer(4, 48000);
        testing::fillSquare(buffer, 0, 0.0316f);
        testing::fillSquare(buffer, 1, 0.0316f);
        testing::fillSquare(buffer, 2, 1.0f);
        testing::fillSquare(buffer, 3, 1.0f);
        juce::AudioBuffer<float> dry;
        dry.makeCopyOf(buffer);
        run(processor, buffer);

        if (external)
        {
            const float expected = testing::consoleReduction(0.0f, -20.0f, 1);
            CHECK(processor.getGainReductionDb() == Approx(expected).margin(0.05));
            const float change = testing::toDb(std::abs(buffer.getSample(0, 47999)) / 0.0316f);
            CHECK(change == Approx(-expected).margin(0.05));
        }
        else
        {
            CHECK(processor.getGainReductionDb() == 0.0f);
            CHECK(testing::maxAbsDiff(buffer, dry, 2) == 0.0f);
        }
    }
}

TEST_CASE("External key with no sidechain bus falls back to the track")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, rate, block, false);
    REQUIRE_FALSE(processor.isSidechainConnected());
    compressHard(processor);
    testing::setParameter(processor, ids::sidechainSource, 1.0f);

    juce::AudioBuffer<float> buffer(2, 24000);
    testing::fillSquare(buffer, 0, 1.0f);
    testing::fillSquare(buffer, 1, 1.0f);
    run(processor, buffer);
    CHECK(processor.getGainReductionDb() == Approx(testing::consoleReduction(0.0f, -20.0f, 1)).margin(0.05));
}

TEST_CASE("Sidechain high-pass keeps low end from driving the compressor")
{
    const auto reductionFor = [](float filterHz)
    {
        LindirGBusAudioProcessor processor;
        testing::prepare(processor, 2, rate, block);
        compressHard(processor);
        testing::setParameter(processor, ids::attackTime, 30.0f); // 30 ms, so ripple averages out
        testing::setParameter(processor, ids::releaseTime, 1.2f); // 1.2 s
        testing::setParameter(processor, ids::sidechainHighPass, filterHz);

        juce::AudioBuffer<float> buffer(2, 96000);

        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const float value = std::sin(6.2831853f * 40.0f * static_cast<float>(sample) / static_cast<float>(rate));
            buffer.setSample(0, sample, value);
            buffer.setSample(1, sample, value);
        }

        run(processor, buffer);
        return processor.getGainReductionDb();
    };

    const float off = reductionFor(lindirg::sidechainHighPassOff);
    const float at250 = reductionFor(250.0f);
    INFO("40 Hz at 0 dBFS: off " << off << " dB, 250 Hz HPF " << at250 << " dB");
    CHECK(off > 12.0f);
    CHECK(at250 < 1.0f);
}
