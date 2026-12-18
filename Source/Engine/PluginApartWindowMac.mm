// A plug-in's window apart, the Mac's own part (0192, layer 3; PluginApartWindow.h).
#include "PluginApartWindow.h"

#import <AppKit/AppKit.h>

namespace kal::apartwindow
{
int64_t ownerOf (void* native)
{
    auto* view = (NSView*) native;
    return view != nil && [view window] != nil ? (int64_t) [[view window] windowNumber] : 0;
}

bool onShownSpace (void* native)
{
    auto* view = (NSView*) native;
    return view != nil && [view window] != nil && [[view window] isOnActiveSpace];
}

// JUCE counts from the top left of the main screen; AppKit from its bottom left.
void placePanel (void* window, juce::Rectangle<int> r, int64_t above, bool visible, bool reorder)
{
    auto* p = (NSWindow*) window;
    if (! visible) { [p orderOut: nil]; return; }
    const CGFloat mainHeight = [[[NSScreen screens] firstObject] frame].size.height;
    const NSRect frame = NSMakeRect (r.getX(), mainHeight - r.getBottom(), r.getWidth(), r.getHeight());
    if (! NSEqualRects ([p frame], frame)) [p setFrame: frame display: YES];
    // Just over Kalibre's window, so its other windows (and other apps') still cover it as they cover Kalibre's.
    if (reorder || ! [p isVisible]) [p orderWindow: NSWindowAbove relativeTo: (NSInteger) above];
}

} // namespace kal::apartwindow
