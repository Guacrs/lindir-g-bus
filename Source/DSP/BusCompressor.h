// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ConsoleColour.h"
#include "ConsoleDetector.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>

namespace lindirg
{

// v0.1 static gain computer: gain reduction in dB (>= 0) for a detector level
// in dB, a quadratic soft knee centred on the threshold, after Giannoulis,
// Massberg, and Reiss, "Digital Dynamic Range Compressor Design - A Tutorial
// and Analysis", JAES 60(6), 2012. Kept for the v0.1 engine.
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

// v0.1 gain-reduction ballistics in the log domain. Kept for the v0.1 engine.
class Ballistics
{
public:
    static constexpr float autoFastRelease = 0.1f;
    static constexpr float autoSlowAttack = 0.6f;
    static constexpr float autoSlowRelease = 1.5f;

    void prepare(double sampleRate) noexcept;
    void prepareKeepingState(double sampleRate) noexcept; // new rate, same reduction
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

// The console's timed fade: the gain moves linearly in dB, so the amplitude
// follows an exponential curve, from 0 dB to -80 dB over the rate, and then
// the last step to silence. Releasing the switch fades back up at the same rate.
class AutoFade
{
public:
    static constexpr float floorDb = -80.0f;

    void prepare(double sampleRate) noexcept { rate = sampleRate > 0.0 ? sampleRate : 48000.0; }
    void setFadedOut(bool out, bool snap) noexcept;
    void setRateSeconds(float seconds) noexcept { rateSeconds = std::max(0.05f, seconds); }

    // Gain for the next sample. Exactly 1 while idle at full level.
    float next() noexcept;
    bool isIdleAtUnity() const noexcept { return ! fadingOut && levelDb >= 0.0f; }
    float currentDb() const noexcept { return levelDb; }

private:
    double rate = 48000.0;
    float rateSeconds = 10.0f;
    bool fadingOut = false;
    float levelDb = 0.0f; // floorDb or below means silent
};

enum class Engine
{
    console = 0,
    feedForward
};

// How a stereo key drives the gain. Linked is the console's dominant link:
// the louder channel sets one gain for both. Summed hears (L + R) / 2 and
// sets one gain. Dual mono gives each channel its own detector and gain.
// Mid/Side detects and reduces (L + R) / 2 and (L - R) / 2 separately and
// decodes back to left and right. With a mono main or key, every mode acts
// as Linked.
enum class StereoMode
{
    linked = 0,
    summed,
    dualMono,
    midSide
};

struct CompressorSettings
{
    Engine engine = Engine::console;
    float thresholdDb = -10.0f;
    int ratioIndex = 1;
    float ratio = 4.0f;
    float attackMs = 10.0f;
    float releaseSeconds = 0.3f;
    bool autoRelease = true;
    float makeupDb = 0.0f;
    float mix = 1.0f; // 0..1, dry to compressed
    float sidechainFilterHz = 0.0f;
    bool autoFadeOut = false;
    float fadeSeconds = 10.0f;
    float headroomDb = 0.0f; // 0 is Clean: no analog colour
    float outputTrimDb = 0.0f;
    bool parallelMix = false; // dry stays at full level and Mix adds the compressed signal
    float rangeDb = 0.0f; // caps the applied reduction; 0 is no cap
    StereoMode stereoMode = StereoMode::linked;
};

// The bus compressor. Stereo linked: the larger of the two key channels sets
// one gain for both main channels, as the console's dominant sidechain does.
//
// Console engine (default): the detector hears the key after a sidechain VCA
// that follows the reduction, so the loop is feedback, and its timing is the
// console's RC network (see ConsoleDetector.h). The audio VCAs apply the
// reduction through the 22.7 us control pole of the console's VCA control
// network. Make-up gain is summed into the audio VCAs only, so it never
// changes what the detector hears.
//
// v0.1 engine: feed-forward, a 6 dB knee, one-pole ballistics. Sessions saved
// by v0.1 open on it so they sound the same.
//
// Both detectors always run, so switching the model crossfades the applied
// reduction in dB over 30 ms between two warmed-up detectors instead of
// jumping. The threshold ramps over 20 ms, so automation and knob moves do
// not step. A non-finite key sample is read as silence by the detector, so a
// single Inf or NaN cannot latch the gain.
//
// Make-up applies to the compressed signal, Mix blends that against the
// untouched input (or, in Parallel, adds it to the input at full level), the
// output trim follows, and then the auto-fade. No lookahead, no latency.
//
// The stereo mode picks what each detector hears and how its gain reaches
// the two channels (see StereoMode). Each mode has up to two detector lanes,
// each a full console and v0.1 detector. Changing the mode starts the new
// lanes from the state of the first old one and crossfades the 2x2 gain
// matrix from the old mode's to the new one's over 20 ms, with the old
// lanes still running, so the switch does not click.
//
// Range, when set, caps the reduction the audio VCAs apply; the detector's
// loop runs as before, so the gain holds at the cap and lets go as usual. It
// ramps over 20 ms when it changes or turns on or off.
//
// With a Headroom set, the compressed signal passes through the console's
// input stage, the VCA's distortion, make-up, and the output stage (see
// ConsoleColour.h) before Mix; the dry side of Mix stays untouched. Turning it
// on or off crossfades over 20 ms, and a headroom change ramps the ceiling.
// Clean skips all of it, so it stays bit-exact.
//
// prepare() keeps the detectors, the fade, and the ramps where they are when
// called again (a host changing its buffer size), and only resets them the
// first time. reset() clears the detectors.
class BusCompressor
{
public:
    static constexpr double rampSeconds = 0.02;
    static constexpr double engineFadeSeconds = 0.03;
    static constexpr double vcaControlPoleSeconds = 22.7e-6;
    // The cap Range ramps to and from when it is turned off or on: far above
    // any reduction the loop reaches, so the cap is inert there.
    static constexpr float rangeOffDb = 80.0f;

