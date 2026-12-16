// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PluginState.h"

#include "TimeControls.h"

#include <cmath>

namespace lindirg
{
namespace
{
juce::StringArray names(const char* const* list, int count)
{
    juce::StringArray result;

    for (int index = 0; index < count; ++index)
        result.add(list[index]);

    return result;
}
} // namespace

PluginState::PluginState(juce::AudioProcessor& processor)
    : apvts(processor, nullptr, "LindirGBus", createParameterLayout())
{
    threshold = apvts.getRawParameterValue(ParameterIDs::threshold);
    ratio = apvts.getRawParameterValue(ParameterIDs::ratio);
    makeup = apvts.getRawParameterValue(ParameterIDs::makeup);
    mix = apvts.getRawParameterValue(ParameterIDs::mix);
    sidechainFilter = apvts.getRawParameterValue(ParameterIDs::sidechainFilter);
    sidechainSource = apvts.getRawParameterValue(ParameterIDs::sidechainSource);
    bypass = apvts.getRawParameterValue(ParameterIDs::bypass);
    model = apvts.getRawParameterValue(ParameterIDs::model);
    autoFade = apvts.getRawParameterValue(ParameterIDs::autoFade);
    fadeRate = apvts.getRawParameterValue(ParameterIDs::fadeRate);
    oversampling = apvts.getRawParameterValue(ParameterIDs::oversampling);
    headroom = apvts.getRawParameterValue(ParameterIDs::headroom);
    sidechainHighPass = apvts.getRawParameterValue(ParameterIDs::sidechainHighPass);
    outputTrim = apvts.getRawParameterValue(ParameterIDs::outputTrim);
    mixMode = apvts.getRawParameterValue(ParameterIDs::mixMode);
    extended = apvts.getRawParameterValue(ParameterIDs::extended);
    extendedRatio = apvts.getRawParameterValue(ParameterIDs::extendedRatio);
    range = apvts.getRawParameterValue(ParameterIDs::range);
    stereoMode = apvts.getRawParameterValue(ParameterIDs::stereoMode);
    noise = apvts.getRawParameterValue(ParameterIDs::noise);
    attackTime = apvts.getRawParameterValue(ParameterIDs::attackTime);
    releaseTime = apvts.getRawParameterValue(ParameterIDs::releaseTime);

    apvts.state.setProperty("schemaVersion", schemaVersion, nullptr);
}

juce::AudioProcessorValueTreeState::ParameterLayout PluginState::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> parameters;

    parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParameterIDs::threshold, 1 },
        "Threshold",
        juce::NormalisableRange<float> { thresholdMin, thresholdMax, 0.1f },
        thresholdDefault,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::ratio, 1 },
        "Ratio",
        names(ratioNames, ratioCount),
        ratioDefaultIndex));

    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::attack, 1 },
        "Attack (old steps)",
        names(attackNames, attackCount),
        attackDefaultIndex));

    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::release, 1 },
        "Release (old steps)",
        names(releaseNames, releaseCount),
        releaseDefaultIndex));

    parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParameterIDs::makeup, 1 },
        "Make-Up",
        juce::NormalisableRange<float> { makeupMin, makeupMax, 0.1f },
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParameterIDs::mix, 1 },
        "Mix",
        juce::NormalisableRange<float> { 0.0f, 100.0f, 1.0f },
        100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::sidechainFilter, 1 },
        "Sidechain HPF (old steps)",
        names(sidechainFilterNames, sidechainFilterCount),
        0));

    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::sidechainSource, 1 },
        "Sidechain Source",
        juce::StringArray { "Internal", "External" },
        static_cast<int>(SidechainSource::internal)));

    parameters.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParameterIDs::bypass, 1 },
        "Bypass",
        false));

    // v0.2.0, appended.
    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::model, 2 },
        "Model",
        names(modelNames, modelCount),
        0));

    parameters.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParameterIDs::autoFade, 2 },
        "Auto Fade",
        false));

    juce::NormalisableRange<float> rateRange { fadeRateMin, fadeRateMax, 0.1f };
    rateRange.setSkewForCentre(10.0f);
    parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParameterIDs::fadeRate, 2 },
        "Fade Rate",
        rateRange,
        fadeRateDefault,
        juce::AudioParameterFloatAttributes().withLabel("s")));

    // v0.2.4, appended.
    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::oversampling, 3 },
        "Oversampling",
        names(oversamplingNames, oversamplingCount),
        0));

    // v0.2.5, appended.
    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::headroom, 4 },
        "Headroom",
        names(headroomNames, headroomCount),
        0));

    // v0.2.6, appended. 19 Hz and below reads as Off.
    juce::NormalisableRange<float> highPassRange { sidechainHighPassOff, sidechainHighPassMax, 1.0f };
    highPassRange.setSkewForCentre(100.0f);
    parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParameterIDs::sidechainHighPass, 5 },
        "Sidechain HPF",
        highPassRange,
        sidechainHighPassOff,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float value, int)
                                         {
                                             return value < sidechainHighPassMin
                                                        ? juce::String("Off")
                                                        : juce::String(juce::roundToInt(value)) + " Hz";
                                         })
            .withValueFromStringFunction([](const juce::String& text)
                                         {
                                             const auto trimmed = text.trim();
                                             if (trimmed.isEmpty() || trimmed.startsWithIgnoreCase("off"))
                                                 return sidechainHighPassOff;
                                             return juce::jlimit(sidechainHighPassOff, sidechainHighPassMax,
                                                                 trimmed.getFloatValue());
                                         })));

    // v0.3.1, appended.
    parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParameterIDs::outputTrim, 6 },
        "Output Trim",
        juce::NormalisableRange<float> { outputTrimMin, outputTrimMax, 0.1f },
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::mixMode, 6 },
        "Mix Mode",
        names(mixModeNames, mixModeCount),
        0));

    // v0.3.2, appended.
    parameters.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParameterIDs::extended, 7 },
        "Extended",
        false));

    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::extendedRatio, 7 },
        "Ratio (Extended)",
        names(extendedRatioNames, extendedRatioCount),
        extendedRatioDefaultIndex));

    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::extendedAttack, 7 },
        "Attack (Extended, old steps)",
        names(extendedAttackNames, extendedAttackCount),
        extendedAttackDefaultIndex));

    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::extendedRelease, 7 },
        "Release (Extended, old steps)",
        names(extendedReleaseNames, extendedReleaseCount),
        extendedReleaseAutoIndex));

    parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParameterIDs::range, 7 },
        "Range",
        juce::NormalisableRange<float> { rangeMin, rangeOff, 0.5f },
        rangeOff,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float value, int)
                                         {
                                             return value > rangeMax ? juce::String("Off")
                                                                     : juce::String(value, 1) + " dB";
                                         })
            .withValueFromStringFunction([](const juce::String& text)
                                         {
                                             const auto trimmed = text.trim();
                                             if (trimmed.isEmpty() || trimmed.startsWithIgnoreCase("off"))
                                                 return rangeOff;
                                             return juce::jlimit(rangeMin, rangeOff, trimmed.getFloatValue());
                                         })));

    // v0.3.3, appended.
    parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParameterIDs::stereoMode, 8 },
        "Stereo Mode",
        names(stereoModeNames, stereoModeCount),
        0));

    // v0.3.4, appended.
    parameters.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParameterIDs::noise, 9 },
        "Noise",
        false));

    // v0.3.5, appended. Continuous attack and release in place of the four
    // stepped controls above, in Extended or not.
    parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParameterIDs::attackTime, 10 },
        "Attack",
        TimeControls::attackRange(),
        attackTimeDefault,
        juce::AudioParameterFloatAttributes()
            .withLabel("ms")
            .withStringFromValueFunction([](float value, int) { return TimeControls::attackText(value); })
            .withValueFromStringFunction([](const juce::String& text) { return TimeControls::attackFromText(text); })));

    parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParameterIDs::releaseTime, 10 },
        "Release",
        TimeControls::releaseRange(),
        releaseTimeDefault,
        juce::AudioParameterFloatAttributes()
            .withLabel("s")
            .withStringFromValueFunction([](float value, int) { return TimeControls::releaseText(value); })
            .withValueFromStringFunction([](const juce::String& text) { return TimeControls::releaseFromText(text); })));

    return { parameters.begin(), parameters.end() };
}

int PluginState::choiceIndex(const std::atomic<float>* value, int count) noexcept
{
    const int index = static_cast<int>(std::lround(value->load(std::memory_order_relaxed)));
    return juce::jlimit(0, count - 1, index);
}

// Threshold and make-up move in 0.1 dB steps. Rounding the value read back to
// that step removes the float error of the range's snapping, which differs
// between compilers (Apple clang fuses the multiply-add), so 0 dB of make-up
// is exactly 0 and unity gain stays bit-exact on every platform.
static float toTenthDb(float value) noexcept
{
    return std::round(value * 10.0f) / 10.0f;
}

float PluginState::getThresholdDb() const noexcept { return toTenthDb(threshold->load(std::memory_order_relaxed)); }
int PluginState::getRatioIndex() const noexcept { return choiceIndex(ratio, ratioCount); }
float PluginState::getRatio() const noexcept { return ratioValues[getRatioIndex()]; }
float PluginState::getAttackMs() const noexcept
{
    return TimeControls::roundAttackMs(attackTime->load(std::memory_order_relaxed));
}

bool PluginState::isAutoRelease() const noexcept
{
    return TimeControls::isAutoRelease(releaseTime->load(std::memory_order_relaxed));
}

float PluginState::getReleaseSeconds() const noexcept
{
    const float value = releaseTime->load(std::memory_order_relaxed);
    return TimeControls::isAutoRelease(value) ? 0.0f : TimeControls::roundReleaseSeconds(value);
}

