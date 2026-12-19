#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include "GlassBackdrop.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

// This file is compiled without ARC (the Projucer default), so retains and
// releases are manual.
//
// Frost
// -----
// An NSVisualEffectView blending behind the window. Its CABackdropLayer is
// filled by the window server with what's on screen behind the window, at a
// fixed 1/8 resolution (other scales come back blank: tested on macOS 27).
// Apple then adds a radius-30 blur, a 1.9x saturation boost and white tint
// layers. We keep the backdrop and its scale, set the blur to 0 and the
// saturation to 1, and hide the tints. What's left is the lightest frost
// the system can give us. The layer names and keys aren't public API; if
// they change, the view simply looks like stock vibrancy. AppKit rebuilds
// these layers on appearance and focus changes, so the tweak is re-applied
// from a timer.
//
// Clear
// -----
// Makes the host's NSWindow non-opaque with a clear background, and clears
// the layer backgrounds between us and its content view. This only works
// when the plug-in's view lives in the host's real window (Ableton). Logic
// runs plug-ins out of process and gives us a stand-in window, so there we
// fall back to Frost. Everything we change is put back when we switch away
// or close, and windows shared by several instances are reference-counted.

namespace
{
    //==========================================================================
    bool isBackdropLayer (CALayer* layer)
    {
        return [NSStringFromClass ([layer class]) rangeOfString: @"BackdropLayer"].location != NSNotFound;
    }

    template <typename Fn>
    void forEachLayer (CALayer* layer, Fn&& fn)
    {
        if (layer == nil)
            return;

        fn (layer);

        for (CALayer* child in [[[layer sublayers] copy] autorelease])
            forEachLayer (child, fn);
    }

    bool setIfDifferent (id object, NSString* key, id value)
    {
        @try
        {
            id current = [object valueForKey: key];

            if (current == value || [current isEqual: value])
                return false;

            [object setValue: value forKey: key];
            return true;
        }
        @catch (NSException*) { return false; }
    }

    // Blur 0, saturation 1, tints hidden. The backdrop's scale and filter
    // list are left alone: changing either makes the capture go blank.
    void lightenFrost (NSView* effectView)
    {
        forEachLayer ([effectView layer], [] (CALayer* layer)
        {
            if (isBackdropLayer (layer))
            {
                bool changed = false;

                for (id filter in [layer filters])
                {
                    NSString* name = nil;
                    @try { name = [filter valueForKey: @"name"]; } @catch (NSException*) {}

                    if ([name isEqualToString: @"gaussianBlur"])
                        changed |= setIfDifferent (filter, @"inputRadius", @0);
                    else if ([name isEqualToString: @"colorSaturate"])
                        changed |= setIfDifferent (filter, @"inputAmount", @1);
                }

                if (changed)
                    [layer setFilters: [[[layer filters] copy] autorelease]];

                return;
            }

            // The tint layers are the backdrop's siblings under the material layer.
            if ([[[layer superlayer] name] hasPrefix: @"kCUI"] && ! [layer isHidden])
                [layer setHidden: YES];
        });
    }

    // Only hides the white tint layers, keeping Apple's soft blur: used for
    // the band of blur just inside the glass's edge.
    void hideTints (NSView* effectView)
    {
        forEachLayer ([effectView layer], [] (CALayer* layer)
        {
            if (! isBackdropLayer (layer) && [[[layer superlayer] name] hasPrefix: @"kCUI"] && ! [layer isHidden])
                [layer setHidden: YES];
        });
    }

    // The window's own corner radius. Not public API, so ask defensively and
    // fall back to the usual values.
    CGFloat windowCornerRadius (NSWindow* window)
    {
        for (NSString* key in @[ @"_cornerRadius", @"cornerRadius" ])
        {
            @try
            {
                id value = [window valueForKey: key];

                if ([value respondsToSelector: @selector (doubleValue)] && [value doubleValue] > 0)
                    return [value doubleValue];
            }
            @catch (NSException*) {}
        }

        if (@available (macOS 26.0, *))
            return 16.0;

        return 10.0;
    }

