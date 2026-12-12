// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ParameterIDs.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace lindirg
{

// Parameters and the session tree. Reads are lock-free atomics, safe on the
// audio thread.
class PluginState
{
public:
    explicit PluginState(juce::AudioProcessor& processor);

    juce::AudioProcessorValueTreeState apvts;

    float getThresholdDb() const noexcept;
    int getRatioIndex() const noexcept;
    float getRatio() const noexcept;
    int getAttackIndex() const noexcept;
    float getAttackMs() const noexcept;
    int getReleaseIndex() const noexcept;
    bool isAutoRelease() const noexcept;
    float getReleaseSeconds() const noexcept;
    float getMakeupDb() const noexcept;
    float getMix() const noexcept; // 0..1
    float getSidechainFilterHz() const noexcept; // 0 when off, else 20 to 500 Hz
    SidechainSource getSidechainSource() const noexcept;
    bool isBypassed() const noexcept;
    int getModelIndex() const noexcept; // 0 console, 1 v0.1
    bool isAutoFadeOut() const noexcept;
    float getFadeRateSeconds() const noexcept;
    int getOversamplingIndex() const noexcept; // 0 off, 1 2x, 2 4x
    int getHeadroomIndex() const noexcept; // 0 clean
    float getHeadroomDb() const noexcept; // 0 when clean
    float getOutputTrimDb() const noexcept;
    bool isParallelMix() const noexcept;
    bool isExtended() const noexcept;
    int getExtendedRatioIndex() const noexcept;
    int getExtendedAttackIndex() const noexcept;
    int getExtendedReleaseIndex() const noexcept;
    float getRangeDb() const noexcept; // 0 when Off
    int getStereoModeIndex() const noexcept; // 0 Linked, 1 Summed, 2 Dual Mono, 3 Mid/Side
    bool isNoiseOn() const noexcept;

    juce::ValueTree copyState();
    void replaceState(const juce::ValueTree& state);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static int choiceIndex(const std::atomic<float>* value, int count) noexcept;

    std::atomic<float>* threshold = nullptr;
    std::atomic<float>* ratio = nullptr;
    std::atomic<float>* attack = nullptr;
    std::atomic<float>* release = nullptr;
    std::atomic<float>* makeup = nullptr;
    std::atomic<float>* mix = nullptr;
    std::atomic<float>* sidechainFilter = nullptr;
    std::atomic<float>* sidechainSource = nullptr;
    std::atomic<float>* bypass = nullptr;
    std::atomic<float>* model = nullptr;
    std::atomic<float>* autoFade = nullptr;
    std::atomic<float>* fadeRate = nullptr;
    std::atomic<float>* oversampling = nullptr;
    std::atomic<float>* headroom = nullptr;
    std::atomic<float>* sidechainHighPass = nullptr;
    std::atomic<float>* outputTrim = nullptr;
    std::atomic<float>* mixMode = nullptr;
    std::atomic<float>* extended = nullptr;
    std::atomic<float>* extendedRatio = nullptr;
    std::atomic<float>* extendedAttack = nullptr;
    std::atomic<float>* extendedRelease = nullptr;
    std::atomic<float>* range = nullptr;
    std::atomic<float>* stereoMode = nullptr;
    std::atomic<float>* noise = nullptr;
};

} // namespace lindirg