    void prepare(double sampleRate, int samplesPerBlock);
    void reset() noexcept;
    void setSettings(const CompressorSettings& settings, bool snap = false) noexcept;

    // sidechain may be nullptr, in which case the main input is the key.
    // With includeFade false the auto-fade is left out, for a caller that
    // runs it after its own bypass stage with applyFade().
    void process(juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain,
                 bool includeFade = true) noexcept;

    // Runs the auto-fade alone over the buffer. The console's fade belongs to
    // the fader, not the compressor, so it keeps running while IN is off.
    // Leaves the buffer bit-exact while the fade is idle at full level.
    void applyFade(juce::AudioBuffer<float>& main) noexcept;

    // Largest applied reduction in the last block, in dB. Lock-free.
    float blockReductionDb() const noexcept { return lastBlockReduction.load(std::memory_order_relaxed); }
    // Largest applied reduction since the last call, in dB, then clears it.
    // For a meter that reads less often than blocks arrive.
    float takePeakReductionDb() noexcept { return peakSinceRead.exchange(0.0f, std::memory_order_relaxed); }
    float currentReductionDb() const noexcept;
    float fadeLevelDb() const noexcept { return fadeDb.load(std::memory_order_relaxed); }
    const TimingNetwork& network() const noexcept { return lanes[0].timing; }
    // Applied reduction of the second detector lane (right, or side), for tests.
    float secondLaneReductionDb() const noexcept { return lanes[1].applied; }
    bool isPrepared() const noexcept { return prepared; }

private:
    // One detector: the console loop and the v0.1 ballistics, with the
    // reduction the audio VCAs see.
    struct Lane
    {
        Ballistics ballistics;
        TimingNetwork timing;
        float audioReduction = 0.0f;
        float consoleReduction = 0.0f;
        float feedForwardReduction = 0.0f;
        float applied = 0.0f; // after the model blend and Range

        void reset() noexcept;
        float process(float level, float threshold, float weight, float range, const ConsoleCurve& curve,
                      float ratio, float vcaPoleCoef) noexcept;
    };

    // The gain for each channel: a 2x2 matrix (diagonal unless Mid/Side is
    // in play), and the reduction each channel's VCA colour should follow.
    struct Gains
    {
        float a00 = 1.0f, a01 = 0.0f, a10 = 0.0f, a11 = 1.0f;
        float reduction0 = 0.0f, reduction1 = 0.0f;
    };

    static Gains gainsFor(StereoMode mode, const Lane (&lanes)[2], bool twoLanes) noexcept;
    static void runLanes(StereoMode mode, Lane (&lanes)[2], bool twoLanes, const float* filtered, int keyChannels,
                         float threshold, float weight, float range, const ConsoleCurve& curve, float ratio,
                         float vcaPoleCoef) noexcept;

    CompressorSettings current;
    ConsoleCurve curve;
    SidechainHighPass highPass;
    Lane lanes[2];
    Lane fadingLanes[2]; // the previous mode's lanes while the mode crossfades
    StereoMode fadingMode = StereoMode::linked;
    bool modeFading = false;
    AutoFade fade;
    double rate = 48000.0;
    bool prepared = false;
    float vcaPoleCoef = 1.0f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeBlend { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> makeupLinear { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixAmount { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> thresholdRamp { -10.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> consoleWeight { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> colourAmount { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> colourCeiling { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> trimLinear { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> parallelAmount { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> rangeLimit { rangeOffDb };
    DcBlocker dcBlocker;
    std::atomic<float> lastBlockReduction { 0.0f };
    std::atomic<float> peakSinceRead { 0.0f };
    std::atomic<float> fadeDb { 0.0f };
};

} // namespace lindirg
