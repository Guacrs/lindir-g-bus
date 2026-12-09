// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "DSP/BusCompressor.h"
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

    // Dry-copy capacity reserved for the bypass crossfade. prepareToPlay sizes
    // at least this many samples so processBlock never allocates.
    static constexpr int bypassDryCapacity = 8192;

    // Lock-free reads for the editor.
    float getGainReductionDb() const noexcept { return compressor.blockReductionDb(); }
    // Largest reduction since the editor last asked, so the needle sees peaks
    // in blocks between its frames.
    float takeGainReductionPeakDb() noexcept { return compressor.takePeakReductionDb(); }
    float getFadeLevelDb() const noexcept { return compressor.fadeLevelDb(); }

private:
    CompressorSettings settingsFromState() const noexcept;
    // Crossfade dry and compressed audio. Uses the buffer prepared in
    // prepareToPlay, and smaller stack chunks if a block is still larger.
    // Does not allocate.
    void crossfadeBypass(juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain);

    static constexpr double bypassFadeSeconds = 0.01;

    PluginState state;
    BusCompressor compressor;

    // Set by setStateInformation on the message thread; the audio thread
    // applies the loaded settings at the start of its next block.
    std::atomic<bool> snapPending { false };

    // 1 while the compressor is in, 0 while bypassed, ramped over 10 ms.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> inAmount { 1.0f };
    juce::AudioBuffer<float> dry;
    bool wasBypassed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LindirGBusAudioProcessor)
};

} // namespace lindirg
