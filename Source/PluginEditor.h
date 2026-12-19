#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "GlassBackdrop.h"

// The whole editor is a pane of glass: the host window behind it is made
// see-through, and we draw only the glass's edges and highlights.
class SheetOfGlassAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit SheetOfGlassAudioProcessorEditor (SheetOfGlassAudioProcessor&);
    ~SheetOfGlassAudioProcessorEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override { backdrop.update(); }

private:
    void timerCallback() override;

    bool constructed = false;

    struct GlassLookAndFeel : juce::LookAndFeel_V4
    {
        void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
    };

    GlassLookAndFeel lookAndFeel;
    SheetOfGlassAudioProcessor& processor;
    GlassBackdrop backdrop { *this };

    // Inner glows along the sides and bottom: a wide soft one, a tight bright
    // one at the rim, and a faint shade lifting from the bottom edge.
    melatonin::InnerShadow edgeGlow {
        { juce::Colours::white.withAlpha (0.14f), 7,  { 0, 0 }, 0 },
        { juce::Colours::white.withAlpha (0.22f), 4,  { 0, 0 }, 0 },
        { juce::Colours::black.withAlpha (0.06f), 10, { 0, -3 }, 0 },
    };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SheetOfGlassAudioProcessorEditor)
};
