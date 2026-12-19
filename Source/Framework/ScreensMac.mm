/*
    kf::ui's screens on the Mac - see Screens.h. NSScreen's, as JUCE's
    Displays::findDisplays reads them (juce_Windowing_mac.mm): flipped so the
    main screen's top left is 0, 0, its visible frame the usable area, its
    backing scale the pixels a point, its notch's insets.
*/

#include "Screens.h"

#import <AppKit/AppKit.h>

#include <cmath>

namespace kf::ui
{
namespace
{
draw::Rect flipped (NSRect r, CGFloat mainBottom)
{
    return { (float) r.origin.x, (float) (mainBottom - (r.origin.y + r.size.height)), (float) r.size.width, (float) r.size.height };
}
} // namespace

std::vector<Screen> screens()
{
    std::vector<Screen> out;
    @autoreleasepool
    {
        CGFloat mainBottom = 0;
        for (NSScreen* s in [NSScreen screens])
        {
            Screen d;
            d.main = mainBottom == 0;
            if (d.main) mainBottom = [s frame].size.height;
            d.userArea = flipped ([s visibleFrame], mainBottom);
            d.area = flipped ([s frame], mainBottom);
            const CGFloat k = [s backingScaleFactor];
            const auto f = d.area;
            d.pixels = { (int) std::nearbyint (f.x * k), (int) std::nearbyint (f.y * k), (int) std::nearbyint (f.w * k), (int) std::nearbyint (f.h * k) };
            d.scale = k;
            const NSSize dpi = [[[s deviceDescription] objectForKey: NSDeviceResolution] sizeValue];
            d.dpi = (dpi.width + dpi.height) / 2.0;
            if (@available (macOS 12.0, *))
            {
                const NSEdgeInsets i = [s safeAreaInsets];
                d.safe = { (int) std::nearbyint (i.top), (int) std::nearbyint (i.left), (int) std::nearbyint (i.bottom), (int) std::nearbyint (i.right) };
            }
            out.push_back (d);
        }
    }
    return out;
}

// [NSEvent mouseLocation] from the main screen's top (JUCE's getCurrentRawMousePosition).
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

// JUCE's: whether the app is active ([NSApp isActive]).
bool inFront() { return NSApp != nil && [NSApp isActive]; }
} // namespace kf::ui
