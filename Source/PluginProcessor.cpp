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
      state(*this),
      history(state.apvts),
      compare(state.apvts, history)
{
    // Linear-phase half-band filters, so the delayed dry path lines up with
    // the wet one sample for sample. Integer latency keeps that delay whole.
    for (size_t index = 0; index < mainOversampler.size(); ++index)
    {
        const auto stages = index + 1;
        mainOversampler[index] = std::make_unique<juce::dsp::Oversampling<float>>(
            2, stages, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        keyOversampler[index] = std::make_unique<juce::dsp::Oversampling<float>>(
            2, stages, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    }
}

int LindirGBusAudioProcessor::latencyForOversampling(int index) const noexcept
{
    if (index <= 0 || index > static_cast<int>(mainOversampler.size()))
        return 0;

    return juce::roundToInt(mainOversampler[static_cast<size_t>(index - 1)]->getLatencyInSamples());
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
    settings.headroomDb = state.getHeadroomDb();
    settings.outputTrimDb = state.getOutputTrimDb();
    settings.parallelMix = state.isParallelMix();
    settings.stereoMode = static_cast<StereoMode>(state.getStereoModeIndex());

    // Extended swaps in its own ratio, attack, and release, and turns Range on.
    if (state.isExtended())
    {
        settings.ratio = extendedRatioValues[state.getExtendedRatioIndex()];
        settings.attackMs = extendedAttackMs[state.getExtendedAttackIndex()];
        const int release = state.getExtendedReleaseIndex();
        settings.autoRelease = release == extendedReleaseAutoIndex;
        settings.releaseSeconds = settings.autoRelease ? Ballistics::autoFastRelease : extendedReleaseSeconds[release];
        settings.rangeDb = state.getRangeDb();
    }
    return settings;
}

void LindirGBusAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    // A second prepare (a buffer-size change) keeps the detectors, the fade,
    // the make-up ramps, the bypass crossfade, and the oversampling in use.
    const bool first = ! compressor.isPrepared();
    hostRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    hostBlock = std::max(1, samplesPerBlock);

    if (first)
        activeOversampling = state.getOversamplingIndex();

    compressor.setSettings(settingsFromState(), first);
    noise.prepare(hostRate);
    noise.setEnabled(state.isNoiseOn(), first);
    compressor.prepare(hostRate * factorFor(activeOversampling), hostBlock * factorFor(activeOversampling));

    if (first)
    {
        const bool bypassed = state.isBypassed();
        inAmount.reset(hostRate, bypassFadeSeconds);
        inAmount.setCurrentAndTargetValue(bypassed ? 0.0f : 1.0f);
        wasBypassed = bypassed;
        switchGain.reset(hostRate, oversamplingFadeSeconds);
        switchGain.setCurrentAndTargetValue(1.0f);
    }
    else
    {
        // reset() snaps the smoother to its target. Put the in-progress ramp
        // back so a buffer-size change does not finish the bypass early.
        const float current = inAmount.getCurrentValue();
        const float target = inAmount.getTargetValue();
        inAmount.reset(hostRate, bypassFadeSeconds);
        inAmount.setCurrentAndTargetValue(current);
        inAmount.setTargetValue(target);

        const float switchNow = switchGain.getCurrentValue();
        const float switchTarget = switchGain.getTargetValue();
        switchGain.reset(hostRate, oversamplingFadeSeconds);
        switchGain.setCurrentAndTargetValue(switchNow);
        switchGain.setTargetValue(switchTarget);
    }

    // Sized here, on the calling thread. processBlock only reads this storage.
    const int drySamples = std::max(samplesPerBlock, bypassDryCapacity);
    if (dry.getNumChannels() < 2 || dry.getNumSamples() < drySamples)
        dry.setSize(2, drySamples, false, false, true);

    if (oversamplerCapacity < drySamples)
    {
        for (size_t index = 0; index < mainOversampler.size(); ++index)
        {
            mainOversampler[index]->initProcessing(static_cast<size_t>(drySamples));
            keyOversampler[index]->initProcessing(static_cast<size_t>(drySamples));
        }

        oversamplerCapacity = drySamples;
    }
    else if (first)
    {
        for (size_t index = 0; index < mainOversampler.size(); ++index)
        {
            mainOversampler[index]->reset();
            keyOversampler[index]->reset();
        }
    }

    if (first)
    {
        int longest = 0;

        for (int index = 0; index < oversamplingCount; ++index)
            longest = std::max(longest, latencyForOversampling(index));

        dryDelay.prepare(longest);
        dryDelay.setDelay(latencyForOversampling(activeOversampling));
    }

    setLatencySamples(latencyForOversampling(activeOversampling));
}

void LindirGBusAudioProcessor::releaseResources() {}

void LindirGBusAudioProcessor::reset()
{
    compressor.reset();
    noise.reset();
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

    bool playing = false;

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            playing = position->getIsPlaying();

    hostPlaying.store(playing, std::memory_order_relaxed);

    const int numSamples = buffer.getNumSamples();
    auto main = getBusBuffer(buffer, true, 0);
    auto output = getBusBuffer(buffer, false, 0);

    for (int channel = main.getNumChannels(); channel < output.getNumChannels(); ++channel)
        output.clear(channel, 0, numSamples);

    // Settings change only here, on the audio thread. A session just loaded
    // jumps straight to its values; anything else ramps.
    const bool snap = snapPending.exchange(false);
    compressor.setSettings(settingsFromState(), snap);
    noise.setEnabled(state.isNoiseOn(), snap);
    updateOversampling();

    const bool bypassed = state.isBypassed();

    if (bypassed != wasBypassed)
    {
        inAmount.setTargetValue(bypassed ? 0.0f : 1.0f);
        wasBypassed = bypassed;
    }

    // Fully bypassed and settled: the compressor is out, and the buffer
    // leaves exactly as it came in unless the auto-fade is moving. With
    // oversampling on, the input is delayed by the reported latency so the
    // track stays in time. The fade is the console's fader, not part of the
    // compressor, so it keeps running. The detectors restart from rest when
    // the compressor comes back.
    if (! inAmount.isSmoothing() && inAmount.getTargetValue() <= 0.0f)
    {
        compressor.reset();
        dryDelay.process(main.getArrayOfWritePointers(), main.getNumChannels(), numSamples);
    }
    else
    {
        juce::AudioBuffer<float> sidechain;

        if (state.getSidechainSource() == SidechainSource::external && isSidechainConnected())
            sidechain = getBusBuffer(buffer, true, 1);

        crossfadeBypass(main, sidechain.getNumChannels() > 0 ? &sidechain : nullptr);
    }

    compressor.applyFade(main);

    // The short fade around a change of oversampling. Untouched at unity.
    if (switchGain.isSmoothing() || switchGain.getTargetValue() < 1.0f)
    {
        float* const* data = main.getArrayOfWritePointers();

        for (int sample = 0; sample < numSamples; ++sample)
        {
            const float gain = switchGain.getNextValue();

            for (int channel = 0; channel < main.getNumChannels(); ++channel)
                data[channel][sample] *= gain;
        }
    }
}

void LindirGBusAudioProcessor::updateOversampling() noexcept
{
    const int wanted = state.getOversamplingIndex();

    // Faded out: change now, then fade back in.
    if (switchGain.getTargetValue() <= 0.0f && ! switchGain.isSmoothing())
    {
        if (wanted != activeOversampling)
            applyOversampling(wanted);

        switchGain.setTargetValue(1.0f);
        return;
    }

    if (wanted != activeOversampling)
        switchGain.setTargetValue(0.0f);
    else if (switchGain.getTargetValue() < 1.0f)
        switchGain.setTargetValue(1.0f); // changed back before the fade finished
}

void LindirGBusAudioProcessor::applyOversampling(int index) noexcept
{
    activeOversampling = juce::jlimit(0, oversamplingCount - 1, index);

    // The detector charge and the ramps are in dB and carry across the rate
    // change. The filters start clean; the audio is faded out while they do.
    compressor.prepare(hostRate * factorFor(activeOversampling), hostBlock * factorFor(activeOversampling));

    for (size_t stage = 0; stage < mainOversampler.size(); ++stage)
    {
        mainOversampler[stage]->reset();
        keyOversampler[stage]->reset();
    }

    const int latency = latencyForOversampling(activeOversampling);
    dryDelay.setDelay(latency);

    // The AU wrapper passes this on to the host from the message thread.
    if (latency != getLatencySamples())
        setLatencySamples(latency);
}

void LindirGBusAudioProcessor::runWet(juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain) noexcept
{
    runCompressor(main, sidechain);

    // The noise floor joins at the host rate, after the compressor and the
    // oversampling, so its level does not depend on either.
    noise.process(main);
}

void LindirGBusAudioProcessor::runCompressor(juce::AudioBuffer<float>& main,
                                             const juce::AudioBuffer<float>* sidechain) noexcept
{
    if (activeOversampling == 0 || oversamplerCapacity <= 0)
    {
        compressor.process(main, sidechain, false);
        return;
    }

    auto& upMain = *mainOversampler[static_cast<size_t>(activeOversampling - 1)];
    auto& upKey = *keyOversampler[static_cast<size_t>(activeOversampling - 1)];
    const int channels = std::min(main.getNumChannels(), 2);
    const int numSamples = main.getNumSamples();
    juce::dsp::AudioBlock<float> whole(main.getArrayOfWritePointers(), static_cast<size_t>(channels),
                                       static_cast<size_t>(numSamples));

    for (int offset = 0; offset < numSamples; offset += oversamplerCapacity)
    {
        const int count = std::min(oversamplerCapacity, numSamples - offset);
        auto block = whole.getSubBlock(static_cast<size_t>(offset), static_cast<size_t>(count));
        auto high = upMain.processSamplesUp(block);
        float* highPointers[2] {};

        for (int channel = 0; channel < channels; ++channel)
            highPointers[channel] = high.getChannelPointer(static_cast<size_t>(channel));

        juce::AudioBuffer<float> highMain(highPointers, channels, static_cast<int>(high.getNumSamples()));
        juce::AudioBuffer<float> highKeyBuffer;
        const juce::AudioBuffer<float>* highKey = nullptr;

        if (sidechain != nullptr && sidechain->getNumChannels() > 0 && sidechain->getNumSamples() >= offset + count)
        {
            const int keyChannels = std::min(sidechain->getNumChannels(), 2);
            juce::dsp::AudioBlock<const float> keyBlock(sidechain->getArrayOfReadPointers(),
                                                        static_cast<size_t>(keyChannels),
                                                        static_cast<size_t>(offset), static_cast<size_t>(count));
            auto keyHigh = upKey.processSamplesUp(keyBlock);
            float* keyPointers[2] {};

            for (int channel = 0; channel < keyChannels; ++channel)
                keyPointers[channel] = keyHigh.getChannelPointer(static_cast<size_t>(channel));

            highKeyBuffer = juce::AudioBuffer<float>(keyPointers, keyChannels, static_cast<int>(keyHigh.getNumSamples()));
            highKey = &highKeyBuffer;
        }

        compressor.process(highMain, highKey, false);
        upMain.processSamplesDown(block);
    }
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
        // Keep the delayed dry path current for the next bypass.
        dryDelay.push(main.getArrayOfReadPointers(), channels, numSamples);
        runWet(main, sidechain);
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

            dryDelay.process(dry.getArrayOfWritePointers(), blendChannels, count);
        }
        else
        {
            for (int channel = 0; channel < blendChannels; ++channel)
                saved[channel] = mainPtrs[channel][offset];

            float* savedPointers[2] { &saved[0], &saved[1] };
            dryDelay.process(savedPointers, blendChannels, 1);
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

        runWet(mainChunk, key);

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
    history.requestReset();
}

namespace
{
const juce::Identifier presetNameProperty { "presetName" };
}

bool LindirGBusAudioProcessor::loadPreset(const juce::String& name)
{
    const auto snapshot = presets.load(name);

    if (! snapshot.isValid())
        return false;

    history.commitNow();
    StateSnapshot::apply(state.apvts, snapshot);
    history.commitNow();
    state.apvts.state.setProperty(presetNameProperty, name.trim(), nullptr);
    return true;
}

bool LindirGBusAudioProcessor::savePreset(const juce::String& name)
{
    if (! presets.save(name, StateSnapshot::capture(state.apvts)))
        return false;

    state.apvts.state.setProperty(presetNameProperty, name.trim(), nullptr);
    return true;
}

void LindirGBusAudioProcessor::loadDefaultState()
{
    history.commitNow();
    StateSnapshot::apply(state.apvts, juce::ValueTree(StateSnapshot::type));
    history.commitNow();
    state.apvts.state.removeProperty(presetNameProperty, nullptr);
}

juce::String LindirGBusAudioProcessor::getPresetName() const
{
    return state.apvts.state.getProperty(presetNameProperty).toString();
}

void LindirGBusAudioProcessor::setExtended(bool on)
{
    auto& apvts = state.apvts;
    const auto set = [&apvts](const char* id, float plainValue)
    {
        if (auto* parameter = apvts.getParameter(id))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(parameter->convertTo0to1(plainValue));
            parameter->endChangeGesture();
        }
    };

    if (on && ! state.isExtended())
    {
        set(ParameterIDs::extendedRatio, static_cast<float>(extendedRatioForConsole[state.getRatioIndex()]));
        set(ParameterIDs::extendedAttack, static_cast<float>(extendedAttackForConsole[state.getAttackIndex()]));
        set(ParameterIDs::extendedRelease, static_cast<float>(extendedReleaseForConsole[state.getReleaseIndex()]));
    }

    set(ParameterIDs::extended, on ? 1.0f : 0.0f);
}

} // namespace lindirg
