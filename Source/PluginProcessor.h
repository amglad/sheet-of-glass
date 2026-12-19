#pragma once

#include <JuceHeader.h>

// Pass-through processor: audio leaves exactly as it arrived.
class SheetOfGlassAudioProcessor : public juce::AudioProcessor
{
public:
    SheetOfGlassAudioProcessor();
    ~SheetOfGlassAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // The only state is the editor's size.
    void getStateInformation (juce::MemoryBlock& data) override
    {
        juce::ValueTree state ("sheetOfGlass");
        state.setProperty ("width", editorWidth.load(), nullptr);
        state.setProperty ("height", editorHeight.load(), nullptr);
        juce::MemoryOutputStream out (data, false);
        state.writeToStream (out);
    }

    void setStateInformation (const void* data, int size) override
    {
        // Tolerant of empty or older state: keep the defaults then.
        const auto state = juce::ValueTree::readFromData (data, (size_t) juce::jmax (0, size));

        if (state.hasType ("sheetOfGlass"))
        {
            editorWidth  = (int) state.getProperty ("width", editorWidth.load());
            editorHeight = (int) state.getProperty ("height", editorHeight.load());
            sizeRestored = true; // an open editor picks this up and resizes
        }
    }

    std::atomic<int> editorWidth { 640 }, editorHeight { 420 };
    std::atomic<bool> sizeRestored { false };

private:
    template <typename SampleType>
    void passThrough (juce::AudioBuffer<SampleType>&);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SheetOfGlassAudioProcessor)
};
