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
    compressor.setSettings(settingsFromState(), true);
    compressor.prepare(sampleRate, samplesPerBlock);
    inputMeter.reset();
    outputMeter.reset();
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

    inputMeter.process(main);

    // Bypass leaves the buffer as it came in. With no latency there is
    // nothing to line up.
    if (state.isBypassed())
    {
        compressor.reset();
        outputMeter.process(main);
        return;
    }

    juce::AudioBuffer<float> sidechain;

    if (state.getSidechainSource() == SidechainSource::external && isSidechainConnected())
        sidechain = getBusBuffer(buffer, true, 1);

    compressor.setSettings(settingsFromState());
    compressor.process(main, sidechain.getNumChannels() > 0 ? &sidechain : nullptr);
    outputMeter.process(main);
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
    compressor.setSettings(settingsFromState(), true);
}

} // namespace lindirg
