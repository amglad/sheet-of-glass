#include "PluginEditor.h"

namespace
{
    // The look, in one place. Alphas are 0..1; keep them small.
    constexpr float edgeBand        = 16.0f;  // how far the soft "thick glass" edge reaches in
    constexpr float bodyTint        = 0.015f; // white over the whole pane
    constexpr float innerLine       = 0.10f;  // dark hairline just inside the bright rim
    constexpr float rimTop          = 0.75f;  // bright 1px rim, near the header
    constexpr float rimBottom       = 0.25f;  // bright 1px rim, along the bottom
    constexpr float dispersionCyan  = 0.07f;  // colour fringe just inside the rim
    constexpr float dispersionPink  = 0.05f;
    constexpr float edgeGlowTop     = 0.18f;  // light caught in the edge, near the header (white)
    constexpr float edgeShadeBottom = 0.05f;  // thickness shading in the edge, bottom (black)
    constexpr float sheen           = 0.06f;  // diagonal highlight from the top-left
    constexpr float headerShade     = 0.08f;  // soft shade just under the title bar, as if it sits on the glass
    constexpr float headerShadeSize = 7.0f;
    constexpr float rimFadeIn       = 5.0f;   // the rims fade in over this much under the title bar
    constexpr float cornerGlint     = 0.60f;  // highlight where the bottom corners curve
    constexpr float bevelInset      = 5.0f;   // where the glass's thickness ends: a soft inner bevel
    constexpr float bevelLight      = 0.07f;
    constexpr float bevelWidth      = 2.5f;   // how soft that ridge is

    // The glass's sides and bottom, inset by `inset`, with rounded bottom
    // corners. Open at the top, where it meets the host's title bar.
    juce::Path openEdge (juce::Rectangle<float> r, float inset, float cornerRadius)
    {
        const auto x0 = r.getX() + inset, x1 = r.getRight() - inset;
        const auto y0 = r.getY(), y1 = r.getBottom() - inset;
        const auto rad = juce::jmax (0.0f, cornerRadius - inset);
        const auto k = rad * 0.5523f; // cubic approximation of a quarter circle

        juce::Path p;
        p.startNewSubPath (x0, y0);
        p.lineTo (x0, y1 - rad);
        p.cubicTo (x0, y1 - rad + k, x0 + rad - k, y1, x0 + rad, y1);
        p.lineTo (x1 - rad, y1);
        p.cubicTo (x1 - rad + k, y1, x1, y1 - rad + k, x1, y1 - rad);
        p.lineTo (x1, y0);
        return p;
    }

    juce::Path body (juce::Rectangle<float> r, float cornerRadius)
    {
        auto p = openEdge (r, 0.0f, cornerRadius);
        p.closeSubPath();
        return p;
    }

    void strokeEdge (juce::Graphics& g, juce::Rectangle<float> r, float inset, float cornerRadius,
                     juce::Colour top, juce::Colour bottom, float width = 1.0f)
    {
        // Fade in from nothing just under the title bar, then run top to bottom.
        juce::ColourGradient grad (top.withAlpha (0.0f), r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false);
        grad.addColour (juce::jlimit (0.0, 1.0, (double) (rimFadeIn / r.getHeight())), top);
        g.setGradientFill (grad);
        g.strokePath (openEdge (r, inset, cornerRadius), juce::PathStrokeType (width));
    }
}

void SheetOfGlassAudioProcessorEditor::GlassLookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging)
{
    // Two faint diagonal ticks, like etched marks in the glass.
    const auto alpha = (isMouseOver || isMouseDragging) ? 0.55f : 0.3f;
    g.setColour (juce::Colours::white.withAlpha (alpha));

    for (const float f : { 0.45f, 0.75f })
        g.drawLine ((float) w * f, (float) h - 3.0f, (float) w - 3.0f, (float) h * f, 1.0f);
}

SheetOfGlassAudioProcessorEditor::SheetOfGlassAudioProcessorEditor (SheetOfGlassAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setOpaque (false);
    backdrop.onStateChanged = [this] { repaint(); };
    setLookAndFeel (&lookAndFeel);
    setResizable (true, true);
    setResizeLimits (320, 200, 2400, 1600);
    setSize (juce::jlimit (320, 2400, p.editorWidth.load()), juce::jlimit (200, 1600, p.editorHeight.load()));
}

