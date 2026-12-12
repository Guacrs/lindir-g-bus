// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <cstdint>

namespace lindirg
{

// An optional, very low noise floor, as a console's bus output has. White,
// uncorrelated between left and right, at levelDbfs RMS on each channel:
// -88 dBu with 0 dBu at -18 dBFS. That level is a choice in the range quoted
// for consoles of the era, not a measurement of a G384.
//
// It is added at the host rate after the compressor, so oversampling does not
// change its level, and before the auto-fade, so a fade takes it down too.
// Turning it on or off ramps over 20 ms. Off and settled leaves the buffer
// untouched, bit-exact. The generator is seeded the same way every time, so
// a render is repeatable. Nothing here allocates.
class ConsoleNoise
{
public:
    static constexpr float levelDbfs = -106.0f;
    static constexpr int maxChannels = 2;
    static constexpr double rampSeconds = 0.02;

    void prepare(double sampleRate) noexcept
    {
        const bool on = amount.getTargetValue() > 0.0f;
        amount.reset(sampleRate > 0.0 ? sampleRate : 48000.0, rampSeconds);
        amount.setCurrentAndTargetValue(on ? 1.0f : 0.0f);
    }

    void reset() noexcept
    {
        state[0] = seed0;
        state[1] = seed1;
    }

    void setEnabled(bool on, bool snap) noexcept
    {
        const float target = on ? 1.0f : 0.0f;

        if (snap)
            amount.setCurrentAndTargetValue(target);
        else
            amount.setTargetValue(target);
    }

    bool isActive() const noexcept { return amount.isSmoothing() || amount.getTargetValue() > 0.0f; }

    void process(juce::AudioBuffer<float>& buffer) noexcept
    {
        if (! isActive())
            return;

        // Uniform in [-1, 1) has an RMS of 1 / sqrt(3).
        const float scale = std::sqrt(3.0f) * std::pow(10.0f, levelDbfs / 20.0f);
        const int channels = std::min(buffer.getNumChannels(), maxChannels);
        float* const* data = buffer.getArrayOfWritePointers();

        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const float gain = amount.getNextValue() * scale;

            for (int channel = 0; channel < channels; ++channel)
                data[channel][sample] += gain * next(channel);
        }
    }

private:
    static constexpr std::uint32_t seed0 = 0x9e3779b9u;
    static constexpr std::uint32_t seed1 = 0x7f4a7c15u;

    // xorshift32, mapped to [-1, 1).
    float next(int channel) noexcept
    {
        auto& x = state[channel];
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return static_cast<float>(static_cast<double>(x) * (2.0 / 4294967296.0) - 1.0);
    }

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> amount { 0.0f };
    std::uint32_t state[maxChannels] { seed0, seed1 };
};

} // namespace lindirg
