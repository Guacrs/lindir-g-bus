// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PluginProcessor.h"
#include "UI/PluginEditor.h"

#include <algorithm>

namespace lindirg
{

LindirGBusAudioProcessor::LindirGBusAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this)
{
}

CompressorSettings LindirGBusAudioProcessor::settingsFromState() const noexcept
{
    CompressorSettings settings;
    settings.engine = state.getModelIndex() == 0 ? Engine::console : Engine::feedForward;
    settings.thresholdDb = state.getThresholdDb();
    settings.ratioIndex = state.getRatioIndex();
    settings.ratio = state.getRatio();
    settings.attackMs = state.getAttackMs();
    settings.autoRelease = state.isAutoRelease();
    settings.releaseSeconds = settings.autoRelease ? Ballistics::autoFastRelease : state.getReleaseSeconds();
    settings.makeupDb = state.getMakeupDb();
    settings.mix = state.getMix();
    settings.sidechainFilterHz = state.getSidechainFilterHz();
    settings.autoFadeOut = state.isAutoFadeOut();
    settings.fadeSeconds = state.getFadeRateSeconds();
    return settings;
}

void LindirGBusAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    // A second prepare (a buffer-size change) keeps the detectors, the fade,
    // the make-up ramps, and the bypass crossfade where they are.
    const bool first = ! compressor.isPrepared();
    compressor.setSettings(settingsFromState(), first);
    compressor.prepare(sampleRate, samplesPerBlock);

    if (first)
    {
        const bool bypassed = state.isBypassed();
        inAmount.reset(sampleRate, bypassFadeSeconds);
        inAmount.setCurrentAndTargetValue(bypassed ? 0.0f : 1.0f);
        wasBypassed = bypassed;
    }
    else
    {
        // reset() snaps the smoother to its target. Put the in-progress ramp
        // back so a buffer-size change does not finish the bypass early.
        const float current = inAmount.getCurrentValue();
        const float target = inAmount.getTargetValue();
        inAmount.reset(sampleRate, bypassFadeSeconds);
        inAmount.setCurrentAndTargetValue(current);
        inAmount.setTargetValue(target);
    }

    // Sized here, on the calling thread. processBlock only reads this storage.
    const int drySamples = std::max(samplesPerBlock, bypassDryCapacity);
    if (dry.getNumChannels() < 2 || dry.getNumSamples() < drySamples)
        dry.setSize(2, drySamples, false, false, true);

    setLatencySamples(0);
}

void LindirGBusAudioProcessor::releaseResources() {}

void LindirGBusAudioProcessor::reset()
{
    compressor.reset();
}

bool LindirGBusAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto main = layouts.getMainOutputChannelSet();

    if (layouts.getMainInputChannelSet() != main)
        return false;

    if (main != juce::AudioChannelSet::mono() && main != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sidechain = layouts.getChannelSet(true, 1);

        if (! sidechain.isDisabled() && sidechain != juce::AudioChannelSet::mono()
            && sidechain != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}

bool LindirGBusAudioProcessor::isSidechainConnected() const noexcept
{
    if (getBusCount(true) < 2)
        return false;

    const auto* bus = getBus(true, 1);
    return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

void LindirGBusAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ignoreUnused(midi);
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    auto main = getBusBuffer(buffer, true, 0);
    auto output = getBusBuffer(buffer, false, 0);

    for (int channel = main.getNumChannels(); channel < output.getNumChannels(); ++channel)
        output.clear(channel, 0, numSamples);

    // Settings change only here, on the audio thread. A session just loaded
    // jumps straight to its values; anything else ramps.
    compressor.setSettings(settingsFromState(), snapPending.exchange(false));

    const bool bypassed = state.isBypassed();

    if (bypassed != wasBypassed)
    {
        inAmount.setTargetValue(bypassed ? 0.0f : 1.0f);
        wasBypassed = bypassed;
    }

    // Fully bypassed and settled: the compressor is out, and the buffer
    // leaves exactly as it came in unless the auto-fade is moving. The fade
    // is the console's fader, not part of the compressor, so it keeps
    // running. The detectors restart from rest when the compressor comes back.
    if (! inAmount.isSmoothing() && inAmount.getTargetValue() <= 0.0f)
    {
        compressor.reset();
        compressor.applyFade(main);
        return;
    }

    juce::AudioBuffer<float> sidechain;

    if (state.getSidechainSource() == SidechainSource::external && isSidechainConnected())
        sidechain = getBusBuffer(buffer, true, 1);

    crossfadeBypass(main, sidechain.getNumChannels() > 0 ? &sidechain : nullptr);
    compressor.applyFade(main);
}

void LindirGBusAudioProcessor::crossfadeBypass(juce::AudioBuffer<float>& main,
                                               const juce::AudioBuffer<float>* sidechain)
{
    const int channels = main.getNumChannels();
    const int numSamples = main.getNumSamples();

    if (channels <= 0 || numSamples <= 0)
        return;

    if (! inAmount.isSmoothing())
    {
        compressor.process(main, sidechain, false);
        return;
    }

    // The dry buffer was sized in prepareToPlay. A still-larger block is
    // crossfaded in chunks that fit in it. One-sample stack copies cover a
    // block that arrives before prepare. Neither path allocates.
    const int capacity = channels <= dry.getNumChannels() ? dry.getNumSamples() : 0;
    float* const* mainPtrs = main.getArrayOfWritePointers();
    const int blendChannels = std::min(channels, 2);

    int offset = 0;

    while (offset < numSamples)
    {
        const int count = capacity > 0 ? std::min(capacity, numSamples - offset) : 1;
        float saved[2] {};

        if (capacity > 0)
        {
            for (int channel = 0; channel < blendChannels; ++channel)
                dry.copyFrom(channel, 0, main, channel, offset, count);
        }
        else
        {
            for (int channel = 0; channel < blendChannels; ++channel)
                saved[channel] = mainPtrs[channel][offset];
        }

        juce::AudioBuffer<float> mainChunk(mainPtrs, channels, offset, count);
        const juce::AudioBuffer<float>* key = nullptr;
        juce::AudioBuffer<float> keyChunk;

        if (sidechain != nullptr && sidechain->getNumChannels() > 0
            && sidechain->getNumSamples() >= offset + count)
        {
            keyChunk = juce::AudioBuffer<float>(const_cast<float**>(sidechain->getArrayOfReadPointers()),
                                                sidechain->getNumChannels(), offset, count);
            key = &keyChunk;
        }

        compressor.process(mainChunk, key, false);

        for (int sample = 0; sample < count; ++sample)
        {
            const float in = inAmount.getNextValue();

            for (int channel = 0; channel < blendChannels; ++channel)
            {
                const float wet = mainPtrs[channel][offset + sample];
                const float undried = capacity > 0 ? dry.getSample(channel, sample) : saved[channel];
                mainPtrs[channel][offset + sample] = undried + in * (wet - undried);
            }
        }

        offset += count;
    }
}

juce::AudioProcessorParameter* LindirGBusAudioProcessor::getBypassParameter() const
{
    return state.apvts.getParameter(ParameterIDs::bypass);
}

juce::AudioProcessorEditor* LindirGBusAudioProcessor::createEditor()
{
    return new PluginEditor(*this);
}

void LindirGBusAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void LindirGBusAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    const std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));

    if (xml == nullptr || ! xml->hasTagName(state.apvts.state.getType()))
        return;

    state.replaceState(juce::ValueTree::fromXml(*xml));

    // The audio thread may be running; it applies the loaded settings itself.
    snapPending.store(true);
}

} // namespace lindirg
