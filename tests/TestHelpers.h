// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace testing
{

inline void prepare(lindirg::LindirGBusAudioProcessor& processor, int channels, double sampleRate, int blockSize,
                    bool withSidechain = false)
{
    juce::AudioProcessor::BusesLayout layout;
    const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    layout.inputBuses.add(set);
    layout.inputBuses.add(withSidechain ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
    layout.outputBuses.add(set);
    REQUIRE(processor.setBusesLayout(layout));
    processor.setRateAndBufferSizeDetails(sampleRate, blockSize);
    processor.prepareToPlay(sampleRate, blockSize);
}

inline void setParameter(lindirg::LindirGBusAudioProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.getState().apvts.getParameter(id);
    REQUIRE(parameter != nullptr);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

// Steady reduction the console engine settles on for a steady peak level.
inline float consoleReduction(float inputDb, float thresholdDb, int ratioIndex)
{
    return lindirg::ConsoleCurve::forRatioIndex(ratioIndex).reductionForInput(inputDb, thresholdDb);
}

inline void useV01(lindirg::LindirGBusAudioProcessor& processor)
{
    setParameter(processor, lindirg::ParameterIDs::model, 1.0f);
}

inline float toDb(float gain)
{
    return 20.0f * std::log10(std::max(gain, 1.0e-9f));
}

inline float fromDb(float db)
{
    return std::pow(10.0f, db / 20.0f);
}

// A square wave keeps |x| constant, so a peak detector sees a steady level and
// the gain reduction is exact.
inline void fillSquare(juce::AudioBuffer<float>& buffer, int channel, float amplitude, int period = 96)
{
    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        buffer.setSample(channel, sample, ((sample / (period / 2)) % 2 == 0) ? amplitude : -amplitude);
}

inline float maxAbsDiff(const juce::AudioBuffer<float>& left, const juce::AudioBuffer<float>& right, int channels)
{
    float difference = 0.0f;

    for (int channel = 0; channel < channels; ++channel)
        for (int sample = 0; sample < left.getNumSamples(); ++sample)
            difference = std::max(difference, std::abs(left.getSample(channel, sample) - right.getSample(channel, sample)));

    return difference;
}

} // namespace testing
