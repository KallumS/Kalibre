// A plug-in's window apart, the Mac's own part (0192, layer 3; PluginApartWindow.h).
#include "PluginApartWindow.h"

#import <AppKit/AppKit.h>

// The helper's window: frameless, and a panel that doesn't make the helper the
// active app when clicked, so Kalibre's menus stay at the top of the screen and
// Kalibre stays in front; it still takes the plug-in's typing.
@interface KalibreApartPanel : NSPanel
@end

@implementation KalibreApartPanel
- (BOOL) canBecomeKeyWindow { return YES; }
- (BOOL) canBecomeMainWindow { return NO; }
@end

namespace kal::apartwindow
{
int64_t ownerOf (juce::ComponentPeer& peer)
{
    auto* view = (NSView*) peer.getNativeHandle();
    return view != nil && [view window] != nil ? (int64_t) [[view window] windowNumber] : 0;
}

bool onShownSpace (juce::ComponentPeer& peer)
{
    auto* view = (NSView*) peer.getNativeHandle();
    return view != nil && [view window] != nil && [[view window] isOnActiveSpace];
}

void* makePanel()
{
    auto* p = [[KalibreApartPanel alloc] initWithContentRect: NSMakeRect (0, 0, 16, 16)
                                                   styleMask: NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                                                     backing: NSBackingStoreBuffered
                                                       defer: NO];
    [p setReleasedWhenClosed: NO];
    [p setHidesOnDeactivate: NO];
    [p setHasShadow: NO];
    [p setOpaque: NO];
    [p setBackgroundColor: [NSColor clearColor]];
    [p setFloatingPanel: NO];
    [p setBecomesKeyOnlyIfNeeded: NO];
    [p setLevel: NSNormalWindowLevel];
    // Wherever Kalibre's window is (another Space, full screen); Kalibre says when it isn't shown.
    [p setCollectionBehavior: NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary
                              | NSWindowCollectionBehaviorIgnoresCycle];
    return p;
}

void* panelView (void* panel) { return [(KalibreApartPanel*) panel contentView]; }

// JUCE counts from the top left of the main screen; AppKit from its bottom left.
void placePanel (void* panel, juce::Rectangle<int> r, int64_t above, bool visible, bool reorder)
{
    auto* p = (KalibreApartPanel*) panel;
    if (! visible) { [p orderOut: nil]; return; }
    const CGFloat mainHeight = [[[NSScreen screens] firstObject] frame].size.height;
    const NSRect frame = NSMakeRect (r.getX(), mainHeight - r.getBottom(), r.getWidth(), r.getHeight());
    if (! NSEqualRects ([p frame], frame)) [p setFrame: frame display: YES];
    // Just over Kalibre's window, so its other windows (and other apps') still cover it as they cover Kalibre's.
    if (reorder || ! [p isVisible]) [p orderWindow: NSWindowAbove relativeTo: (NSInteger) above];
}

void closePanel (void* panel)
{
    auto* p = (KalibreApartPanel*) panel;
    [p orderOut: nil];
    [p close];
    [p release];
}
} // namespace kal::apartwindow
