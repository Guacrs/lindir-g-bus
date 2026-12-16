// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// v0.2.5: analog colour, set by the Headroom control.

#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using Catch::Approx;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
constexpr double twoPi = 6.283185307179586;
constexpr double rate = 48000.0;
constexpr double tone = 1000.0;
constexpr int blockSize = 480;

// Index of a headroom in dB.
float headroomIndex(float db)
{
    for (int index = 0; index < lindirg::headroomCount; ++index)
        if (lindirg::headroomDb[index] == db)
            return static_cast<float>(index);

    FAIL("no such headroom");
    return 0.0f;
}

std::vector<float> renderTone(LindirGBusAudioProcessor& processor, float amplitudeDb, int blocks,
                              long long& position, std::vector<float>* input = nullptr)
{
    std::vector<float> out;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, blockSize);
    const auto amplitude = testing::fromDb(amplitudeDb);

    for (int block = 0; block < blocks; ++block)
    {
        for (int sample = 0; sample < blockSize; ++sample, ++position)
        {
            const auto value = static_cast<float>(amplitude * std::sin(twoPi * tone * static_cast<double>(position) / rate));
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

// Amplitude of the given harmonic of the test tone over the last 4800
// samples (100 whole cycles), by Goertzel.
double harmonic(const std::vector<float>& signal, int number)
{
    const int length = 4800;
    const size_t start = signal.size() - static_cast<size_t>(length);
    const double w = twoPi * tone * number / rate;
    double re = 0.0, im = 0.0;

    for (int n = 0; n < length; ++n)
    {
        const double x = signal[start + static_cast<size_t>(n)];
        re += x * std::cos(w * n);
        im -= x * std::sin(w * n);
    }

    return 2.0 * std::sqrt(re * re + im * im) / length;
}

double thdPercent(const std::vector<float>& signal)
{
    double sum = 0.0;

    for (int number = 2; number <= 9; ++number)
        sum += std::pow(harmonic(signal, number), 2.0);

    return 100.0 * std::sqrt(sum) / harmonic(signal, 1);
}

struct Setup
{
    float headroomDb = 0.0f;
    float thresholdDb = 0.0f;
    float mix = 100.0f;
};

std::vector<float> settledTone(const Setup& setup, float amplitudeDb, std::vector<float>* input = nullptr)
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, rate, blockSize);
    testing::setParameter(processor, ids::threshold, setup.thresholdDb);
    testing::setParameter(processor, ids::attackTime, 30.0f);  // 30 ms
    testing::setParameter(processor, ids::releaseTime, 1.2f); // 1.2 s
    testing::setParameter(processor, ids::mix, setup.mix);
    testing::setParameter(processor, ids::headroom, headroomIndex(setup.headroomDb));
    long long position = 0;
    return renderTone(processor, amplitudeDb, 200, position, input);
}
} // namespace

TEST_CASE("Headroom is Clean by default and in a session from before it existed")
{
    LindirGBusAudioProcessor fresh;
    CHECK(fresh.getState().getHeadroomIndex() == 0);
    CHECK(fresh.getState().getHeadroomDb() == 0.0f);

    juce::XmlElement xml("LindirGBus");
    auto* threshold = xml.createNewChildElement("PARAM");
    threshold->setAttribute("id", ids::threshold);
    threshold->setAttribute("value", -12.0);
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary(xml, data);
    LindirGBusAudioProcessor old;
    old.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
    CHECK(old.getState().getHeadroomIndex() == 0);
}

TEST_CASE("The colour stages have unity gain at low level")
{
    CHECK(lindirg::ConsoleColour::stage(1.0e-4f, 0.1f, 0.1f) == Approx(1.0e-4f).epsilon(1.0e-6));
    CHECK(lindirg::ConsoleColour::stage(-1.0e-4f, 0.1f, 0.1f) == Approx(-1.0e-4f).epsilon(1.0e-6));
    CHECK(lindirg::ConsoleColour::stage(0.0f, 0.1f, 0.1f) == 0.0f);
    // Never past the ceiling, and the positive side clips higher.
    CHECK(lindirg::ConsoleColour::stage(100.0f, 0.1f, 0.1f) < 0.1101f);
    CHECK(lindirg::ConsoleColour::stage(-100.0f, 0.1f, 0.1f) > -0.0901f);
    CHECK(lindirg::ConsoleColour::stage(0.2f, 0.1f, 0.1f) > -lindirg::ConsoleColour::stage(-0.2f, 0.1f, 0.1f));
}

TEST_CASE("At 28 dB of headroom a normal level stays nearly clean")
{
    const auto out = settledTone({ 28.0f, 0.0f }, -18.0f);
    CHECK(thdPercent(out) < 0.01);
    CHECK(testing::toDb(static_cast<float>(harmonic(out, 1))) == Approx(-18.0f).margin(0.01f));
}

