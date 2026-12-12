// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <iterator>

namespace lindirg
{

// The analog colour of the console's bus compressor path: its input stage, the
// VCA, and its output stage. All of it is a choice of this project, not a fit
// to a measurement; see README.md.
//
// Each op-amp stage is a clipper whose small-signal gain is exactly 1, which
// stays close to linear until the signal nears its ceiling and then rounds
// into it: x / (1 + |x / c|^3)^(1/3). The two half-waves clip at slightly
// different levels, as a stage that does not swing symmetrically about its
// rail midpoint does, which adds even harmonics near clipping. The VCA adds a
// second-harmonic term that grows with the gain reduction, the way a
// decilinear VCA's distortion rises as it attenuates. The DC that the
// asymmetry leaves is removed with a 2 Hz high-pass.
namespace ConsoleColour
{
// Positive half-wave ceiling is c * (1 + bias), negative c * (1 - bias).
inline constexpr float inputBias = 0.1f;
inline constexpr float outputBias = -0.06f;
// Second-harmonic coefficient of the VCA per dB of reduction, relative to the
// stage ceiling. At 12 dB of reduction and a level 12 dB under the ceiling it
// gives about 0.2%, the bench figure reported for a G-bus at 12 dB.
inline constexpr float vcaEvenPerDb = 0.0013f;
inline constexpr double dcBlockerHz = 2.0;

inline float stage(float x, float ceiling, float bias) noexcept
{
    const float limit = ceiling * (x >= 0.0f ? 1.0f + bias : 1.0f - bias);
    const float u = std::abs(x) / limit;
    return x / std::cbrt(1.0f + u * u * u);
}

inline float vca(float x, float ceiling, float reductionDb) noexcept
{
    const float k = vcaEvenPerDb * std::max(0.0f, reductionDb);
    return x + k * x * x / ceiling;
}

// The console's operating level, 0 dBu, taken as -18 dBFS.
inline constexpr float operatingLevelDbfs = -18.0f;

// Headroom is how far above the operating level the stages start to clip.
inline float ceilingForHeadroom(float headroomDb) noexcept
{
    return std::pow(10.0f, (operatingLevelDbfs + headroomDb) / 20.0f);
}
} // namespace ConsoleColour

// One-pole DC blocker: y = x - x1 + r * y1.
class DcBlocker
{
public:
    static constexpr int maxChannels = 2;

    void prepare(double sampleRate, double hz) noexcept
    {
        const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        r = static_cast<float>(std::exp(-2.0 * 3.141592653589793 * hz / rate));
    }

    void reset() noexcept
    {
        std::fill(std::begin(x1), std::end(x1), 0.0f);
        std::fill(std::begin(y1), std::end(y1), 0.0f);
    }

    float process(int channel, float x) noexcept
    {
        const float y = x - x1[channel] + r * y1[channel];
        x1[channel] = x;
        y1[channel] = std::isfinite(y) ? y : 0.0f;
        return y1[channel];
    }

private:
    float r = 0.9997f;
    float x1[maxChannels] {}, y1[maxChannels] {};
};

} // namespace lindirg
