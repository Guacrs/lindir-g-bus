// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// v0.3.5: continuous attack and release, and older sessions and presets
// keeping the times their switches were on.

#include "TestHelpers.h"
#include "UI/PluginEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;
namespace snapshot = lindirg::StateSnapshot;

namespace
{
juce::RangedAudioParameter& param(LindirGBusAudioProcessor& processor, const char* id)
{
    auto* value = processor.getState().apvts.getParameter(id);
    REQUIRE(value != nullptr);
    return *value;
}

void setNormalised(LindirGBusAudioProcessor& processor, const char* id, float value)
{
    param(processor, id).setValueNotifyingHost(value);
}

// A session as v0.3.4 saved it: every parameter up to noise, the stepped
// attack and release, and schema 9.
juce::ValueTree v034Session(int attack, int release, bool extendedOn = false, int extendedAttack = 4,
                            int extendedRelease = 6)
{
    LindirGBusAudioProcessor source;
    auto tree = source.getState().copyState();

    for (const char* id : { ids::attackTime, ids::releaseTime })
        tree.removeChild(tree.getChildWithProperty("id", id), nullptr);

    const auto set = [&tree](const char* id, float value)
    {
        tree.getChildWithProperty("id", id).setProperty("value", value, nullptr);
    };

    set(ids::attack, static_cast<float>(attack));
    set(ids::release, static_cast<float>(release));
    set(ids::extended, extendedOn ? 1.0f : 0.0f);
    set(ids::extendedAttack, static_cast<float>(extendedAttack));
    set(ids::extendedRelease, static_cast<float>(extendedRelease));
    tree.setProperty("schemaVersion", 9, nullptr);
    return tree;
}

// A preset as v0.3.0 to v0.3.4 saved it: the snapshot holds the stepped
// controls and nothing newer.
juce::ValueTree v034Snapshot(int attack, int release, bool extendedOn, int extendedAttack, int extendedRelease)
{
    juce::ValueTree shot(snapshot::type);
    const auto add = [&shot](const char* id, float value)
    {
        juce::ValueTree child(snapshot::valueType);
        child.setProperty(snapshot::idProperty, id, nullptr);
        child.setProperty(snapshot::valueProperty, value, nullptr);
        shot.appendChild(child, nullptr);
    };

    add(ids::threshold, -22.0f);
    add(ids::attack, static_cast<float>(attack));
    add(ids::release, static_cast<float>(release));
    add(ids::extended, extendedOn ? 1.0f : 0.0f);
    add(ids::extendedAttack, static_cast<float>(extendedAttack));
    add(ids::extendedRelease, static_cast<float>(extendedRelease));
    return shot;
}

struct TempFolder
{
    TempFolder()
        : folder(juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getChildFile("LindirGTimeTest-" + juce::Uuid().toString()))
    {
    }

    ~TempFolder() { folder.deleteRecursively(); }

    juce::File folder;
};

// Reduction a few milliseconds into a square-wave burst well over the
// threshold, at 2:1, where the loop's effective attack is about half the
// setting.
float reductionAfter(float attackMs, double seconds)
{
    constexpr double rate = 48000.0;
    constexpr int block = 16;
    LindirGBusAudioProcessor processor;
    testing::setParameter(processor, ids::threshold, -30.0f);
    testing::setParameter(processor, ids::ratio, 0.0f);
    testing::setParameter(processor, ids::attackTime, attackMs);
    testing::setParameter(processor, ids::releaseTime, 0.3f);
    testing::prepare(processor, 2, rate, block);

    juce::AudioBuffer<float> buffer(2, block);
    juce::MidiBuffer midi;
    const int blocks = static_cast<int>(seconds * rate / block);

    for (int index = 0; index < blocks; ++index)
    {
        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < block; ++sample)
                buffer.setSample(channel, sample, sample < block / 2 ? 0.1f : -0.1f);

        processor.processBlock(buffer, midi);
    }

    return processor.getGainReductionDb();
}
} // namespace

