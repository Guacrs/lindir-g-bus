// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PluginProcessor.h"
#include "UI/PluginEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

using lindirg::CompareSlots;
using lindirg::ParameterHistory;
using lindirg::PresetLibrary;
using Processor = lindirg::LindirGBusAudioProcessor;
namespace ids = lindirg::ParameterIDs;
namespace snapshot = lindirg::StateSnapshot;

juce::RangedAudioParameter& param(Processor& processor, const juce::String& id)
{
    auto* value = processor.getState().apvts.getParameter(id);
    REQUIRE(value != nullptr);
    return *value;
}

float plain(Processor& processor, const juce::String& id)
{
    auto& p = param(processor, id);
    return p.convertFrom0to1(p.getValue());
}

void setPlain(Processor& processor, const juce::String& id, float value)
{
    auto& p = param(processor, id);
    p.setValueNotifyingHost(p.convertTo0to1(value));
}

// The editor polls every frame. One poll sees the change, then time passes
// beyond the settle window and the next poll commits it.
double settle(ParameterHistory& history, double now, bool playing = false)
{
    now += 30.0;
    history.poll(now, playing);
    now += ParameterHistory::settleMs + 10.0;
    history.poll(now, playing);
    return now;
}

struct TempFolder
{
    TempFolder()
        : folder(juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getChildFile("LindirGPresetTest-" + juce::Uuid().toString()))
    {
    }

    ~TempFolder() { folder.deleteRecursively(); }

    juce::File folder;
};

const juce::String threshold = ids::threshold;
const juce::String makeup = ids::makeup;
const juce::String mix = ids::mix;

} // namespace

TEST_CASE("History records an edit, undoes it, and redoes it")
{
    Processor processor;
    auto& history = processor.getHistory();
    double now = 1000.0;
    history.poll(now, false);

    setPlain(processor, threshold, -20.0f);
    history.poll(now, false);
    CHECK(history.undoCount() == 0); // still settling

    now = settle(history, now);
    REQUIRE(history.undoCount() == 1);
    CHECK_FALSE(history.canRedo());

    REQUIRE(history.undo(now));
    CHECK(plain(processor, threshold) == Catch::Approx(lindirg::thresholdDefault).margin(1.0e-3));
    CHECK(history.canRedo());

    // Undo itself is not a new step.
    now = settle(history, now);
    CHECK(history.undoCount() == 0);
    CHECK(history.redoCount() == 1);

    REQUIRE(history.redo(now));
    CHECK(plain(processor, threshold) == Catch::Approx(-20.0f).margin(1.0e-3));
    CHECK(history.undoCount() == 1);
    CHECK_FALSE(history.redo(now));
}

TEST_CASE("A slow drag is one step and playback automation is none")
{
    Processor processor;
    auto& history = processor.getHistory();
    double now = 1000.0;

    auto& knob = param(processor, threshold);
    knob.beginChangeGesture();

    for (int step = 1; step <= 10; ++step)
    {
        knob.setValueNotifyingHost(knob.convertTo0to1(-10.0f - static_cast<float>(step)));
        now += ParameterHistory::settleMs * 2.0;
        history.poll(now, true);
    }

    CHECK(history.undoCount() == 0); // the gesture is still open
    knob.endChangeGesture();
    now = settle(history, now, true);
    REQUIRE(history.undoCount() == 1);

    // Much later, the host plays automation on make-up gain.
    now += ParameterHistory::userWindowMs * 4.0;
    setPlain(processor, makeup, 6.0f);
    now = settle(history, now, true);
    CHECK(history.undoCount() == 1);

    REQUIRE(history.undo(now));
    CHECK(plain(processor, threshold) == Catch::Approx(lindirg::thresholdDefault).margin(1.0e-3));
    CHECK(plain(processor, makeup) == Catch::Approx(6.0f).margin(1.0e-3));
}

TEST_CASE("A new edit after undo drops the redo branch, and history is bounded")
{
    Processor processor;
    auto& history = processor.getHistory();
    double now = 1000.0;

    setPlain(processor, threshold, -12.0f);
    now = settle(history, now);
    setPlain(processor, threshold, -14.0f);
    now = settle(history, now);
    REQUIRE(history.undo(now));
    CHECK(history.redoCount() == 1);

    setPlain(processor, mix, 50.0f);
    now = settle(history, now);
    CHECK(history.redoCount() == 0);
    CHECK(plain(processor, threshold) == Catch::Approx(-12.0f).margin(1.0e-3));

    for (int step = 0; step < ParameterHistory::maxSteps + 20; ++step)
    {
        setPlain(processor, makeup, (step % 2 == 0) ? 1.0f : -1.0f);
        now = settle(history, now);
    }

    CHECK(history.undoCount() == ParameterHistory::maxSteps);
}

TEST_CASE("Undo straight after an edit takes that edit back")
{
    Processor processor;
    setPlain(processor, makeup, 7.0f);
    REQUIRE(processor.getHistory().undo(1000.0));
    CHECK(plain(processor, makeup) == Catch::Approx(0.0f).margin(1.0e-3));
}

