// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// Regression tests for the v0.2.1 review fixes.

#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <thread>

using Catch::Approx;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
void runSquare(LindirGBusAudioProcessor& processor, float amplitude, int blocks, int blockSize = 480)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, blockSize);

    for (int index = 0; index < blocks; ++index)
    {
        testing::fillSquare(buffer, 0, amplitude);
        testing::fillSquare(buffer, 1, amplitude);
        processor.processBlock(buffer, midi);
    }
}

juce::MemoryBlock sessionWith(std::initializer_list<std::pair<const char*, float>> values)
{
    LindirGBusAudioProcessor source;

    for (const auto& [id, value] : values)
        testing::setParameter(source, id, value);

    juce::MemoryBlock data;
    source.getStateInformation(data);
    return data;
}

// Largest sample-to-sample change in |output| / |input| for a constant-magnitude input.
float largestGainStep(const std::vector<float>& gains)
{
    float worst = 0.0f;

    for (size_t n = 1; n < gains.size(); ++n)
        worst = std::max(worst, std::abs(gains[n] - gains[n - 1]));

    return worst;
}
} // namespace

TEST_CASE("Loading a session changes nothing until the audio thread's next block, then snaps")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, 0.0f);
    runSquare(processor, 0.1f, 4);

    const auto data = sessionWith({ { ids::threshold, 0.0f }, { ids::makeup, 6.0f } });
    processor.setStateInformation(data.getData(), static_cast<int>(data.getSize()));

    // The next block runs with the loaded make-up from its first sample: no ramp.
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, 480);
    testing::fillSquare(buffer, 0, 0.1f);
    testing::fillSquare(buffer, 1, 0.1f);
    processor.processBlock(buffer, midi);
    CHECK(buffer.getSample(0, 0) == Approx(0.1f * testing::fromDb(6.0f)).epsilon(1.0e-4));
}

TEST_CASE("A buffer-size change keeps the fade and the gain reduction")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::releaseTime, 1.2f); // 1.2 s
    testing::setParameter(processor, ids::fadeRate, 2.0f);
    runSquare(processor, 1.0f, 50);
    const float reductionBefore = processor.getGainReductionDb();
    REQUIRE(reductionBefore > 10.0f);

    testing::setParameter(processor, ids::autoFade, 1.0f);
    runSquare(processor, 1.0f, 100); // 1 s of a 2 s fade
    const float fadeBefore = processor.getFadeLevelDb();
    REQUIRE(fadeBefore == Approx(-40.0f).margin(1.0f));

    // Logic changes its buffer size: prepareToPlay again, same rate.
    processor.prepareToPlay(48000.0, 256);
    runSquare(processor, 1.0f, 1, 256);
    CHECK(processor.getFadeLevelDb() < fadeBefore);
    CHECK(processor.getFadeLevelDb() > fadeBefore - 1.0f);
    CHECK(processor.getGainReductionDb() == Approx(reductionBefore).margin(0.2f));
}

TEST_CASE("A single Inf or NaN sample does not latch the gain")
{
    for (const int model : { 0, 1 })
    {
        for (const float bad : { std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN() })
        {
            LindirGBusAudioProcessor processor;
            testing::prepare(processor, 2, 48000.0, 480);
            testing::setParameter(processor, ids::model, static_cast<float>(model));
            testing::setParameter(processor, ids::threshold, -20.0f);
            testing::setParameter(processor, ids::releaseTime, 0.1f); // 0.1 s

            juce::MidiBuffer midi;
            juce::AudioBuffer<float> buffer(2, 480);
            buffer.clear();
            buffer.setSample(0, 100, bad);
            processor.processBlock(buffer, midi);

            // A second later, a quiet signal below threshold passes at unity.
            runSquare(processor, 0.01f, 100);
            juce::AudioBuffer<float> check(2, 480);
            testing::fillSquare(check, 0, 0.01f);
            testing::fillSquare(check, 1, 0.01f);
            processor.processBlock(check, midi);
            INFO("model " << model << " bad " << bad);
            CHECK(check.getSample(0, 10) == 0.01f);
            CHECK(processor.getGainReductionDb() == 0.0f);
        }
    }
}

