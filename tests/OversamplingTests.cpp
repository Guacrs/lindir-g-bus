// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// v0.2.4: oversampling of the detector and the gain stage.

#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <vector>

using Catch::Approx;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
constexpr double twoPi = 6.283185307179586;

// Renders a stereo sine through the processor block by block and returns
// channel 0's input and output.
struct Render
{
    std::vector<float> in;
    std::vector<float> out;
};

Render renderSine(LindirGBusAudioProcessor& processor, double hz, float amplitude, int blocks, int blockSize,
                  double rate = 48000.0, double phase = 0.0, long long position = 0)
{
    Render result;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, blockSize);

    for (int index = 0; index < blocks; ++index)
    {
        for (int sample = 0; sample < blockSize; ++sample, ++position)
        {
            const auto value = static_cast<float>(amplitude * std::sin(twoPi * hz * static_cast<double>(position) / rate + phase));
            buffer.setSample(0, sample, value);
            buffer.setSample(1, sample, value);
            result.in.push_back(value);
        }

        processor.processBlock(buffer, midi);

        for (int sample = 0; sample < blockSize; ++sample)
            result.out.push_back(buffer.getSample(0, sample));
    }

    return result;
}

void settleOn(LindirGBusAudioProcessor& processor, int index)
{
    testing::setParameter(processor, ids::oversampling, static_cast<float>(index));
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> silence(std::max(2, processor.getTotalNumInputChannels()), 480);

    // 5 ms out, change, 5 ms back in.
    for (int block = 0; block < 4; ++block)
    {
        silence.clear();
        processor.processBlock(silence, midi);
    }
}
} // namespace

TEST_CASE("Oversampling is off by default and in a session from before it existed")
{
    LindirGBusAudioProcessor fresh;
    testing::prepare(fresh, 2, 48000.0, 512);
    CHECK(fresh.getState().getOversamplingIndex() == 0);
    CHECK(fresh.getActiveOversampling() == 0);
    CHECK(fresh.getLatencySamples() == 0);

    juce::XmlElement xml("LindirGBus");
    auto* threshold = xml.createNewChildElement("PARAM");
    threshold->setAttribute("id", ids::threshold);
    threshold->setAttribute("value", -12.0);
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary(xml, data);
    LindirGBusAudioProcessor old;
    old.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
    CHECK(old.getState().getOversamplingIndex() == 0);
}

TEST_CASE("2x and 4x report their latency to the host")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    const int twice = processor.latencyForOversampling(1);
    const int four = processor.latencyForOversampling(2);
    CHECK(processor.latencyForOversampling(0) == 0);
    CHECK(twice > 0);
    CHECK(four >= twice);
    CHECK(four < 256); // a few milliseconds at most

    settleOn(processor, 2);
    CHECK(processor.getActiveOversampling() == 2);
    CHECK(processor.getLatencySamples() == four);

    settleOn(processor, 1);
    CHECK(processor.getActiveOversampling() == 1);
    CHECK(processor.getLatencySamples() == twice);

    settleOn(processor, 0);
    CHECK(processor.getLatencySamples() == 0);
}

TEST_CASE("A session saved with 4x opens with 4x and its latency already reported")
{
    juce::MemoryBlock saved;
    {
        LindirGBusAudioProcessor source;
        testing::setParameter(source, ids::oversampling, 2.0f);
        source.getStateInformation(saved);
    }

    LindirGBusAudioProcessor processor;
    processor.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    testing::prepare(processor, 2, 48000.0, 512);
    CHECK(processor.getActiveOversampling() == 2);
    CHECK(processor.getLatencySamples() == processor.latencyForOversampling(2));
}

TEST_CASE("Below threshold, oversampling passes the input delayed by the reported latency")
{
    for (const int index : { 1, 2 })
    {
        LindirGBusAudioProcessor processor;
        testing::prepare(processor, 2, 48000.0, 480);
        testing::setParameter(processor, ids::threshold, 0.0f);
        settleOn(processor, index);
        const int latency = processor.getLatencySamples();

        const auto render = renderSine(processor, 1000.0, 0.25f, 40, 480);
        float worst = 0.0f;

        for (size_t n = 4800; n < render.out.size(); ++n)
            worst = std::max(worst, std::abs(render.out[n] - render.in[n - static_cast<size_t>(latency)]));

        INFO("oversampling index " << index << ", latency " << latency);
        CHECK(worst < 0.25f * 0.002f); // within 0.02 dB of the delayed input
    }
}

TEST_CASE("Bypassed with oversampling on, the output is the input delayed by the latency, bit-exact")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, -30.0f);
    settleOn(processor, 2);
    testing::setParameter(processor, ids::bypass, 1.0f);
    const int latency = processor.getLatencySamples();
    REQUIRE(latency > 0);

    const auto render = renderSine(processor, 440.0, 0.8f, 20, 480);

    for (size_t n = 960; n < render.out.size(); ++n)
        REQUIRE(render.out[n] == render.in[n - static_cast<size_t>(latency)]);
}

