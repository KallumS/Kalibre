// The Mac's reading of the screen for a plug-in's picture (decision 0138): the
// window server's copy of Kalibre's own window (every view in it, Metal and
// OpenGL ones too), or AppKit asked to draw the view where that gives nothing.
// CGWindowListCreateImage is looked up when it's needed: Apple has marked it
// for replacement, and a Mac without it falls back to AppKit's drawing.

#include "PluginPictures.h"

#import <AppKit/AppKit.h>
#include <dlfcn.h>

namespace kal::pictures
{
namespace
{
kf::draw::Image fromCG (CGImageRef cg)
{
    if (cg == nullptr) return {};
    const auto w = (int) CGImageGetWidth (cg), h = (int) CGImageGetHeight (cg);
    if (w <= 0 || h <= 0) return {};
    kf::draw::Image out (w, h, true);
    {
        auto& px = out.edit();
        auto space = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
        // Premultiplied 0xAARRGGBB words: blue first in memory.
        auto ctx = CGBitmapContextCreate (px.pixels.data(), (size_t) w, (size_t) h, 8, (size_t) w * 4, space,
                                          (uint32_t) kCGImageAlphaPremultipliedFirst | (uint32_t) kCGBitmapByteOrder32Little);
        if (ctx != nullptr)
        {
            CGContextDrawImage (ctx, CGRectMake (0, 0, w, h), cg);
            CGContextRelease (ctx);
        }
        CGColorSpaceRelease (space);
    }
    return out;
}

using WindowListImage = CGImageRef (*) (CGRect, CGWindowListOption, CGWindowID, CGWindowImageOption);
WindowListImage windowListImage()
{
    static auto fn = (WindowListImage) dlsym (RTLD_DEFAULT, "CGWindowListCreateImage");
    return fn;
}
} // namespace

namespace
{
// What's on the screen where `inView` is in `view` (in its own points).
kf::draw::Image grabIn (NSView* view, NSRect inView)
{
    NSWindow* window = [view window];
    if (view == nil || window == nil) return {};
    kf::draw::Image img;
    if (auto fn = windowListImage())
    {
        // In the screen's coordinates as the window server counts them: from the top left of the main screen.
        const NSRect onScreen = [window convertRectToScreen: [view convertRect: inView toView: nil]];
        const CGFloat mainHeight = [[[NSScreen screens] firstObject] frame].size.height;
        const CGRect r = CGRectMake (onScreen.origin.x, mainHeight - onScreen.origin.y - onScreen.size.height, onScreen.size.width, onScreen.size.height);
        if (auto cg = fn (r, kCGWindowListOptionIncludingWindow, (CGWindowID) [window windowNumber],
                          (CGWindowImageOption) (kCGWindowImageBoundsIgnoreFraming | kCGWindowImageBestResolution)))
        {
            img = fromCG (cg);
            CGImageRelease (cg);
        }
    }
    if (img.isNull() || looksBlank (img))
    {
        if (NSBitmapImageRep* rep = [view bitmapImageRepForCachingDisplayInRect: inView])
        {
            [view cacheDisplayInRect: inView toBitmapImageRep: rep];
            if (auto drawn = fromCG ([rep CGImage]); drawn.isValid()) img = drawn;
        }
    }
    return img;
}
} // namespace

kf::draw::Image grabNativeIn (void* window, kf::draw::IntRect a, int windowWidth)
{
    auto* view = (NSView*) window;
    if (view == nil) return {};
    // Where it is in the view (counting from the top left), in points.
    const double ratio = windowWidth > 0 ? [view bounds].size.width / (double) windowWidth : 1.0;
    return grabIn (view, NSMakeRect (a.x * ratio, a.y * ratio, a.w * ratio, a.h * ratio));
}

kf::draw::Image grabNative (juce::Component& c)
{
    auto* peer = c.getPeer();
    if (peer == nullptr || ! c.isShowing()) return {};
    auto& top = peer->getComponent();
    const auto r = top.getLocalArea (&c, c.getLocalBounds());
    return grabNativeIn (peer->getNativeHandle(), { r.getX(), r.getY(), r.getWidth(), r.getHeight() }, top.getWidth());
}

kf::draw::Image grabNativeView (void* handle)
{
    auto* view = (NSView*) handle;
    if (view == nil || [view isHiddenOrHasHiddenAncestor]) return {};
    return grabIn (view, [view bounds]);
}

} // namespace kal::pictures
