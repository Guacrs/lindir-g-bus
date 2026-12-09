// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DSP/BusCompressor.h"
#include "State/ParameterIDs.h"
#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using lindirg::ConsoleCurve;
using lindirg::TimingNetwork;

namespace
{
constexpr double rate = 48000.0;

lindirg::CompressorSettings console(int ratioIndex, float attackMs, int releaseIndex, float thresholdDb)
{
    lindirg::CompressorSettings s;
    s.engine = lindirg::Engine::console;
    s.thresholdDb = thresholdDb;
    s.ratioIndex = ratioIndex;
    s.ratio = lindirg::ratioValues[ratioIndex];
    s.attackMs = attackMs;
    s.autoRelease = releaseIndex == lindirg::releaseAutoIndex;
    s.releaseSeconds = s.autoRelease ? 0.1f : lindirg::releaseSeconds[releaseIndex];
    return s;
}

// Runs a steady-peak square at a level through a compressor, sample by sample.
std::vector<float> runSquare(lindirg::BusCompressor& compressor, float levelDb, double seconds)
{
    const float amplitude = testing::fromDb(levelDb);
    const auto count = static_cast<size_t>(seconds * rate);
    std::vector<float> reduction(count);
    juce::AudioBuffer<float> block(2, 1);

    for (size_t n = 0; n < count; ++n)
    {
        const float value = ((n / 24) % 2 == 0) ? amplitude : -amplitude;
        block.setSample(0, 0, value);
        block.setSample(1, 0, value);
        compressor.process(block, nullptr);
        reduction[n] = compressor.currentReductionDb();
    }

    return reduction;
}
} // namespace

TEST_CASE("Console curve: the feedback view inverts the feed-forward view")
{
    for (int index = 0; index < lindirg::ratioCount; ++index)
    {
        const auto curve = ConsoleCurve::forRatioIndex(index);

        for (float input = -40.0f; input <= 10.0f; input += 0.05f)
        {
            const float reduction = curve.reductionForInput(input, -20.0f);
            INFO("ratio " << curve.ratio << " input " << input);
            CHECK(curve.reductionForOutput(input - reduction, -20.0f) == Approx(reduction).margin(2.0e-4));
        }
    }
}

TEST_CASE("Console curve: one threshold gives the measured G384 reductions at 0 dBFS")
{
    // 14.5, 16.3, and 16.7 dB at 2:1, 4:1, and 10:1 for one threshold setting.
    const float threshold = -16.7f / 0.9f;
    CHECK(ConsoleCurve::forRatioIndex(0).reductionForInput(0.0f, threshold) == Approx(14.5f).margin(0.01));
    CHECK(ConsoleCurve::forRatioIndex(1).reductionForInput(0.0f, threshold) == Approx(16.3f).margin(0.01));
    CHECK(ConsoleCurve::forRatioIndex(2).reductionForInput(0.0f, threshold) == Approx(16.7f).margin(0.01));

    // Lower ratios move the knee down, and the knee narrows as the ratio rises.
    CHECK(ConsoleCurve::forRatioIndex(0).offsetDb < ConsoleCurve::forRatioIndex(1).offsetDb);
    CHECK(ConsoleCurve::forRatioIndex(1).offsetDb < ConsoleCurve::forRatioIndex(2).offsetDb);
    CHECK(ConsoleCurve::forRatioIndex(0).kneeDb > ConsoleCurve::forRatioIndex(1).kneeDb);
    CHECK(ConsoleCurve::forRatioIndex(1).kneeDb > ConsoleCurve::forRatioIndex(2).kneeDb);
}

TEST_CASE("Console loop settles on the static curve for a steady level")
{
    for (int index = 0; index < lindirg::ratioCount; ++index)
    {
        for (const float level : { -25.0f, -15.0f, -6.0f, 0.0f })
        {
            lindirg::BusCompressor compressor;
            compressor.setSettings(console(index, 1.0f, 1, -20.0f), true);
            compressor.prepare(rate, 512);
            const auto r = runSquare(compressor, level, 0.5);
            INFO("ratio index " << index << " level " << level);
            CHECK(r.back() == Approx(testing::consoleReduction(level, -20.0f, index)).margin(0.02));
        }
    }
}

