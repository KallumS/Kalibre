// kf::ui::NativeChild on the Mac: an NSView of its own, a subview of the
// window's (0199 layer 4). Counted from the top left, as Kalibre's views and
// JUCE's are.
#include "NativeChild.h"

#import <AppKit/AppKit.h>

@interface KFNativeChildView : NSView
@end
@implementation KFNativeChildView
- (BOOL) isFlipped { return YES; }
@end

namespace kf::ui
{
struct NativeChild::Native
{
    KFNativeChildView* view = nil;
    float scale = 0;
    bool placedBefore = false;
};

NativeChild::NativeChild() : native (std::make_unique<Native>())
{
    native->view = [[KFNativeChildView alloc] initWithFrame: NSMakeRect (0, 0, 400, 300)];
    [native->view setAutoresizesSubviews: YES];
}

NativeChild::~NativeChild()
{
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
    const bool first = ! native->placedBefore;
    if ([v superview] != p)
    {
        [v removeFromSuperview];
        [p addSubview: v];
        native->placedBefore = true;
    }
    NSRect f = NSMakeRect (r.x, r.y, r.w, r.h);
    if (! [p isFlipped]) f.origin.y = [p bounds].size.height - r.y - r.h;
    if (! NSEqualRects ([v frame], f)) [v setFrame: f];
    [v setHidden: ! showing];
    if (first && native->placedBefore && onFirstPlaced) onFirstPlaced();
}

void NativeChild::setPixelsPerPoint (float s) { native->scale = s; }
float NativeChild::pixelsPerPoint() const { return 1; }

} // namespace kf::ui
