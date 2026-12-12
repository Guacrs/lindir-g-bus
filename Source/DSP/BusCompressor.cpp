// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BusCompressor.h"

#include <algorithm>
#include <cmath>

namespace lindirg
{
namespace
{
constexpr float levelFloorDb = -120.0f;
constexpr float settleDb = 1.0e-6f;

inline float toDb(float magnitude) noexcept
{
    return magnitude > 1.0e-6f ? 20.0f * std::log10(magnitude) : levelFloorDb;
}

inline float toGain(float db) noexcept
{
    // exp(0) is exactly 1, so no reduction and no make-up leave samples bit-exact.
    return std::exp(db * 0.11512925464970229f);
}
} // namespace

//==============================================================================
void SidechainHighPass::prepare(double sampleRate) noexcept
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const float hz = cutoff;
    cutoff = -1.0f;
    setCutoff(hz);
    reset();
}

void SidechainHighPass::reset() noexcept
{
    std::fill(std::begin(s1), std::end(s1), 0.0f);
    std::fill(std::begin(s2), std::end(s2), 0.0f);
}

void SidechainHighPass::setCutoff(float hz) noexcept
{
    if (juce::exactlyEqual(hz, cutoff))
        return;

    const bool wasActive = active;
    cutoff = hz;
    active = hz > 0.0f;

    if (! active)
        return;

    const double limited = std::min(static_cast<double>(hz), 0.45 * rate);
    g = static_cast<float>(std::tan(juce::MathConstants<double>::pi * limited / rate));
    r2 = static_cast<float>(std::sqrt(2.0)); // 2R for Q = 1/sqrt(2)
    h = 1.0f / (1.0f + r2 * g + g * g);

    if (! wasActive)
        reset();
}

float SidechainHighPass::process(int channel, float input) noexcept
{
    if (! active)
        return input;

    float& z1 = s1[channel];
    float& z2 = s2[channel];
    const float hp = (input - (r2 + g) * z1 - z2) * h;
    const float v1 = g * hp;
    const float bp = v1 + z1;
    z1 = bp + v1;
    const float v2 = g * bp;
    const float lp = v2 + z2;
    z2 = lp + v2;
    return hp;
}

//==============================================================================
float Ballistics::coefficient(double sampleRate, float seconds) noexcept
{
    if (seconds <= 0.0f)
        return 0.0f;

    return static_cast<float>(std::exp(-1.0 / (static_cast<double>(seconds) * sampleRate)));
}

void Ballistics::prepare(double sampleRate) noexcept
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    fastReleaseCoef = coefficient(rate, autoFastRelease);
    slowAttackCoef = coefficient(rate, autoSlowAttack);
    slowReleaseCoef = coefficient(rate, autoSlowRelease);
    reset();
}

void Ballistics::prepareKeepingState(double sampleRate) noexcept
{
    const float keepFast = fast;
    const float keepSlow = slow;
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    fastReleaseCoef = coefficient(rate, autoFastRelease);
    slowAttackCoef = coefficient(rate, autoSlowAttack);
    slowReleaseCoef = coefficient(rate, autoSlowRelease);
    fast = std::isfinite(keepFast) ? keepFast : 0.0f;
    slow = std::isfinite(keepSlow) ? keepSlow : 0.0f;
}

void Ballistics::reset() noexcept
{
    fast = 0.0f;
    slow = 0.0f;
}

void Ballistics::setTimes(float attackMs, float releaseSeconds, bool autoRelease) noexcept
{
    attackCoef = coefficient(rate, attackMs * 0.001f);
    releaseCoef = coefficient(rate, releaseSeconds);
    autoMode = autoRelease;

    if (! autoMode)
        slow = 0.0f;
}

float Ballistics::process(float target) noexcept
{
    const float fastRelease = autoMode ? fastReleaseCoef : releaseCoef;
    const float coef = target > fast ? attackCoef : fastRelease;
    fast = target + coef * (fast - target);

    if (fast < settleDb)
        fast = 0.0f;

    if (! autoMode)
        return fast;

    const float slowCoef = fast > slow ? slowAttackCoef : slowReleaseCoef;
    slow = fast + slowCoef * (slow - fast);

    if (slow < settleDb)
        slow = 0.0f;

    return std::max(fast, slow);
}