    // A stretchable mask for the edge blur: opaque at the sides and bottom,
    // fading to nothing towards the middle, following the bottom corners,
    // open at the top where it fades in under the title bar.
    NSImage* makeEdgeMask (CGFloat radius)
    {
        const CGFloat band = GlassBackdrop::edgeBlurWidth;
        const CGFloat fadeIn = GlassBackdrop::edgeBlurFadeIn;
        const CGFloat side = std::max (radius, band) + 2;
        const CGFloat top = fadeIn + 1;
        const CGFloat w = side * 2 + 2, h = top + side + 2;
        const int scale = 2;
        const int pw = (int) (w * scale), ph = (int) (h * scale);

        auto* rep = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes: nullptr pixelsWide: pw pixelsHigh: ph
                                                          bitsPerSample: 8 samplesPerPixel: 4 hasAlpha: YES isPlanar: NO
                                                         colorSpaceName: NSDeviceRGBColorSpace bytesPerRow: pw * 4 bitsPerPixel: 32] autorelease];
        auto* pixels = [rep bitmapData];

        for (int py = 0; py < ph; ++py)
        {
            for (int px = 0; px < pw; ++px)
            {
                // Point centre in points, y measured down from the top.
                const CGFloat x = (px + 0.5) / scale, y = (py + 0.5) / scale;
                const CGFloat fromBottom = h - y;
                CGFloat dist = std::min ({ x, w - x, fromBottom });

                // In a bottom corner, measure from the rounded edge instead.
                const CGFloat cx = x < radius ? radius : (x > w - radius ? w - radius : x);
                if (fromBottom < radius && cx != x)
                    dist = radius - std::hypot (x - cx, fromBottom - radius);

                CGFloat alpha = 0;

                if (dist >= 0 && dist < band)
                    alpha = GlassBackdrop::edgeBlurAlpha * std::pow (1.0 - dist / band, 1.6);

                alpha *= std::min ((CGFloat) 1, y / fadeIn);

                auto* p = pixels + (py * pw + px) * 4;
                p[0] = p[1] = p[2] = 0;
                p[3] = (unsigned char) std::lround (std::clamp (alpha, (CGFloat) 0, (CGFloat) 1) * 255);
            }
        }

        auto* image = [[[NSImage alloc] initWithSize: NSMakeSize (w, h)] autorelease];
        [rep setSize: NSMakeSize (w, h)];
        [image addRepresentation: rep];
        [image setCapInsets: NSEdgeInsetsMake (top, side, side, side)];
        [image setResizingMode: NSImageResizingModeStretch];
        return image;
    }

    //==========================================================================
    // The host window is made clear by the first instance that asks and
    // restored by the last one that lets go.
    struct ClearedWindowState
    {
        int users = 0;
        BOOL wasOpaque = YES;
        BOOL hadShadow = YES;
        NSColor* originalBackground = nil;                   // retained
        std::vector<std::pair<CALayer*, CGColorRef>> layers; // both retained
    };

    std::map<NSWindow*, ClearedWindowState>& clearedWindows()
    {
        static std::map<NSWindow*, ClearedWindowState> windows;
        return windows;
    }

    void acquireClearWindow (NSWindow* window, NSView* firstAncestor)
    {
        auto& state = clearedWindows()[window];

        if (state.users++ > 0)
            return;

        [window retain];
        state.wasOpaque = [window isOpaque];
        state.hadShadow = [window hasShadow];
        state.originalBackground = [[window backgroundColor] retain];

        [window setOpaque: NO];
        [window setBackgroundColor: [NSColor clearColor]];

        // macOS shapes a transparent window's shadow from its pixels, so our
        // faint highlights would get grey shadow outlines inside the glass.
        [window setHasShadow: NO];

        for (NSView* view = firstAncestor; view != nil; view = [view superview])
        {
            if (CALayer* layer = [view layer])
            {
                CGColorRef colour = [layer backgroundColor];

                if (colour != nullptr)
                    CGColorRetain (colour);

                state.layers.emplace_back ([layer retain], colour);
                [layer setBackgroundColor: nullptr];
            }

            if (view == [window contentView])
                break;
        }
    }

    void releaseClearWindow (NSWindow* window)
    {
        auto& windows = clearedWindows();
        auto it = windows.find (window);

        if (it == windows.end())
            return;

        auto& state = it->second;

        if (--state.users > 0)
            return;

        for (auto& [layer, colour] : state.layers)
        {
            [layer setBackgroundColor: colour];

            if (colour != nullptr)
                CGColorRelease (colour);

            [layer release];
        }

        [window setBackgroundColor: state.originalBackground];
        [state.originalBackground release];
        [window setOpaque: state.wasOpaque];
        [window setHasShadow: state.hadShadow];
        [window release];

        windows.erase (it);
    }

    // True when our view is in the host's real, on-screen window. In Logic
    // the window is a stand-in for one that lives in another process.
    bool isInRealHostWindow (NSWindow* window)
    {
        if ([NSStringFromClass ([window class]) rangeOfString: @"ServiceViewController"].location != NSNotFound)
            return false;

        const auto number = (CGWindowID) [window windowNumber];
        auto* list = (NSArray*) CGWindowListCopyWindowInfo (kCGWindowListOptionIncludingWindow, number);
        const bool onScreen = [list count] > 0;
        [list release];
        return onScreen;
    }

    //==========================================================================
   #if JUCE_DEBUG
    void logAttach (const juce::String& what, NSView* view)
    {
        juce::String out;
        out << "==== " << juce::Time::getCurrentTime().toString (true, true, true, true) << "  " << what << "\n"
            << "host: " << juce::String ([[[NSProcessInfo processInfo] processName] UTF8String])
            << "  window: " << juce::String ([NSStringFromClass ([[view window] class]) UTF8String])
            << " opaque=" << (int) [[view window] isOpaque] << "\n";

        for (NSView* v = view; v != nil; v = [v superview])
            out << "  " << juce::String ([NSStringFromClass ([v class]) UTF8String])
                << " layer=" << juce::String ([NSStringFromClass ([[v layer] class]) UTF8String]) << "\n";

        juce::File::getSpecialLocation (juce::File::userHomeDirectory)
            .getChildFile ("Library/Logs/sheet of glass.log")
            .appendText (out + "\n");
    }
   #else
    void logAttach (const juce::String&, NSView*) {}
   #endif
}