TEST_CASE("Console loop: effective attack is the nominal time divided by the loop gain")
{
    for (const int ratioIndex : { 1, 2 })
    {
        for (const float attack : { 1.0f, 10.0f, 30.0f })
        {
            lindirg::BusCompressor compressor;
            compressor.setSettings(console(ratioIndex, attack, 3, -30.0f), true);
            compressor.prepare(rate, 512);
            const auto curve = ConsoleCurve::forRatioIndex(ratioIndex);
            const auto r = runSquare(compressor, -30.0f + curve.offsetDb + 10.0f, 0.4);
            const float final = r.back();
            size_t n = 0;

            while (n < r.size() && r[n] < 0.632f * final)
                ++n;

            const double t63 = static_cast<double>(n) / rate;
            const double expected = attack * 0.001 / curve.ratio;
            INFO("ratio " << curve.ratio << " attack " << attack << " ms: t63 " << t63 * 1000.0 << " ms");
            CHECK(t63 == Approx(expected).epsilon(0.12));
        }
    }
}

TEST_CASE("Console loop stays stable at the fastest attack and 10:1")
{
    for (const double sampleRate : { 44100.0, 96000.0 })
    {
        lindirg::BusCompressor compressor;
        compressor.setSettings(console(2, 0.1f, 0, -30.0f), true);
        compressor.prepare(sampleRate, 64);
        juce::AudioBuffer<float> block(2, 64);
        float worst = 0.0f;

        for (int index = 0; index < 2000; ++index)
        {
            for (int sample = 0; sample < 64; ++sample)
            {
                const double t = static_cast<double>(index * 64 + sample) / sampleRate;
                const float value = static_cast<float>(std::sin(6.283185307 * 40.0 * t) + 0.3 * std::sin(6.283185307 * 3100.0 * t));
                block.setSample(0, sample, value);
                block.setSample(1, sample, value);
            }

            compressor.process(block, nullptr);

            for (int sample = 0; sample < 64; ++sample)
                REQUIRE(std::isfinite(block.getSample(0, sample)));

            worst = std::max(worst, compressor.currentReductionDb());
        }

        // Never more than the curve asks for at the signal's peak.
        CHECK(worst <= testing::consoleReduction(testing::toDb(1.3f), -30.0f, 2) + 0.05f);
    }
}

TEST_CASE("Console fixed release is the RC time constant in silence")
{
    for (int index = 0; index < 4; ++index)
    {
        lindirg::BusCompressor compressor;
        compressor.setSettings(console(1, 1.0f, index, -30.0f), true);
        compressor.prepare(rate, 512);
        runSquare(compressor, 0.0f, 0.5);
        const float start = compressor.currentReductionDb();
        const auto r = runSquare(compressor, -150.0f, lindirg::releaseSeconds[index]);
        INFO("release " << lindirg::releaseSeconds[index]);
        CHECK(r.back() == Approx(start * std::exp(-1.0f)).epsilon(0.01));
    }
}