TEST_CASE("Attack and release default to 10 ms and Auto and read as text")
{
    LindirGBusAudioProcessor processor;
    auto& state = processor.getState();
    CHECK(state.getAttackMs() == 10.0f);
    CHECK(state.isAutoRelease());
    CHECK(param(processor, ids::attackTime).getCurrentValueAsText() == "10 ms");
    CHECK(param(processor, ids::releaseTime).getCurrentValueAsText() == "Auto");

    const auto attackText = [&](float ms) { return param(processor, ids::attackTime).getText(param(processor, ids::attackTime).convertTo0to1(ms), 0); };
    const auto releaseText = [&](float s) { return param(processor, ids::releaseTime).getText(param(processor, ids::releaseTime).convertTo0to1(s), 0); };
    CHECK(attackText(0.1f) == "0.1 ms");
    CHECK(attackText(0.35f) == "0.35 ms");
    CHECK(attackText(2.2f) == "2.2 ms");
    CHECK(attackText(20.0f) == "20 ms");
    CHECK(attackText(30.0f) == "30 ms");
    CHECK(releaseText(0.45f) == "0.45 s");
    CHECK(releaseText(1.2f) == "1.2 s");
    CHECK(releaseText(lindirg::releaseTimeAuto) == "Auto");

    // Typed values, as Logic's parameter field sends them.
    auto& attack = param(processor, ids::attackTime);
    auto& release = param(processor, ids::releaseTime);
    CHECK(attack.convertFrom0to1(attack.getValueForText("4.5")) == Approx(4.5f).margin(1.0e-4));
    CHECK(release.convertFrom0to1(release.getValueForText("0.7")) == Approx(0.7f).margin(1.0e-4));
    CHECK(release.convertFrom0to1(release.getValueForText("auto")) == lindirg::releaseTimeAuto);
}

TEST_CASE("Every console and extended time reads back exactly")
{
    LindirGBusAudioProcessor processor;
    auto& state = processor.getState();

    for (const float ms : lindirg::extendedAttackMs)
    {
        INFO(ms << " ms");
        testing::setParameter(processor, ids::attackTime, ms);
        CHECK(state.getAttackMs() == ms);
    }

    for (const float seconds : lindirg::extendedReleaseSeconds)
    {
        INFO(seconds << " s");
        testing::setParameter(processor, ids::releaseTime, seconds);
        CHECK_FALSE(state.isAutoRelease());
        CHECK(state.getReleaseSeconds() == seconds);
    }

    testing::setParameter(processor, ids::releaseTime, lindirg::releaseTimeAuto);
    CHECK(state.isAutoRelease());
    CHECK(state.getReleaseSeconds() == 0.0f);
}

TEST_CASE("Attack and release turn smoothly between the marks")
{
    LindirGBusAudioProcessor processor;
    auto& state = processor.getState();

    // Halfway round the attack knob is about 1.7 ms, between the 1 and 3 ms marks.
    setNormalised(processor, ids::attackTime, 0.5f);
    CHECK(state.getAttackMs() == Approx(1.7f).margin(0.05f));

    // Many small turns each give a new time, and they only ever go up.
    float last = 0.0f;
    int distinct = 0;

    for (int step = 0; step <= 200; ++step)
    {
        setNormalised(processor, ids::attackTime, static_cast<float>(step) / 200.0f);
        const float ms = state.getAttackMs();
        CHECK(ms >= last);
        distinct += ms > last ? 1 : 0;
        last = ms;
    }

    CHECK(distinct > 150);
    CHECK(last == 30.0f);

    last = 0.0f;
    distinct = 0;

    for (int step = 0; step <= 180; ++step)
    {
        setNormalised(processor, ids::releaseTime, lindirg::releaseFixedSpan * static_cast<float>(step) / 180.0f);
        REQUIRE_FALSE(state.isAutoRelease());
        const float seconds = state.getReleaseSeconds();
        CHECK(seconds >= last);
        distinct += seconds > last ? 1 : 0;
        last = seconds;
    }

    CHECK(distinct > 90);
    CHECK(last == 1.2f);

    // The console's marks sit about where the stepped knob had them.
    auto& attack = param(processor, ids::attackTime);
    CHECK(attack.convertTo0to1(0.1f) == Approx(0.0f).margin(1.0e-4));
    CHECK(attack.convertTo0to1(1.0f) == Approx(0.4f).margin(0.01));
    CHECK(attack.convertTo0to1(10.0f) == Approx(0.8f).margin(0.01));
    CHECK(attack.convertTo0to1(30.0f) == Approx(1.0f).margin(1.0e-4));

    // Past 1.2 s the release knob has a detent: the near half is 1.2 s, the
    // far half Auto.
    setNormalised(processor, ids::releaseTime, 0.93f);
    CHECK_FALSE(state.isAutoRelease());
    CHECK(state.getReleaseSeconds() == 1.2f);
    setNormalised(processor, ids::releaseTime, 0.97f);
    CHECK(state.isAutoRelease());
    setNormalised(processor, ids::releaseTime, 1.0f);
    CHECK(state.isAutoRelease());
}