float Ballistics::currentDb() const noexcept
{
    return autoMode ? std::max(fast, slow) : fast;
}

//==============================================================================
void AutoFade::setFadedOut(bool out, bool snap) noexcept
{
    fadingOut = out;

    if (snap)
        levelDb = out ? floorDb - 1.0f : 0.0f;
}

float AutoFade::next() noexcept
{
    const float step = (-floorDb) / (rateSeconds * static_cast<float>(rate));

    if (fadingOut)
        levelDb = std::max(floorDb - 1.0f, levelDb - step);
    else if (levelDb < 0.0f)
        levelDb = std::min(0.0f, std::max(levelDb, floorDb) + step);

    if (levelDb >= 0.0f)
        return 1.0f;

    if (levelDb <= floorDb)
        return 0.0f;

    return toGain(levelDb);
}

//==============================================================================
void BusCompressor::prepare(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    const double newRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const bool first = ! prepared;
    const bool rateChanged = ! juce::exactlyEqual(newRate, rate);
    rate = newRate;

    // Keep the detector charge, the fade, and the ramps across a second
    // prepare: reductions and the fade are in dB, which do not depend on the
    // sample rate. Only the coefficients are recomputed.
    if (first || rateChanged)
        highPass.prepare(rate);

    vcaPoleCoef = static_cast<float>(1.0 - std::exp(-1.0 / (vcaControlPoleSeconds * rate)));

    if (first || rateChanged)
    {
        const float makeupNow = makeupLinear.getCurrentValue();
        const float mixNow = mixAmount.getCurrentValue();
        const float thresholdNow = thresholdRamp.getCurrentValue();
        const float weightNow = consoleWeight.getCurrentValue();
        const float colourNow = colourAmount.getCurrentValue();
        const float colourTarget = colourAmount.getTargetValue();
        const float ceilingNow = colourCeiling.getCurrentValue();
        const float trimNow = trimLinear.getCurrentValue();
        const float parallelNow = parallelAmount.getCurrentValue();
        const float rangeNow = rangeLimit.getCurrentValue();
        rangeLimit.reset(rate, rampSeconds);
        makeupLinear.reset(rate, rampSeconds);
        trimLinear.reset(rate, rampSeconds);
        parallelAmount.reset(rate, rampSeconds);
        colourAmount.reset(rate, rampSeconds);
        colourCeiling.reset(rate, rampSeconds);
        mixAmount.reset(rate, rampSeconds);
        thresholdRamp.reset(rate, rampSeconds);
        consoleWeight.reset(rate, engineFadeSeconds);

        if (! first)
        {
            makeupLinear.setCurrentAndTargetValue(makeupNow);
            mixAmount.setCurrentAndTargetValue(mixNow);
            thresholdRamp.setCurrentAndTargetValue(thresholdNow);
            consoleWeight.setCurrentAndTargetValue(weightNow);
            colourAmount.setCurrentAndTargetValue(colourNow);
            colourAmount.setTargetValue(colourTarget);
            colourCeiling.setCurrentAndTargetValue(ceilingNow);
            trimLinear.setCurrentAndTargetValue(trimNow);
            parallelAmount.setCurrentAndTargetValue(parallelNow);
            rangeLimit.setCurrentAndTargetValue(rangeNow);
        }

        dcBlocker.prepare(rate, ConsoleColour::dcBlockerHz);
    }

    ballistics.prepareKeepingState(rate);
    timing.prepareKeepingState(rate);
    fade.prepare(rate);
    setSettings(current, first);

    if (first)
        reset();

    prepared = true;
}

void BusCompressor::reset() noexcept
{
    highPass.reset();
    ballistics.reset();
    timing.reset();
    audioReduction = 0.0f;
    consoleReduction = 0.0f;
    feedForwardReduction = 0.0f;
    dcBlocker.reset();
    lastBlockReduction.store(0.0f, std::memory_order_relaxed);
}

float BusCompressor::currentReductionDb() const noexcept
{
    const float weight = consoleWeight.getCurrentValue();
    return weight * timing.reductionDb() + (1.0f - weight) * ballistics.currentDb();
}