TEST_CASE("A bypass crossfade survives blocks larger than prepareToPlay")
{
    constexpr int prepareSize = 64;
    const int total = LindirGBusAudioProcessor::bypassDryCapacity + 2048;

    const auto render = [&](bool oneBlock)
    {
        LindirGBusAudioProcessor processor;
        testing::prepare(processor, 2, 48000.0, prepareSize);
        testing::setParameter(processor, ids::threshold, -30.0f);
        runSquare(processor, 1.0f, 800, prepareSize);

        testing::setParameter(processor, ids::bypass, 1.0f);
        juce::AudioBuffer<float> buffer(2, total);
        testing::fillSquare(buffer, 0, 1.0f);
        testing::fillSquare(buffer, 1, 1.0f);
        juce::MidiBuffer midi;

        if (oneBlock)
        {
            processor.processBlock(buffer, midi);
        }
        else
        {
            for (int offset = 0; offset < total; offset += prepareSize)
            {
                const int count = std::min(prepareSize, total - offset);
                juce::AudioBuffer<float> view(buffer.getArrayOfWritePointers(), 2, offset, count);
                processor.processBlock(view, midi);
            }
        }

        return buffer;
    };

    // One block bigger than both the prepared size and the dry capacity, against
    // the same fade split into prepared-sized blocks.
    const auto large = render(true);
    const auto small = render(false);
    CHECK(testing::maxAbsDiff(large, small, 2) < 1.0e-4f);

    float worst = 0.0f;
    float previous = std::abs(large.getSample(0, 0));
    bool finite = std::isfinite(previous);

    for (int sample = 0; sample < total; ++sample)
    {
        for (int channel = 0; channel < 2; ++channel)
            finite = finite && std::isfinite(large.getSample(channel, sample));

        const float gain = std::abs(large.getSample(0, sample));

        if (sample > 0)
            worst = std::max(worst, std::abs(gain - previous));

        previous = gain;
    }

    CHECK(finite);
    CHECK(std::abs(large.getSample(0, 0)) < 0.5f);
    CHECK(worst < 0.01f);
    // The ramp is 10 ms, so a chunk boundary past it must still be unity.
    // A chunk that restarted the ramp would jump back to the compressed level.
    CHECK(std::abs(large.getSample(0, LindirGBusAudioProcessor::bypassDryCapacity)) == Approx(1.0f).margin(1.0e-4));
    CHECK(std::abs(large.getSample(0, total - 1)) == Approx(1.0f).margin(1.0e-4));
}

TEST_CASE("Re-preparing mid bypass ramp keeps the ramp moving")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, -30.0f);
    runSquare(processor, 1.0f, 50);

    testing::setParameter(processor, ids::bypass, 1.0f);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> first(2, 240);
    testing::fillSquare(first, 0, 1.0f);
    testing::fillSquare(first, 1, 1.0f);
    processor.processBlock(first, midi);

    const float before = std::abs(first.getSample(0, 239));
    REQUIRE(before > 0.2f);
    REQUIRE(before < 0.9f);

    processor.setRateAndBufferSizeDetails(48000.0, 256);
    processor.prepareToPlay(48000.0, 256);

    juce::AudioBuffer<float> next(2, 64);
    testing::fillSquare(next, 0, 1.0f);
    testing::fillSquare(next, 1, 1.0f);
    processor.processBlock(next, midi);

    const float after = std::abs(next.getSample(0, 0));
    CHECK(std::abs(after - before) < 0.02f);

    juce::AudioBuffer<float> rest(2, 480);
    testing::fillSquare(rest, 0, 1.0f);
    testing::fillSquare(rest, 1, 1.0f);
    processor.processBlock(rest, midi);
    CHECK(std::abs(rest.getSample(0, 479)) == Approx(1.0f).margin(1.0e-4));
}

