// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// v0.3.3: stereo detection modes.

#include "TestHelpers.h"
#include "UI/PluginEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using Catch::Approx;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
constexpr double twoPi = 6.283185307179586;
constexpr double rate = 48000.0;
constexpr int blockSize = 480;

enum Mode
{
    linked = 0,
    summed,
    dualMono,
    midSide
};

struct Stereo
{
    std::vector<float> left, right;
};

// Renders 1 kHz sines; left and right levels in dBFS, right optionally
// inverted. A level of -200 is silence.
Stereo render(LindirGBusAudioProcessor& processor, float leftDb, float rightDb, int blocks, long long& position,
              bool invertRight = false, int channels = 2)
{
    Stereo out;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(channels, blockSize);
    const float a = leftDb <= -200.0f ? 0.0f : testing::fromDb(leftDb);
    const float b = (rightDb <= -200.0f ? 0.0f : testing::fromDb(rightDb)) * (invertRight ? -1.0f : 1.0f);

    for (int block = 0; block < blocks; ++block)
    {
        for (int sample = 0; sample < blockSize; ++sample, ++position)
        {
            const auto s = static_cast<float>(std::sin(twoPi * 1000.0 * static_cast<double>(position) / rate));
            buffer.setSample(0, sample, a * s);

            if (channels > 1)
                buffer.setSample(1, sample, b * s);
        }

        processor.processBlock(buffer, midi);

        for (int sample = 0; sample < blockSize; ++sample)
        {
            out.left.push_back(buffer.getSample(0, sample));
            out.right.push_back(channels > 1 ? buffer.getSample(1, sample) : 0.0f);
        }
    }

    return out;
}

void setUp(LindirGBusAudioProcessor& processor, Mode mode, int channels = 2)
{
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::stereoMode, static_cast<float>(mode));
    testing::prepare(processor, channels, rate, blockSize);
}

float peakOf(const std::vector<float>& signal, size_t from)
{
    float peak = 0.0f;

    for (size_t index = from; index < signal.size(); ++index)
        peak = std::max(peak, std::abs(signal[index]));

    return peak;
}

// Largest second difference. A sine's is its peak times w^2; a step in the
// gain shows up as a spike far above that.
float largestBend(const std::vector<float>& signal, size_t from)
{
    float bend = 0.0f;

    for (size_t index = std::max<size_t>(from, 2); index < signal.size(); ++index)
        bend = std::max(bend, std::abs(signal[index] - 2.0f * signal[index - 1] + signal[index - 2]));

    return bend;
}
} // namespace

TEST_CASE("Stereo mode defaults to Linked, also in older sessions")
{
    LindirGBusAudioProcessor processor;
    auto& state = processor.getState();
    CHECK(state.getStereoModeIndex() == 0);
    CHECK(state.apvts.getParameter(ids::stereoMode)->getCurrentValueAsText() == "Linked");

    testing::setParameter(processor, ids::stereoMode, 3.0f);
    CHECK(state.apvts.getParameter(ids::stereoMode)->getCurrentValueAsText() == "Mid/Side");

    auto older = state.copyState();
    older.removeChild(older.getChildWithProperty("id", ids::stereoMode), nullptr);
    older.setProperty("schemaVersion", 7, nullptr);
    LindirGBusAudioProcessor opened;
    opened.getState().replaceState(older);
    CHECK(opened.getState().getStereoModeIndex() == 0);
    CHECK(static_cast<int>(opened.getState().copyState().getProperty("schemaVersion")) == lindirg::schemaVersion);
}

TEST_CASE("With the same signal on both sides, Summed is Linked, bit-exact")
{
    LindirGBusAudioProcessor link;
    LindirGBusAudioProcessor sum;
    setUp(link, linked);
    setUp(sum, summed);
    long long a = 0, b = 0;
    const auto reference = render(link, -6.0f, -6.0f, 40, a);
    const auto output = render(sum, -6.0f, -6.0f, 40, b);

    for (size_t index = 0; index < reference.left.size(); ++index)
    {
        REQUIRE(output.left[index] == reference.left[index]);
        REQUIRE(output.right[index] == reference.right[index]);
    }

    // With uncorrelated levels Summed hears less than the louder side.
    LindirGBusAudioProcessor linkOne;
    LindirGBusAudioProcessor sumOne;
    setUp(linkOne, linked);
    setUp(sumOne, summed);
    a = b = 0;
    render(linkOne, -6.0f, -200.0f, 60, a);
    render(sumOne, -6.0f, -200.0f, 60, b);
    CHECK(sumOne.getGainReductionDb() < linkOne.getGainReductionDb() - 1.0f);
    CHECK(sumOne.getGainReductionDb() > 1.0f);
}

