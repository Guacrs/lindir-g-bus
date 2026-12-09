// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DSP/BusCompressor.h"
#include "State/ParameterIDs.h"
#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using lindirg::Ballistics;

namespace
{
// Samples until the reduction falls below a level (here a quarter of its peak), from where it is now.
int samplesToFall(Ballistics& ballistics, float belowDb, int limit)
{
    for (int sample = 0; sample < limit; ++sample)
        if (ballistics.process(0.0f) < belowDb)
            return sample;

    return limit;
}
} // namespace

TEST_CASE("v0.1 engine: every attack switch position is a one-pole time constant")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
    {
        for (const float attackMs : lindirg::attackMs)
        {
            Ballistics ballistics;
            ballistics.prepare(rate);
            ballistics.setTimes(attackMs, 0.3f, false);
            const double tauSamples = attackMs * 0.001 * rate;
            const int count = std::max(1, static_cast<int>(std::lround(tauSamples)));
            float reduction = 0.0f;

            for (int sample = 0; sample < count; ++sample)
                reduction = ballistics.process(10.0f);

            INFO("rate " << rate << " attack " << attackMs << " ms");
            const double expected = 10.0 * (1.0 - std::exp(-count / tauSamples));
            CHECK(reduction == Approx(expected).epsilon(1.0e-3));
            CHECK(std::abs(count - tauSamples) < 0.5 + 1.0e-9);
        }
    }
}

TEST_CASE("v0.1 engine: every fixed release position is a one-pole time constant")
{
    for (const float releaseSeconds : lindirg::releaseSeconds)
    {
        Ballistics ballistics;
        ballistics.prepare(48000.0);
        ballistics.setTimes(0.1f, releaseSeconds, false);

        for (int sample = 0; sample < 4800; ++sample)
            ballistics.process(10.0f);

        REQUIRE(ballistics.currentDb() == Approx(10.0f).margin(1.0e-3));
        const int tau = static_cast<int>(std::lround(releaseSeconds * 48000.0));
        float reduction = 0.0f;

        for (int sample = 0; sample < tau; ++sample)
            reduction = ballistics.process(0.0f);

        INFO("release " << releaseSeconds << " s");
        CHECK(reduction == Approx(10.0f * std::exp(-1.0f)).epsilon(0.01));
    }
}

TEST_CASE("v0.1 engine: reduction settles to exactly zero after release")
{
    Ballistics ballistics;
    ballistics.prepare(48000.0);
    ballistics.setTimes(1.0f, 0.1f, false);

    for (int sample = 0; sample < 4800; ++sample)
        ballistics.process(12.0f);

    for (int sample = 0; sample < 48000 * 3; ++sample)
        ballistics.process(0.0f);

    CHECK(ballistics.currentDb() == 0.0f);
}

TEST_CASE("v0.1 engine: auto release lets go of a transient quickly and of sustained compression slowly")
{
    constexpr double rate = 48000.0;

    Ballistics burst;
    burst.prepare(rate);
    burst.setTimes(1.0f, 0.0f, true);

    for (int sample = 0; sample < static_cast<int>(0.02 * rate); ++sample)
        burst.process(8.0f);

    const float burstPeak = burst.currentDb();
    const int burstRecovery = samplesToFall(burst, 0.25f * burstPeak, static_cast<int>(10 * rate));

    Ballistics sustained;
    sustained.prepare(rate);
    sustained.setTimes(1.0f, 0.0f, true);

    for (int sample = 0; sample < static_cast<int>(3.0 * rate); ++sample)
        sustained.process(8.0f);

    const float sustainedPeak = sustained.currentDb();
    const int sustainedRecovery = samplesToFall(sustained, 0.25f * sustainedPeak, static_cast<int>(10 * rate));

    INFO("burst " << burstRecovery / rate << " s, sustained " << sustainedRecovery / rate << " s");
    CHECK(burstPeak > 7.5f);
    CHECK(sustainedPeak == Approx(8.0f).margin(0.05));
    CHECK(burstRecovery < static_cast<int>(0.25 * rate));
    CHECK(sustainedRecovery > static_cast<int>(1.5 * rate));
    CHECK(sustainedRecovery > 6 * burstRecovery);
}

TEST_CASE("v0.1 engine: a steady level over threshold is reduced by the static curve")
{
    lindirg::BusCompressor compressor;
    lindirg::CompressorSettings settings;
    settings.engine = lindirg::Engine::feedForward;
    settings.thresholdDb = -20.0f;
    settings.ratio = 4.0f;
    settings.attackMs = 3.0f;
    settings.releaseSeconds = 0.3f;
    settings.autoRelease = false;
    compressor.setSettings(settings, true);
    compressor.prepare(48000.0, 512);

    juce::AudioBuffer<float> buffer(2, 48000);
    testing::fillSquare(buffer, 0, 1.0f);
    testing::fillSquare(buffer, 1, 1.0f);
    compressor.process(buffer, nullptr);

    // 0 dBFS is 20 dB over: 15 dB of reduction at 4:1.
    CHECK(compressor.currentReductionDb() == Approx(15.0f).margin(0.01));
    CHECK(testing::toDb(std::abs(buffer.getSample(0, 47999))) == Approx(-15.0f).margin(0.02));
    CHECK(testing::toDb(std::abs(buffer.getSample(1, 47999))) == Approx(-15.0f).margin(0.02));
}
