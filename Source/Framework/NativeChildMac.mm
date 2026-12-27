// kf::ui::NativeChild on the Mac: an NSView of its own (its handle, what a
// plug-in's view goes in), inside a clipping view that's a subview of the
// window's (0199 layer 4). Counted from the top left, as Kalibre's views and
// JUCE's are. The clipping view is the part that shows; its bounds are scaled
// (0199 layer 7, piece 6, as the rack's PluginClip did, 0058): AppKit draws
// what's in it smaller, the same both ways, and hands it the mouse in its own
// points, and the handle inside keeps the view's own size, so a plug-in's view
// is never resized by being shrunk.
//
// A plug-in drawn with OpenGL has a surface as big as its view in the screen's
// pixels, the shrinking left out of it, while some (JUCE's older OpenGL views: XO)
// draw at the size their window's view has shrunk: a tiny picture in the corner of
// a black box. So while it's shrunk, what each OpenGL view draws is looked at, and
// where it's that size its surface is made it too: the Mac then shows it filling
// the view, each pixel one of the screen's (UAT 22 December). From then on its
// surface changes with how much it's shrunk, at once: the plug-in draws again only
// then, so later would be too late.
#define GL_SILENCE_DEPRECATION
#include "NativeChild.h"

#import <AppKit/AppKit.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>

#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>

@interface KFNativeChildView : NSView
{
@public
    std::function<void()> inWindowNow;   // told each time it's put in a window
}
@end
@implementation KFNativeChildView
- (BOOL) isFlipped { return YES; }
- (void) viewDidMoveToWindow
{
    [super viewDidMoveToWindow];
    if ([self window] != nil && inWindowNow) inWindowNow();
}
@end

// What cuts it: since macOS 14 a view doesn't cut what's inside it unless it
// says so, and a plug-in's layer-backed view needs the layer cut too.
@interface KFNativeChildClip : NSView
@end
@implementation KFNativeChildClip
- (BOOL) isFlipped { return YES; }
- (BOOL) clipsToBounds { return YES; }
- (BOOL) isOpaque { return NO; }
@end

namespace
{
struct Pixels
{
    int w = 0, h = 0;
    bool about (Pixels o) const { return std::abs (w - o.w) <= 2 && std::abs (h - o.h) <= 2; }
};
Pixels pixelsOf (NSView* inUnitsOf, NSSize size)
{
    const NSSize z = [inUnitsOf convertSizeToBacking: size];
    return { (int) std::lround (std::abs (z.width)), (int) std::lround (std::abs (z.height)) };
}

// Each OpenGL view in `v`: its surface the size it's drawn at where that's its shrunk
// size, its own otherwise. Whether there are any; `made` when one's was made its shrunk size.
bool fitSurfaces (NSView* v, bool& made)
{
    bool any = false;
    if ([v isKindOfClass: [NSOpenGLView class]] && [v superview] != nil)
    {
        any = true;
        CGLContextObj ctx = [[(NSOpenGLView*) v openGLContext] CGLContextObj];
        if (ctx != nullptr)
        {
            // Locked as it's drawn (on a thread of the plug-in's own, often).
            CGLLockContext (ctx);
            GLint on = 0, now[2] {}, drawn[4] {};
            CGLIsEnabled (ctx, kCGLCESurfaceBackingSize, &on);
            CGLGetParameter (ctx, kCGLCPSurfaceBackingSize, now);
            CGLContextObj was = CGLGetCurrentContext();
            CGLSetCurrentContext (ctx);
            glGetIntegerv (GL_VIEWPORT, drawn);
            CGLSetCurrentContext (was);
            const Pixels is { drawn[2], drawn[3] };
            const auto whole = pixelsOf (v, [v bounds].size), shrunk = pixelsOf ([v superview], [v frame].size);
            const bool atShrunk = drawn[0] == 0 && drawn[1] == 0 && ! shrunk.about (whole) && is.about (shrunk);
            bool changed = false;
            if (atShrunk && (! on || ! is.about ({ now[0], now[1] })))
            {
                const GLint size[2] { is.w, is.h };
                CGLSetParameter (ctx, kCGLCPSurfaceBackingSize, size);
                CGLEnable (ctx, kCGLCESurfaceBackingSize);
                changed = made = true;
            }
            else if (on && ! atShrunk && (is.about (whole) || shrunk.about (whole)))
            {
                CGLDisable (ctx, kCGLCESurfaceBackingSize);
                changed = true;
            }
            CGLUnlockContext (ctx);
            if (changed)
            {
                [[(NSOpenGLView*) v openGLContext] update];
                [v setNeedsDisplay: YES];
            }
        }
    }
    for (NSView* k in [[v subviews] copy]) any = fitSurfaces (k, made) || any;
    return any;
}

// The surfaces already made a shrunk size made the one it's shrunk to now, before the
// plug-in sees it and draws again.
void followShrinking (NSView* v)
{
    if ([v isKindOfClass: [NSOpenGLView class]] && [v superview] != nil)
        if (CGLContextObj ctx = [[(NSOpenGLView*) v openGLContext] CGLContextObj]; ctx != nullptr)
        {
            GLint on = 0;
            CGLIsEnabled (ctx, kCGLCESurfaceBackingSize, &on);
            const auto shrunk = pixelsOf ([v superview], [v frame].size);
            if (on && shrunk.w > 0 && shrunk.h > 0)
            {
                CGLLockContext (ctx);
                const GLint size[2] { shrunk.w, shrunk.h };
                CGLSetParameter (ctx, kCGLCPSurfaceBackingSize, size);
                CGLUnlockContext (ctx);
                [[(NSOpenGLView*) v openGLContext] update];
            }
        }
    for (NSView* k in [[v subviews] copy]) followShrinking (k);
}
} // namespace