TEST_CASE("Console auto release is the stacked 43 ms and 5.1 s network")
{
    // After sustained compression the charge sits mostly on the slow cell, in
    // the ratio of the two resistors.
    lindirg::BusCompressor sustained;
    sustained.setSettings(console(1, 1.0f, lindirg::releaseAutoIndex, -30.0f), true);
    sustained.prepare(rate, 512);
    runSquare(sustained, -20.0f, 30.0);
    const auto& network = sustained.network();
    const double slowShare = network.slowCellDb() / (network.fastCellDb() + network.slowCellDb());
    CHECK(slowShare == Approx(TimingNetwork::autoR2 / (TimingNetwork::autoR1 + TimingNetwork::autoR2)).margin(0.01));

    // In silence each cell then decays with its own time constant.
    const float fast0 = network.fastCellDb();
    const float slow0 = network.slowCellDb();
    runSquare(sustained, -150.0f, 0.0428);
    CHECK(network.fastCellDb() == Approx(fast0 * std::exp(-1.0f)).epsilon(0.02));
    CHECK(network.slowCellDb() == Approx(slow0 * std::exp(-0.0428f / 5.1f)).epsilon(0.002));

    // A 10 ms burst charges mostly the fast cell and recovers quickly; a long
    // one hangs on.
    const auto recovery = [](double burst)
    {
        lindirg::BusCompressor compressor;
        compressor.setSettings(console(1, 1.0f, lindirg::releaseAutoIndex, -30.0f), true);
        compressor.prepare(rate, 512);
        runSquare(compressor, -20.0f, burst);
        const float peak = compressor.currentReductionDb();
        const auto r = runSquare(compressor, -150.0f, 15.0);
        size_t n = 0;

        while (n < r.size() && r[n] > 0.368f * peak)
            ++n;

        return static_cast<double>(n) / rate;
    };

    const double shortBurst = recovery(0.01);
    const double longBurst = recovery(2.0);
    INFO("10 ms burst " << shortBurst << " s, 2 s burst " << longBurst << " s");
    CHECK(shortBurst < 0.08);
    CHECK(longBurst > 2.0);
}

TEST_CASE("Make-up gain does not change what the detector hears")
{
    float reductions[2] {};

    for (int pass = 0; pass < 2; ++pass)
    {
        lindirg::BusCompressor compressor;
        auto settings = console(1, 3.0f, 1, -24.0f);
        settings.makeupDb = pass == 0 ? 0.0f : 12.0f;
        compressor.setSettings(settings, true);
        compressor.prepare(rate, 512);
        reductions[pass] = runSquare(compressor, -6.0f, 0.5).back();
    }

    CHECK(reductions[0] == reductions[1]);
    CHECK(reductions[0] > 5.0f);
}

TEST_CASE("Auto fade moves linearly in dB, reaches silence at the rate, and comes back bit-exact")
{
    lindirg::AutoFade fade;
    fade.prepare(1000.0);
    fade.setRateSeconds(2.0f);
    fade.setFadedOut(false, true);
    CHECK(fade.next() == 1.0f);

    fade.setFadedOut(true, false);
    float gain = 1.0f;

    for (int n = 0; n < 1000; ++n)
        gain = fade.next();

    CHECK(testing::toDb(gain) == Approx(lindirg::AutoFade::floorDb * 0.5f).margin(0.1));

    for (int n = 0; n < 1001; ++n)
        gain = fade.next();

    CHECK(gain == 0.0f);

    fade.setFadedOut(false, false);

    for (int n = 0; n < 2100; ++n)
        gain = fade.next();

    CHECK(gain == 1.0f);
    CHECK(fade.isIdleAtUnity());
}

TEST_CASE("Auto fade through the processor silences the output and returns to unity")
{
    lindirg::LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 480);
    testing::setParameter(processor, lindirg::ParameterIDs::threshold, 0.0f);
    testing::setParameter(processor, lindirg::ParameterIDs::fadeRate, 1.0f);
    testing::setParameter(processor, lindirg::ParameterIDs::autoFade, 1.0f);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, 480);

    for (int index = 0; index < 110; ++index)
    {
        testing::fillSquare(buffer, 0, 0.1f);
        testing::fillSquare(buffer, 1, 0.1f);
        processor.processBlock(buffer, midi);
    }

    CHECK(buffer.getMagnitude(0, 480) == 0.0f);
    testing::setParameter(processor, lindirg::ParameterIDs::autoFade, 0.0f);

    for (int index = 0; index < 110; ++index)
    {
        testing::fillSquare(buffer, 0, 0.1f);
        testing::fillSquare(buffer, 1, 0.1f);
        processor.processBlock(buffer, midi);
    }

    CHECK(buffer.getSample(0, 0) == 0.1f);
}