TEST_CASE("A time between two marks compresses between them")
{
    // A slower attack lets more of the burst through before the gain comes down.
    const float fast = reductionAfter(1.0f, 0.001);
    const float between = reductionAfter(2.0f, 0.001);
    const float slow = reductionAfter(3.0f, 0.001);
    INFO(fast << " " << between << " " << slow);
    CHECK(fast > between + 0.1f);
    CHECK(between > slow + 0.1f);
}

TEST_CASE("A v0.3.4 session keeps the attack and release its switches were on")
{
    for (int attack = 0; attack < lindirg::attackCount; ++attack)
    {
        for (int release = 0; release < lindirg::releaseCount; ++release)
        {
            LindirGBusAudioProcessor opened;
            opened.getState().replaceState(v034Session(attack, release));
            const auto& state = opened.getState();
            INFO("attack " << attack << " release " << release);
            CHECK(state.getAttackMs() == lindirg::attackMs[attack]);

            if (release == lindirg::releaseAutoIndex)
            {
                CHECK(state.isAutoRelease());
            }
            else
            {
                CHECK_FALSE(state.isAutoRelease());
                CHECK(state.getReleaseSeconds() == lindirg::releaseSeconds[release]);
            }

            CHECK(static_cast<int>(opened.getState().copyState().getProperty("schemaVersion")) == lindirg::schemaVersion);
        }
    }

    // With Extended on, the extended switches were the ones in use.
    for (int attack = 0; attack < lindirg::extendedAttackCount; ++attack)
    {
        for (int release = 0; release < lindirg::extendedReleaseCount; ++release)
        {
            LindirGBusAudioProcessor opened;
            opened.getState().replaceState(v034Session(0, 0, true, attack, release));
            const auto& state = opened.getState();
            INFO("extended attack " << attack << " release " << release);
            CHECK(state.isExtended());
            CHECK(state.getAttackMs() == lindirg::extendedAttackMs[attack]);

            if (release == lindirg::extendedReleaseAutoIndex)
                CHECK(state.isAutoRelease());
            else
                CHECK(state.getReleaseSeconds() == lindirg::extendedReleaseSeconds[release]);
        }
    }
}

TEST_CASE("Older sessions through the host keep their times, and new ones keep theirs")
{
    // Through setStateInformation, as Logic opens a project.
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary(*v034Session(1, 2).createXml(), data);
    LindirGBusAudioProcessor opened;
    opened.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
    CHECK(opened.getState().getAttackMs() == 0.3f);
    CHECK(opened.getState().getReleaseSeconds() == 0.6f);

    // A session from before Extended existed reads the console switches.
    auto older = v034Session(5, 3);

    for (const char* id : { ids::extended, ids::extendedRatio, ids::extendedAttack, ids::extendedRelease, ids::range })
        older.removeChild(older.getChildWithProperty("id", id), nullptr);

    LindirGBusAudioProcessor oldest;
    oldest.getState().replaceState(older);
    CHECK(oldest.getState().getAttackMs() == 30.0f);
    CHECK(oldest.getState().getReleaseSeconds() == 1.2f);

    // A v0.3.5 session keeps a time between the marks, whatever its old
    // steps say.
    juce::MemoryBlock saved;
    {
        LindirGBusAudioProcessor source;
        testing::setParameter(source, ids::attack, 0.0f);
        testing::setParameter(source, ids::attackTime, 2.2f);
        testing::setParameter(source, ids::releaseTime, 0.45f);
        source.getStateInformation(saved);
    }

    LindirGBusAudioProcessor restored;
    restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    CHECK(restored.getState().getAttackMs() == 2.2f);
    CHECK(restored.getState().getReleaseSeconds() == 0.45f);
}

