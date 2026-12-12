// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace lindirg
{

// Static curve of the console engine, per ratio switch position.
//
// The threshold knob sets the knee of the 10:1 position. 4:1 and 2:1 move the
// knee down, as the console's ratio switch does by changing the offset at the
// rectifier. The offsets and knee widths are fitted to published measurements
// of a 1991 G384 (Thompson and Heilemann, DAFx26 dataset, reported against a
// circuit model in chijenpeng/classic-bus-compressor): at one threshold, a
// 0 dBFS sine is reduced by 14.5, 16.3, and 16.7 dB at 2:1, 4:1, and 10:1, and
// the knee is about 3.9 dB wide at 2:1, 0.8 dB at 4:1, and close to hard at 10:1.
struct ConsoleCurve
{
    float ratio = 4.0f;
    float kneeDb = 0.8f;
    float offsetDb = 0.0f; // added to the threshold knob

    static ConsoleCurve forRatioIndex(int index) noexcept;
    // Any ratio: the three measured ones exactly, others by following the
    // slope 1 - 1/R between them and beyond (see the .cpp). Not measured.
    static ConsoleCurve forRatio(float ratio) noexcept;

    // Feed-forward view: gain reduction for an input level. Used by tests and
    // the measurement tool to state the curve the loop settles on.
    float reductionForInput(float inputDb, float thresholdDb) const noexcept;

    // Feedback view: gain reduction asked for by a detector that hears the
    // already-reduced signal (input minus reduction). Solving the loop with
    // this gives back reductionForInput() exactly. slope receives d/d(level).
    float reductionForOutput(float outputDb, float thresholdDb, float* slope = nullptr) const noexcept;
};

// The timing network: the rectified detector charges a capacitor through the
// attack resistor while it is above the capacitor's voltage (the diode
// conducts), and the capacitor discharges through the release resistor. The
// capacitor voltage is the gain reduction in dB: the VCAs are decilinear.
//
// Fixed releases are one capacitor. Auto is the console's stacked pair, two
// parallel RC cells in series: 91k across 0.47 uF (43 ms) and 750k across
// 6.8 uF (5.1 s), with the pairing measured on original units by GroupDIY
// members (the GSSL clone schematic swaps the resistors). A short peak mostly
// charges the small capacitor and lets go fast; sustained reduction charges
// the large one and lets go slowly.
//
// The detector is in a feedback loop (it listens after a sidechain VCA that
// tracks the reduction), so each sample is solved implicitly with backward
// Euler and a safeguarded Newton step. That keeps the loop stable at 0.1 ms
// attack and 10:1, where an explicit one-sample delay would oscillate.
class TimingNetwork
{
public:
    static constexpr double autoC1 = 0.47; // uF
    static constexpr double autoR1 = 0.091; // Mohm
    static constexpr double autoC2 = 6.8;
    static constexpr double autoR2 = 0.75;

    void prepare(double sampleRate) noexcept;
    void prepareKeepingState(double sampleRate) noexcept; // new rate, same charge
    void reset() noexcept;
    void setTimes(float attackSeconds, float releaseSeconds, bool autoRelease) noexcept;

    // levelDb: the detector level before the sidechain VCA. Returns the gain
    // reduction in dB after this sample.
    float process(float levelDb, float thresholdDb, const ConsoleCurve& curve) noexcept;

    float reductionDb() const noexcept { return static_cast<float>(autoMode ? v1 + v2 : v1); }
    float fastCellDb() const noexcept { return static_cast<float>(v1); }
    float slowCellDb() const noexcept { return static_cast<float>(autoMode ? v2 : 0.0); }

private:
    // Solves v (1 + k) - a - k H(level - v) = 0 for v >= 0. Monotonic in v.
    static double solve(double a, double k, double levelDb, double thresholdDb, const ConsoleCurve& curve,
                        double guess) noexcept;

    double h = 1.0 / 48000.0;
    double attackTau = 0.01;
    double releaseTau = 0.3;
    double releaseDecay = 0.0;
    double attackR = 0.0; // Mohm, auto mode
    double decay1 = 0.0, decay2 = 0.0;
    double div1 = 1.0, div2 = 1.0; // backward-Euler divisors for the auto cells
    bool autoMode = false;
    double v1 = 0.0; // fixed: the one capacitor; auto: the 0.47 uF cell
    double v2 = 0.0; // auto: the 6.8 uF cell
};

} // namespace lindirg
