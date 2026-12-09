// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "DSP/BusCompressor.h"
#include "DSP/LevelMeter.h"
#include "State/PluginState.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace lindirg
{

class LindirGBusAudioProcessor : public juce::AudioProcessor
{
public:
    LindirGBusAudioProcessor();
    ~LindirGBusAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Lindir G Bus"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    bool isSidechainConnected() const noexcept;

    PluginState& getState() noexcept { return state; }
    const PluginState& getState() const noexcept { return state; }

    // Lock-free reads for the editor.
    float getGainReductionDb() const noexcept { return compressor.blockReductionDb(); }
    float getFadeLevelDb() const noexcept { return compressor.fadeLevelDb(); }
    LevelMeter::Reading getInputMeter() const noexcept { return inputMeter.read(); }
    LevelMeter::Reading getOutputMeter() const noexcept { return outputMeter.read(); }
    void resetPeakHolds() noexcept
    {
        inputMeter.requestPeakReset();
        outputMeter.requestPeakReset();
    }

private:
    CompressorSettings settingsFromState() const noexcept;

    PluginState state;
    BusCompressor compressor;
    LevelMeter inputMeter;
    LevelMeter outputMeter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LindirGBusAudioProcessor)
};

} // namespace lindirg
