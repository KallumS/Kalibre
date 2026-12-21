// A plug-in's own view on the Mac in a view of Kalibre's own that's shrunk and
// cut (0199 layer 7, piece 6, step 5b): kf::ui::NativeChild told by its window
// what of it shows and how much it's shrunk, as the rack's PluginClip did with
// a clipping, scaling view of its own (0058). A stand-in for the plug-in's view
// (a red NSView that would stretch with what holds it) is drawn shrunk and cut
// at the edge of what holds it, clicked where it shows, never stretched.

#include "Check.h"
#include "NativeChild.h"
#include "WindowMac.h"

#import <AppKit/AppKit.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <algorithm>

@interface KFTestPluginView : NSView
@end
@implementation KFTestPluginView
- (BOOL) isFlipped { return YES; }
- (void) drawRect: (NSRect) r
{
    [[NSColor colorWithSRGBRed: 1 green: 0 blue: 0 alpha: 1] setFill];
    NSRectFill (r);
}
@end

namespace
{
struct Plain : kf::ui::View
{
    void paint (kf::draw::Canvas& c) override
    {
        c.setColour (kf::draw::Colour (0xff204060));
        c.fillRect (localBounds());
    }
};

std::string text (NSRect r)
{
    char b[96];
    std::snprintf (b, sizeof (b), "%.2f,%.2f %.2fx%.2f", r.origin.x, r.origin.y, r.size.width, r.size.height);
    return b;
}
std::string text (kf::draw::Rect r) { return text (NSMakeRect (r.x, r.y, r.w, r.h)); }

// The red pixels in the window's picture, and the box around them (in points).
struct Red { int count = 0; NSRect box = NSZeroRect; };
Red redIn (NSView* v)
{
    NSBitmapImageRep* rep = [v bitmapImageRepForCachingDisplayInRect: [v bounds]];
    [v cacheDisplayInRect: [v bounds] toBitmapImageRep: rep];
    const int pw = (int) [rep pixelsWide], ph = (int) [rep pixelsHigh];
    const double k = (double) pw / [v bounds].size.width;
    Red out;
    int x0 = pw, y0 = ph, x1 = -1, y1 = -1;
    for (int y = 0; y < ph; ++y)
        for (int x = 0; x < pw; ++x)
        {
            // The bytes as drawn, in the display's own space (sRGB's red is about 0.92, 0.2, 0.14 there).
            NSColor* c = [rep colorAtX: x y: y];
            if ([c redComponent] > 0.8 && [c greenComponent] < 0.4 && [c blueComponent] < 0.4)
            {
                ++out.count;
                x0 = std::min (x0, x); y0 = std::min (y0, y); x1 = std::max (x1, x); y1 = std::max (y1, y);
            }
        }
    if (x1 >= 0) out.box = NSMakeRect (x0 / k, y0 / k, (x1 + 1 - x0) / k, (y1 + 1 - y0) / k);
    out.count = (int) std::lround (out.count / (k * k));
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6): a plug-in's view on the Mac in a view that's shrunk and cut is drawn shrunk, cut at the edge of what holds it, and clicked where it shows, never stretched, as the rack's clip did")
{
    Plain root, clip, panel;
    kf::ui::NativeChild child;
    root.add (clip);
    clip.add (panel);
    panel.add (child);
    clip.setBounds ({ 50, 40, 200, 150 });
    panel.setBounds ({ 0, 0, 300, 200 });
    child.setBounds ({ 0, 0, 300, 200 });
    kf::ui::MacWindow::Options o;
    o.title = "Cut";
    o.frame = { 200, 200, 400, 300 };
    kf::ui::MacWindow mac (root, o);   // never shown
    NSView* top = (__bridge NSView*) mac.nsView();

    // The plug-in's view, at its own size, made to stretch with what holds it.
    KFTestPluginView* plugin = [[KFTestPluginView alloc] initWithFrame: NSMakeRect (0, 0, 300, 200)];
    [plugin setAutoresizingMask: NSViewWidthSizable | NSViewHeightSizable];
    [(__bridge NSView*) child.handle() addSubview: plugin];

    struct Case { const char* what; float scale, x, y; NSRect area, shown; };
    const Case cases[] {
        { "whole, in its place", 1.0f, 0, 0, NSMakeRect (50, 40, 300, 200), NSMakeRect (50, 40, 200, 150) },
        { "halved, moved up and left", 0.5f, -20, -10, NSMakeRect (30, 30, 150, 100), NSMakeRect (50, 40, 130, 90) },
        { "three quarters, inside", 0.75f, 10, 20, NSMakeRect (60, 60, 225, 150), NSMakeRect (60, 60, 190, 130) },
        { "whole again", 1.0f, 0, 0, NSMakeRect (50, 40, 300, 200), NSMakeRect (50, 40, 200, 150) },
    };
    for (auto& c : cases)
    {
        panel.setTransform (kf::draw::Transform::scaled (c.scale).translated (c.x, c.y));
        // Where the window says it is, and what of it shows.
        const auto shown = mac.window().shownOf (child);
        CHECK_EQ (text (shown.area), text (c.area));
        CHECK_EQ (text (shown.part), text (c.shown));
        CHECK (std::abs (shown.scale - c.scale) < 1e-6f);
        // The plug-in's view: never stretched, on the screen where the view is, cut where it's held.
        CHECK_EQ (text ([plugin frame]), text (NSMakeRect (0, 0, 300, 200)));
        const NSRect onTop = [plugin convertRect: [plugin bounds] toView: top];
        CHECK_EQ (text (onTop), text (c.area));
        // What the views that cut it leave (AppKit's visibleRect means little in a window never shown).
        NSRect seen = onTop;
        for (NSView* up = [plugin superview]; up != nil && up != top; up = [up superview])
            if ([up clipsToBounds]) seen = NSIntersectionRect (seen, [up convertRect: [up bounds] toView: top]);
        CHECK_EQ (text (seen), text (c.shown));
        // Drawn: red only where it shows.
        const auto red = redIn (top);
        if (std::abs (red.count - (int) (c.shown.size.width * c.shown.size.height)) > (int) (c.shown.size.width + c.shown.size.height) * 2)
            std::printf ("  %s: %d red points, %s, wanted %s\n", c.what, red.count, text (red.box).c_str(), text (c.shown).c_str());
        CHECK (std::abs (red.count - (int) (c.shown.size.width * c.shown.size.height)) <= (int) (c.shown.size.width + c.shown.size.height) * 2);
        CHECK (NSContainsRect (NSInsetRect (c.shown, -1, -1), red.box));
        // Clicked: where it shows, at its own point; where it's cut, not at all.
        NSView* host = [top superview] != nil ? [top superview] : top;
        const NSPoint inside = NSMakePoint (NSMidX (c.shown), NSMidY (c.shown));
        NSView* hit = [host hitTest: [top convertPoint: inside toView: host]];
        CHECK (hit == plugin);
        const NSPoint local = [plugin convertPoint: inside fromView: top];
        CHECK (std::abs (local.x - (inside.x - c.area.origin.x) / c.scale) < 0.01);
        CHECK (std::abs (local.y - (inside.y - c.area.origin.y) / c.scale) < 0.01);
        if (c.area.origin.x < c.shown.origin.x)
        {
            const NSPoint cut = NSMakePoint (c.area.origin.x + 2, c.area.origin.y + 2);
            CHECK ([host hitTest: [top convertPoint: cut toView: host]] != plugin);
        }
    }
    // Hidden with what holds it.
    clip.setVisible (false);
    CHECK ([plugin isHiddenOrHasHiddenAncestor]);
    clip.setVisible (true);
    CHECK (! [plugin isHiddenOrHasHiddenAncestor]);
    // Scrolled right out: not shown at all.
    panel.setTransform (kf::draw::Transform::scaled (0.5f).translated (-400, 0));
    CHECK ([plugin isHiddenOrHasHiddenAncestor] || NSIsEmptyRect ([plugin visibleRect]));
    [plugin removeFromSuperview];
}