TEST_CASE("A preset saved before v0.3.5 loads with the same times")
{
    TempFolder temp;
    lindirg::PresetLibrary library(temp.folder);
    REQUIRE(library.save("Old Glue", v034Snapshot(3, 1, false, 0, 0)));
    REQUIRE(library.save("Old Ext", v034Snapshot(0, 0, true, 5, 4)));
    REQUIRE(library.save("Old Auto", v034Snapshot(4, lindirg::releaseAutoIndex, false, 0, 0)));

    LindirGBusAudioProcessor processor;
    processor.setPresetFolder(temp.folder);
    auto& state = processor.getState();

    REQUIRE(processor.loadPreset("Old Glue"));
    CHECK(state.getThresholdDb() == Approx(-22.0f));
    CHECK(state.getAttackMs() == 3.0f);
    CHECK(state.getReleaseSeconds() == 0.3f);
    CHECK_FALSE(state.isExtended());

    REQUIRE(processor.loadPreset("Old Ext"));
    CHECK(state.isExtended());
    CHECK(state.getAttackMs() == 20.0f);
    CHECK(state.getReleaseSeconds() == 0.8f);

    REQUIRE(processor.loadPreset("Old Auto"));
    CHECK(state.getAttackMs() == 10.0f);
    CHECK(state.isAutoRelease());

    // Loaded, it matches itself, so A/B and the preset menu see no change.
    CHECK(snapshot::matches(state.apvts, v034Snapshot(4, lindirg::releaseAutoIndex, false, 0, 0)));

    // A preset saved now holds the continuous times, not the steps.
    testing::setParameter(processor, ids::attackTime, 7.5f);
    testing::setParameter(processor, ids::releaseTime, 0.9f);
    REQUIRE(library.save("New", snapshot::capture(state.apvts)));
    const auto stored = library.load("New");
    CHECK(stored.getChildWithProperty(snapshot::idProperty, ids::attackTime).isValid());
    CHECK_FALSE(stored.getChildWithProperty(snapshot::idProperty, ids::attack).isValid());
    CHECK_FALSE(stored.getChildWithProperty(snapshot::idProperty, ids::extendedRelease).isValid());
    processor.loadDefaultState();
    CHECK(state.getAttackMs() == 10.0f);
    REQUIRE(processor.loadPreset("New"));
    CHECK(state.getAttackMs() == 7.5f);
    CHECK(state.getReleaseSeconds() == 0.9f);
}

TEST_CASE("The old stepped controls no longer move anything, and the new ones are undone")
{
    LindirGBusAudioProcessor processor;
    auto& state = processor.getState();
    testing::setParameter(processor, ids::attackTime, 4.0f);
    testing::setParameter(processor, ids::releaseTime, 0.5f);

    // An automation lane recorded on the old controls in an older project.
    testing::setParameter(processor, ids::attack, 0.0f);
    testing::setParameter(processor, ids::release, 4.0f);
    testing::setParameter(processor, ids::extended, 1.0f);
    testing::setParameter(processor, ids::extendedAttack, 6.0f);
    testing::setParameter(processor, ids::extendedRelease, 6.0f);
    CHECK(state.getAttackMs() == 4.0f);
    CHECK(state.getReleaseSeconds() == 0.5f);

    CHECK(snapshot::covers(ids::attackTime));
    CHECK(snapshot::covers(ids::releaseTime));

    for (const char* id : { ids::attack, ids::release, ids::extendedAttack, ids::extendedRelease })
        CHECK_FALSE(snapshot::covers(id));

    auto& history = processor.getHistory();
    double now = 0.0;
    const auto edit = [&](const char* id, float value)
    {
        history.poll(now, false);
        testing::setParameter(processor, id, value);
        now += 30.0;
        history.poll(now, false);
        now += lindirg::ParameterHistory::settleMs + 10.0;
        history.poll(now, false);
    };

    edit(ids::attackTime, 4.0f);
    edit(ids::attackTime, 12.5f);
    CHECK(state.getAttackMs() == 12.5f);
    REQUIRE(history.canUndo());
    history.undo(now + 10.0);
    CHECK(state.getAttackMs() == 4.0f);
}

TEST_CASE("The attack and release knobs are continuous with the console marks")
{
    LindirGBusAudioProcessor processor;
    testing::prepare(processor, 2, 48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> base(processor.createEditor());
    auto* editor = dynamic_cast<lindirg::PluginEditor*>(base.get());
    REQUIRE(editor != nullptr);

    auto* attack = editor->findKnob(ids::attackTime);
    auto* release = editor->findKnob(ids::releaseTime);
    REQUIRE(attack != nullptr);
    REQUIRE(release != nullptr);
    CHECK(lindirg::KnobLook::switchSteps(*attack) == 0);
    CHECK(lindirg::KnobLook::switchSteps(*release) == 0);

    attack->setValue(2.2, juce::sendNotificationSync);
    CHECK(processor.getState().getAttackMs() == 2.2f);
    CHECK(attack->getTextFromValue(attack->getValue()) == "2.2 ms");
    release->setValue(0.45, juce::sendNotificationSync);
    CHECK(processor.getState().getReleaseSeconds() == 0.45f);
}
