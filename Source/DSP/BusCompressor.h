// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>

namespace lindirg
{

// Static gain computer: gain reduction in dB (>= 0) for a detector level in
// dB. A quadratic soft knee centred on the threshold, after Giannoulis,
// Massberg, and Reiss, "Digital Dynamic Range Compressor Design - A Tutorial
// and Analysis", JAES 60(6), 2012.
struct GainComputer
{
    static constexpr float kneeDb = 6.0f;

    static float reductionDb(float levelDb, float thresholdDb, float ratio, float knee = kneeDb) noexcept
    {
        const float over = levelDb - thresholdDb;
        const float slope = 1.0f - 1.0f / ratio;

        if (2.0f * over <= -knee)
            return 0.0f;

        if (knee > 0.0f && 2.0f * over < knee)
        {
            const float x = over + 0.5f * knee;
            return slope * x * x / (2.0f * knee);
        }

        return slope * over;
    }
};

// Second-order Butterworth high-pass on the detector feed only. A topology-
// preserving state-variable filter (Zavalishin, The Art of VA Filter Design),
// so a cutoff change mid-stream stays stable.
class SidechainHighPass
{
public:
    static constexpr int maxChannels = 2;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void setCutoff(float hz) noexcept; // 0 turns the filter off
    bool isActive() const noexcept { return active; }
    float process(int channel, float input) noexcept;

private:
    double rate = 48000.0;
    float cutoff = 0.0f;
    bool active = false;
    float g = 0.0f, r2 = 0.0f, h = 0.0f;
    float s1[maxChannels] {}, s2[maxChannels] {};
};

// Gain-reduction ballistics in the log domain ("smooth decoupled" in the
// paper above). Attack and release are one-pole time constants: a step in the
// target reaches 63% of its size after one time constant.
//
// Auto release is program dependent. A fast follower releases with a 0.1 s
// time constant. A slow follower charges from the fast one over 0.6 s and
// releases over 1.5 s. The applied reduction is the larger of the two, so a
// short transient lets go quickly and sustained compression lets go slowly.
class Ballistics
{
public:
    static constexpr float autoFastRelease = 0.1f;
    static constexpr float autoSlowAttack = 0.6f;
    static constexpr float autoSlowRelease = 1.5f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void setTimes(float attackMs, float releaseSeconds, bool autoRelease) noexcept;
    float process(float targetDb) noexcept;
    float currentDb() const noexcept;

private:
    static float coefficient(double rate, float seconds) noexcept;

    double rate = 48000.0;
    float attackCoef = 0.0f;
    float releaseCoef = 0.0f;
    float fastReleaseCoef = 0.0f;
    float slowAttackCoef = 0.0f;
    float slowReleaseCoef = 0.0f;
    bool autoMode = false;
    float fast = 0.0f;
    float slow = 0.0f;
};

struct CompressorSettings
{
    float thresholdDb = -10.0f;
    float ratio = 4.0f;
    float attackMs = 10.0f;
    float releaseSeconds = 0.3f;
    bool autoRelease = true;
    float makeupDb = 0.0f;
    float mix = 1.0f; // 0..1, dry to compressed
    float sidechainFilterHz = 0.0f;
};

// The whole bus compressor. Feed-forward and stereo linked: one detector
// reads the louder of the sidechain channels, sample by sample, and one gain
// is applied to every main channel. The detector feed is the main input or an
// external key, through the optional high-pass. Make-up gain applies to the
// compressed signal, and Mix blends that against the untouched input, so a
// 0% mix is the dry signal. No lookahead and no reported latency.
class BusCompressor
{
public:
    static constexpr double rampSeconds = 0.02;

    void prepare(double sampleRate, int samplesPerBlock);
    void reset() noexcept;
    void setSettings(const CompressorSettings& settings, bool snap = false) noexcept;

    // sidechain may be nullptr, in which case the main input is the key.
    void process(juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain) noexcept;

    // Largest gain reduction in the last block, in dB. Lock-free.
    float blockReductionDb() const noexcept { return lastBlockReduction.load(std::memory_order_relaxed); }
    float currentReductionDb() const noexcept { return ballistics.currentDb(); }

private:
    CompressorSettings current;
    SidechainHighPass highPass;
    Ballistics ballistics;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> makeupLinear { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixAmount { 1.0f };
    std::atomic<float> lastBlockReduction { 0.0f };
};

} // namespace lindirg