TEST_CASE("Less headroom gives more distortion, and 4 dB is heavy")
{
    std::vector<double> thd;

    for (const float headroom : { 28.0f, 20.0f, 12.0f, 4.0f })
        thd.push_back(thdPercent(settledTone({ headroom, 0.0f }, -12.0f)));

    INFO("THD % at 28, 20, 12, 4 dB: " << thd[0] << ", " << thd[1] << ", " << thd[2] << ", " << thd[3]);
    CHECK(thd[0] < thd[1]);
    CHECK(thd[1] < thd[2]);
    CHECK(thd[2] < thd[3]);
    CHECK(thd[0] < 0.02);
    CHECK(thd[3] > 3.0);
}

TEST_CASE("Near clipping the stages add even harmonics, not only odd ones")
{
    const auto out = settledTone({ 8.0f, 0.0f }, -12.0f);
    const double second = harmonic(out, 2) / harmonic(out, 1);
    CHECK(testing::toDb(static_cast<float>(second)) > -60.0f);
}

TEST_CASE("The VCA's distortion grows with the gain reduction")
{
    // 28 dB of headroom keeps the op-amp stages out of it, so what changes
    // between the two is the VCA. Clean at the same settings is the baseline
    // for the gain moving inside each cycle.
    const auto secondDb = [](float headroom, float threshold)
    {
        const auto out = settledTone({ headroom, threshold }, -6.0f);
        return testing::toDb(static_cast<float>(harmonic(out, 2) / harmonic(out, 1)));
    };

    const float noReduction = secondDb(28.0f, 0.0f);
    const float reducing = secondDb(28.0f, -24.0f);
    const float cleanReducing = secondDb(0.0f, -24.0f);
    INFO("second harmonic, dB re fundamental: " << noReduction << " without reduction, " << reducing
                                                << " reducing, " << cleanReducing << " Clean and reducing");
    CHECK(reducing > noReduction + 10.0f);
    CHECK(reducing > cleanReducing + 6.0f);
}

TEST_CASE("Coloured output carries no DC and stays under the output stage's ceiling")
{
    const auto out = settledTone({ 4.0f, 0.0f }, 0.0f);
    const size_t tail = 48000;
    double mean = 0.0;
    float peak = 0.0f;

    for (size_t n = out.size() - tail; n < out.size(); ++n)
    {
        mean += out[n];
        peak = std::max(peak, std::abs(out[n]));
    }

    mean /= static_cast<double>(tail);
    const float ceiling = lindirg::ConsoleColour::ceilingForHeadroom(4.0f);
    CHECK(std::abs(mean) < 1.0e-4);
    CHECK(peak < ceiling * 1.15f);
}

TEST_CASE("With Mix at 0 the colour leaves the dry signal bit-exact")
{
    std::vector<float> input;
    const auto out = settledTone({ 4.0f, -30.0f, 0.0f }, -6.0f, &input);
    REQUIRE(out.size() == input.size());

    // After Mix's 20 ms ramp from its default.
    for (size_t n = 4 * blockSize; n < out.size(); ++n)
        REQUIRE(out[n] == input[n]);
}

TEST_CASE("Headroom changes while playing fade, and Clean returns bit-exact")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, rate, blockSize);
    testing::setParameter(processor, ids::threshold, 0.0f);
    long long position = 0;
    std::vector<float> out = renderTone(processor, -20.0f, 20, position);

    for (const float headroom : { 4.0f, 28.0f, 8.0f, 0.0f })
    {
        testing::setParameter(processor, ids::headroom, headroomIndex(headroom));
        const auto part = renderTone(processor, -20.0f, 20, position);
        out.insert(out.end(), part.begin(), part.end());
    }

    float largestStep = 0.0f;

    for (size_t n = 1; n < out.size(); ++n)
    {
        REQUIRE(std::isfinite(out[n]));
        largestStep = std::max(largestStep, std::abs(out[n] - out[n - 1]));
    }

    // A 1 kHz sine at -20 dBFS moves at most 0.0131 per sample.
    CHECK(largestStep < 0.018f);

    std::vector<float> input;
    const auto clean = renderTone(processor, -20.0f, 5, position, &input);

    CHECK(processor.getGainReductionDb() == 0.0f);

    for (size_t n = 0; n < clean.size(); ++n)
    {
        INFO(n << ": " << std::hexfloat << clean[n] << " " << input[n]);
        REQUIRE(clean[n] == input[n]);
    }
}

TEST_CASE("Colour works with oversampling and on the v0.1 engine")
{
    for (const bool v01 : { false, true })
    {
        LindirGBusAudioProcessor processor;
        testing::setParameter(processor, ids::oversampling, 2.0f);
        testing::setParameter(processor, ids::headroom, headroomIndex(12.0f));
        testing::setParameter(processor, ids::threshold, -20.0f);

        if (v01)
            testing::useV01(processor);

        testing::prepare(processor, 2, rate, blockSize);
        long long position = 0;
        const auto out = renderTone(processor, -6.0f, 100, position);
        CHECK(processor.getGainReductionDb() > 3.0f);
        CHECK(thdPercent(out) > 0.01);

        for (const float sample : out)
            REQUIRE(std::isfinite(sample));
    }
}
