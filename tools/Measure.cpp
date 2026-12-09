// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// Bench measurements of both engines against published figures for the
// hardware. Writes a Markdown report. Runs on any platform:
//
//   LindirGBusMeasure docs/measurements.md

#include "DSP/BusCompressor.h"
#include "State/ParameterIDs.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <complex>
#include <iostream>
#include <sstream>
#include <vector>

using namespace lindirg;

namespace
{
constexpr double rate = 48000.0;
constexpr double twoPi = 6.283185307179586;
// One global calibration per engine, as for the measured unit: the threshold
// that makes a 0 dBFS 1 kHz sine read 16.7 dB at 10:1 (30 ms, 1.2 s). Found
// by bisection in main(). The knee of the 10:1 curve alone would be -18.56.
float calibration[2] = { -16.7f / 0.9f, -16.7f / 0.9f };

CompressorSettings settingsFor(Engine engine, int ratioIndex, float attackMs, int releaseIndex)
{
    CompressorSettings s;
    s.engine = engine;
    s.thresholdDb = calibration[static_cast<int>(engine)];
    s.ratioIndex = ratioIndex;
    s.ratio = ratioValues[ratioIndex];
    s.attackMs = attackMs;
    s.autoRelease = releaseIndex == releaseAutoIndex;
    s.releaseSeconds = s.autoRelease ? Ballistics::autoFastRelease : releaseSeconds[releaseIndex];
    return s;
}

struct Rig
{
    BusCompressor compressor;

    explicit Rig(const CompressorSettings& settings)
    {
        compressor.setSettings(settings, true);
        compressor.prepare(rate, 256);
    }