TEST_CASE("Switching bypass ramps over 10 ms instead of clicking")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, -30.0f);
    runSquare(processor, 1.0f, 50); // about 17 dB of steady reduction

    std::vector<float> gains;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, 480);

    for (int index = 0; index < 4; ++index)
    {
        if (index == 1)
            testing::setParameter(processor, ids::bypass, 1.0f);

        testing::fillSquare(buffer, 0, 1.0f);
        testing::fillSquare(buffer, 1, 1.0f);
        processor.processBlock(buffer, midi);

        for (int n = 0; n < 480; ++n)
            gains.push_back(std::abs(buffer.getSample(0, n)));
    }

    CHECK(gains.front() < 0.2f);
    CHECK(gains.back() == 1.0f);
    // A full-scale jump over 480 samples moves at most about 1/480 a sample.
    CHECK(largestGainStep(gains) < 0.004f);
}

TEST_CASE("Switching the model crossfades two running detectors")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::ratio, 0.0f); // 2:1, where the two engines differ most
    runSquare(processor, 1.0f, 100);

    std::vector<float> gains;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, 480);

    for (int index = 0; index < 6; ++index)
    {
        if (index == 1)
            testing::setParameter(processor, ids::model, 1.0f);

        testing::fillSquare(buffer, 0, 1.0f);
        testing::fillSquare(buffer, 1, 1.0f);
        processor.processBlock(buffer, midi);

        for (int n = 0; n < 480; ++n)
            gains.push_back(std::abs(buffer.getSample(0, n)));
    }

    // The engines settle about 5 dB apart here; the move is spread over 30 ms.
    CHECK(testing::toDb(gains.back() / gains.front()) > 3.0f);
    CHECK(largestGainStep(gains) < 0.002f);
}

TEST_CASE("The meter peak holds a short burst until the editor reads it")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::attackTime, 0.1f);
    testing::setParameter(processor, ids::releaseTime, 0.1f);
    processor.takeGainReductionPeakDb();

    runSquare(processor, 1.0f, 1);  // a 10 ms hit
    runSquare(processor, 0.0f, 50); // then 500 ms of silence before the editor looks

    CHECK(processor.getGainReductionDb() < 1.0f);    // the latest block has let go
    CHECK(processor.takeGainReductionPeakDb() > 10.0f); // the peak is still there
    CHECK(processor.takeGainReductionPeakDb() < 1.0f);  // and is cleared once read
}

TEST_CASE("A v0.1 session switches the model once, straight to v0.1")
{
    struct Watcher : juce::AudioProcessorParameter::Listener
    {
        std::vector<float> values;
        void parameterValueChanged(int, float value) override { values.push_back(value); }
        void parameterGestureChanged(int, bool) override {}
    };

    LindirGBusAudioProcessor processor;
    auto* model = processor.getState().apvts.getParameter(ids::model);
    model->setValueNotifyingHost(1.0f); // currently on v0.1, so a reset to the default would show

    juce::XmlElement xml("LindirGBus");
    auto* threshold = xml.createNewChildElement("PARAM");
    threshold->setAttribute("id", ids::threshold);
    threshold->setAttribute("value", -12.0);
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary(xml, data);

    Watcher watcher;
    model->addListener(&watcher);
    processor.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
    model->removeListener(&watcher);

    CHECK(processor.getState().getModelIndex() == 1);

    for (const float value : watcher.values)
        CHECK(value == 1.0f); // never the Console default on the way
}