void BusCompressor::setSettings(const CompressorSettings& settings, bool snap) noexcept
{
    current = settings;
    current.ratio = std::max(1.0f, settings.ratio);
    current.mix = juce::jlimit(0.0f, 1.0f, settings.mix);
    curve = ConsoleCurve::forRatio(current.ratio);
    highPass.setCutoff(current.sidechainFilterHz);
    ballistics.setTimes(current.attackMs, current.releaseSeconds, current.autoRelease);
    timing.setTimes(current.attackMs * 0.001f, current.releaseSeconds, current.autoRelease);
    fade.setRateSeconds(current.fadeSeconds);
    fade.setFadedOut(current.autoFadeOut, snap);

    const float makeupTarget = toGain(current.makeupDb);
    const float trimTarget = toGain(current.outputTrimDb);
    const float parallelTarget = current.parallelMix ? 1.0f : 0.0f;
    const float rangeTarget = current.rangeDb > 0.0f ? current.rangeDb : rangeOffDb;
    const float weightTarget = current.engine == Engine::console ? 1.0f : 0.0f;
    const bool coloured = current.headroomDb > 0.0f;
    const float colourTarget = coloured ? 1.0f : 0.0f;

    // The ceiling only matters while the colour is in. Coming in from Clean,
    // it starts at its new value and the colour fades in; going to Clean,
    // it stays where it was while the colour fades out.
    if (coloured)
    {
        const float ceiling = ConsoleColour::ceilingForHeadroom(current.headroomDb);
        const bool wasOut = colourAmount.getCurrentValue() <= 0.0f && colourAmount.getTargetValue() <= 0.0f;

        if (snap || wasOut)
            colourCeiling.setCurrentAndTargetValue(ceiling);
        else
            colourCeiling.setTargetValue(ceiling);

        if (wasOut)
            dcBlocker.reset();
    }

    if (snap)
        colourAmount.setCurrentAndTargetValue(colourTarget);
    else
        colourAmount.setTargetValue(colourTarget);

    if (snap)
    {
        makeupLinear.setCurrentAndTargetValue(makeupTarget);
        trimLinear.setCurrentAndTargetValue(trimTarget);
        parallelAmount.setCurrentAndTargetValue(parallelTarget);
        rangeLimit.setCurrentAndTargetValue(rangeTarget);
        mixAmount.setCurrentAndTargetValue(current.mix);
        thresholdRamp.setCurrentAndTargetValue(current.thresholdDb);
        consoleWeight.setCurrentAndTargetValue(weightTarget);
    }
    else
    {
        makeupLinear.setTargetValue(makeupTarget);
        trimLinear.setTargetValue(trimTarget);
        parallelAmount.setTargetValue(parallelTarget);
        rangeLimit.setTargetValue(rangeTarget);
        mixAmount.setTargetValue(current.mix);
        thresholdRamp.setTargetValue(current.thresholdDb);
        consoleWeight.setTargetValue(weightTarget);
    }
}

void BusCompressor::applyFade(juce::AudioBuffer<float>& main) noexcept
{
    const int channels = main.getNumChannels();
    const int numSamples = main.getNumSamples();
    float* const* data = main.getArrayOfWritePointers();

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const float gain = fade.next();

        if (juce::exactlyEqual(gain, 1.0f))
            continue;

        for (int channel = 0; channel < channels; ++channel)
            data[channel][sample] *= gain;
    }

    fadeDb.store(fade.currentDb(), std::memory_order_relaxed);
}