//==============================================================================
struct GlassBackdrop::Impl
{
    ~Impl() { detach(); }

    void detach()
    {
        if (effectView != nil)
        {
            [effectView removeFromSuperview];
            [effectView release];
            effectView = nil;
        }

        if (clearedWindow != nil)
        {
            releaseClearWindow (clearedWindow);
            clearedWindow = nil;
        }

        if (peerView != nil)
        {
            [peerView release];
            peerView = nil;
        }
    }

    bool needsReattach (NSView* view, NSWindow* window, Mode wanted) const
    {
        return view != peerView
            || wanted != applied
            || (effectView != nil && [effectView superview] != [view superview])
            || (clearedWindow != nil && clearedWindow != window);
    }

    void attach (NSView* view, NSWindow* window, Mode wanted)
    {
        peerView = [view retain];
        applied = wanted;

        radius = windowCornerRadius (window);

        if (wanted == Mode::clear)
        {
            acquireClearWindow (window, [view superview]);
            clearedWindow = window;
            logAttach ("clear", view);

            if (! GlassBackdrop::edgeBlurEnabled)
                return;
        }

        auto* effect = [[NSVisualEffectView alloc] initWithFrame: [view frame]];
        [effect setBlendingMode: NSVisualEffectBlendingModeBehindWindow];
        [effect setMaterial: NSVisualEffectMaterialHUDWindow];
        [effect setState: NSVisualEffectStateActive];
        [effect setAutoresizingMask: NSViewNotSizable];
        effectView = effect;

        if (wanted == Mode::clear)
            [effect setMaskImage: makeEdgeMask (radius)];
        else
            logAttach ("frost", view);

        [[view superview] addSubview: effectView positioned: NSWindowBelow relativeTo: view];
    }

    void sync()
    {
        if (effectView == nil || peerView == nil)
            return;

        if (! NSEqualRects ([effectView frame], [peerView frame]))
            [effectView setFrame: [peerView frame]];

        // Hosts sometimes add or reorder views; keep the effect directly below us.
        auto* siblings = [[peerView superview] subviews];

        if ([siblings indexOfObjectIdenticalTo: effectView] > [siblings indexOfObjectIdenticalTo: peerView])
            [[peerView superview] addSubview: effectView positioned: NSWindowBelow relativeTo: peerView];

        if (applied == Mode::clear)
            hideTints (effectView);
        else
            lightenFrost (effectView);
    }

    NSView* peerView = nil;        // retained, the JUCE view we sit behind
    NSView* effectView = nil;      // retained
    NSWindow* clearedWindow = nil; // kept alive by the registry
    Mode applied = Mode::frost;
    CGFloat radius = 12.0;
};

//==============================================================================
GlassBackdrop::GlassBackdrop (juce::Component& componentToSitBehind)
    : impl (std::make_unique<Impl>()),
      owner (componentToSitBehind)
{
}

GlassBackdrop::~GlassBackdrop()
{
    stopTimer();
    impl.reset(); // removes our view and restores the host window
}

void GlassBackdrop::update()
{
    // The peer and its place in the host's view tree can appear late or
    // change, and AppKit rebuilds the frost's layers, so keep checking.
    if (! isTimerRunning())
        startTimer (250);

    auto* peer = owner.isShowing() ? owner.getPeer() : nullptr;
    auto* view = peer != nullptr ? (NSView*) peer->getNativeHandle() : nil;
    auto* window = view != nil ? [view window] : nil;

    // No host view yet, or the standalone app, where we own the whole window.
    if (view == nil || [view superview] == nil || window == nil || view == [window contentView])
    {
        impl->detach();
        setClear (false, cornerRadius);
        return;
    }

    const auto wanted = isInRealHostWindow (window) ? Mode::clear : Mode::frost;

    if (impl->needsReattach (view, window, wanted))
    {
        impl->detach();
        impl->attach (view, window, wanted);
    }

    impl->sync();
    setClear (wanted == Mode::clear, (float) impl->radius);
}

void GlassBackdrop::setClear (bool isNowClear, float radius)
{
    if (isNowClear == clear && radius == cornerRadius)
        return;

    clear = isNowClear;
    cornerRadius = radius;

    if (onStateChanged != nullptr)
        onStateChanged();
}
