// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <random>

using Catch::Approx;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
juce::AudioBuffer<float> sine(int channels, int samples, float amplitude)
{
    juce::AudioBuffer<float> buffer(channels, samples);

    for (int channel = 0; channel < channels; ++channel)
        for (int sample = 0; sample < samples; ++sample)
            buffer.setSample(channel, sample, amplitude * std::sin(0.031f * static_cast<float>(sample + 17 * channel)));

    return buffer;
}

void process(LindirGBusAudioProcessor& processor, juce::AudioBuffer<float>& buffer)
{
    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi);
}

void compressHeavily(LindirGBusAudioProcessor& processor)
{
    testing::setParameter(processor, ids::threshold, -40.0f);
    testing::setParameter(processor, ids::ratio, 2.0f); // 10:1
    testing::setParameter(processor, ids::attackTime, 0.1f);
    testing::setParameter(processor, ids::makeup, 12.0f);
}
} // namespace

TEST_CASE("Audio Unit basics: no latency, no tail, no MIDI")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 512);
    CHECK(processor.getLatencySamples() == 0);
    CHECK(processor.getTailLengthSeconds() == 0.0);
    CHECK_FALSE(processor.acceptsMidi());
    CHECK(processor.getName() == "Lindir G Bus");
    CHECK(processor.getBypassParameter() == processor.getState().apvts.getParameter(ids::bypass));
}

TEST_CASE("Layouts: mono and stereo, matching in and out, sidechain mono or stereo")
{
    LindirGBusAudioProcessor processor;

    const auto layout = [](juce::AudioChannelSet main, juce::AudioChannelSet out, juce::AudioChannelSet key)
    {
        juce::AudioProcessor::BusesLayout result;
        result.inputBuses.add(main);
        result.inputBuses.add(key);
        result.outputBuses.add(out);
        return result;
    };

    using Set = juce::AudioChannelSet;
    CHECK(processor.checkBusesLayoutSupported(layout(Set::stereo(), Set::stereo(), Set::disabled())));
    CHECK(processor.checkBusesLayoutSupported(layout(Set::mono(), Set::mono(), Set::mono())));
    CHECK(processor.checkBusesLayoutSupported(layout(Set::stereo(), Set::stereo(), Set::stereo())));
    CHECK_FALSE(processor.checkBusesLayoutSupported(layout(Set::mono(), Set::stereo(), Set::disabled())));
    CHECK_FALSE(processor.checkBusesLayoutSupported(layout(Set::create5point1(), Set::create5point1(), Set::disabled())));
    CHECK_FALSE(processor.checkBusesLayoutSupported(layout(Set::stereo(), Set::stereo(), Set::quadraphonic())));
}

TEST_CASE("Bypass leaves heavy settings bit-exact")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 512);
    compressHeavily(processor);
    testing::setParameter(processor, ids::bypass, 1.0f);

    // The switch crossfades over 10 ms (one 512-sample block at 48 kHz covers it).
    auto first = sine(2, 512, 0.9f);
    process(processor, first);

    for (int index = 0; index < 8; ++index)
    {
        auto buffer = sine(2, 512, 0.9f);
        juce::AudioBuffer<float> dry;
        dry.makeCopyOf(buffer);
        process(processor, buffer);
        CHECK(testing::maxAbsDiff(buffer, dry, 2) == 0.0f);
    }
}

TEST_CASE("Below threshold with no make-up the signal is bit-exact")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 512);
    testing::setParameter(processor, ids::threshold, 0.0f);

    auto buffer = sine(2, 512, 0.1f); // -20 dBFS peak
    juce::AudioBuffer<float> dry;
    dry.makeCopyOf(buffer);
    process(processor, buffer);
    CHECK(testing::maxAbsDiff(buffer, dry, 2) == 0.0f);
    CHECK(processor.getGainReductionDb() == 0.0f);
}

TEST_CASE("Make-up of +6 dB below threshold about doubles the level")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 512);
    testing::setParameter(processor, ids::threshold, 0.0f);
    testing::setParameter(processor, ids::makeup, 6.0f);

    // Let the 20 ms ramp finish.
    for (int index = 0; index < 4; ++index)
    {
        auto warm = sine(2, 512, 0.1f);
        process(processor, warm);
    }

    auto buffer = sine(2, 512, 0.1f);
    juce::AudioBuffer<float> dry;
    dry.makeCopyOf(buffer);
    process(processor, buffer);
    CHECK(buffer.getSample(0, 100) / dry.getSample(0, 100) == Approx(testing::fromDb(6.0f)).epsilon(1.0e-4));
}

