#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "GlassBackdrop.h"

// The whole editor is a pane of glass: the host window behind it is made
// see-through, and we draw only the glass's edges and highlights.
class SheetOfGlassAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit SheetOfGlassAudioProcessorEditor (SheetOfGlassAudioProcessor&);
    ~SheetOfGlassAudioProcessorEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics&) override;
    void resized() override
    {
        processor.editorWidth = getWidth();
        processor.editorHeight = getHeight();
        backdrop.update();
    }
    void parentHierarchyChanged() override { backdrop.update(); }

private:
    struct GlassLookAndFeel : juce::LookAndFeel_V4
    {
        void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
    };

    GlassLookAndFeel lookAndFeel;
    SheetOfGlassAudioProcessor& processor;
    GlassBackdrop backdrop { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SheetOfGlassAudioProcessorEditor)
};