namespace kf::ui
{
struct NativeChild::Native
{
    KFNativeChildClip* clip = nil;
    KFNativeChildView* view = nil;
    float scale = 0;
    bool placedBefore = false;
    bool toldInWindow = false;   // onFirstPlaced told
    bool placing = false;        // within hostIn: told at its end, once it has its place
    // As the window last told it: where it is, the part that shows (none told: all of
    // it), how much it's shrunk, its own size.
    draw::Rect at, part;
    bool partTold = false;
    float shrunk = 1.0f;
    bool showing = false;
    bool behind = false;         // stayBehind: left where it is, until it's placed again

    // Its OpenGL views looked at: often just after it's placed (a plug-in makes and
    // draws them in its own time), then once a second while it has any.
    NSTimer* watching = nil;
    int looks = 0;
    void watchSurfaces()
    {
        looks = 0;
        if (watching != nil && [watching timeInterval] < 0.5) return;
        lookEvery (0.1);
    }
    void lookEvery (double seconds)
    {
        stopWatching();
        watching = [NSTimer timerWithTimeInterval: seconds repeats: YES block: ^(NSTimer*) { look(); }];
        [watching setTolerance: seconds * 0.3];
        [[NSRunLoop mainRunLoop] addTimer: watching forMode: NSRunLoopCommonModes];
    }
    // Some draw again only when they're shrunk differently (ShaperBox 3), so the first drawing
    // stays, small, on the surface made since: shrunk a hair more for a tenth of a second.
    NSTimer* nudged = nil;
    NSRect ownBounds = NSZeroRect;   // the clipping view's, as laid out
    void nudge()
    {
        NSRect b = ownBounds;
        b.size.width *= 1.02;
        b.size.height *= 1.02;
        [clip setBounds: b];
        followShrinking (view);
        nudged = [NSTimer timerWithTimeInterval: 0.1 repeats: NO block: ^(NSTimer*) { endNudge(); }];
        [[NSRunLoop mainRunLoop] addTimer: nudged forMode: NSRunLoopCommonModes];
    }
    void endNudge()
    {
        if (nudged == nil) return;
        [nudged invalidate];
        nudged = nil;
        [clip setBounds: ownBounds];
        followShrinking (view);
    }
    void stopWatching() { [watching invalidate]; watching = nil; }
    void look()
    {
        if (! showing || [view window] == nil) return;
        if (nudged != nil) return;
        bool made = false;
        const bool any = fitSurfaces (view, made);
        if (made) nudge();
        if (++looks < 50) return;
        if (! any || shrunk == 1.0f) stopWatching();
        else if ([watching timeInterval] < 0.5) lookEvery (1.0);
    }

    void tellIfInWindow (NativeChild& c)
    {
        if (toldInWindow || placing || ! placedBefore || [view window] == nil) return;
        toldInWindow = true;
        if (c.onFirstPlaced) c.onFirstPlaced();
    }

    void layOut (draw::Point ownSize)
    {
        NSView* p = [clip superview];
        if (p == nil) return;
        const float s = shrunk > 0.0f ? shrunk : 1.0f;
        const bool another = s != laidOut;
        if (another) laidOut = s;
        const auto v = partTold ? part : at;
        NSRect f = NSMakeRect (v.x, v.y, v.w, v.h);
        if (! [p isFlipped]) f.origin.y = [p bounds].size.height - v.y - v.h;
        if (! NSEqualRects ([clip frame], f)) [clip setFrame: f];
        // Its bounds in the view's own points: the part that shows, from the view's top left.
        const NSRect b = NSMakeRect ((v.x - at.x) / s, (v.y - at.y) / s, v.w / s, v.h / s);
        ownBounds = b;
        endNudge();
        if (! NSEqualRects ([clip bounds], b)) [clip setBounds: b];
        // The handle at the view's own size (not the shrunk one, nor a fraction off it).
        const NSRect h = s == 1.0f ? NSMakeRect (0, 0, at.w, at.h) : NSMakeRect (0, 0, ownSize.x, ownSize.y);
        if (! NSEqualRects ([view frame], h)) [view setFrame: h];
        [clip setHidden: ! showing || v.w <= 0 || v.h <= 0];
        [clip setNeedsDisplay: YES];
        if (another) followShrinking (view);
        if (another || (s != 1.0f && watching == nil && showing && ! wasShowing)) watchSurfaces();
        wasShowing = showing;
        keepRoom();
    }
    float laidOut = 1.0f;
    bool wasShowing = false;

