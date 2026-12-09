// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DSP/BusCompressor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using lindirg::GainComputer;
using Catch::Approx;

TEST_CASE("Below the knee there is no gain reduction")
{
    for (const float ratio : { 2.0f, 4.0f, 10.0f })
    {
        CHECK(GainComputer::reductionDb(-40.0f, -10.0f, ratio) == 0.0f);
        CHECK(GainComputer::reductionDb(-13.0f, -10.0f, ratio) == 0.0f); // knee starts 3 dB below
    }
}

TEST_CASE("Above the knee the slope is 1 - 1/ratio")
{
    // 20 dB over threshold.
    CHECK(GainComputer::reductionDb(10.0f, -10.0f, 2.0f) == Approx(10.0f));
    CHECK(GainComputer::reductionDb(10.0f, -10.0f, 4.0f) == Approx(15.0f));
    CHECK(GainComputer::reductionDb(10.0f, -10.0f, 10.0f) == Approx(18.0f));
}

TEST_CASE("The knee is continuous at both edges and monotonic")
{
    for (const float ratio : { 2.0f, 4.0f, 10.0f })
    {
        const float half = 0.5f * GainComputer::kneeDb;
        CHECK(GainComputer::reductionDb(-10.0f - half + 1.0e-4f, -10.0f, ratio) == Approx(0.0f).margin(1.0e-4));

        const float slope = 1.0f - 1.0f / ratio;
        CHECK(GainComputer::reductionDb(-10.0f + half - 1.0e-4f, -10.0f, ratio)
              == Approx(slope * half).margin(1.0e-3));

        // At the threshold itself a quadratic knee gives an eighth of the knee times the slope.
        CHECK(GainComputer::reductionDb(-10.0f, -10.0f, ratio) == Approx(slope * GainComputer::kneeDb / 8.0f));

        float previous = 0.0f;

        for (float level = -30.0f; level <= 10.0f; level += 0.05f)
        {
            const float reduction = GainComputer::reductionDb(level, -10.0f, ratio);
            CHECK(reduction >= previous - 1.0e-6f);
            previous = reduction;
        }
    }
}

TEST_CASE("Sidechain high-pass is off at 0 Hz and attenuates below its cutoff")
{
    lindirg::SidechainHighPass filter;
    filter.prepare(48000.0);
    filter.setCutoff(0.0f);
    CHECK_FALSE(filter.isActive());
    CHECK(filter.process(0, 0.5f) == 0.5f);

    const auto steadyPeak = [&filter](float hz)
    {
        filter.reset();
        float peak = 0.0f;

        for (int sample = 0; sample < 48000; ++sample)
        {
            const float out = filter.process(0, std::sin(6.2831853f * hz * static_cast<float>(sample) / 48000.0f));

            if (sample > 24000)
                peak = std::max(peak, std::abs(out));
        }

        return 20.0f * std::log10(peak);
    };

    filter.setCutoff(150.0f);
    CHECK(filter.isActive());
    CHECK(steadyPeak(150.0f) == Approx(-3.01f).margin(0.15f));     // Butterworth corner
    CHECK(steadyPeak(37.5f) == Approx(-24.1f).margin(0.5f));       // two octaves down, 12 dB/octave
    CHECK(steadyPeak(2000.0f) == Approx(0.0f).margin(0.05f));
}
