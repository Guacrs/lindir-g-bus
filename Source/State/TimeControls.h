// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ParameterIDs.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <optional>

namespace lindirg
{

// The continuous attack and release of v0.3.5: their knob ranges, how their
// values read and print, and how an older session's or preset's switch
// positions become them.
namespace TimeControls
{
// Attack in 0.01 ms steps under 1 ms and 0.1 ms steps from 1 ms, so each of
// the console's times reads back exactly.
inline float roundAttackMs(float ms) noexcept
{
    const float clamped = juce::jlimit(attackTimeMin, attackTimeMax, ms);
    return clamped < 0.995f ? std::round(clamped * 100.0f) / 100.0f
                            : std::round(clamped * 10.0f) / 10.0f;
}

// Release in 0.01 s steps. Anything nearer Auto than the last fixed time is
// Auto, so float error at 1.2 s never reads as Auto.
inline bool isAutoRelease(float value) noexcept
{
    return value >= 0.5f * (releaseTimeMax + releaseTimeAuto);
}

inline float roundReleaseSeconds(float seconds) noexcept
{
    if (isAutoRelease(seconds))
        return releaseTimeAuto;

    return std::round(juce::jlimit(releaseTimeMin, releaseTimeMax, seconds) * 100.0f) / 100.0f;
}

// Logarithmic over the whole turn.
inline juce::NormalisableRange<float> attackRange()
{
    const float ratio = std::log(attackTimeMax / attackTimeMin);

    return juce::NormalisableRange<float>(
        attackTimeMin, attackTimeMax,
        [ratio](float start, float, float proportion) { return start * std::exp(proportion * ratio); },
        [ratio](float start, float, float value) { return std::log(std::max(value, start) / start) / ratio; },
        [](float, float, float value) { return roundAttackMs(value); });
}

// Logarithmic from 0.1 to 1.2 s over the first releaseFixedSpan of the turn,
// then a detent: the near half reads 1.2 s, the far half Auto.
inline juce::NormalisableRange<float> releaseRange()
{
    const float ratio = std::log(releaseTimeMax / releaseTimeMin);

    return juce::NormalisableRange<float>(
        releaseTimeMin, releaseTimeAuto,
        [ratio](float start, float, float proportion)
        {
            if (proportion <= releaseFixedSpan)
                return start * std::exp(proportion / releaseFixedSpan * ratio);

            const float detent = (proportion - releaseFixedSpan) / (1.0f - releaseFixedSpan);
            return releaseTimeMax + detent * (releaseTimeAuto - releaseTimeMax);
        },
        [ratio](float start, float, float value)
        {
            if (value <= releaseTimeMax)
                return releaseFixedSpan * std::log(std::max(value, start) / start) / ratio;

            const float detent = (std::min(value, releaseTimeAuto) - releaseTimeMax) / (releaseTimeAuto - releaseTimeMax);
            return releaseFixedSpan + detent * (1.0f - releaseFixedSpan);
        },
        [](float, float, float value)
        {
            return roundReleaseSeconds(value);
        });
}

// Up to two decimals, with no trailing zeros: 0.1, 0.35, 2.4, 30.
inline juce::String trimmedNumber(float value)
{
    auto text = juce::String(value, 2);

    while (text.containsChar('.') && (text.endsWithChar('0') || text.endsWithChar('.')))
        text = text.dropLastCharacters(1);

    return text;
}

inline juce::String attackText(float ms) { return trimmedNumber(roundAttackMs(ms)) + " ms"; }

inline juce::String releaseText(float seconds)
{
    return isAutoRelease(seconds) ? juce::String("Auto") : trimmedNumber(roundReleaseSeconds(seconds)) + " s";
}

inline float attackFromText(const juce::String& text)
{
    return roundAttackMs(text.trim().getFloatValue());
}

inline float releaseFromText(const juce::String& text)
{
    const auto trimmed = text.trim();

    if (trimmed.isEmpty() || trimmed.startsWithIgnoreCase("auto"))
        return releaseTimeAuto;

    return roundReleaseSeconds(std::min(trimmed.getFloatValue(), releaseTimeMax));
}

// What an older session or preset's stepped attack and release come to.
// lookup(id) returns the saved plain value of that parameter, or nothing when
// it was not saved. While Extended was on, its own switches were the ones in
// use; otherwise the console's were.
struct Times
{
    float attackMs = attackTimeDefault;
    float release = releaseTimeDefault; // seconds, or releaseTimeAuto
};

template <typename Lookup>
Times fromSteps(Lookup&& lookup)
{
    const auto index = [&lookup](const char* id, int count, int fallback)
    {
        const std::optional<float> value = lookup(id);

        if (! value.has_value() || ! std::isfinite(*value))
            return fallback;

        return juce::jlimit(0, count - 1, static_cast<int>(std::lround(*value)));
    };

    const std::optional<float> extendedValue = lookup(ParameterIDs::extended);
    const bool extendedOn = extendedValue.has_value() && std::isfinite(*extendedValue) && *extendedValue >= 0.5f;
    Times times;

    if (extendedOn)
    {
        times.attackMs = extendedAttackMs[index(ParameterIDs::extendedAttack, extendedAttackCount, extendedAttackDefaultIndex)];
        const int release = index(ParameterIDs::extendedRelease, extendedReleaseCount, extendedReleaseAutoIndex);
        times.release = release == extendedReleaseAutoIndex ? releaseTimeAuto : extendedReleaseSeconds[release];
    }
    else
    {
        times.attackMs = attackMs[index(ParameterIDs::attack, attackCount, attackDefaultIndex)];
        const int release = index(ParameterIDs::release, releaseCount, releaseDefaultIndex);
        times.release = release == releaseAutoIndex ? releaseTimeAuto : releaseSeconds[release];
    }

    return times;
}

// Adds attackMs and releaseS, worked out from the steps, to a tree of
// children with an id and a value property (a session's PARAM children or a
// snapshot's V children) when it does not name them. Returns true when it
// added anything.
inline bool addMissing(juce::ValueTree& tree, const juce::Identifier& childType,
                       const juce::Identifier& idProperty, const juce::Identifier& valueProperty)
{
    const auto find = [&](const char* id) -> juce::ValueTree
    {
        for (const auto& child : tree)
            if (child.hasType(childType) && child.getProperty(idProperty).toString() == id)
                return child;

        return {};
    };

    const bool hasAttack = find(ParameterIDs::attackTime).isValid();
    const bool hasRelease = find(ParameterIDs::releaseTime).isValid();

    if (hasAttack && hasRelease)
        return false;

    const auto times = fromSteps([&](const char* id) -> std::optional<float>
    {
        const auto child = find(id);

        if (! child.isValid() || ! child.hasProperty(valueProperty))
            return std::nullopt;

        return static_cast<float>(static_cast<double>(child.getProperty(valueProperty)));
    });

    const auto add = [&](const char* id, float value)
    {
        juce::ValueTree child(childType);
        child.setProperty(idProperty, id, nullptr);
        child.setProperty(valueProperty, value, nullptr);
        tree.appendChild(child, nullptr);
    };

    if (! hasAttack)
        add(ParameterIDs::attackTime, times.attackMs);

    if (! hasRelease)
        add(ParameterIDs::releaseTime, times.release);

    return true;
}
} // namespace TimeControls

} // namespace lindirg
