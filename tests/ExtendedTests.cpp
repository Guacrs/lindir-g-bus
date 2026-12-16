// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// v0.3.2: Extended ratios, attack and release times, and Range.

#include "DSP/BusCompressor.h"
#include "State/ParameterIDs.h"
#include "TestHelpers.h"
#include "UI/PluginEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using Catch::Approx;
using lindirg::ConsoleCurve;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;

namespace
{
constexpr double twoPi = 6.283185307179586;
constexpr double rate = 48000.0;
constexpr int blockSize = 480;

std::vector<float> render(LindirGBusAudioProcessor& processor, float amplitudeDb, int blocks, long long& position)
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
        }

        processor.processBlock(buffer, midi);

        for (int sample = 0; sample < blockSize; ++sample)
            out.push_back(buffer.getSample(0, sample));
    }

    return out;
}

float plain(LindirGBusAudioProcessor& processor, const char* id)
{
    auto* parameter = processor.getState().apvts.getParameter(id);
    REQUIRE(parameter != nullptr);
    return parameter->convertFrom0to1(parameter->getValue());
}

lindirg::CompressorSettings extended(float ratio, float attackMs, float releaseSeconds, float thresholdDb)
{
    lindirg::CompressorSettings s;
    s.engine = lindirg::Engine::console;
    s.thresholdDb = thresholdDb;
    s.ratio = ratio;
    s.attackMs = attackMs;
    s.autoRelease = false;
    s.releaseSeconds = releaseSeconds;
    return s;
}

std::vector<float> runSquare(lindirg::BusCompressor& compressor, float levelDb, double seconds, double sampleRate = rate)
{
    const float amplitude = testing::fromDb(levelDb);
    const auto count = static_cast<size_t>(seconds * sampleRate);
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

float largestStep(const std::vector<float>& signal, size_t from, size_t to)
{
    float step = 0.0f;

    for (size_t index = std::max<size_t>(from, 1); index < to; ++index)
        step = std::max(step, std::abs(signal[index] - signal[index - 1]));

    return step;
}
} // namespace

TEST_CASE("Extended defaults to off with Range off, also in older sessions")
{
    LindirGBusAudioProcessor processor;
    auto& state = processor.getState();
    CHECK_FALSE(state.isExtended());
    CHECK(state.getRangeDb() == 0.0f);
    CHECK(state.apvts.getParameter(ids::range)->getCurrentValueAsText() == "Off");
    CHECK(state.apvts.getParameter(ids::extendedRatio)->getCurrentValueAsText() == "4:1");
    CHECK(state.apvts.getParameter(ids::extendedAttack)->getCurrentValueAsText() == "10 ms");
    CHECK(state.apvts.getParameter(ids::extendedRelease)->getCurrentValueAsText() == "Auto");

    testing::setParameter(processor, ids::range, 8.0f);
    CHECK(state.apvts.getParameter(ids::range)->getCurrentValueAsText() == "8.0 dB");
    CHECK(state.getRangeDb() == Approx(8.0f));
    testing::setParameter(processor, ids::range, lindirg::rangeOff);
    CHECK(state.getRangeDb() == 0.0f);

    // A v0.3.1 session names none of the new parameters.
    auto older = state.copyState();

    for (const char* id : { ids::extended, ids::extendedRatio, ids::extendedAttack, ids::extendedRelease, ids::range })
        older.removeChild(older.getChildWithProperty("id", id), nullptr);

    older.setProperty("schemaVersion", 6, nullptr);
    LindirGBusAudioProcessor opened;
    opened.getState().replaceState(older);
    CHECK_FALSE(opened.getState().isExtended());
    CHECK(opened.getState().getRangeDb() == 0.0f);
    CHECK(static_cast<int>(opened.getState().copyState().getProperty("schemaVersion")) == lindirg::schemaVersion);
}

TEST_CASE("With Extended off, the extended controls change nothing, bit-exact")
{
    LindirGBusAudioProcessor plainOne;
    LindirGBusAudioProcessor touched;

    for (auto* processor : { &plainOne, &touched })
    {
        testing::setParameter(*processor, ids::threshold, -30.0f);
        testing::prepare(*processor, 2, rate, blockSize);
    }

    testing::setParameter(touched, ids::extendedRatio, 6.0f);
    testing::setParameter(touched, ids::extendedAttack, 0.0f);
    testing::setParameter(touched, ids::extendedRelease, 2.0f);
    testing::setParameter(touched, ids::range, 3.0f);

    long long a = 0, b = 0;
    const auto reference = render(plainOne, -6.0f, 40, a);
    const auto output = render(touched, -6.0f, 40, b);

    for (size_t index = 0; index < reference.size(); ++index)
        REQUIRE(output[index] == reference[index]);
}

