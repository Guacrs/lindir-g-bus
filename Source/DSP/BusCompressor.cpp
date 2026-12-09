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
void BusCompressor::prepare(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    highPass.prepare(sampleRate);
    ballistics.prepare(sampleRate);
    makeupLinear.reset(sampleRate, rampSeconds);
    mixAmount.reset(sampleRate, rampSeconds);
    setSettings(current, true);
    reset();
}

void BusCompressor::reset() noexcept
{
    highPass.reset();
    ballistics.reset();
    lastBlockReduction.store(0.0f, std::memory_order_relaxed);
}

void BusCompressor::setSettings(const CompressorSettings& settings, bool snap) noexcept
{
    current = settings;
    current.ratio = std::max(1.0f, settings.ratio);
    current.mix = juce::jlimit(0.0f, 1.0f, settings.mix);
    highPass.setCutoff(current.sidechainFilterHz);
    ballistics.setTimes(current.attackMs, current.releaseSeconds, current.autoRelease);

    const float makeupTarget = toGain(current.makeupDb);

    if (snap)
    {
        makeupLinear.setCurrentAndTargetValue(makeupTarget);
        mixAmount.setCurrentAndTargetValue(current.mix);
    }
    else
    {
        makeupLinear.setTargetValue(makeupTarget);
        mixAmount.setTargetValue(current.mix);
    }
}

void BusCompressor::process(juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain) noexcept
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

    const bool mixSettled = ! mixAmount.isSmoothing();
    const bool fullyWet = mixSettled && mixAmount.getTargetValue() >= 1.0f;
    const bool fullyDry = mixSettled && mixAmount.getTargetValue() <= 0.0f;

    for (int sample = 0; sample < numSamples; ++sample)
    {
        // Detector reads the key before this sample is touched, so an
        // internal key is the true input even though the buffer is in place.
        float peak = 0.0f;

        for (int channel = 0; channel < keyChannels; ++channel)
        {
            const float filtered = highPass.process(channel, keyData[channel][sample]);
            peak = std::max(peak, std::abs(filtered));
        }

        const float target = GainComputer::reductionDb(toDb(peak), current.thresholdDb, current.ratio);
        const float reduction = ballistics.process(target);
        blockMax = std::max(blockMax, reduction);

        const float makeup = makeupLinear.getNextValue();
        const float mix = mixAmount.getNextValue();

        if (fullyDry)
            continue;

        const float wetGain = toGain(-reduction) * makeup;

        if (fullyWet)
        {
            if (! juce::exactlyEqual(wetGain, 1.0f))
                for (int channel = 0; channel < channels; ++channel)
                    data[channel][sample] *= wetGain;

            continue;
        }

        const float gain = (1.0f - mix) + mix * wetGain;

        for (int channel = 0; channel < channels; ++channel)
            data[channel][sample] *= gain;
    }

    lastBlockReduction.store(blockMax, std::memory_order_relaxed);
}

} // namespace lindirg
