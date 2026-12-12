// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>

namespace lindirg
{

// A whole-sample delay for the dry path, so the bypass crossfade and a fully
// bypassed plug-in line up with an oversampled wet path that reports latency.
// The storage is sized in prepare(); process() and push() never allocate.
// With a delay of 0 both leave the audio untouched, bit-exact.
class DryDelay
{
public:
    static constexpr int maxChannels = 2;

    void prepare(int maxDelaySamples)
    {
        size = std::max(1, maxDelaySamples + 1);
        ring.setSize(maxChannels, size, false, true, false);
        clear();
    }

    void setDelay(int samples) noexcept
    {
        delay = juce::jlimit(0, size - 1, samples);
        clear();
    }

    int getDelay() const noexcept { return delay; }

    void clear() noexcept
    {
        ring.clear();
        writeAt = 0;
    }

    // Replaces the samples with the ones from delay samples earlier.
    void process(float* const* data, int channels, int numSamples) noexcept
    {
        run(data, channels, numSamples, true);
    }

    // Keeps the history current without changing the samples.
    void push(const float* const* data, int channels, int numSamples) noexcept
    {
        run(const_cast<float* const*>(data), channels, numSamples, false);
    }

private:
    void run(float* const* data, int channels, int numSamples, bool replace) noexcept
    {
        if (delay == 0)
            return;

        const int used = std::min(channels, maxChannels);
        float* const* store = ring.getArrayOfWritePointers();

        for (int sample = 0; sample < numSamples; ++sample)
        {
            int readAt = writeAt - delay;

            if (readAt < 0)
                readAt += size;

            for (int channel = 0; channel < used; ++channel)
            {
                const float in = data[channel][sample];

                if (replace)
                    data[channel][sample] = store[channel][readAt];

                store[channel][writeAt] = in;
            }

            if (++writeAt == size)
                writeAt = 0;
        }
    }

    juce::AudioBuffer<float> ring;
    int size = 1;
    int delay = 0;
    int writeAt = 0;
};

} // namespace lindirg
