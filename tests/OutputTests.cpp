// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// v0.3.1: output trim and the parallel mix mode.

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

// Renders a 1 kHz sine at the given level, carrying the phase across calls.
// Returns the left channel of the output; the input goes to *input if given.
std::vector<float> render(LindirGBusAudioProcessor& processor, float amplitudeDb, int blocks, long long& position,
                          std::vector<float>* input = nullptr)
{
    std::vector<float> out;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, blockSize);
    const auto amplitude = testing::fromDb(amplitudeDb);

    for (int block = 0; block < blocks; ++block)
    {
        for (int sample = 0; sample < blockSize; ++sample, ++position)
        {
            const auto value = static_cast<float>(amplitude * std::sin(twoPi * 1000.0 * static_cast<double>(position) / rate));
            buffer.setSample(0, sample, value);
            buffer.setSample(1, sample, value);

            if (input != nullptr)
                input->push_back(value);
        }

        processor.processBlock(buffer, midi);

        for (int sample = 0; sample < blockSize; ++sample)
            out.push_back(buffer.getSample(0, sample));
    }

    return out;
}

float largestStep(const std::vector<float>& signal, size_t from, size_t to)
{
    float step = 0.0f;

    for (size_t index = std::max<size_t>(from, 1); index < to; ++index)
        step = std::max(step, std::abs(signal[index] - signal[index - 1]));

    return step;
}

} // namespace

TEST_CASE("Output trim and mix mode default to 0 dB and Blend, also in older sessions")
{
    LindirGBusAudioProcessor processor;
    auto& state = processor.getState();
    CHECK(state.getOutputTrimDb() == 0.0f);
    CHECK_FALSE(state.isParallelMix());
    CHECK(state.apvts.getParameter(ids::outputTrim)->getCurrentValueAsText() == "0.0");
    CHECK(state.apvts.getParameter(ids::mixMode)->getCurrentValueAsText() == "Blend");

    testing::setParameter(processor, ids::outputTrim, 6.0f);
    testing::setParameter(processor, ids::mixMode, 1.0f);

    // A v0.3.0 session does not name either.
    auto older = state.copyState();
    older.removeChild(older.getChildWithProperty("id", ids::outputTrim), nullptr);
    older.removeChild(older.getChildWithProperty("id", ids::mixMode), nullptr);
    older.setProperty("schemaVersion", 5, nullptr);

    LindirGBusAudioProcessor opened;
    opened.getState().replaceState(older);
    CHECK(opened.getState().getOutputTrimDb() == 0.0f);
    CHECK_FALSE(opened.getState().isParallelMix());
    CHECK(static_cast<int>(opened.getState().copyState().getProperty("schemaVersion")) == lindirg::schemaVersion);
}

TEST_CASE("Output trim scales the output by its gain, after the colour")
{
    for (const float headroom : { 0.0f, 5.0f })
    {
        LindirGBusAudioProcessor plain;
        LindirGBusAudioProcessor trimmed;

        for (auto* processor : { &plain, &trimmed })
        {
            testing::setParameter(*processor, ids::threshold, -30.0f); // reducing
            testing::setParameter(*processor, ids::headroom, headroom);
            testing::prepare(*processor, 2, rate, blockSize);
        }

        testing::setParameter(trimmed, ids::outputTrim, -7.5f);
        long long a = 0, b = 0;
        const auto reference = render(plain, -12.0f, 40, a);
        const auto output = render(trimmed, -12.0f, 40, b);
        const float gain = testing::fromDb(-7.5f);
        float worst = 0.0f;

        // After the 20 ms ramp, every sample is the untrimmed one times the trim.
        for (size_t index = reference.size() / 2; index < reference.size(); ++index)
            worst = std::max(worst, std::abs(output[index] - reference[index] * gain));

        INFO("headroom index " << headroom);
        CHECK(worst < 1.0e-6f);
    }
}

TEST_CASE("Output trim is bypassed with the compressor")
{
    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::outputTrim, 12.0f);
    testing::setParameter(processor, ids::bypass, 1.0f);
    testing::prepare(processor, 2, rate, blockSize);

    long long position = 0;
    std::vector<float> input;
    const auto output = render(processor, -6.0f, 20, position, &input);

    for (size_t index = 0; index < output.size(); ++index)
        REQUIRE(output[index] == input[index]);
}