TEST_CASE("Mix at 0% is the dry signal even under heavy compression")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 512);
    compressHeavily(processor);
    testing::setParameter(processor, ids::mix, 0.0f);

    // Let the 20 ms mix ramp finish.
    for (int index = 0; index < 4; ++index)
    {
        auto warm = sine(2, 512, 0.9f);
        process(processor, warm);
    }

    for (int index = 0; index < 8; ++index)
    {
        auto buffer = sine(2, 512, 0.9f);
        juce::AudioBuffer<float> dry;
        dry.makeCopyOf(buffer);
        process(processor, buffer);
        CHECK(testing::maxAbsDiff(buffer, dry, 2) == 0.0f);
    }

    CHECK(processor.getGainReductionDb() > 20.0f); // the detector still runs, for the meter
}

TEST_CASE("Mix at 50% blends dry and compressed linearly")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, -20.0f);
    testing::setParameter(processor, ids::ratio, 1.0f);
    testing::setParameter(processor, ids::attackTime, 1.0f);
    testing::setParameter(processor, ids::releaseTime, 0.3f);
    testing::setParameter(processor, ids::mix, 50.0f);
    processor.prepareToPlay(48000.0, 480);

    juce::AudioBuffer<float> buffer(2, 480);

    for (int index = 0; index < 100; ++index)
    {
        testing::fillSquare(buffer, 0, 1.0f);
        testing::fillSquare(buffer, 1, 1.0f);
        process(processor, buffer);
    }

    // Half wet: 0.5 + 0.5 * 10^(-GR/20).
    const float reduction = testing::consoleReduction(0.0f, -20.0f, 1);
    CHECK(std::abs(buffer.getSample(0, 479)) == Approx(0.5f + 0.5f * testing::fromDb(-reduction)).epsilon(2.0e-3));
}

TEST_CASE("Mono layout compresses its one channel")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 1, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, -20.0f);
    testing::setParameter(processor, ids::attackTime, 1.0f);

    juce::AudioBuffer<float> buffer(1, 480);

    for (int index = 0; index < 100; ++index)
    {
        testing::fillSquare(buffer, 0, 1.0f);
        process(processor, buffer);
    }

    CHECK(testing::toDb(std::abs(buffer.getSample(0, 479))) == Approx(-testing::consoleReduction(0.0f, -20.0f, 1)).margin(0.05));
}

TEST_CASE("Session state round-trips and records the schema version")
{
    juce::MemoryBlock saved;

    {
        LindirGBusAudioProcessor processor;
        testing::setParameter(processor, ids::threshold, -17.5f);
        testing::setParameter(processor, ids::ratio, 2.0f);
        testing::setParameter(processor, ids::attackTime, 30.0f);
        testing::setParameter(processor, ids::releaseTime, 0.6f);
        testing::setParameter(processor, ids::makeup, 4.5f);
        testing::setParameter(processor, ids::mix, 70.0f);
        testing::setParameter(processor, ids::sidechainHighPass, 150.0f);
        testing::setParameter(processor, ids::sidechainSource, 1.0f);
        processor.getStateInformation(saved);
    }

    LindirGBusAudioProcessor restored;
    restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    const auto& state = restored.getState();
    CHECK(state.getThresholdDb() == Approx(-17.5f));
    CHECK(state.getRatio() == 10.0f);
    CHECK(state.getAttackMs() == 30.0f);
    CHECK(state.getReleaseSeconds() == 0.6f);
    CHECK_FALSE(state.isAutoRelease());
    CHECK(state.getMakeupDb() == Approx(4.5f));
    CHECK(state.getMix() == Approx(0.7f));
    CHECK(state.getSidechainFilterHz() == 150.0f);
    CHECK(state.getSidechainSource() == lindirg::SidechainSource::external);
    CHECK(static_cast<int>(restored.getState().apvts.state.getProperty("schemaVersion")) == lindirg::schemaVersion);
    CHECK(state.getModelIndex() == 0);
}