TEST_CASE("Turning Extended on starts from the console ratio and keeps attack and release, so the sound does not change")
{
    for (int ratio = 0; ratio < lindirg::ratioCount; ++ratio)
    {
        for (const float attack : { 0.1f, 2.2f, 30.0f })
        {
            for (const float release : { 0.1f, 0.45f, lindirg::releaseTimeAuto })
            {
                LindirGBusAudioProcessor processor;
                testing::setParameter(processor, ids::ratio, static_cast<float>(ratio));
                testing::setParameter(processor, ids::attackTime, attack);
                testing::setParameter(processor, ids::releaseTime, release);
                const float attackBefore = processor.getState().getAttackMs();
                const float releaseBefore = processor.getState().getReleaseSeconds();
                const bool autoBefore = processor.getState().isAutoRelease();
                processor.setExtended(true);
                auto& state = processor.getState();
                INFO("ratio " << ratio << " attack " << attack << " release " << release);
                REQUIRE(state.isExtended());
                CHECK(lindirg::extendedRatioValues[state.getExtendedRatioIndex()] == lindirg::ratioValues[ratio]);
                CHECK(state.getAttackMs() == attackBefore);
                CHECK(state.getReleaseSeconds() == releaseBefore);
                CHECK(state.isAutoRelease() == autoBefore);
            }
        }
    }

    // And the audio is the same sample for sample.
    for (const int ratio : { 0, 2 })
    {
        LindirGBusAudioProcessor console;
        LindirGBusAudioProcessor turnedOn;

        for (auto* processor : { &console, &turnedOn })
        {
            testing::setParameter(*processor, ids::threshold, -30.0f);
            testing::setParameter(*processor, ids::ratio, static_cast<float>(ratio));
            testing::setParameter(*processor, ids::attackTime, 0.3f);
            testing::setParameter(*processor, ids::releaseTime, lindirg::releaseTimeAuto);
        }

        turnedOn.setExtended(true);

        for (auto* processor : { &console, &turnedOn })
            testing::prepare(*processor, 2, rate, blockSize);

        long long a = 0, b = 0;
        const auto reference = render(console, -6.0f, 60, a);
        const auto output = render(turnedOn, -6.0f, 60, b);

        for (size_t index = 0; index < reference.size(); ++index)
            REQUIRE(output[index] == reference[index]);
    }

    // Turning it off leaves the extended positions alone, and turning it on
    // again starts once more from the console switches.
    LindirGBusAudioProcessor processor;
    processor.setExtended(true);
    testing::setParameter(processor, ids::extendedRatio, 6.0f);
    processor.setExtended(false);
    CHECK_FALSE(processor.getState().isExtended());
    CHECK(processor.getState().getExtendedRatioIndex() == 6);
    processor.setExtended(true);
    CHECK(processor.getState().getExtendedRatioIndex() == lindirg::extendedRatioForConsole[processor.getState().getRatioIndex()]);
}

TEST_CASE("Extended curves: the console's three exactly, the others between and beyond them")
{
    for (int index = 0; index < lindirg::ratioCount; ++index)
    {
        const auto measured = ConsoleCurve::forRatioIndex(index);
        const auto found = ConsoleCurve::forRatio(lindirg::ratioValues[index]);
        CHECK(found.ratio == measured.ratio);
        CHECK(found.kneeDb == measured.kneeDb);
        CHECK(found.offsetDb == measured.offsetDb);
    }

    float lastKnee = 1.0e9f;
    float lastOffset = 0.0f;
    bool first = true;
    const float offsetDirection = ConsoleCurve::forRatioIndex(2).offsetDb - ConsoleCurve::forRatioIndex(0).offsetDb;

    for (const float ratio : lindirg::extendedRatioValues)
    {
        const auto curve = ConsoleCurve::forRatio(ratio);
        INFO("ratio " << ratio);
        CHECK(curve.ratio == ratio);
        CHECK(curve.kneeDb >= 0.1f);
        CHECK(curve.kneeDb <= lastKnee); // harder as the ratio rises
        CHECK(std::isfinite(curve.offsetDb));

        if (! first)
            CHECK((curve.offsetDb - lastOffset) * offsetDirection >= 0.0f);

        lastKnee = curve.kneeDb;
        lastOffset = curve.offsetDb;
        first = false;

        // The loop view still inverts the feed-forward view, and well over
        // the threshold each dB in adds 1 - 1/R dB of reduction.
        for (float input = -40.0f; input <= 10.0f; input += 0.25f)
        {
            const float reduction = curve.reductionForInput(input, -20.0f);
            CHECK(curve.reductionForOutput(input - reduction, -20.0f) == Approx(reduction).margin(2.0e-4));
        }

        const float slope = curve.reductionForInput(10.0f, -30.0f) - curve.reductionForInput(9.0f, -30.0f);
        CHECK(slope == Approx(1.0f - 1.0f / ratio).margin(1.0e-3));
    }
}

