// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// Regression tests for the v0.2.3 fixes from the December 2026 upgrade review.

#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <regex>
#include <sstream>

using Catch::Approx;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
void runSquare(LindirGBusAudioProcessor& processor, juce::AudioBuffer<float>& buffer, float amplitude, int blocks)
{
    juce::MidiBuffer midi;

    for (int index = 0; index < blocks; ++index)
    {
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            testing::fillSquare(buffer, channel, amplitude);

        processor.processBlock(buffer, midi);
    }
}
} // namespace

TEST_CASE("The version the Audio Unit reports is the newest shipped stage in the roadmap")
{
    std::ifstream file(std::string(LINDIRG_SOURCE_DIR) + "/ROADMAP.md");
    REQUIRE(file.good());
    std::stringstream text;
    text << file.rdbuf();
    const std::string roadmap = text.str();

    const auto shippedAt = roadmap.find("Shipped:");
    const auto plannedAt = roadmap.find("Planned", shippedAt);
    REQUIRE(shippedAt != std::string::npos);
    REQUIRE(plannedAt != std::string::npos);
    const std::string shipped = roadmap.substr(shippedAt, plannedAt - shippedAt);

    std::string newest;
    const std::regex entry(R"(\n- v(\d+\.\d+\.\d+) )");

    for (auto it = std::sregex_iterator(shipped.begin(), shipped.end(), entry); it != std::sregex_iterator(); ++it)
        newest = (*it)[1];

    CHECK(newest == LINDIRG_VERSION_STRING);
}

TEST_CASE("The auto-fade keeps running while IN is off")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, 0.0f);
    testing::setParameter(processor, ids::fadeRate, 1.0f);
    juce::AudioBuffer<float> buffer(2, 480);

    // IN off first and settled, then the fade starts.
    testing::setParameter(processor, ids::bypass, 1.0f);
    runSquare(processor, buffer, 0.1f, 4);
    testing::setParameter(processor, ids::autoFade, 1.0f);

    // Half way through a 1 s fade the output is 40 dB down.
    runSquare(processor, buffer, 0.1f, 50);
    CHECK(processor.getFadeLevelDb() == Approx(-40.0f).margin(0.5f));
    CHECK(testing::toDb(std::abs(buffer.getSample(0, 479)) / 0.1f) == Approx(-40.0f).margin(0.5f));

    // Past the end it is silent, still with IN off.
    runSquare(processor, buffer, 0.1f, 60);
    CHECK(buffer.getMagnitude(0, 480) == 0.0f);

    // Pressing IN while faded out keeps it faded out.
    testing::setParameter(processor, ids::bypass, 0.0f);
    runSquare(processor, buffer, 0.1f, 4);
    CHECK(buffer.getMagnitude(0, 480) == 0.0f);

    // Fading back up with IN off returns to the exact input.
    testing::setParameter(processor, ids::bypass, 1.0f);
    testing::setParameter(processor, ids::autoFade, 0.0f);
    runSquare(processor, buffer, 0.1f, 110);
    CHECK(buffer.getSample(0, 0) == 0.1f);
    CHECK(buffer.getSample(1, 479) == -0.1f);
}

TEST_CASE("A fade in progress does not stop when IN is switched off")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, ids::threshold, 0.0f);
    testing::setParameter(processor, ids::fadeRate, 2.0f);
    testing::setParameter(processor, ids::autoFade, 1.0f);
    juce::AudioBuffer<float> buffer(2, 480);

    runSquare(processor, buffer, 0.1f, 50); // 0.5 s of a 2 s fade
    const float before = processor.getFadeLevelDb();
    REQUIRE(before == Approx(-20.0f).margin(0.5f));

    testing::setParameter(processor, ids::bypass, 1.0f);
    runSquare(processor, buffer, 0.1f, 50);
    CHECK(processor.getFadeLevelDb() == Approx(-40.0f).margin(0.5f));
}