TEST_CASE("Dual mono leaves a quiet channel alone while Linked reduces both")
{
    for (const Mode mode : { linked, dualMono })
    {
        LindirGBusAudioProcessor processor;
        setUp(processor, mode);
        long long position = 0;
        const auto out = render(processor, -6.0f, -50.0f, 60, position);
        const size_t settled = out.left.size() / 2;
        const float leftGainDb = testing::toDb(peakOf(out.left, settled) / testing::fromDb(-6.0f));
        const float rightGainDb = testing::toDb(peakOf(out.right, settled) / testing::fromDb(-50.0f));
        INFO("mode " << mode << ": left " << leftGainDb << " dB, right " << rightGainDb << " dB");
        CHECK(leftGainDb < -12.0f);

        if (mode == dualMono)
            CHECK(rightGainDb == Approx(0.0f).margin(0.01));
        else
            CHECK(rightGainDb == Approx(leftGainDb).margin(0.05));
    }
}

TEST_CASE("Mid/Side compresses mid and side apart")
{
    // Pure mid: the same as Linked.
    LindirGBusAudioProcessor link;
    LindirGBusAudioProcessor ms;
    setUp(link, linked);
    setUp(ms, midSide);
    long long a = 0, b = 0;
    const auto reference = render(link, -6.0f, -6.0f, 40, a);
    const auto output = render(ms, -6.0f, -6.0f, 40, b);
    float worst = 0.0f;

    for (size_t index = 0; index < reference.left.size(); ++index)
        worst = std::max({ worst, std::abs(output.left[index] - reference.left[index]),
                           std::abs(output.right[index] - reference.right[index]) });

    CHECK(worst < 1.0e-5f);

    // Loud side with a quiet mid: the side is reduced, the mid is not.
    // Left = mid + side, right = mid - side.
    LindirGBusAudioProcessor processor;
    setUp(processor, midSide);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, blockSize);
    const float mid = testing::fromDb(-50.0f);
    const float side = testing::fromDb(-6.0f);
    std::vector<float> outMid, outSide;
    long long position = 0;

    for (int block = 0; block < 60; ++block)
    {
        for (int sample = 0; sample < blockSize; ++sample, ++position)
        {
            const double t = static_cast<double>(position) / rate;
            const auto m = static_cast<float>(mid * std::sin(twoPi * 300.0 * t));
            const auto s = static_cast<float>(side * std::sin(twoPi * 1000.0 * t));
            buffer.setSample(0, sample, m + s);
            buffer.setSample(1, sample, m - s);
        }

        processor.processBlock(buffer, midi);

        for (int sample = 0; sample < blockSize; ++sample)
        {
            outMid.push_back(0.5f * (buffer.getSample(0, sample) + buffer.getSample(1, sample)));
            outSide.push_back(0.5f * (buffer.getSample(0, sample) - buffer.getSample(1, sample)));
        }
    }

    const size_t settled = outMid.size() / 2;
    CHECK(testing::toDb(peakOf(outMid, settled) / mid) == Approx(0.0f).margin(0.05));
    CHECK(testing::toDb(peakOf(outSide, settled) / side) < -12.0f);
}

TEST_CASE("With a mono main bus every mode is Linked, bit-exact")
{
    LindirGBusAudioProcessor link;
    setUp(link, linked, 1);
    long long a = 0;
    const auto reference = render(link, -6.0f, -6.0f, 40, a, false, 1);

    for (const Mode mode : { summed, dualMono, midSide })
    {
        LindirGBusAudioProcessor processor;
        setUp(processor, mode, 1);
        long long b = 0;
        const auto output = render(processor, -6.0f, -6.0f, 40, b, false, 1);

        for (size_t index = 0; index < reference.left.size(); ++index)
            REQUIRE(output.left[index] == reference.left[index]);
    }
}