TEST_CASE("Extended 20 ms attack and 0.4 s and 0.8 s releases keep the console's timing")
{
    // Effective attack in the loop is the nominal time over the ratio.
    for (const float ratio : { 3.0f, 4.0f })
    {
        lindirg::BusCompressor compressor;
        compressor.setSettings(extended(ratio, 20.0f, 0.3f, -30.0f), true);
        compressor.prepare(rate, 512);
        const auto curve = ConsoleCurve::forRatio(ratio);
        const auto r = runSquare(compressor, -30.0f + curve.offsetDb + 10.0f, 0.4);
        const float final = r.back();
        size_t n = 0;

        while (n < r.size() && r[n] < 0.632f * final)
            ++n;

        const double t63 = static_cast<double>(n) / rate;
        INFO("ratio " << ratio << ": t63 " << t63 * 1000.0 << " ms");
        CHECK(t63 == Approx(0.020 / ratio).epsilon(0.12));
    }

    for (const float release : { 0.4f, 0.8f })
    {
        lindirg::BusCompressor compressor;
        compressor.setSettings(extended(4.0f, 1.0f, release, -30.0f), true);
        compressor.prepare(rate, 512);
        runSquare(compressor, 0.0f, 0.5);
        const float start = compressor.currentReductionDb();
        const auto r = runSquare(compressor, -150.0f, release);
        INFO("release " << release);
        CHECK(r.back() == Approx(start * std::exp(-1.0f)).epsilon(0.01));
    }
}

TEST_CASE("Limit at the fastest attack stays stable and holds the level")
{
    for (const double sampleRate : { 44100.0, 96000.0 })
    {
        lindirg::BusCompressor compressor;
        compressor.setSettings(extended(50.0f, 0.1f, 0.1f, -30.0f), true);
        compressor.prepare(sampleRate, 64);
        juce::AudioBuffer<float> block(2, 64);
        float worst = 0.0f;

        for (int index = 0; index < 2000; ++index)
        {
            for (int sample = 0; sample < 64; ++sample)
            {
                const double t = static_cast<double>(index * 64 + sample) / sampleRate;
                const float value = static_cast<float>(std::sin(twoPi * 40.0 * t) + 0.3 * std::sin(twoPi * 3100.0 * t));
                block.setSample(0, sample, value);
                block.setSample(1, sample, value);
            }

            compressor.process(block, nullptr);

            for (int sample = 0; sample < 64; ++sample)
                REQUIRE(std::isfinite(block.getSample(0, sample)));

            worst = std::max(worst, compressor.currentReductionDb());
        }

        const auto curve = ConsoleCurve::forRatio(50.0f);
        CHECK(worst <= curve.reductionForInput(testing::toDb(1.3f), -30.0f) + 0.05f);
    }

    // A steady level well over the threshold comes out within a fraction of a
    // dB of the threshold.
    lindirg::BusCompressor limiter;
    limiter.setSettings(extended(50.0f, 1.0f, 0.3f, -30.0f), true);
    limiter.prepare(rate, 512);
    const auto curve = ConsoleCurve::forRatio(50.0f);
    const auto r = runSquare(limiter, -30.0f + curve.offsetDb + 20.0f, 0.5);
    CHECK(20.0f - r.back() < 0.6f);
}

