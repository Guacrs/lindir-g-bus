// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "DSP/BusCompressor.h"
#include "DSP/ConsoleNoise.h"
#include "DSP/DryDelay.h"
#include "State/CompareSlots.h"
#include "State/ParameterHistory.h"
#include "State/PluginState.h"
#include "State/PresetLibrary.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <memory>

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

    // Undo and redo, A/B compare, and presets. Message thread only, except
    // that a session load from any thread resets the history.
    ParameterHistory& getHistory() noexcept { return history; }
    CompareSlots& getCompare() noexcept { return compare; }
    PresetLibrary& getPresets() noexcept { return presets; }
    // Tests use a folder of their own.
    void setPresetFolder(const juce::File& folder) { presets = PresetLibrary(folder); }

    // Loading a preset or the default settings is one undo step. The name
    // of the preset last loaded or saved is kept in the session.
    bool loadPreset(const juce::String& name);
    bool savePreset(const juce::String& name);
    void loadDefaultState();
    juce::String getPresetName() const;

    // Turns Extended on or off from the editor. Turning it on first moves the
    // extended ratio, attack, and release to the console's current positions,
    // so the sound does not change until a knob moves. Message thread only.
    void setExtended(bool on);

    // Whether the host transport was running in the last block, so undo can
    // tell automation from the user's own edits.
    bool isHostPlaying() const noexcept { return hostPlaying.load(std::memory_order_relaxed); }

    // Lock-free reads for the editor.
    float getGainReductionDb() const noexcept { return compressor.blockReductionDb(); }
    // Largest reduction since the editor last asked, so the needle sees peaks
    // in blocks between its frames.
    float takeGainReductionPeakDb() noexcept { return compressor.takePeakReductionDb(); }
    float getFadeLevelDb() const noexcept { return compressor.fadeLevelDb(); }

    // Oversampling in use now: 0 off, 1 2x, 2 4x. A change of the parameter
    // takes effect after a 5 ms fade out, and the audio fades back in.
    int getActiveOversampling() const noexcept { return activeOversampling; }
    // Latency the host is told for a setting, in samples at the host rate.
    int latencyForOversampling(int index) const noexcept;

private:
    CompressorSettings settingsFromState() const noexcept;
    // Crossfade dry and compressed audio. Uses the buffer prepared in
    // prepareToPlay, and smaller stack chunks if a block is still larger.
    // Does not allocate.
    void crossfadeBypass(juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain);
    // The compressor, at the host rate or oversampled. Does not allocate.
    void runWet(juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain) noexcept;
    void runCompressor(juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain) noexcept;
    // Starts and finishes a change of oversampling, on the audio thread.
    void updateOversampling() noexcept;
    void applyOversampling(int index) noexcept;
    static int factorFor(int index) noexcept { return 1 << index; }

    static constexpr double bypassFadeSeconds = 0.01;
    static constexpr double oversamplingFadeSeconds = 0.005;

    PluginState state;
    ParameterHistory history;
    CompareSlots compare;
    PresetLibrary presets;
    BusCompressor compressor;
    ConsoleNoise noise;
    std::atomic<bool> hostPlaying { false };

    // Set by setStateInformation on the message thread; the audio thread
    // applies the loaded settings at the start of its next block.
    std::atomic<bool> snapPending { false };

    // 1 while the compressor is in, 0 while bypassed, ramped over 10 ms.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> inAmount { 1.0f };
    juce::AudioBuffer<float> dry;
    bool wasBypassed = false;

    // [0] is 2x, [1] is 4x. Main and key have their own, so an external key
    // is oversampled with the same filters and stays aligned.
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 2> mainOversampler;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 2> keyOversampler;
    int oversamplerCapacity = 0;
    int activeOversampling = 0;
    double hostRate = 48000.0;
    int hostBlock = 512;
    DryDelay dryDelay;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> switchGain { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LindirGBusAudioProcessor)
};

} // namespace lindirg
