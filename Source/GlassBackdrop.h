#pragma once

#include <JuceHeader.h>

// Makes the host's plug-in window see-through behind a JUCE component, so the
// component can draw glass over whatever is behind it.
//
// The JUCE side stays pure C++; all Cocoa work lives in GlassBackdrop.mm.
// Everything here runs on the message thread.
class GlassBackdrop : private juce::Timer
{
public:
    // A thin band of real (system) blur just inside the glass's sides and
    // bottom, fading to nothing towards the middle. Set to false to turn off.
    static constexpr bool  edgeBlurEnabled = true;
    static constexpr float edgeBlurWidth   = 14.0f; // points in from the edge
    static constexpr float edgeBlurAlpha   = 0.95f; // strength at the very edge
    static constexpr float edgeBlurFadeIn  = 8.0f;  // fade-in under the title bar
    static constexpr float edgeBlurSaturation = 0.6f; // mutes colours smeared into the edge

    explicit GlassBackdrop (juce::Component& componentToSitBehind);
    ~GlassBackdrop() override;

    // True once the host window has been made fully see-through. Hosts that
    // run plug-ins out of process (Logic) can't do that, and get a light
    // frost instead.
    bool isClear() const noexcept { return clear; }

    // The host window's corner radius, so our bottom corners can match it.
    float getCornerRadius() const noexcept { return cornerRadius; }

    // Called when isClear() or the corner radius changes.
    std::function<void()> onStateChanged;

    // Re-attach and re-sync with the native view. Safe to call often.
    void update();

private:
    void timerCallback() override { update(); }
    enum class Mode { frost, clear };
    void setClear (bool, float radius);

    struct Impl;
    std::unique_ptr<Impl> impl;

    juce::Component& owner;
    bool clear = false;
    float cornerRadius = 12.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlassBackdrop)
};
