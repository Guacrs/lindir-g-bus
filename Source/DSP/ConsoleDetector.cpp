// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ConsoleDetector.h"

#include <algorithm>
#include <cmath>

namespace lindirg
{

//==============================================================================
ConsoleCurve ConsoleCurve::forRatioIndex(int index) noexcept
{
    // Offsets put the 0 dBFS reductions at 14.5 / 16.3 / 16.7 dB for one
    // threshold: T = -GR / (1 - 1/R) relative to the 10:1 knee.
    constexpr float t10 = -16.7f / 0.9f;
    switch (index)
    {
        case 0: return { 2.0f, 3.9f, -14.5f / 0.5f - t10 };
        case 2: return { 10.0f, 0.2f, 0.0f };
        default: return { 4.0f, 0.8f, -16.3f / 0.75f - t10 };
    }
}

ConsoleCurve ConsoleCurve::forRatio(float ratio) noexcept
{
    const auto r2 = forRatioIndex(0);
    const auto r4 = forRatioIndex(1);
    const auto r10 = forRatioIndex(2);

    if (std::abs(ratio - r2.ratio) < 1.0e-6f)
        return r2;
    if (std::abs(ratio - r4.ratio) < 1.0e-6f)
        return r4;
    if (std::abs(ratio - r10.ratio) < 1.0e-6f)
        return r10;

    // The extended ratios have no G384 measurement. The knee and the
    // threshold offset follow the slope s = 1 - 1/R piecewise linearly through
    // the three measured ratios, extending the nearest segment beyond them, so
    // a lower ratio starts lower and softer and a higher one higher and harder,
    // as the console's do. The knee never goes below 0.1 dB.
    const float r = std::max(1.01f, ratio);
    const float s = 1.0f - 1.0f / r;
    const auto& a = s < 0.75f ? r2 : r4;
    const auto& b = s < 0.75f ? r4 : r10;
    const float sa = 1.0f - 1.0f / a.ratio;
    const float sb = 1.0f - 1.0f / b.ratio;
    const float t = (s - sa) / (sb - sa);
    return { r, std::max(0.1f, a.kneeDb + t * (b.kneeDb - a.kneeDb)), a.offsetDb + t * (b.offsetDb - a.offsetDb) };
}

float ConsoleCurve::reductionForInput(float inputDb, float thresholdDb) const noexcept
{
    const float over = inputDb - (thresholdDb + offsetDb);
    const float slope = 1.0f - 1.0f / ratio;

    if (2.0f * over <= -kneeDb)
        return 0.0f;

    if (2.0f * over < kneeDb)
    {
        const float x = over + 0.5f * kneeDb;
        return slope * x * x / (2.0f * kneeDb);
    }

    return slope * over;
}

float ConsoleCurve::reductionForOutput(float outputDb, float thresholdDb, float* slopeOut) const noexcept
{
    // With F the feed-forward curve, the loop settles where y = x - F(x).
    // Inverting that per region gives the reduction for a detector level y.
    const float s = 1.0f - 1.0f / ratio;
    const float knee = kneeDb;
    const float yk = outputDb - (thresholdDb + offsetDb) + 0.5f * knee; // y measured from the knee start

    if (yk <= 0.0f)
    {
        if (slopeOut != nullptr)
            *slopeOut = 0.0f;
        return 0.0f;
    }

    if (yk >= knee * (1.0f - 0.5f * s))
    {
        if (slopeOut != nullptr)
            *slopeOut = ratio - 1.0f;
        return (ratio - 1.0f) * (yk - 0.5f * knee);
    }

    // Knee: y' = u - s u^2 / (2W), with u = x measured from the knee start.
    const float root = std::sqrt(std::max(0.0f, 1.0f - 2.0f * s * yk / knee));
    const float u = (1.0f - root) * knee / s;

    if (slopeOut != nullptr)
        *slopeOut = root > 1.0e-6f ? 1.0f / root - 1.0f : ratio - 1.0f;

    return u - yk;
}

//==============================================================================
void TimingNetwork::prepare(double sampleRate) noexcept
{
    h = 1.0 / (sampleRate > 0.0 ? sampleRate : 48000.0);
    decay1 = std::exp(-h / (autoR1 * autoC1));
    decay2 = std::exp(-h / (autoR2 * autoC2));
    div1 = 1.0 + h / (autoR1 * autoC1);
    div2 = 1.0 + h / (autoR2 * autoC2);
    setTimes(static_cast<float>(attackTau), static_cast<float>(releaseTau), autoMode);
    reset();
}

void TimingNetwork::prepareKeepingState(double sampleRate) noexcept
{
    const double keep1 = std::isfinite(v1) ? v1 : 0.0;
    const double keep2 = std::isfinite(v2) ? v2 : 0.0;
    prepare(sampleRate);
    v1 = keep1;
    v2 = keep2;
}

void TimingNetwork::reset() noexcept
{
    v1 = 0.0;
    v2 = 0.0;
}

void TimingNetwork::setTimes(float attackSeconds, float releaseSeconds, bool autoRelease) noexcept
{
    attackTau = std::max(1.0e-6, static_cast<double>(attackSeconds));
    releaseTau = std::max(1.0e-4, static_cast<double>(releaseSeconds));
    releaseDecay = std::exp(-h / releaseTau);

    // The attack resistor charges the series pair, whose capacitance is C1 C2 / (C1 + C2).
    constexpr double series = autoC1 * autoC2 / (autoC1 + autoC2);
    attackR = attackTau / series;

    if (autoRelease != autoMode)
    {
        // Carry the reduction across a switch so the gain does not jump.
        const double total = autoMode ? v1 + v2 : v1;
        autoMode = autoRelease;

        if (autoMode)
        {
            v1 = total * autoR1 / (autoR1 + autoR2);
            v2 = total - v1;
        }
        else
        {
            v1 = total;
            v2 = 0.0;
        }
    }
}

double TimingNetwork::solve(double a, double k, double levelDb, double thresholdDb, const ConsoleCurve& curve,
                            double guess) noexcept
{
    const auto f = [&](double v, double& derivative)
    {
        float slope = 0.0f;
        const double target = curve.reductionForOutput(static_cast<float>(levelDb - v), static_cast<float>(thresholdDb), &slope);
        derivative = 1.0 + k + k * static_cast<double>(slope);
        return v * (1.0 + k) - a - k * target;
    };

    double lo = 0.0;
    double hi = std::max(a, static_cast<double>(curve.reductionForOutput(static_cast<float>(levelDb), static_cast<float>(thresholdDb))));
    double v = std::clamp(guess, lo, hi);

    for (int iteration = 0; iteration < 24; ++iteration)
    {
        double derivative = 1.0;
        const double value = f(v, derivative);

        if (std::abs(value) < 1.0e-7)
            break;

        if (value > 0.0)
            hi = v;
        else
            lo = v;

        double next = v - value / derivative;

        if (! (next > lo && next < hi))
            next = 0.5 * (lo + hi);

        if (std::abs(next - v) < 1.0e-9)
        {
            v = next;
            break;
        }

        v = next;
    }

    return v;
}

float TimingNetwork::process(float levelDb, float thresholdDb, const ConsoleCurve& curve) noexcept
{
    const double previous = autoMode ? v1 + v2 : v1;
    const double target = curve.reductionForOutput(static_cast<float>(levelDb - previous), thresholdDb);
    const bool charging = target > previous;

    if (! autoMode)
    {
        if (charging)
        {
            const double k = h / attackTau;
            v1 = solve(v1, k, levelDb, thresholdDb, curve, v1);
        }
        else
        {
            v1 *= releaseDecay;
        }

        if (v1 < 1.0e-7)
            v1 = 0.0;

        return static_cast<float>(v1);
    }

    if (charging)
    {
        // Backward Euler on both cells with a common charging current i:
        // v = a + b i, i = (H(level - v) - v) / Ra.
        const double a = v1 / div1 + v2 / div2;
        const double b = (h / autoC1) / div1 + (h / autoC2) / div2;
        const double k = b / attackR;
        const double v = solve(a, k, levelDb, thresholdDb, curve, previous);
        const double current = std::max(0.0, (v - a) / b);
        v1 = (v1 + h * current / autoC1) / div1;
        v2 = (v2 + h * current / autoC2) / div2;
    }
    else
    {
        v1 *= decay1;
        v2 *= decay2;
    }

    if (v1 < 1.0e-7)
        v1 = 0.0;

    if (v2 < 1.0e-7)
        v2 = 0.0;

    return static_cast<float>(v1 + v2);
}

} // namespace lindirg