void BusCompressor::process(juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain,
                            bool includeFade) noexcept
{
    const int channels = main.getNumChannels();
    const int numSamples = main.getNumSamples();

    if (channels <= 0 || numSamples <= 0)
        return;

    const juce::AudioBuffer<float>& key = (sidechain != nullptr && sidechain->getNumChannels() > 0
                                           && sidechain->getNumSamples() >= numSamples)
                                              ? *sidechain
                                              : main;
    const int keyChannels = std::min(key.getNumChannels(), SidechainHighPass::maxChannels);

    float* const* data = main.getArrayOfWritePointers();
    const float* const* keyData = key.getArrayOfReadPointers();
    float blockMax = 0.0f;
    // The colour runs while a Headroom is set or while it fades out. Clean
    // and settled leaves the per-sample gain path below, bit-exact at unity.
    const bool colourOn = colourAmount.isSmoothing() || colourAmount.getTargetValue() > 0.0f;

    for (int sample = 0; sample < numSamples; ++sample)
    {
        // Detector reads the key before this sample is touched, so an
        // internal key is the true input even though the buffer is in place.
        // Each channel is rectified and the larger one wins. A non-finite
        // sample is read as silence so it cannot latch the detector.
        float peak = 0.0f;

        for (int channel = 0; channel < keyChannels; ++channel)
        {
            float in = keyData[channel][sample];

            if (! std::isfinite(in))
                in = 0.0f;

            const float filtered = highPass.process(channel, in);
            peak = std::max(peak, std::abs(filtered));
        }

        if (! std::isfinite(peak))
        {
            highPass.reset();
            peak = 0.0f;
        }

        const float level = toDb(peak);
        const float threshold = thresholdRamp.getNextValue();
        const float weight = consoleWeight.getNextValue();

        // Both detectors run all the time; the model switch crossfades them.
        consoleReduction = timing.process(level, threshold, curve);
        feedForwardReduction = ballistics.process(GainComputer::reductionDb(level, threshold, current.ratio));

        if (! std::isfinite(consoleReduction) || ! std::isfinite(feedForwardReduction))
        {
            timing.reset();
            ballistics.reset();
            consoleReduction = 0.0f;
            feedForwardReduction = 0.0f;
        }

        // The console's audio VCAs see the reduction through their control
        // pole; the v0.1 engine applied its reduction directly.
        audioReduction += vcaPoleCoef * (consoleReduction - audioReduction);

        if (audioReduction < 1.0e-6f && consoleReduction <= 0.0f)
            audioReduction = 0.0f;

        const float blended = weight >= 1.0f   ? audioReduction
                              : weight <= 0.0f ? feedForwardReduction
                                               : weight * audioReduction + (1.0f - weight) * feedForwardReduction;
        const float reduction = std::min(blended, rangeLimit.getNextValue());
        blockMax = std::max(blockMax, reduction);

        const float makeup = makeupLinear.getNextValue();
        const float mix = mixAmount.getNextValue();
        // Blend keeps (1 - mix) of the dry input; Parallel keeps all of it.
        // At Blend the added term is exactly 0, so unity stays bit-exact.
        const float dry = (1.0f - mix) + parallelAmount.getNextValue() * mix;
        const float outGain = (includeFade ? fade.next() : 1.0f) * trimLinear.getNextValue();
        const float vcaGain = toGain(-reduction);
        const float wetGain = vcaGain * makeup;

        if (colourOn)
        {
            const float amount = colourAmount.getNextValue();
            const float ceiling = colourCeiling.getNextValue();

            for (int channel = 0; channel < channels; ++channel)
            {
                const float in = data[channel][sample];
                const int lane = std::min(channel, DcBlocker::maxChannels - 1);
                float wet = ConsoleColour::stage(in, ceiling, ConsoleColour::inputBias) * vcaGain;
                wet = ConsoleColour::vca(wet, ceiling, reduction) * makeup;
                wet = ConsoleColour::stage(wet, ceiling, ConsoleColour::outputBias);
                wet = dcBlocker.process(lane, wet);

                const float plain = in * wetGain;
                const float coloured = plain + amount * (wet - plain);
                data[channel][sample] = (dry * in + mix * coloured) * outGain;
            }

            continue;
        }

        const float gain = (dry + mix * wetGain) * outGain;

        // Unity stays bit-exact: no multiply when nothing changes the level.
        if (juce::exactlyEqual(gain, 1.0f))
            continue;

        for (int channel = 0; channel < channels; ++channel)
            data[channel][sample] *= gain;
    }

    lastBlockReduction.store(blockMax, std::memory_order_relaxed);

    // Running maximum for the meter, lock-free.
    float previous = peakSinceRead.load(std::memory_order_relaxed);

    while (blockMax > previous && ! peakSinceRead.compare_exchange_weak(previous, blockMax, std::memory_order_relaxed))
    {
    }

    fadeDb.store(fade.currentDb(), std::memory_order_relaxed);
}

} // namespace lindirg