TEST_CASE("Parallel keeps the dry input at full level and adds the compressed signal")
{
    for (const float mixPercent : { 100.0f, 50.0f, 25.0f })
    {
        LindirGBusAudioProcessor blend;
        LindirGBusAudioProcessor parallel;

        for (auto* processor : { &blend, &parallel })
        {
            testing::setParameter(*processor, ids::threshold, -30.0f);
            testing::setParameter(*processor, ids::mix, mixPercent);
            testing::prepare(*processor, 2, rate, blockSize);
        }

        testing::setParameter(parallel, ids::mixMode, 1.0f);
        long long a = 0, b = 0;
        std::vector<float> input;
        const auto blended = render(blend, -6.0f, 40, a, &input);
        const auto added = render(parallel, -6.0f, 40, b);
        const float mix = mixPercent / 100.0f;
        float worst = 0.0f;

        // Mix does not reach the detector, so both reduce alike. Blend is
        // (1 - mix) dry + mix wet; Parallel is dry + mix wet. They differ by
        // exactly mix times the dry input.
        for (size_t index = blended.size() / 2; index < blended.size(); ++index)
            worst = std::max(worst, std::abs((added[index] - blended[index]) - mix * input[index]));

        INFO("mix " << mixPercent);
        CHECK(worst < 1.0e-5f);
        CHECK(blend.getGainReductionDb() > 3.0f);
    }
}

TEST_CASE("Parallel at 0% mix is the dry input, bit-exact")
{
    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::mix, 0.0f);
    testing::setParameter(processor, ids::mixMode, 1.0f);
    testing::prepare(processor, 2, rate, blockSize);

    long long position = 0;
    std::vector<float> input;
    const auto output = render(processor, -6.0f, 20, position, &input);

    for (size_t index = 0; index < output.size(); ++index)
        REQUIRE(output[index] == input[index]);
}

TEST_CASE("Changing the mix mode or the trim while playing does not click")
{
    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::mix, 60.0f);
    testing::prepare(processor, 2, rate, blockSize);

    long long position = 0;
    std::vector<float> signal = render(processor, -12.0f, 40, position);
    const size_t settled = signal.size();
    const float steady = largestStep(signal, settled / 2, settled);

    testing::setParameter(processor, ids::mixMode, 1.0f);
    auto more = render(processor, -12.0f, 10, position);
    signal.insert(signal.end(), more.begin(), more.end());
    testing::setParameter(processor, ids::outputTrim, 18.0f);
    more = render(processor, -12.0f, 10, position);
    signal.insert(signal.end(), more.begin(), more.end());

    // The steepest a 1 kHz sine can move per sample is its peak times
    // 2 pi f / fs. Bound every step by that of the loudest level reached, so a
    // jump in the gain would show.
    float peak = 0.0f;

    for (size_t index = settled; index < signal.size(); ++index)
        peak = std::max(peak, std::abs(signal[index]));

    const auto allowed = static_cast<float>(peak * twoPi * 1000.0 / rate * 1.05);
    CHECK(steady > 0.0f);
    CHECK(largestStep(signal, settled, signal.size()) < allowed);
}

TEST_CASE("Trim and mix mode are undoable and stored with A/B and presets")
{
    CHECK(lindirg::ParameterHistory::isUndoable(ids::outputTrim));
    CHECK(lindirg::ParameterHistory::isUndoable(ids::mixMode));

    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::outputTrim, -3.0f);
    processor.getCompare().toggle();
    testing::setParameter(processor, ids::outputTrim, 4.0f);
    testing::setParameter(processor, ids::mixMode, 1.0f);
    processor.getCompare().toggle();
    CHECK(processor.getState().getOutputTrimDb() == Approx(-3.0f));
    CHECK_FALSE(processor.getState().isParallelMix());
}

TEST_CASE("Editor has the trim knob and the parallel switch")
{
    LindirGBusAudioProcessor processor;
    lindirg::PluginEditor editor(processor);
    auto& button = editor.getParallelButton();
    CHECK(button.isVisible());
    CHECK_FALSE(button.getToggleState());
    button.setToggleState(true, juce::sendNotificationSync);
    CHECK(processor.getState().isParallelMix());
    CHECK(editor.getLocalBounds().contains(button.getBounds()));
}