TEST_CASE("Threshold automation ramps instead of stepping")
{
    lindirg::BusCompressor compressor;
    lindirg::CompressorSettings settings;
    settings.thresholdDb = -10.0f;
    settings.ratioIndex = 2;
    settings.ratio = 10.0f;
    settings.attackMs = 0.1f;
    settings.autoRelease = false;
    settings.releaseSeconds = 0.1f;
    compressor.setSettings(settings, true);
    compressor.prepare(48000.0, 480);

    juce::AudioBuffer<float> block(2, 1);
    std::vector<float> reductions;

    for (int n = 0; n < 4800; ++n)
    {
        if (n == 2400)
        {
            settings.thresholdDb = -30.0f; // a 20 dB step in one block
            compressor.setSettings(settings);
        }

        const float value = ((n / 24) % 2 == 0) ? 0.5f : -0.5f;
        block.setSample(0, 0, value);
        block.setSample(1, 0, value);
        compressor.process(block, nullptr);
        reductions.push_back(compressor.currentReductionDb());
    }

    float worst = 0.0f;

    for (size_t n = 2401; n < reductions.size(); ++n)
        worst = std::max(worst, std::abs(reductions[n] - reductions[n - 1]));

    CHECK(reductions.back() - reductions[2399] > 15.0f);
    CHECK(worst < 0.1f); // 18 dB over 960 samples is under 0.02 dB a sample
}

TEST_CASE("Session loads saves and automation from another thread while audio runs", "[threads]")
{
    // What a host may do: the audio thread renders while the main thread
    // loads and saves sessions and moves parameters. Run under ThreadSanitizer
    // this reports any unsynchronised access between the two.
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 128);

    const auto sessionA = sessionWith({ { ids::threshold, -30.0f }, { ids::ratio, 2.0f }, { ids::makeup, 6.0f },
                                        { ids::releaseTime, lindirg::releaseTimeAuto }, { ids::autoFade, 1.0f }, { ids::fadeRate, 1.0f } });
    const auto sessionB = sessionWith({ { ids::threshold, -5.0f }, { ids::ratio, 0.0f }, { ids::model, 1.0f },
                                        { ids::mix, 40.0f }, { ids::bypass, 1.0f } });

    std::atomic<bool> running { true };
    std::atomic<int> rendered { 0 };
    std::atomic<bool> finite { true };

    std::thread audio([&]
    {
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer(2, 128);
        juce::Random random(3);

        while (running.load())
        {
            for (int n = 0; n < 128; ++n)
            {
                buffer.setSample(0, n, random.nextFloat() * 2.0f - 1.0f);
                buffer.setSample(1, n, random.nextFloat() * 2.0f - 1.0f);
            }

            processor.processBlock(buffer, midi);

            for (int n = 0; n < 128; ++n)
                if (! std::isfinite(buffer.getSample(0, n)) || ! std::isfinite(buffer.getSample(1, n)))
                    finite.store(false);

            rendered.fetch_add(1);
        }
    });

    juce::Random random(11);
    const char* parameterIds[] = { ids::threshold, ids::ratio, ids::attack, ids::release, ids::makeup, ids::mix,
                                   ids::sidechainFilter, ids::model, ids::autoFade, ids::fadeRate, ids::bypass,
                                   ids::sidechainHighPass, ids::attackTime, ids::releaseTime };

    for (int round = 0; round < 300; ++round)
    {
        const auto& session = (round % 2 == 0) ? sessionA : sessionB;
        processor.setStateInformation(session.getData(), static_cast<int>(session.getSize()));

        for (const char* id : parameterIds)
            processor.getState().apvts.getParameter(id)->setValueNotifyingHost(random.nextFloat());

        juce::MemoryBlock saved;
        processor.getStateInformation(saved);
        REQUIRE(saved.getSize() > 0);
    }

    // Let the audio thread render at least a few hundred blocks in all.
    while (rendered.load() < 400)
        std::this_thread::yield();

    running.store(false);
    audio.join();
    CHECK(finite.load());
    CHECK(rendered.load() >= 400);
}
