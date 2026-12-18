// kf::ui::NativeChild on the Mac: an NSView of its own (its handle, what a
// plug-in's view goes in), inside a clipping view that's a subview of the
// window's (0199 layer 4). Counted from the top left, as Kalibre's views and
// JUCE's are. The clipping view is the part that shows; its bounds are scaled
// (0199 layer 7, piece 6, as the rack's PluginClip did, 0058): AppKit draws
// what's in it smaller, the same both ways, and hands it the mouse in its own
// points, and the handle inside keeps the view's own size, so a plug-in's view
// is never resized by being shrunk.
#include "NativeChild.h"

#import <AppKit/AppKit.h>

#include <cmath>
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
        const auto v = partTold ? part : at;
        NSRect f = NSMakeRect (v.x, v.y, v.w, v.h);
        if (! [p isFlipped]) f.origin.y = [p bounds].size.height - v.y - v.h;
        if (! NSEqualRects ([clip frame], f)) [clip setFrame: f];
        // Its bounds in the view's own points: the part that shows, from the view's top left.
        const NSRect b = NSMakeRect ((v.x - at.x) / s, (v.y - at.y) / s, v.w / s, v.h / s);
        if (! NSEqualRects ([clip bounds], b)) [clip setBounds: b];
        // The handle at the view's own size (not the shrunk one, nor a fraction off it).
        const NSRect h = s == 1.0f ? NSMakeRect (0, 0, at.w, at.h) : NSMakeRect (0, 0, ownSize.x, ownSize.y);
        if (! NSEqualRects ([view frame], h)) [view setFrame: h];
        [clip setHidden: ! showing || v.w <= 0 || v.h <= 0];
        [clip setNeedsDisplay: YES];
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

void NativeChild::hostIn (void* parent, draw::Rect r, bool showing)
{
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

void NativeChild::setPixelsPerPoint (float s) { native->scale = s; }
float NativeChild::pixelsPerPoint() const { return 1; }

} // namespace kf::ui