float PluginState::getMakeupDb() const noexcept { return toTenthDb(makeup->load(std::memory_order_relaxed)); }
float PluginState::getMix() const noexcept { return juce::jlimit(0.0f, 1.0f, mix->load(std::memory_order_relaxed) * 0.01f); }
float PluginState::getSidechainFilterHz() const noexcept
{
    const float hz = sidechainHighPass->load(std::memory_order_relaxed);
    return hz < sidechainHighPassMin ? 0.0f : std::round(std::min(hz, sidechainHighPassMax));
}

SidechainSource PluginState::getSidechainSource() const noexcept
{
    return static_cast<SidechainSource>(choiceIndex(sidechainSource, 2));
}

bool PluginState::isBypassed() const noexcept { return bypass->load(std::memory_order_relaxed) >= 0.5f; }
int PluginState::getModelIndex() const noexcept { return choiceIndex(model, modelCount); }
bool PluginState::isAutoFadeOut() const noexcept { return autoFade->load(std::memory_order_relaxed) >= 0.5f; }
float PluginState::getFadeRateSeconds() const noexcept { return fadeRate->load(std::memory_order_relaxed); }
int PluginState::getOversamplingIndex() const noexcept { return choiceIndex(oversampling, oversamplingCount); }
int PluginState::getHeadroomIndex() const noexcept { return choiceIndex(headroom, headroomCount); }
float PluginState::getHeadroomDb() const noexcept { return headroomDb[getHeadroomIndex()]; }
float PluginState::getOutputTrimDb() const noexcept { return toTenthDb(outputTrim->load(std::memory_order_relaxed)); }
bool PluginState::isParallelMix() const noexcept { return choiceIndex(mixMode, mixModeCount) == 1; }
int PluginState::getStereoModeIndex() const noexcept { return choiceIndex(stereoMode, stereoModeCount); }
bool PluginState::isNoiseOn() const noexcept { return noise->load(std::memory_order_relaxed) >= 0.5f; }
bool PluginState::isExtended() const noexcept { return extended->load(std::memory_order_relaxed) >= 0.5f; }
int PluginState::getExtendedRatioIndex() const noexcept { return choiceIndex(extendedRatio, extendedRatioCount); }

float PluginState::getRangeDb() const noexcept
{
    const float value = range->load(std::memory_order_relaxed);
    return value > rangeMax ? 0.0f : juce::jlimit(rangeMin, rangeMax, value);
}

juce::ValueTree PluginState::copyState()
{
    auto copy = apvts.copyState();
    copy.setProperty("schemaVersion", schemaVersion, nullptr);
    return copy;
}

void PluginState::replaceState(const juce::ValueTree& state)
{
    if (! state.hasType(apvts.state.getType()))
        return;

    // A parameter a session does not name opens at its default, except the
    // model, the sidechain high-pass, and attack and release (below): a session
    // from before the model existed opens on the v0.1 engine. The
    // value is written into the loaded tree before it is applied, so the host
    // hears one load, not a parameter change in the middle of it.
    auto loaded = state.createCopy();
    bool namesModel = false;
    bool namesHighPass = false;
    juce::var oldStep;

    for (const auto& child : loaded)
    {
        if (! child.hasType("PARAM"))
            continue;

        const auto id = child.getProperty("id").toString();
        namesModel = namesModel || id == ParameterIDs::model;
        namesHighPass = namesHighPass || id == ParameterIDs::sidechainHighPass;

        if (id == ParameterIDs::sidechainFilter)
            oldStep = child.getProperty("value");
    }

    // A session from before v0.2.6 keeps its sidechain high-pass step, now as
    // the continuous control's frequency.
    if (! namesHighPass)
    {
        const int step = oldStep.isVoid() ? 0
                                          : juce::jlimit(0, sidechainFilterCount - 1,
                                                         static_cast<int>(std::lround(static_cast<double>(oldStep))));
        const float hz = step == 0 ? sidechainHighPassOff : sidechainFilterHz[step];
        juce::ValueTree highPassParam("PARAM");
        highPassParam.setProperty("id", ParameterIDs::sidechainHighPass, nullptr);
        highPassParam.setProperty("value", hz, nullptr);
        loaded.appendChild(highPassParam, nullptr);
    }

    // A session from before v0.3.5 keeps the attack and release it was
    // using, the extended switches' if Extended was on, the console's if not.
    TimeControls::addMissing(loaded, "PARAM", "id", "value");

    if (! namesModel)
    {
        juce::ValueTree modelParam("PARAM");
        modelParam.setProperty("id", ParameterIDs::model, nullptr);
        modelParam.setProperty("value", 1.0, nullptr);
        loaded.appendChild(modelParam, nullptr);
    }

    apvts.replaceState(loaded);
    apvts.state.setProperty("schemaVersion", schemaVersion, nullptr);
}

} // namespace lindirg