    // The screen's room below its top, now and at the last places it was put.
    std::array<double, 16> rooms {};
    size_t nextRoom = 0;
    double roomBelow() const
    {
        NSWindow* w = [view window];
        NSScreen* s = [w screen] != nil ? [w screen] : [NSScreen mainScreen];
        if (w == nil || s == nil) return 0;
        const NSRect at = [w convertRectToScreen: [view convertRect: [view bounds] toView: nil]];
        return NSMaxY (at) - NSMinY ([s visibleFrame]);
    }
    void keepRoom()
    {
        const double r = roomBelow();
        if (r == rooms[(nextRoom + rooms.size() - 1) % rooms.size()]) return;
        rooms[nextRoom] = r;
        nextRoom = (nextRoom + 1) % rooms.size();
    }
};

// onFirstPlaced once it's first in a window: put in a view that isn't in one
// yet (the rack's plug-ins, in their holder before it's in Kalibre's window),
// it's told when that view goes in one, not before, when a plug-in attached
// to it couldn't be (UAT 16 December: the rack's plug-ins left black).
NativeChild::NativeChild() : native (std::make_unique<Native>())
{
    native->clip = [[KFNativeChildClip alloc] initWithFrame: NSMakeRect (0, 0, 400, 300)];
    [native->clip setWantsLayer: YES];
    native->clip.layer.masksToBounds = YES;
    [native->clip setAutoresizesSubviews: NO];   // shrunk, it keeps what's in it at its size
    native->view = [[KFNativeChildView alloc] initWithFrame: NSMakeRect (0, 0, 400, 300)];
    [native->view setAutoresizesSubviews: YES];
    native->view->inWindowNow = [this] { native->tellIfInWindow (*this); };
    [native->clip addSubview: native->view];
}

NativeChild::~NativeChild()
{
    native->stopWatching();
    [native->nudged invalidate];
    native->nudged = nil;
    native->view->inWindowNow = nullptr;
    if (auto* p = parent()) p->remove (*this);   // its window told while it's still whole
    [native->view removeFromSuperview];
    [native->clip removeFromSuperview];
    native->view = nil;
    native->clip = nil;
}

void* NativeChild::handle() const { return (__bridge void*) native->view; }
bool NativeChild::inWindow() const { return [native->view window] != nil; }

void NativeChild::cutTo (draw::Rect shown, float scale)
{
    native->part = shown;
    native->partTold = true;
    native->shrunk = scale;
    if ([native->clip superview] != nil) native->layOut ({ bounds().w, bounds().h });
}

bool NativeChild::hadRoomBelow (int points) const
{
    const auto is = [points] (double room) { return room > 0 && std::abs (room - points) < 2.0; };
    if (is (native->roomBelow())) return true;
    for (double r : native->rooms) if (is (r)) return true;
    return false;
}
float NativeChild::shrunkTo() const { return native->shrunk > 0.0f ? native->shrunk : 1.0f; }

void NativeChild::resized()
{
    const NSRect f = NSMakeRect (0, 0, bounds().w, bounds().h);
    if (! NSEqualRects ([native->view frame], f)) [native->view setFrame: f];
}

void NativeChild::hostIn (void* parent, draw::Rect r, bool showing)
{
    if (native->behind && parent == nullptr) return;
    native->behind = false;
    KFNativeChildClip* c = native->clip;
    NSView* p = (__bridge NSView*) parent;
    if (p == nil)
    {
        [c setHidden: YES];
        [c removeFromSuperview];
        return;
    }
    native->placing = true;
    if ([c superview] != p)
    {
        native->placedBefore = true;
        [c removeFromSuperview];
        [p addSubview: c];
    }
    native->at = r;
    native->showing = showing;
    native->layOut ({ bounds().w, bounds().h });
    native->placing = false;
    native->tellIfInWindow (*this);   // else once what it's in goes in a window (viewDidMoveToWindow)
}

bool NativeChild::stayBehind()
{
    if ([native->view window] == nil) return false;
    native->showing = false;
    [native->clip setHidden: YES];
    cutTo (native->part, 1.0f);
    native->stopWatching();
    native->behind = true;
    if (auto* p = parent()) p->remove (*this);
    return true;
}

void NativeChild::setPixelsPerPoint (float s) { native->scale = s; }
float NativeChild::pixelsPerPoint() const { return 1; }

} // namespace kf::ui
