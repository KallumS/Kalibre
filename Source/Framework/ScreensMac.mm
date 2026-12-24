/*
    kf::ui's screens on the Mac - see Screens.h. Each NSScreen, in the order the
    Mac lists them (the main one first): turned over so the main screen's top left
    is 0, 0 and y runs down; its visible frame (below the menu bar, beside the
    Dock) the usable area; its backing scale the pixels a point; its notch's insets.
*/

#include "Screens.h"
#include "Motion.h"

#import <AppKit/AppKit.h>

#include <cmath>

namespace kf::ui
{
namespace
{
int whole (CGFloat v) { return (int) std::nearbyint (v); }

// From the Mac's way up (y from the bottom) to Kalibre's (y from the main screen's top).
draw::Rect turnedOver (NSRect r, CGFloat mainBottom)
{
    return { (float) r.origin.x, (float) (mainBottom - (r.origin.y + r.size.height)), (float) r.size.width, (float) r.size.height };
}

Screen screenOf (NSScreen* s, CGFloat mainBottom)
{
    Screen d;
    d.userArea = turnedOver ([s visibleFrame], mainBottom);
    d.area = turnedOver ([s frame], mainBottom);
    const CGFloat k = [s backingScaleFactor];
    const auto a = d.area;
    d.pixels = { whole (a.x * k), whole (a.y * k), whole (a.w * k), whole (a.h * k) };
    d.scale = k;
    const NSSize dpi = [[[s deviceDescription] objectForKey: NSDeviceResolution] sizeValue];
    d.dpi = (dpi.width + dpi.height) / 2.0;
    if (@available (macOS 12.0, *))
    {
        const NSEdgeInsets i = [s safeAreaInsets];
        d.safe = { whole (i.top), whole (i.left), whole (i.bottom), whole (i.right) };
    }
    return d;
}
} // namespace

std::vector<Screen> screens()
{
    std::vector<Screen> out;
    @autoreleasepool
    {
        // The main screen is the first listed; its height turns the others over too.
        CGFloat mainBottom = 0;
        for (NSScreen* s in [NSScreen screens])
        {
            const bool main = mainBottom == 0;
            if (main) mainBottom = [s frame].size.height;
            auto d = screenOf (s, mainBottom);
            d.main = main;
            out.push_back (d);
        }
    }
    return out;
}

// Where the pointer is, turned over from the main screen's top.
draw::Point pointerNow()
{
    @autoreleasepool
    {
        const NSPoint p = [NSEvent mouseLocation];
        NSArray<NSScreen*>* all = [NSScreen screens];
        const CGFloat top = all.count > 0 ? [all[0] frame].size.height : 0;
        return { (float) p.x, (float) (top - p.y) };
    }
}

bool buttonsHeldNow() { return [NSEvent pressedMouseButtons] != 0; }

// System Settings > Accessibility > Display > Reduce Motion (Motion.h, 0207).
bool systemReducesMotion()
{
    @autoreleasepool { return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion]; }
}

// Whether Kalibre is the active app.
bool inFront() { return NSApp != nil && [NSApp isActive]; }
} // namespace kf::ui