TEST_CASE("A new instance runs the console engine and a v0.1 session opens on v0.1")
{
    LindirGBusAudioProcessor fresh;
    CHECK(fresh.getState().getModelIndex() == 0);

    // A v0.1 session names every v0.1 parameter and nothing newer.
    juce::XmlElement xml("LindirGBus");
    xml.setAttribute("schemaVersion", 1);

    for (const char* id : { ids::threshold, ids::ratio, ids::attack, ids::release, ids::makeup, ids::mix,
                            ids::sidechainFilter, ids::sidechainSource, ids::bypass })
    {
        auto* parameter = xml.createNewChildElement("PARAM");
        parameter->setAttribute("id", id);
        parameter->setAttribute("value", fresh.getState().apvts.getParameter(id)->convertFrom0to1(
                                             fresh.getState().apvts.getParameter(id)->getDefaultValue()));
    }

    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary(xml, data);
    LindirGBusAudioProcessor old;
    old.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
    CHECK(old.getState().getModelIndex() == 1);
    CHECK_FALSE(old.getState().isAutoFadeOut());
    CHECK(old.getState().getFadeRateSeconds() == Approx(lindirg::fadeRateDefault));
}

TEST_CASE("A session that does not name a parameter opens it at its default")
{
    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::makeup, 9.0f);
    testing::setParameter(processor, ids::releaseTime, 0.1f);

    juce::XmlElement xml("LindirGBus");
    auto* threshold = xml.createNewChildElement("PARAM");
    threshold->setAttribute("id", ids::threshold);
    threshold->setAttribute("value", -25.0);
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary(xml, data);
    processor.setStateInformation(data.getData(), static_cast<int>(data.getSize()));

    CHECK(processor.getState().getThresholdDb() == Approx(-25.0f));
    CHECK(processor.getState().getMakeupDb() == 0.0f);
    CHECK(processor.getState().isAutoRelease());
}

TEST_CASE("Every 0.1 dB make-up and threshold position reads back exactly")
{
    // The range's snapping in single precision leaves errors like 1.5e-7 dB,
    // and their size depends on the compiler. Read-back is exact to the step.
    LindirGBusAudioProcessor processor;
    auto* makeup = processor.getState().apvts.getParameter(ids::makeup);
    auto* threshold = processor.getState().apvts.getParameter(ids::threshold);

    for (int tenth = -100; tenth <= 200; ++tenth)
    {
        makeup->setValueNotifyingHost(makeup->convertTo0to1(static_cast<float>(tenth) / 10.0f));
        REQUIRE(processor.getState().getMakeupDb() == static_cast<float>(tenth) / 10.0f);
    }

    for (int tenth = -400; tenth <= 0; ++tenth)
    {
        threshold->setValueNotifyingHost(threshold->convertTo0to1(static_cast<float>(tenth) / 10.0f));
        REQUIRE(processor.getState().getThresholdDb() == static_cast<float>(tenth) / 10.0f);
    }

    // The default make-up after a round trip through the normalised value is unity.
    makeup->setValueNotifyingHost(makeup->getDefaultValue());
    CHECK(processor.getState().getMakeupDb() == 0.0f);
}

TEST_CASE("Fast automation of every parameter stays finite and bounded")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 44100.0, 64);
    std::mt19937 random(7);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    std::normal_distribution<float> noise(0.0f, 0.4f);
    juce::AudioBuffer<float> buffer(2, 64);
    const char* parameterIds[] = { ids::threshold, ids::ratio, ids::attack, ids::release, ids::makeup,
                                   ids::mix, ids::sidechainFilter, ids::sidechainSource, ids::model,
                                   ids::fadeRate, ids::oversampling, ids::headroom, ids::sidechainHighPass,
                                   ids::attackTime, ids::releaseTime };

    for (int index = 0; index < 4000; ++index)
    {
        for (const char* id : parameterIds)
            processor.getState().apvts.getParameter(id)->setValueNotifyingHost(unit(random));

        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < 64; ++sample)
                buffer.setSample(channel, sample, noise(random));

        process(processor, buffer);

        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < 64; ++sample)
            {
                const float value = buffer.getSample(channel, sample);
                REQUIRE(std::isfinite(value));
                REQUIRE(std::abs(value) < 30.0f); // +20 dB make-up on loud noise at most
            }
    }
}