    // Runs a mono-in-stereo signal, returns the network's reduction per sample.
    std::vector<float> run(const std::vector<float>& signal, std::vector<float>* output = nullptr)
    {
        std::vector<float> reduction(signal.size());
        juce::AudioBuffer<float> block(2, 1);

        for (size_t n = 0; n < signal.size(); ++n)
        {
            block.setSample(0, 0, signal[n]);
            block.setSample(1, 0, signal[n]);
            compressor.process(block, nullptr);
            reduction[n] = compressor.currentReductionDb();

            if (output != nullptr)
                (*output)[n] = block.getSample(0, 0);
        }

        return reduction;
    }
};

std::vector<float> sine(double hz, float db, double seconds)
{
    std::vector<float> s(static_cast<size_t>(seconds * rate));
    const float a = std::pow(10.0f, db / 20.0f);

    for (size_t n = 0; n < s.size(); ++n)
        s[n] = a * static_cast<float>(std::sin(twoPi * hz * static_cast<double>(n) / rate));

    return s;
}

// A constant-magnitude square at 1 kHz: a peak detector sees a steady level,
// so step responses show the network and not the ripple.
std::vector<float> square(float db, double seconds)
{
    std::vector<float> s(static_cast<size_t>(seconds * rate));
    const float a = std::pow(10.0f, db / 20.0f);

    for (size_t n = 0; n < s.size(); ++n)
        s[n] = ((n / 24) % 2 == 0) ? a : -a;

    return s;
}

std::vector<float> concat(std::vector<float> a, const std::vector<float>& b)
{
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

float mean(const std::vector<float>& v, size_t from, size_t to)
{
    double sum = 0.0;

    for (size_t n = from; n < to; ++n)
        sum += v[n];

    return static_cast<float>(sum / static_cast<double>(to - from));
}

// Seconds from `start` until the reduction first crosses `level`, rising or falling.
double timeToCross(const std::vector<float>& r, size_t start, float level, bool rising)
{
    for (size_t n = start; n < r.size(); ++n)
        if (rising ? r[n] >= level : r[n] <= level)
            return static_cast<double>(n - start) / rate;

    return -1.0;
}

std::string fmt(double value, int decimals = 2, bool allowNegative = false)
{
    if (value < 0.0 && ! allowNegative)
        return "n/a";

    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(decimals);
    out << value;
    return out.str();
}


// Steady reduction for a 1 kHz sine at a peak level, slow time constants.
float steadyReduction(Engine engine, int ratioIndex, float levelDb)
{
    Rig rig(settingsFor(engine, ratioIndex, 30.0f, 3));
    const auto r = rig.run(sine(1000.0, levelDb, 3.0));
    return mean(r, r.size() - 4800, r.size());
}

// THD of the output, harmonics 2-10 over the fundamental, by single-bin DFTs
// over a whole number of cycles.
double thdPercent(const std::vector<float>& y, size_t from, double hz)
{
    const size_t cycles = static_cast<size_t>(std::floor(static_cast<double>(y.size() - from) * hz / rate));
    const size_t length = static_cast<size_t>(std::llround(static_cast<double>(cycles) * rate / hz));
    double fundamental = 0.0;
    double harmonics = 0.0;

    for (int k = 1; k <= 10; ++k)
    {
        std::complex<double> acc { 0.0, 0.0 };
        const double w = twoPi * hz * k / rate;

        for (size_t n = 0; n < length; ++n)
        {
            // Hann window to keep leakage from the gain modulation out of other bins.
            const double win = 0.5 - 0.5 * std::cos(twoPi * static_cast<double>(n) / static_cast<double>(length));
            acc += static_cast<double>(y[from + n]) * win * std::polar(1.0, -w * static_cast<double>(n));
        }

        const double magnitude = std::abs(acc);

        if (k == 1)
            fundamental = magnitude;
        else
            harmonics += magnitude * magnitude;
    }

    return 100.0 * std::sqrt(harmonics) / fundamental;
}
} // namespace

int main(int argc, char* argv[])
{
    std::ostringstream md;
    const Engine engines[] = { Engine::feedForward, Engine::console };

    for (const Engine engine : engines)
    {
        float lo = -30.0f, hi = -10.0f;

        for (int step = 0; step < 20; ++step)
        {
            calibration[static_cast<int>(engine)] = 0.5f * (lo + hi);
            const float gr = steadyReduction(engine, 2, 0.0f);
            (gr > 16.7f ? lo : hi) = calibration[static_cast<int>(engine)];
        }
    }

    md << "# Lindir G Bus bench measurements\n\n";
    md << "Generated by `LindirGBusMeasure` (`tools/Measure.cpp`) at 48 kHz. Each engine gets one global "
       << "calibration, as the measured G384 did (0 dBFS = +22 dBu): the threshold that makes a 0 dBFS "
       << "1 kHz sine read 16.7 dB at 10:1 with 30 ms attack and 1.2 s release. That is "
       << fmt(calibration[0], 2, true) << " dBFS for v0.1 and " << fmt(calibration[1], 2, true)
       << " dBFS for v0.2. Every other figure is then measured, not fitted. Hardware figures are from a "
       << "1991 SSL Logic FX G384 (Thompson and Heilemann, DAFx26 dataset), as reported in "
       << "chijenpeng/classic-bus-compressor, and from forum bench tests where noted.\n\n";

    // 1. Static reduction at 0 dBFS.
    md << "## 1. Gain reduction for a 0 dBFS 1 kHz sine\n\n";
    md << "30 ms attack, 1.2 s release, mean of the last 100 ms of 3 s.\n\n";
    md << "| Ratio | G384 | v0.1 | v0.2 console |\n| --- | --- | --- | --- |\n";
    const float hardware[] = { 14.5f, 16.3f, 16.7f };

    for (int ratio = 0; ratio < ratioCount; ++ratio)
        md << "| " << ratioNames[ratio] << " | " << fmt(hardware[ratio], 1) << " dB | "
           << fmt(steadyReduction(Engine::feedForward, ratio, 0.0f), 1) << " dB | "
           << fmt(steadyReduction(Engine::console, ratio, 0.0f), 1) << " dB |\n";

    md << "\nSame, with 1 ms attack (less sag between peaks):\n\n";
    md << "| Ratio | G384 | v0.1 | v0.2 console |\n| --- | --- | --- | --- |\n";

    for (int ratio = 0; ratio < ratioCount; ++ratio)
    {
        md << "| " << ratioNames[ratio] << " | " << fmt(hardware[ratio], 1) << " dB";

        for (const Engine engine : engines)
        {
            Rig rig(settingsFor(engine, ratio, 1.0f, 3));
            const auto r = rig.run(sine(1000.0, 0.0f, 3.0));
            md << " | " << fmt(mean(r, r.size() - 4800, r.size()), 1) << " dB";
        }

        md << " |\n";
    }

    // 2. Knee width from the measured curve: 10%-90% of the final slope, over 0.8.
    md << "\n## 2. Knee width\n\n";
    md << "Static curve stepped in 0.25 dB with a square (steady peak level), width of the slope's "
          "10% to 90% rise divided by 0.8 (the full width of a quadratic knee).\n\n";
    md << "| Ratio | G384 | v0.1 | v0.2 console |\n| --- | --- | --- | --- |\n";
    const char* hardwareKnee[] = { "3.9 dB", "0.8 dB", "near hard" };

    for (int ratio = 0; ratio < ratioCount; ++ratio)
    {
        md << "| " << ratioNames[ratio] << " | " << hardwareKnee[ratio];

        for (const Engine engine : engines)
        {
            std::vector<float> levels, reductions;

            for (float level = -45.0f; level <= -5.0f; level += 0.25f)
            {
                Rig rig(settingsFor(engine, ratio, 1.0f, 0));
                const auto r = rig.run(square(level, 0.4));
                levels.push_back(level);
                reductions.push_back(r.back());
            }

            const float slope = 1.0f - 1.0f / ratioValues[ratio];
            float at10 = 0.0f, at90 = 0.0f;
            bool found10 = false, found90 = false;

            for (size_t i = 1; i < levels.size(); ++i)
            {
                const float local = (reductions[i] - reductions[i - 1]) / 0.25f;
                const float mid = 0.5f * (levels[i] + levels[i - 1]);

                if (! found10 && local >= 0.1f * slope) { at10 = mid; found10 = true; }
                if (! found90 && local >= 0.9f * slope) { at90 = mid; found90 = true; }
            }

            md << " | " << ((found10 && found90) ? fmt((at90 - at10) / 0.8f, 1) + " dB" : std::string("n/a"));
        }

        md << " |\n";
    }

    // 3. Attack.
    md << "\n## 3. Attack, time to 63% of the final reduction\n\n";
    md << "4:1, a steady level stepped from silence to 10 dB over the knee. The hardware's effective "
          "attack is much faster than the nominal value because of the loop gain (Thompson and "
          "Heilemann); v0.1 is feed-forward and follows the label.\n\n";
    md << "| Attack | v0.1 | v0.2 console |\n| --- | --- | --- |\n";

    for (int a = 0; a < attackCount; ++a)
    {
        md << "| " << attackNames[a];

        for (const Engine engine : engines)
        {
            Rig rig(settingsFor(engine, 1, attackMs[a], 3));
            const float level = calibration[static_cast<int>(engine)] + ConsoleCurve::forRatioIndex(1).offsetDb + 10.0f;
            const auto r = rig.run(concat(square(-90.0f, 0.01), square(level, 0.5)));
            const float final = r.back();
            const size_t start = static_cast<size_t>(0.01 * rate);
            md << " | " << fmt(timeToCross(r, start, 0.632f * final, true) * 1000.0, 3) << " ms";
        }

        md << " |\n";
    }

    // 4. Fixed release in silence.
    md << "\n## 4. Release, time to fall to 37% in silence\n\n";
    md << "| Release | v0.1 | v0.2 console |\n| --- | --- | --- |\n";

    for (int rel = 0; rel < 4; ++rel)
    {
        md << "| " << releaseNames[rel];

        for (const Engine engine : engines)
        {
            Rig rig(settingsFor(engine, 1, 1.0f, rel));
            const auto r = rig.run(concat(square(-10.0f, 1.0), square(-120.0f, 4.0)));
            const size_t stop = static_cast<size_t>(1.0 * rate);
            md << " | " << fmt(timeToCross(r, stop, 0.368f * r[stop - 1], false), 3) << " s";
        }

        md << " |\n";
    }

    // 5. Auto release program dependence.
    md << "\n## 5. Auto release after bursts of different length\n\n";
    md << "4:1, 1 ms attack, bursts 10 dB over the knee, then silence. Time for the reduction to fall "
          "to 37% and to 10% of its value at the end of the burst.\n\n";
    md << "| Burst | v0.1 to 37% | v0.1 to 10% | v0.2 to 37% | v0.2 to 10% |\n| --- | --- | --- | --- | --- |\n";

    for (const double burst : { 0.01, 0.1, 1.0, 5.0 })
    {
        md << "| " << fmt(burst * 1000.0, 0) << " ms";
        std::string cells[4];
        int index = 0;

        for (const Engine engine : engines)
        {
            Rig rig(settingsFor(engine, 1, 1.0f, releaseAutoIndex));
            const float level = calibration[static_cast<int>(engine)] + ConsoleCurve::forRatioIndex(1).offsetDb + 10.0f;
            const auto r = rig.run(concat(square(level, burst), square(-120.0f, 20.0)));
            const size_t stop = static_cast<size_t>(burst * rate);
            cells[index++] = fmt(timeToCross(r, stop, 0.368f * r[stop - 1], false), 3) + " s";
            cells[index++] = fmt(timeToCross(r, stop, 0.1f * r[stop - 1], false), 3) + " s";
        }

        md << " | " << cells[0] << " | " << cells[1] << " | " << cells[2] << " | " << cells[3] << " |\n";
    }

    // 6. Distortion under gain reduction.
    md << "\n## 6. THD at 500 Hz with about 12 dB of gain reduction\n\n";
    md << "4:1, the sine level found so the mean reduction is 12 dB, THD of harmonics 2 to 10 over the "
          "last second. Bench test of an SSL 500-series G-bus (THAT VCAs, settings not stated): "
          "0.001% at unity, 0.22% with 12 dB of compression (GroupDIY, 2021). Neither engine models "
          "VCA nonlinearity, so this is the distortion of the gain moving within each cycle.\n\n";
    md << "| Attack / release | v0.1 | v0.2 console |\n| --- | --- | --- |\n";

    for (const int a : { 1, 3, 5 })
    {
        for (const int rel : { 0, 1, releaseAutoIndex })
        {
            md << "| " << attackNames[a] << " / " << releaseNames[rel];

            for (const Engine engine : engines)
            {
                // Find the level for 12 dB mean reduction by bisection.
                float lo = -40.0f, hi = 20.0f, level = 0.0f;
                std::vector<float> out;

                for (int step = 0; step < 18; ++step)
                {
                    level = 0.5f * (lo + hi);
                    Rig rig(settingsFor(engine, 1, attackMs[a], rel));
                    const auto r = rig.run(sine(500.0, level, 1.0));
                    const float gr = mean(r, r.size() / 2, r.size());
                    (gr > 12.0f ? hi : lo) = level;
                }

                Rig rig(settingsFor(engine, 1, attackMs[a], rel));
                const auto signal = sine(500.0, level, 3.0);
                out.assign(signal.size(), 0.0f);
                rig.run(signal, &out);
                md << " | " << fmt(thdPercent(out, out.size() - static_cast<size_t>(rate), 500.0), 3) << "%";
            }

            md << " |\n";
        }
    }

    // 7. Ratio switch at one setting.
    md << "\n## 7. Steady reduction across levels, 1 kHz sine\n\n";
    md << "| Input | 2:1 v0.1 | 2:1 v0.2 | 4:1 v0.1 | 4:1 v0.2 | 10:1 v0.1 | 10:1 v0.2 |\n| --- | --- | --- | --- | --- | --- | --- |\n";

    for (const float level : { -30.0f, -24.0f, -18.0f, -12.0f, -6.0f, 0.0f })
    {
        md << "| " << fmt(level, 0, true) << " dBFS";

        for (int ratio = 0; ratio < ratioCount; ++ratio)
            for (const Engine engine : engines)
                md << " | " << fmt(steadyReduction(engine, ratio, level), 1);

        md << " |\n";
    }

    // 8. Cost.
    md << "\n## 8. Processing cost\n\n";
    md << "60 s of stereo noise and a 60 Hz tone at 48 kHz in 512-sample blocks, 4:1, 1 ms, Auto, "
          "12 dB or so of reduction, on the machine that wrote this report.\n\n";
    md << "| Engine | Share of real time |\n| --- | --- |\n";

    for (const Engine engine : engines)
    {
        BusCompressor compressor;
        compressor.setSettings(settingsFor(engine, 1, 1.0f, releaseAutoIndex), true);
        compressor.prepare(rate, 512);
        juce::AudioBuffer<float> block(2, 512);
        juce::Random random(7);
        const int blocks = static_cast<int>(60.0 * rate / 512.0);
        const double startTime = juce::Time::getMillisecondCounterHiRes();

        for (int b = 0; b < blocks; ++b)
        {
            for (int n = 0; n < 512; ++n)
            {
                const double t = static_cast<double>(b * 512 + n) / rate;
                const float tone = 0.5f * static_cast<float>(std::sin(twoPi * 60.0 * t));
                block.setSample(0, n, tone + 0.3f * (random.nextFloat() - 0.5f));
                block.setSample(1, n, tone + 0.3f * (random.nextFloat() - 0.5f));
            }

            compressor.process(block, nullptr);
        }

        const double seconds = (juce::Time::getMillisecondCounterHiRes() - startTime) * 0.001;
        md << "| " << (engine == Engine::console ? "v0.2 console" : "v0.1") << " | "
           << fmt(100.0 * seconds / 60.0, 2) << "% |\n";
    }

    const std::string report = md.str();
    std::cout << report;

    if (argc > 1)
    {
        juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
        file.replaceWithText(report);
    }

    return 0;
}