TEST_CASE("Bypass, auto-fade, oversampling, and the old filter steps are outside history, A/B, and presets")
{
    CHECK_FALSE(ParameterHistory::isUndoable(ids::bypass));
    CHECK_FALSE(ParameterHistory::isUndoable(ids::autoFade));
    CHECK_FALSE(ParameterHistory::isUndoable(ids::oversampling));
    CHECK_FALSE(ParameterHistory::isUndoable(ids::sidechainFilter));
    CHECK(ParameterHistory::isUndoable(ids::threshold));
    CHECK(ParameterHistory::isUndoable(ids::headroom));
    CHECK(ParameterHistory::isUndoable(ids::sidechainHighPass));
    CHECK(ParameterHistory::isUndoable(ids::fadeRate));
    CHECK(ParameterHistory::isUndoable(ids::model));

    CHECK_FALSE(snapshot::covers(ids::bypass));
    CHECK(snapshot::covers(ids::threshold));

    Processor processor;
    auto& history = processor.getHistory();
    double now = 1000.0;
    param(processor, ids::bypass).setValueNotifyingHost(1.0f);
    param(processor, ids::oversampling).setValueNotifyingHost(1.0f);
    now = settle(history, now);
    CHECK(history.undoCount() == 0);

    // Switching A/B leaves bypass and oversampling where they are.
    processor.getCompare().toggle();
    CHECK(plain(processor, ids::bypass) == Catch::Approx(1.0f));
    CHECK(processor.getState().getOversamplingIndex() == 2);
}

TEST_CASE("Loading a session clears the history")
{
    Processor source;
    setPlain(source, threshold, -25.0f);
    juce::MemoryBlock block;
    source.getStateInformation(block);

    Processor processor;
    auto& history = processor.getHistory();
    double now = 1000.0;
    setPlain(processor, makeup, 3.0f);
    now = settle(history, now);
    REQUIRE(history.undoCount() == 1);

    processor.setStateInformation(block.getData(), static_cast<int>(block.getSize()));
    now = settle(history, now);
    CHECK(history.undoCount() == 0);
    CHECK(history.redoCount() == 0);
    CHECK(plain(processor, threshold) == Catch::Approx(-25.0f).margin(1.0e-3));
}

TEST_CASE("A and B hold separate settings")
{
    Processor processor;
    auto& compare = processor.getCompare();
    REQUIRE(compare.active() == CompareSlots::a);

    setPlain(processor, threshold, -18.0f);

    // B starts as a copy of A.
    compare.toggle();
    REQUIRE(compare.active() == CompareSlots::b);
    CHECK(plain(processor, threshold) == Catch::Approx(-18.0f).margin(1.0e-3));
    CHECK_FALSE(compare.slotsDiffer());

    setPlain(processor, threshold, -30.0f);
    setPlain(processor, ids::sidechainHighPass, 150.0f);
    CHECK(compare.slotsDiffer());

    compare.toggle();
    CHECK(plain(processor, threshold) == Catch::Approx(-18.0f).margin(1.0e-3));
    CHECK(plain(processor, ids::sidechainHighPass) == Catch::Approx(lindirg::sidechainHighPassOff).margin(1.0e-3));

    compare.switchTo(CompareSlots::b);
    CHECK(plain(processor, threshold) == Catch::Approx(-30.0f).margin(1.0e-3));
    CHECK(plain(processor, ids::sidechainHighPass) == Catch::Approx(150.0f).margin(1.0e-3));
}

TEST_CASE("Copy goes from the active slot to the other one")
{
    Processor processor;
    auto& compare = processor.getCompare();
    compare.toggle(); // B
    setPlain(processor, makeup, 3.0f);
    compare.toggle(); // A, make-up 0
    setPlain(processor, makeup, -4.0f);

    compare.copyActiveToOther();
    CHECK(plain(processor, makeup) == Catch::Approx(-4.0f).margin(1.0e-3));
    compare.toggle();
    CHECK(plain(processor, makeup) == Catch::Approx(-4.0f).margin(1.0e-3));
}

TEST_CASE("A/B is kept with the session, and switching starts a fresh history")
{
    juce::MemoryBlock block;

    {
        Processor processor;
        setPlain(processor, threshold, -15.0f);
        processor.getHistory().commitNow();
        REQUIRE(processor.getHistory().undoCount() == 1);
        processor.getCompare().toggle();
        processor.getHistory().poll(20000.0, false);
        processor.getHistory().poll(30000.0, false);
        CHECK(processor.getHistory().undoCount() == 0);
        setPlain(processor, threshold, -35.0f);
        processor.getStateInformation(block);
    }

    Processor restored;
    restored.setStateInformation(block.getData(), static_cast<int>(block.getSize()));
    CHECK(restored.getCompare().active() == CompareSlots::b);
    CHECK(plain(restored, threshold) == Catch::Approx(-35.0f).margin(1.0e-3));

    restored.getCompare().toggle();
    CHECK(plain(restored, threshold) == Catch::Approx(-15.0f).margin(1.0e-3));
}

