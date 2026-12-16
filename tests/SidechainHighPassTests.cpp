// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// v0.2.6: the continuous sidechain high-pass, Off or 20 to 500 Hz.

#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <random>

using Catch::Approx;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
juce::MemoryBlock sessionNaming(std::initializer_list<std::pair<const char*, double>> values)
{
    juce::XmlElement xml("LindirGBus");

    for (const auto& [id, value] : values)
    {
        auto* parameter = xml.createNewChildElement("PARAM");
        parameter->setAttribute("id", id);
        parameter->setAttribute("value", value);
    }

    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary(xml, data);
    return data;
}

// Steady-state gain of the detector filter for a sine at hz, from the peak of
// its output after it has settled.
float filterGain(double rate, float cutoff, float hz)
{
    lindirg::SidechainHighPass filter;
    filter.setCutoff(cutoff);
    filter.prepare(rate);
    const int length = static_cast<int>(rate * 2.0);
    float peak = 0.0f;

    for (int n = 0; n < length; ++n)
    {
        const auto x = static_cast<float>(std::sin(6.283185307179586 * hz * n / rate));
        const float y = filter.process(0, x);

        if (n > length / 2)
            peak = std::max(peak, std::abs(y));
    }

    return peak;
}
} // namespace

TEST_CASE("The sidechain high-pass is Off by default and reads in Hz")
{
    LindirGBusAudioProcessor processor;
    CHECK(processor.getState().getSidechainFilterHz() == 0.0f);

    auto* parameter = processor.getState().apvts.getParameter(ids::sidechainHighPass);
    REQUIRE(parameter != nullptr);
    CHECK(parameter->getText(parameter->getDefaultValue(), 20) == "Off");
    CHECK(parameter->getText(parameter->convertTo0to1(120.0f), 20) == "120 Hz");
    CHECK(parameter->convertFrom0to1(parameter->getValueForText("Off")) == lindirg::sidechainHighPassOff);
    CHECK(parameter->convertFrom0to1(parameter->getValueForText("75 Hz")) == Approx(75.0f));

    for (const float hz : { 20.0f, 37.0f, 120.0f, 333.0f, 500.0f })
    {
        testing::setParameter(processor, ids::sidechainHighPass, hz);
        CHECK(processor.getState().getSidechainFilterHz() == hz);
    }
}

TEST_CASE("An older session keeps its sidechain high-pass step")
{
    const float expected[] = { 0.0f, 60.0f, 90.0f, 150.0f, 250.0f };

    for (int step = 0; step < lindirg::sidechainFilterCount; ++step)
    {
        INFO("step " << step);
        LindirGBusAudioProcessor processor;
        const auto data = sessionNaming({ { ids::threshold, -12.0 }, { ids::sidechainFilter, step } });
        processor.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
        CHECK(processor.getState().getSidechainFilterHz() == expected[step]);
    }

    // A session that names neither opens Off.
    LindirGBusAudioProcessor processor;
    const auto data = sessionNaming({ { ids::threshold, -12.0 } });
    processor.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
    CHECK(processor.getState().getSidechainFilterHz() == 0.0f);
}

TEST_CASE("A v0.2.6 session keeps its frequency, and the old step no longer drives the filter")
{
    juce::MemoryBlock saved;
    {
        LindirGBusAudioProcessor source;
        testing::setParameter(source, ids::sidechainHighPass, 137.0f);
        source.getStateInformation(saved);
    }

    LindirGBusAudioProcessor restored;
    restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    CHECK(restored.getState().getSidechainFilterHz() == 137.0f);

    testing::setParameter(restored, ids::sidechainFilter, 4.0f);
    CHECK(restored.getState().getSidechainFilterHz() == 137.0f);
}

TEST_CASE("The filter is 3 dB down at its cutoff across the range, also oversampled")
{
    for (const double rate : { 44100.0, 48000.0, 192000.0 })
    {
        for (const float cutoff : { 20.0f, 60.0f, 150.0f, 500.0f })
        {
            INFO(rate << " Hz rate, " << cutoff << " Hz cutoff");
            CHECK(testing::toDb(filterGain(rate, cutoff, cutoff)) == Approx(-3.01f).margin(0.05f));
            // Second order: an octave below is about 12 dB down, a decade above passes.
            CHECK(testing::toDb(filterGain(rate, cutoff, cutoff * 0.5f)) == Approx(-12.3f).margin(0.3f));
            CHECK(testing::toDb(filterGain(rate, cutoff, cutoff * 10.0f)) == Approx(0.0f).margin(0.05f));
        }
    }
}

TEST_CASE("A cutoff between the old steps changes how much the low end drives the compressor")
{
    // 80 Hz at 0 dBFS. Each higher cutoff leaves less of it in the detector.
    const auto reductionFor = [](float cutoff)
    {
        LindirGBusAudioProcessor processor;
        testing::prepare(processor, 2, 48000.0, 480);
        testing::setParameter(processor, ids::threshold, -20.0f);
        testing::setParameter(processor, ids::attackTime, 30.0f);
        testing::setParameter(processor, ids::releaseTime, 1.2f);
        testing::setParameter(processor, ids::sidechainHighPass, cutoff);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer(2, 480);
        long long position = 0;

        for (int block = 0; block < 200; ++block)
        {
            for (int sample = 0; sample < 480; ++sample, ++position)
            {
                const auto value = static_cast<float>(std::sin(6.283185307179586 * 80.0 * position / 48000.0));
                buffer.setSample(0, sample, value);
                buffer.setSample(1, sample, value);
            }

            processor.processBlock(buffer, midi);
        }

        return processor.getGainReductionDb();
    };

    const float off = reductionFor(lindirg::sidechainHighPassOff);
    const float at40 = reductionFor(40.0f);
    const float at120 = reductionFor(120.0f);
    const float at400 = reductionFor(400.0f);
    INFO("off " << off << ", 40 Hz " << at40 << ", 120 Hz " << at120 << ", 400 Hz " << at400);
    CHECK(off > at40);
    CHECK(at40 > at120 + 1.0f);
    CHECK(at120 > at400 + 1.0f);
}

TEST_CASE("Sweeping the sidechain high-pass while playing stays stable")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 64);
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::oversampling, 1.0f);
    std::mt19937 random(3);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    std::normal_distribution<float> noise(0.0f, 0.5f);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, 64);

    for (int block = 0; block < 3000; ++block)
    {
        processor.getState().apvts.getParameter(ids::sidechainHighPass)->setValueNotifyingHost(unit(random));

        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < 64; ++sample)
                buffer.setSample(channel, sample, noise(random));

        processor.processBlock(buffer, midi);

        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < 64; ++sample)
                REQUIRE(std::isfinite(buffer.getSample(channel, sample)));

        REQUIRE(processor.getGainReductionDb() >= 0.0f);
        REQUIRE(processor.getGainReductionDb() < 60.0f);
    }
}
