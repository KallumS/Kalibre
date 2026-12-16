// kf::ui::NativeChild on the Mac: an NSView of its own, a subview of the
// window's (0199 layer 4). Counted from the top left, as Kalibre's views and
// JUCE's are.
#include "NativeChild.h"

#import <AppKit/AppKit.h>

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

namespace kf::ui
{
struct NativeChild::Native
{
    KFNativeChildView* view = nil;
    float scale = 0;
    bool placedBefore = false;
    bool toldInWindow = false;   // onFirstPlaced told
    bool placing = false;        // within hostIn: told at its end, once it has its place
    void tellIfInWindow (NativeChild& c)
    {
        if (toldInWindow || placing || ! placedBefore || [view window] == nil) return;
        toldInWindow = true;
        if (c.onFirstPlaced) c.onFirstPlaced();
    }
};

// onFirstPlaced once it's first in a window: put in a view that isn't in one
// yet (the rack's plug-ins, in their holder before it's in Kalibre's window),
// it's told when that view goes in one, not before, when a plug-in attached
// to it couldn't be (UAT 16 December: the rack's plug-ins left black).
NativeChild::NativeChild() : native (std::make_unique<Native>())
{
    native->view = [[KFNativeChildView alloc] initWithFrame: NSMakeRect (0, 0, 400, 300)];
    [native->view setAutoresizesSubviews: YES];
    native->view->inWindowNow = [this] { native->tellIfInWindow (*this); };
}

NativeChild::~NativeChild()
{
    native->view->inWindowNow = nullptr;
    if (auto* p = parent()) p->remove (*this);   // its window told while it's still whole
    [native->view removeFromSuperview];
    native->view = nil;
}

void* NativeChild::handle() const { return (__bridge void*) native->view; }
bool NativeChild::inWindow() const { return [native->view window] != nil; }

void NativeChild::hostIn (void* parent, draw::Rect r, bool showing)
{
    KFNativeChildView* v = native->view;
    NSView* p = (__bridge NSView*) parent;
    if (p == nil)
    {
        [v setHidden: YES];
        [v removeFromSuperview];
        return;
    }
    native->placing = true;
    if ([v superview] != p)
    {
        native->placedBefore = true;
        [v removeFromSuperview];
        [p addSubview: v];
    }
    NSRect f = NSMakeRect (r.x, r.y, r.w, r.h);
    if (! [p isFlipped]) f.origin.y = [p bounds].size.height - r.y - r.h;
    if (! NSEqualRects ([v frame], f)) [v setFrame: f];
    [v setHidden: ! showing];
    native->placing = false;
    native->tellIfInWindow (*this);   // else once what it's in goes in a window (viewDidMoveToWindow)
}

void NativeChild::setPixelsPerPoint (float s) { native->scale = s; }
float NativeChild::pixelsPerPoint() const { return 1; }

} // namespace kf::ui
