// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PluginProcessor.h"
#include "UI/PluginEditor.h"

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
    // and the ramps where they are; see BusCompressor::prepare.
    const bool first = ! compressor.isPrepared();
    compressor.setSettings(settingsFromState(), first);
    compressor.prepare(sampleRate, samplesPerBlock);

    const bool bypassed = state.isBypassed();
    inAmount.reset(sampleRate, bypassFadeSeconds);
    inAmount.setCurrentAndTargetValue(bypassed ? 0.0f : 1.0f);
    wasBypassed = bypassed;
    dry.setSize(2, std::max(1, samplesPerBlock), false, false, true);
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

    // Fully bypassed and settled: the buffer leaves exactly as it came in.
    // The detectors restart from rest when the compressor comes back in.
    if (! inAmount.isSmoothing() && inAmount.getTargetValue() <= 0.0f)
    {
        compressor.reset();
        return;
    }

    juce::AudioBuffer<float> sidechain;

    if (state.getSidechainSource() == SidechainSource::external && isSidechainConnected())
        sidechain = getBusBuffer(buffer, true, 1);

    const auto* key = sidechain.getNumChannels() > 0 ? &sidechain : nullptr;

    if (! inAmount.isSmoothing())
    {
        compressor.process(main, key);
        return;
    }

    // Switching IN or bypass: crossfade the compressed and dry signals over
    // 10 ms so the switch does not click.
    const int channels = main.getNumChannels();

    if (dry.getNumChannels() < channels || dry.getNumSamples() < numSamples)
        dry.setSize(std::max(channels, dry.getNumChannels()), numSamples, false, false, true);

    for (int channel = 0; channel < channels; ++channel)
        dry.copyFrom(channel, 0, main, channel, 0, numSamples);

    compressor.process(main, key);

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const float in = inAmount.getNextValue();

        for (int channel = 0; channel < channels; ++channel)
        {
            const float wet = main.getSample(channel, sample);
            main.setSample(channel, sample, dry.getSample(channel, sample) + in * (wet - dry.getSample(channel, sample)));
        }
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