TEST_CASE("A preset saves, lists, loads as one undo step, and Default Settings resets")
{
    CHECK(PresetLibrary::defaultFolder().getFullPathName().endsWith("Library/Audio/Presets/Guacrs/Lindir G Bus"));

    TempFolder temp;
    Processor processor;
    processor.setPresetFolder(temp.folder);
    setPlain(processor, threshold, -22.0f);
    setPlain(processor, ids::headroom, 3.0f);
    REQUIRE(processor.savePreset("Drum Glue"));
    CHECK(processor.getPresetName() == "Drum Glue");
    CHECK(temp.folder.getChildFile("Drum Glue.lindirpreset").existsAsFile());
    REQUIRE(processor.savePreset("air"));
    const auto names = processor.getPresets().names();
    REQUIRE(names.size() == 2);
    CHECK(names[0] == "air");
    CHECK(names[1] == "Drum Glue");

    setPlain(processor, threshold, -5.0f);
    setPlain(processor, makeup, 4.0f);
    REQUIRE(processor.loadPreset("Drum Glue"));
    CHECK(plain(processor, threshold) == Catch::Approx(-22.0f).margin(1.0e-3));
    CHECK(processor.getState().getHeadroomIndex() == 3);
    CHECK(plain(processor, makeup) == Catch::Approx(0.0f).margin(1.0e-3));

    REQUIRE(processor.getHistory().undo(1000.0));
    CHECK(plain(processor, threshold) == Catch::Approx(-5.0f).margin(1.0e-3));
    CHECK(plain(processor, makeup) == Catch::Approx(4.0f).margin(1.0e-3));

    processor.loadDefaultState();
    CHECK(plain(processor, threshold) == Catch::Approx(lindirg::thresholdDefault).margin(1.0e-3));
    CHECK(processor.getPresetName().isEmpty());
    CHECK_FALSE(processor.loadPreset("Missing"));
}

TEST_CASE("Preset files with odd names, foreign contents, or newer formats are handled")
{
    TempFolder temp;
    PresetLibrary library(temp.folder);
    Processor processor;
    const auto shot = snapshot::capture(processor.getState().apvts);

    CHECK_FALSE(library.save("   ", shot));
    REQUIRE(library.save("../Bus: glue/2", shot));
    REQUIRE(temp.folder.findChildFiles(juce::File::findFiles, false).size() == 1);
    CHECK(library.names()[0] == "../Bus: glue/2");
    CHECK(library.remove("../Bus: glue/2"));

    temp.folder.getChildFile("broken.lindirpreset").replaceWithText("<LindirPreset");
    temp.folder.getChildFile("foreign.lindirpreset").replaceWithText("<Other/>");
    temp.folder.getChildFile("future.lindirpreset").replaceWithText(
        "<LindirPreset formatVersion=\"99\" name=\"future\"><Snapshot/></LindirPreset>");
    CHECK(library.names().isEmpty());
    CHECK_FALSE(library.load("future").isValid());
}

TEST_CASE("The preset name is kept with the session")
{
    TempFolder temp;
    juce::MemoryBlock block;

    {
        Processor processor;
        processor.setPresetFolder(temp.folder);
        REQUIRE(processor.savePreset("Mix Bus"));
        processor.getStateInformation(block);
    }

    Processor restored;
    restored.setStateInformation(block.getData(), static_cast<int>(block.getSize()));
    CHECK(restored.getPresetName() == "Mix Bus");

    lindirg::PluginEditor editor(restored);
    CHECK(editor.getPresetButton().getButtonText() == "Mix Bus");
}

TEST_CASE("Editor shortcuts and bar buttons drive undo, redo, and A/B")
{
    Processor processor;
    lindirg::PluginEditor editor(processor);
    setPlain(processor, threshold, -24.0f);

    CHECK(editor.keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0)));
    CHECK(plain(processor, threshold) == Catch::Approx(lindirg::thresholdDefault).margin(1.0e-3));
    CHECK(editor.keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)));
    CHECK(plain(processor, threshold) == Catch::Approx(-24.0f).margin(1.0e-3));
    CHECK_FALSE(editor.keyPressed(juce::KeyPress('z', 0, 0)));

    editor.getCompareButton().onClick();
    CHECK(processor.getCompare().active() == CompareSlots::b);
    CHECK(editor.getCompareButton().getButtonText() == "B");
    CHECK(editor.getCompareCopyButton().getButtonText() == "B>A");
    setPlain(processor, threshold, -6.0f);
    editor.getCompareButton().onClick();
    CHECK(plain(processor, threshold) == Catch::Approx(-24.0f).margin(1.0e-3));

    // Every bar button sits inside the editor at every size.
    for (auto* button : { &editor.getUndoButton(), &editor.getRedoButton(), &editor.getCompareButton(),
                          &editor.getCompareCopyButton(), &editor.getPresetButton() })
    {
        CHECK(button->isVisible());
        CHECK(editor.getLocalBounds().contains(button->getBounds()));
    }
}