void SheetOfGlassAudioProcessorEditor::paint (juce::Graphics& g)
{
    namespace Colours = juce::Colours;
    const auto r = getLocalBounds().toFloat();
    const auto radius = backdrop.getCornerRadius();
    const auto bodyPath = body (r, radius);

    g.setColour (Colours::white.withAlpha (bodyTint));
    g.fillPath (bodyPath);

    // The thick edge: light near the header, shade along the bottom, fading
    // softly inward so there's no hard inner line.
    for (float depth = 1.5f; depth < edgeBand; depth += 1.0f)
    {
        const auto falloff = std::pow (1.0f - depth / edgeBand, 2.2f);
        strokeEdge (g, r, depth, radius, Colours::white.withAlpha (edgeGlowTop * falloff),
                                 Colours::black.withAlpha (edgeShadeBottom * falloff));
    }

    {
        // Sheen: a soft diagonal highlight fading out by the middle.
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (bodyPath);

        juce::ColourGradient grad (Colours::white.withAlpha (sheen), r.getX(), r.getY(),
                                   Colours::white.withAlpha (0.0f),
                                   r.getX() + r.getWidth() * 0.45f, r.getY() + r.getHeight() * 0.55f, false);
        grad.addColour (0.35, Colours::white.withAlpha (sheen * 0.35f));
        g.setGradientFill (grad);
        g.fillPath (bodyPath);
    }

    // The glass's thickness: a soft, rounded ridge of light a few pixels in,
    // with no hard lines, like light travelling inside the edge of a slab.
    for (float depth = 2.0f; depth < bevelInset * 2.5f; depth += 0.5f)
    {
        const auto d = (depth - bevelInset) / bevelWidth;
        const auto a = bevelLight * std::exp (-d * d);
        strokeEdge (g, r, depth, radius, Colours::white.withAlpha (a), Colours::white.withAlpha (a * 0.4f), 0.5f);
    }

    // Colour fringe just inside the rim, like light splitting at the edge.
    strokeEdge (g, r, 2.5f, radius, juce::Colour (0xff7fe8ff).withAlpha (dispersionCyan), juce::Colour (0xff7fe8ff).withAlpha (dispersionCyan * 0.5f));
    strokeEdge (g, r, 3.5f, radius, juce::Colour (0xffff9ad8).withAlpha (dispersionPink), juce::Colour (0xffff9ad8).withAlpha (dispersionPink * 0.5f));

    // Bright rim on the very edge, lined up with the title bar's own edge,
    // then a dark hairline just inside so it reads on light backgrounds.
    strokeEdge (g, r, 0.5f, radius, Colours::white.withAlpha (rimTop), Colours::white.withAlpha (rimBottom));
    strokeEdge (g, r, 1.5f, radius, Colours::black.withAlpha (innerLine), Colours::black.withAlpha (innerLine * 0.7f));

    // A soft shade under the title bar, as if it rests on top of the glass.
    g.setGradientFill ({ Colours::black.withAlpha (headerShade), 0.0f, r.getY(),
                         Colours::black.withAlpha (0.0f), 0.0f, r.getY() + headerShadeSize, false });
    g.fillRect (r.withHeight (headerShadeSize));

    // Glints where the bottom corners curve: glass catches light on its bends.
    for (const bool left : { true, false })
    {
        const auto cx = left ? r.getX() + radius : r.getRight() - radius;
        const auto cy = r.getBottom() - radius;
        const auto corner = juce::Rectangle<float> (left ? r.getX() : r.getRight() - radius * 1.6f,
                                                    r.getBottom() - radius * 1.6f,
                                                    radius * 1.6f, radius * 1.6f);

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (corner.getSmallestIntegerContainer());

        // Brightest at the middle of the curve, fading towards the straight edges.
        const auto mid = juce::Point<float> (cx, cy) + juce::Point<float> (left ? -1.0f : 1.0f, 1.0f) * (radius * 0.7071f);
        g.setGradientFill ({ Colours::white.withAlpha (cornerGlint), mid,
                             Colours::white.withAlpha (0.0f), mid + juce::Point<float> (radius, 0.0f), true });
        g.strokePath (openEdge (r, 0.75f, radius), juce::PathStrokeType (1.5f));
    }
}
