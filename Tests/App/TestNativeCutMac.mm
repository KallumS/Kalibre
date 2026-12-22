// A plug-in's own view on the Mac in a view of Kalibre's own that's shrunk and
// cut (0199 layer 7, piece 6, step 5b): kf::ui::NativeChild told by its window
// what of it shows and how much it's shrunk, as the rack's PluginClip did with
// a clipping, scaling view of its own (0058). A stand-in for the plug-in's view
// (a red NSView that would stretch with what holds it) is drawn shrunk and cut
// at the edge of what holds it, clicked where it shows, never stretched.

#include "Check.h"
#include "Messages.h"
#include "NativeChild.h"
#include "WindowMac.h"

#import <AppKit/AppKit.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>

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

// XO 1.8 (UAT 22 December) draws its window with OpenGL, sized by its window's view, which
// is shrunk in the rack, into a surface as big as the view unshrunk: a tiny picture in the
// corner of a black box. Two stand-ins: one that draws so, one that draws as big as its surface.
@interface KFTestGLView : NSOpenGLView
@end
@implementation KFTestGLView
@end

TEST ("UAT 22 December: a plug-in drawn with OpenGL at its shrunk size (XO, tiny in the corner of a black box) has its surface made that size, so it fills its place, and followed as that changes; one drawn at its full size is left alone")
{
    const NSOpenGLPixelFormatAttribute wanted[] { NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0 };
    NSOpenGLPixelFormat* format = [[NSOpenGLPixelFormat alloc] initWithAttributes: wanted];
    if (format == nil) { std::printf ("  no OpenGL here\n"); return; }
    Plain root, panel;
    kf::ui::NativeChild child;
    root.add (panel);
    panel.add (child);
    panel.setBounds ({ 0, 0, 300, 200 });
    child.setBounds ({ 0, 0, 300, 200 });
    kf::ui::MacWindow::Options o;
    o.title = "OpenGL";
    o.frame = { 200, 200, 400, 300 };
    kf::ui::MacWindow mac (root, o);

    NSView* plugin = [[NSView alloc] initWithFrame: NSMakeRect (0, 0, 300, 200)];
    KFTestGLView* gl = [[KFTestGLView alloc] initWithFrame: NSMakeRect (0, 0, 300, 200) pixelFormat: format];
    [gl setWantsBestResolutionOpenGLSurface: YES];
    [plugin addSubview: gl];
    [(__bridge NSView*) child.handle() addSubview: plugin];
    CGLContextObj ctx = [[gl openGLContext] CGLContextObj];

    struct Size { int w = 0, h = 0; };
    auto backing = [] (NSView* v) { const NSSize z = [v convertSizeToBacking: NSMakeSize (300, 200)]; return Size { (int) std::lround (std::abs (z.width)), (int) std::lround (std::abs (z.height)) }; };
    auto draws = [&] (Size z)
    {
        CGLLockContext (ctx);
        CGLContextObj was = CGLGetCurrentContext();
        CGLSetCurrentContext (ctx);
        glViewport (0, 0, z.w, z.h);
        glClearColor (0, 0, 1, 1);
        glClear (GL_COLOR_BUFFER_BIT);
        CGLSetCurrentContext (was);
        CGLUnlockContext (ctx);
    };
    // Its surface's own size, or none said (as big as its view).
    auto surface = [&] { GLint on = 0, z[2] {}; CGLIsEnabled (ctx, kCGLCESurfaceBackingSize, &on); CGLGetParameter (ctx, kCGLCPSurfaceBackingSize, z); return on ? Size { z[0], z[1] } : Size {}; };
    // Drawn again and again, as a plug-in's own thread does, at its shrunk size or its full one.
    bool byShrunk = false;
    auto until = [&] (bool own)
    {
        for (int i = 0; i < 200; ++i)
        {
            const auto z = backing (byShrunk ? plugin : gl);
            draws (z);
            kf::messages::runDispatchLoopUntil (15);
            const auto s = surface();
            if (own ? s.w == 0 : (std::abs (s.w - z.w) <= 1 && std::abs (s.h - z.h) <= 1)) return true;
        }
        return false;
    };

    const auto full = backing (gl);
    draws (full);
    kf::messages::runDispatchLoopUntil (200);
    CHECK_EQ (surface().w, 0);   // not shrunk: left alone
    byShrunk = true;
    for (float scale : { 0.5f, 0.75f, 0.4f })
    {
        panel.setTransform (kf::draw::Transform::scaled (scale));
        const auto shrunk = backing (plugin);
        CHECK (shrunk.w < full.w);
        // Known to be one, its surface follows at once, before it draws again (it does only then).
        if (scale != 0.5f) CHECK ((std::abs (surface().w - shrunk.w) <= 1 && std::abs (surface().h - shrunk.h) <= 1));
        const bool made = until (false);   // as XO
        if (! made) std::printf ("  at %.2f: drawn %dx%d, surface %dx%d, its view %dx%d\n", scale, shrunk.w, shrunk.h, surface().w, surface().h, full.w, full.h);
        CHECK (made);
    }
    // One drawn as big as its view (most): its surface left as it is.
    byShrunk = false;
    CHECK (until (true));
    // Shrunk no more.
    byShrunk = true;
    panel.setTransform (kf::draw::Transform::scaled (0.5f));
    CHECK (until (false));
    panel.setTransform ({});
    CHECK (until (true));
    [plugin removeFromSuperview];
}