TEST_CASE("Range caps the reduction and ramps without a click")
{
    LindirGBusAudioProcessor uncapped;
    LindirGBusAudioProcessor capped;

    for (auto* processor : { &uncapped, &capped })
    {
        testing::setParameter(*processor, ids::threshold, -30.0f);
        processor->setExtended(true);
        testing::prepare(*processor, 2, rate, blockSize);
    }

    testing::setParameter(capped, ids::range, 6.0f);
    long long a = 0, b = 0;
    render(uncapped, -6.0f, 100, a);
    render(capped, -6.0f, 100, b);
    CHECK(uncapped.getGainReductionDb() > 12.0f);
    CHECK(capped.getGainReductionDb() == Approx(6.0f).margin(1.0e-3));

    // Turning Range on and moving it while reducing ramps the gain.
    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::threshold, -30.0f);
    processor.setExtended(true);
    testing::prepare(processor, 2, rate, blockSize);
    long long position = 0;
    auto signal = render(processor, -12.0f, 60, position);
    const size_t settled = signal.size();

    testing::setParameter(processor, ids::range, 2.0f);
    auto more = render(processor, -12.0f, 20, position);
    signal.insert(signal.end(), more.begin(), more.end());
    testing::setParameter(processor, ids::range, lindirg::rangeOff);
    more = render(processor, -12.0f, 20, position);
    signal.insert(signal.end(), more.begin(), more.end());

    // A step would show as a jump beyond the sine's own steepest slope at
    // the largest level it reaches.
    float peak = 0.0f;

    for (size_t index = settled; index < signal.size(); ++index)
        peak = std::max(peak, std::abs(signal[index]));

    CHECK(largestStep(signal, settled, signal.size()) < peak * static_cast<float>(twoPi * 1000.0 / rate) * 1.05f);
}

TEST_CASE("Range does nothing with Extended off")
{
    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::range, 3.0f);
    testing::prepare(processor, 2, rate, blockSize);
    long long position = 0;
    render(processor, -6.0f, 100, position);
    CHECK(processor.getGainReductionDb() > 12.0f);
}

TEST_CASE("Extended and its controls go with A/B and undo")
{
    LindirGBusAudioProcessor processor;
    auto& compare = processor.getCompare();
    processor.setExtended(true);
    testing::setParameter(processor, ids::range, 5.0f);

    compare.toggle(); // B starts as a copy of A
    CHECK(processor.getState().isExtended());
    processor.setExtended(false);
    CHECK(compare.slotsDiffer());
    compare.toggle();
    CHECK(processor.getState().isExtended());
    CHECK(plain(processor, ids::range) == Approx(5.0f));

    // Turning Extended on is one undo step.
    LindirGBusAudioProcessor fresh;
    auto& history = fresh.getHistory();
    double now = 0.0;
    history.poll(now, false);
    testing::setParameter(fresh, ids::ratio, 2.0f);
    now += 30.0;
    history.poll(now, false);
    now += lindirg::ParameterHistory::settleMs + 10.0;
    history.poll(now, false);
    fresh.setExtended(true);
    now += 30.0;
    history.poll(now, false);
    now += lindirg::ParameterHistory::settleMs + 10.0;
    history.poll(now, false);
    REQUIRE(fresh.getState().isExtended());
    REQUIRE(fresh.getState().getExtendedRatioIndex() == 4);
    REQUIRE(history.canUndo());
    history.undo(now + 10.0);
    CHECK_FALSE(fresh.getState().isExtended());
    CHECK(fresh.getState().getExtendedRatioIndex() == lindirg::extendedRatioDefaultIndex);
    CHECK(fresh.getState().getRatio() == 10.0f);
}

TEST_CASE("The EXT lamp swaps the ratio switch for the extended one and shows Range")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, rate, 512);
    std::unique_ptr<juce::AudioProcessorEditor> base(processor.createEditor());
    auto* editor = dynamic_cast<lindirg::PluginEditor*>(base.get());
    REQUIRE(editor != nullptr);

    const char* console[] = { ids::ratio };
    const char* extras[] = { ids::extendedRatio, ids::range };

    const auto check = [&](bool on)
    {
        CHECK(editor->getExtendedButton().getToggleState() == on);

        for (const char* id : console)
        {
            INFO(id);
            REQUIRE(editor->findKnob(id) != nullptr);
            CHECK(editor->findKnob(id)->isVisible() == ! on);
        }

        for (const char* id : extras)
        {
            INFO(id);
            REQUIRE(editor->findKnob(id) != nullptr);
            CHECK(editor->findKnob(id)->isVisible() == on);
        }

        // Attack and release are the same continuous knobs either way.
        for (const char* id : { ids::attackTime, ids::releaseTime })
        {
            INFO(id);
            REQUIRE(editor->findKnob(id) != nullptr);
            CHECK(editor->findKnob(id)->isVisible());
        }

        for (const char* id : { ids::attack, ids::release, ids::extendedAttack, ids::extendedRelease })
            CHECK(editor->findKnob(id) == nullptr);
    };

    check(false);
    editor->getExtendedButton().onClick();
    CHECK(processor.getState().isExtended());
    check(true);
    CHECK(lindirg::KnobLook::switchSteps(*editor->findKnob(ids::extendedRatio)) == lindirg::extendedRatioCount);

    processor.setExtended(false);
    check(false);
}