TEST_CASE("An external stereo key drives each channel in Dual mono")
{
    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::stereoMode, static_cast<float>(dualMono));
    testing::setParameter(processor, ids::sidechainSource, 1.0f);
    testing::prepare(processor, 2, rate, blockSize, true);

    // Main and key share one buffer: channels 0-1 main, 2-3 key.
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(4, blockSize);
    const float level = testing::fromDb(-20.0f);
    const float loud = testing::fromDb(-6.0f);
    long long position = 0;
    std::vector<float> left, right;

    for (int block = 0; block < 60; ++block)
    {
        for (int sample = 0; sample < blockSize; ++sample, ++position)
        {
            const auto s = static_cast<float>(std::sin(twoPi * 1000.0 * static_cast<double>(position) / rate));
            buffer.setSample(0, sample, level * s);
            buffer.setSample(1, sample, level * s);
            buffer.setSample(2, sample, 0.0f);
            buffer.setSample(3, sample, loud * s);
        }

        processor.processBlock(buffer, midi);

        for (int sample = 0; sample < blockSize; ++sample)
        {
            left.push_back(buffer.getSample(0, sample));
            right.push_back(buffer.getSample(1, sample));
        }
    }

    const size_t settled = left.size() / 2;
    CHECK(testing::toDb(peakOf(left, settled) / level) == Approx(0.0f).margin(0.01));
    CHECK(testing::toDb(peakOf(right, settled) / level) < -10.0f);
}

TEST_CASE("Changing the stereo mode while playing does not click")
{
    for (const bool coloured : { false, true })
    {
        LindirGBusAudioProcessor processor;
        testing::setParameter(processor, ids::headroom, coloured ? 4.0f : 0.0f);
        setUp(processor, linked);
        long long position = 0;
        auto signal = render(processor, -6.0f, -24.0f, 60, position);
        const size_t settled = signal.left.size();

        for (const Mode mode : { dualMono, midSide, summed, midSide, linked, dualMono })
        {
            testing::setParameter(processor, ids::stereoMode, static_cast<float>(mode));
            const auto more = render(processor, -6.0f, -24.0f, 10, position);
            signal.left.insert(signal.left.end(), more.left.begin(), more.left.end());
            signal.right.insert(signal.right.end(), more.right.begin(), more.right.end());
        }

        // A step in the gain would bend the sine far more than its own
        // curvature at the largest level it reaches.
        const auto w = static_cast<float>(twoPi * 1000.0 / rate);
        INFO("coloured " << coloured << ": left " << largestBend(signal.left, settled) / (peakOf(signal.left, settled) * w * w)
                         << ", right " << largestBend(signal.right, settled) / (peakOf(signal.right, settled) * w * w));
        CHECK(largestBend(signal.left, settled) < peakOf(signal.left, settled) * w * w * 1.5f);
        CHECK(largestBend(signal.right, settled) < peakOf(signal.right, settled) * w * w * 1.5f);

        for (const float value : signal.left)
            REQUIRE(std::isfinite(value));
    }
}

TEST_CASE("The STEREO knob has the four modes and goes with A/B")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, rate, 512);
    std::unique_ptr<juce::AudioProcessorEditor> base(processor.createEditor());
    auto* editor = dynamic_cast<lindirg::PluginEditor*>(base.get());
    REQUIRE(editor != nullptr);
    auto* knob = editor->findKnob(ids::stereoMode);
    REQUIRE(knob != nullptr);
    CHECK(lindirg::KnobLook::switchSteps(*knob) == lindirg::stereoModeCount);
    knob->setValue(2.0, juce::sendNotificationSync);
    CHECK(processor.getState().getStereoModeIndex() == 2);

    auto& compare = processor.getCompare();
    compare.toggle();
    testing::setParameter(processor, ids::stereoMode, 3.0f);
    compare.toggle();
    CHECK(processor.getState().getStereoModeIndex() == 2);
}