// ShaperBox 3 and MidiShaper (every plug-in opened, the same day) draw as XO does, but once, and
// again only when how much they're shrunk changes: their surface was made the right size after
// that one drawing, and the tiny picture stayed until the rack was next made taller.
TEST ("UAT 22 December: a plug-in drawn with OpenGL that draws again only when it's shrunk differently is drawn again once its surface is made its size (ShaperBox 3, tiny in the corner)")
{
    const NSOpenGLPixelFormatAttribute wanted[] { NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0 };
    NSOpenGLPixelFormat* format = [[NSOpenGLPixelFormat alloc] initWithAttributes: wanted];
    if (format == nil) { std::printf ("  no OpenGL here\n"); return; }
    Plain root, panel;
    kf::ui::NativeChild child;
    root.add (panel);
    panel.add (child);
    panel.setBounds ({ 0, 0, 300, 200 });
    child.setBounds ({ 0, 0, 300, 200 });
    panel.setTransform (kf::draw::Transform::scaled (0.5f));
    kf::ui::MacWindow::Options o;
    o.title = "OpenGL once";
    o.frame = { 200, 200, 400, 300 };
    kf::ui::MacWindow mac (root, o);
    NSView* plugin = [[NSView alloc] initWithFrame: NSMakeRect (0, 0, 300, 200)];
    KFTestGLView* gl = [[KFTestGLView alloc] initWithFrame: NSMakeRect (0, 0, 300, 200) pixelFormat: format];
    [gl setWantsBestResolutionOpenGLSurface: YES];
    [plugin addSubview: gl];
    [(__bridge NSView*) child.handle() addSubview: plugin];
    CGLContextObj ctx = [[gl openGLContext] CGLContextObj];

    int drawnW = 0, onSurface = 0, times = 0;
    const auto look = [&]
    {
        const NSSize z = [plugin convertSizeToBacking: NSMakeSize (300, 200)];
        const int w = (int) std::lround (std::abs (z.width)), h = (int) std::lround (std::abs (z.height));
        if (w == drawnW) return;
        CGLLockContext (ctx);
        CGLContextObj was = CGLGetCurrentContext();
        CGLSetCurrentContext (ctx);
        glViewport (0, 0, w, h);
        glClear (GL_COLOR_BUFFER_BIT);
        GLint on = 0, is[2] {};
        CGLIsEnabled (ctx, kCGLCESurfaceBackingSize, &on);
        CGLGetParameter (ctx, kCGLCPSurfaceBackingSize, is);
        CGLSetCurrentContext (was);
        CGLUnlockContext (ctx);
        drawnW = w;
        onSurface = on ? is[0] : 0;
        ++times;
    };
    kf::messages::runDispatchLoopUntil (60);   // the Mac puts its surface in place first
    [[gl openGLContext] update];
    for (int i = 0; i < 80; ++i) { look(); kf::messages::runDispatchLoopUntil (15); }
    const int shrunk = (int) std::lround ([plugin convertSizeToBacking: NSMakeSize (300, 200)].width);
    std::printf ("  drawn %d times, last %d wide on a surface %d wide; its view shows %d\n", times, drawnW, onSurface, shrunk);
    CHECK (std::abs (drawnW - shrunk) <= 1);
    CHECK (std::abs (onSurface - shrunk) <= 1);   // the last drawing was on a surface its size
    CHECK (times <= 4);                            // and it's left in peace after
    const NSRect at = [plugin convertRect: [plugin bounds] toView: (__bridge NSView*) mac.nsView()];
    CHECK_EQ (text (at), text (NSMakeRect (0, 0, 150, 100)));   // where it was
    [plugin removeFromSuperview];
}
