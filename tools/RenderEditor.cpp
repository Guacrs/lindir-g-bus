// Copyright (c) 2026 Guacrs
// SPDX-License-Identifier: GPL-3.0-or-later

// Headless editor render for CI: drives a synthetic drum-bus-like signal
// through the processor so the needle sits on a real reading, then writes the
// editor to a PNG.

#include "PluginProcessor.h"
#include "UI/PluginEditor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <iostream>

namespace
{
int fail(const char* message)
{
    std::cerr << "LindirGBusScreenshot: " << message << '\n';
    return 1;
}

void setParameter(lindirg::LindirGBusAudioProcessor& processor, const char* id, float value)
{
    if (auto* parameter = processor.getState().apvts.getParameter(id))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}
} // namespace

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI initialiser;

    if (argc < 2)
        return fail("usage: LindirGBusScreenshot output.png");

    lindirg::LindirGBusAudioProcessor processor;
    setParameter(processor, lindirg::ParameterIDs::threshold, -24.0f);
    setParameter(processor, lindirg::ParameterIDs::ratio, 1.0f);  // 4:1
    setParameter(processor, lindirg::ParameterIDs::attack, 5.0f); // 30 ms
    setParameter(processor, lindirg::ParameterIDs::makeup, 3.0f);
    setParameter(processor, lindirg::ParameterIDs::sidechainFilter, 2.0f); // 90 Hz

    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(juce::AudioChannelSet::stereo());
    layout.inputBuses.add(juce::AudioChannelSet::disabled());
    layout.outputBuses.add(juce::AudioChannelSet::stereo());

    if (! processor.setBusesLayout(layout))
        return fail("could not set the stereo layout");

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;
    processor.setRateAndBufferSizeDetails(sampleRate, blockSize);
    processor.prepareToPlay(sampleRate, blockSize);

    std::unique_ptr<juce::AudioProcessorEditor> base(processor.createEditor());
    auto* editor = dynamic_cast<lindirg::PluginEditor*>(base.get());

    if (editor == nullptr)
        return fail("the editor is not a Lindir G Bus editor");

    // A kick-like thump every half second over a sustained chord.
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block(2, blockSize);
    long long position = 0;
    constexpr double twoPi = 6.283185307179586;

    for (int index = 0; index < 90; ++index)
    {
        for (int sample = 0; sample < blockSize; ++sample, ++position)
        {
            const double time = static_cast<double>(position) / sampleRate;
            const double beat = std::fmod(time, 0.5);
            const double kick = 0.5 * std::exp(-beat * 18.0) * std::sin(twoPi * (55.0 + 90.0 * std::exp(-beat * 30.0)) * beat);
            const double chord = 0.09 * (std::sin(twoPi * 220.0 * time) + std::sin(twoPi * 277.2 * time) + std::sin(twoPi * 329.6 * time));
            block.setSample(0, sample, static_cast<float>(kick + chord));
            block.setSample(1, sample, static_cast<float>(kick + 0.85 * chord));
        }

        processor.processBlock(block, midi);
        editor->refreshMeters(index == 0);
        editor->getNeedle().update(processor.getGainReductionDb(), static_cast<float>(blockSize / sampleRate));
    }

    const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f);
    juce::File output = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
    output.deleteFile();
    juce::FileOutputStream stream(output);

    if (! stream.openedOk())
        return fail("could not open the output file");

    juce::PNGImageFormat png;

    if (! png.writeImageToStream(image, stream))
        return fail("could not write the PNG");

    std::cout << "Wrote " << output.getFullPathName() << " (" << image.getWidth() << "x" << image.getHeight()
              << "), needle " << editor->getNeedle().needleDb() << " dB\n";
    return 0;
}