TEST_CASE("Oversampling reads a high-frequency peak that falls between samples")
{
    // 12 kHz at 48 kHz with a 45 degree phase: every sample lands at 0.707 of
    // the peak, so the detector at the host rate reads 3 dB low.
    const auto reductionAt = [](int index)
    {
        LindirGBusAudioProcessor processor;
        testing::prepare(processor, 2, 48000.0, 480);
        testing::setParameter(processor, ids::threshold, -20.0f);
        testing::setParameter(processor, ids::attackTime, 1.0f);
        testing::setParameter(processor, ids::releaseTime, 0.3f);
        settleOn(processor, index);
        renderSine(processor, 12000.0, 1.0f, 100, 480, 48000.0, twoPi / 8.0);
        return processor.getGainReductionDb();
    };

    const float trueReduction = testing::consoleReduction(0.0f, -20.0f, 1);
    const float sampledReduction = testing::consoleReduction(-3.0103f, -20.0f, 1);
    const float off = reductionAt(0);
    const float four = reductionAt(2);

    CHECK(off == Approx(sampledReduction).margin(0.3));
    CHECK(four == Approx(trueReduction).margin(0.5));
    CHECK(four > off + 1.5f);
}

TEST_CASE("Changing oversampling while playing fades instead of clicking")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 256);
    testing::setParameter(processor, ids::threshold, -20.0f);
    renderSine(processor, 200.0, 0.5f, 40, 256);

    std::vector<float> out;
    long long position = 40 * 256; // carry on the same sine without a jump

    for (const int index : { 2, 1, 0, 2, 0 })
    {
        testing::setParameter(processor, ids::oversampling, static_cast<float>(index));
        const auto render = renderSine(processor, 200.0, 0.5f, 10, 256, 48000.0, 0.0, position);
        position += 10 * 256;
        out.insert(out.end(), render.out.begin(), render.out.end());
        CHECK(processor.getActiveOversampling() == index);
    }

    float largestStep = 0.0f;

    for (size_t n = 1; n < out.size(); ++n)
    {
        REQUIRE(std::isfinite(out[n]));
        largestStep = std::max(largestStep, std::abs(out[n] - out[n - 1]));
    }

    // A 200 Hz sine at 0.5 moves at most 0.013 per sample; the 5 ms fades
    // add at most 0.002. A latency jump without the fade would be ~0.1 or more.
    CHECK(largestStep < 0.03f);
}

TEST_CASE("An external key is oversampled too and still ducks the track")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480, true);
    testing::setParameter(processor, ids::threshold, -20.0f);
    testing::setParameter(processor, ids::sidechainSource, 1.0f);
    settleOn(processor, 1);

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(4, 480);

    for (int index = 0; index < 100; ++index)
    {
        testing::fillSquare(buffer, 0, 0.05f);
        testing::fillSquare(buffer, 1, 0.05f);
        testing::fillSquare(buffer, 2, 1.0f);
        testing::fillSquare(buffer, 3, 1.0f);
        processor.processBlock(buffer, midi);
    }

    CHECK(processor.getGainReductionDb() == Approx(testing::consoleReduction(0.0f, -20.0f, 1)).margin(0.5));
}

TEST_CASE("With oversampling, one large block renders the same as small ones")
{
    // Larger than the oversamplers were sized for, so it runs in pieces.
    constexpr int largeBlock = LindirGBusAudioProcessor::bypassDryCapacity + 1008;
    static_assert(largeBlock * 2 % 100 == 0);

    const auto render = [](int blockSize)
    {
        LindirGBusAudioProcessor processor;
        testing::setParameter(processor, ids::threshold, -25.0f);
        testing::setParameter(processor, ids::attackTime, 0.3f);
        testing::setParameter(processor, ids::oversampling, 2.0f);
        testing::prepare(processor, 2, 48000.0, 64); // the first prepare picks up 4x straight away
        REQUIRE(processor.getActiveOversampling() == 2);
        return renderSine(processor, 330.0, 0.9f, largeBlock * 2 / blockSize, blockSize).out;
    };

    const auto small = render(100);
    const auto large = render(largeBlock);
    REQUIRE(small.size() == large.size());
    float worst = 0.0f;

    for (size_t n = 0; n < small.size(); ++n)
        worst = std::max(worst, std::abs(small[n] - large[n]));

    CHECK(worst < 1.0e-5f);
}

TEST_CASE("Mono with 4x oversampling compresses its one channel")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 1, 44100.0, 441);
    testing::setParameter(processor, ids::threshold, -20.0f);
    testing::setParameter(processor, ids::attackTime, 1.0f);
    settleOn(processor, 2);

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(1, 441);

    for (int index = 0; index < 200; ++index)
    {
        for (int sample = 0; sample < 441; ++sample)
            buffer.setSample(0, sample, static_cast<float>(std::sin(twoPi * 100.0 * (index * 441 + sample) / 44100.0)));

        processor.processBlock(buffer, midi);
        REQUIRE(std::isfinite(buffer.getSample(0, 440)));
    }

    CHECK(processor.getGainReductionDb() > 5.0f);
}
