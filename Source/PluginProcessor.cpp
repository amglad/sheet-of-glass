#include "PluginProcessor.h"
#include "PluginEditor.h"

SheetOfGlassAudioProcessor::SheetOfGlassAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

void SheetOfGlassAudioProcessor::prepareToPlay (double, int) {}

bool SheetOfGlassAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    // Input must match output so every channel passes straight through.
    return layouts.getMainInputChannelSet() == out;
}

template <typename SampleType>
void SheetOfGlassAudioProcessor::passThrough (juce::AudioBuffer<SampleType>& buffer)
{
    // The host hands us the input in the same buffer it reads the output from,
    // so passing audio through means leaving it alone. Only clear output
    // channels that have no matching input.
    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
}

void SheetOfGlassAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    passThrough (buffer);
}

void SheetOfGlassAudioProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&)
{
    passThrough (buffer);
}

juce::AudioProcessorEditor* SheetOfGlassAudioProcessor::createEditor()
{
    return new SheetOfGlassAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SheetOfGlassAudioProcessor();
}

