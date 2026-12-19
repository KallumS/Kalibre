// Linux's reading of the screen for a plug-in's picture (decision 0138): X11's
// own, from the window itself (its plug-in's embedded windows inside it), or
// from the screen where the window gave nothing (a window drawn by OpenGL).

#include "Maths.h"
#include "PluginPictures.h"
#include "SwipeWatch.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>

namespace kal::pictures
{
using namespace juce;

namespace
{
int shiftOf (unsigned long mask)
{
    int s = 0;
    while (mask != 0 && (mask & 1) == 0) { mask >>= 1; ++s; }
    return s;
}

kf::draw::Image fromX (XImage* xi)
{
    if (xi == nullptr) return {};
    kf::draw::Image out (xi->width, xi->height, false);
    const int rs = shiftOf (xi->red_mask), gs = shiftOf (xi->green_mask), bs = shiftOf (xi->blue_mask);
    const auto rm = xi->red_mask >> rs, gm = xi->green_mask >> gs, bm = xi->blue_mask >> bs;
    if (rm == 0 || gm == 0 || bm == 0) { XDestroyImage (xi); return {}; }
    auto& px = out.edit();
    for (int y = 0; y < xi->height; ++y)
        for (int x = 0; x < xi->width; ++x)
        {
            const auto p = XGetPixel (xi, x, y);
            px.pixels[(size_t) y * (size_t) xi->width + (size_t) x] = 0xff000000u | ((uint32_t) (((p >> rs) & rm) * 255 / rm) << 16)
                                                                      | ((uint32_t) (((p >> gs) & gm) * 255 / gm) << 8) | (uint32_t) (((p >> bs) & bm) * 255 / bm);
        }
    XDestroyImage (xi);
    return out;
}
} // namespace

namespace
{
// What's on the screen where `area` is (in points of a window `pointsWide` wide) in X window `window`;
// all of it when `pointsWide` is 0.
kf::draw::Image grabIn (::Window window, Rectangle<int> area, int pointsWide)
{
    Display* d = XOpenDisplay (nullptr);
    if (d == nullptr || window == 0) { if (d) XCloseDisplay (d); return {}; }
    keepXErrorsQuiet();   // a window gone or off the screen: no picture, no exit

    kf::draw::Image result;
    XWindowAttributes a {};
    if (XGetWindowAttributes (d, window, &a) && a.map_state == IsViewable)
    {
        // Where it is in the window, in the window's own pixels.
        const double ratio = pointsWide > 0 ? (double) a.width / (double) pointsWide : 1.0;
        if (pointsWide <= 0) area = { 0, 0, a.width, a.height };   // all of it, in its own pixels
        const auto px = Rectangle<int> (kf::roundToInt (area.getX() * ratio), kf::roundToInt (area.getY() * ratio),
                                        kf::roundToInt (area.getWidth() * ratio), kf::roundToInt (area.getHeight() * ratio))
                            .getIntersection ({ 0, 0, a.width, a.height });
        if (! px.isEmpty())
        {
            result = fromX (XGetImage (d, window, px.getX(), px.getY(), (unsigned) px.getWidth(), (unsigned) px.getHeight(), AllPlanes, ZPixmap));
            if (result.isNull() || looksBlank (result))
            {
                // From the screen instead: the window is in front of everything.
                int rx = 0, ry = 0;
                ::Window child = 0;
                const auto root = DefaultRootWindow (d);
                XWindowAttributes ra {};
                if (XTranslateCoordinates (d, window, root, px.getX(), px.getY(), &rx, &ry, &child) && XGetWindowAttributes (d, root, &ra))
                {
                    const auto onScreen = Rectangle<int> (rx, ry, px.getWidth(), px.getHeight()).getIntersection ({ 0, 0, ra.width, ra.height });
                    if (! onScreen.isEmpty())
                        if (auto fromScreen = fromX (XGetImage (d, root, onScreen.getX(), onScreen.getY(), (unsigned) onScreen.getWidth(),
                                                                (unsigned) onScreen.getHeight(), AllPlanes, ZPixmap)); fromScreen.isValid())
                            result = fromScreen;
                }
            }
        }
    }
    XSync (d, False);
    XCloseDisplay (d);
    return result;
}

} // namespace

kf::draw::Image grabNativeIn (void* window, kf::draw::IntRect area, int windowWidth)
{
    return grabIn ((::Window) (pointer_sized_uint) window, { area.x, area.y, area.w, area.h }, windowWidth);
}

kf::draw::Image grabNative (Component& c)
{
    auto* peer = c.getPeer();
    if (peer == nullptr || ! c.isShowing()) return {};
    auto& top = peer->getComponent();
    return grabIn ((::Window) (pointer_sized_uint) peer->getNativeHandle(), top.getLocalArea (&c, c.getLocalBounds()), top.getWidth());
}

// All of it, in its own pixels.
kf::draw::Image grabNativeView (void* handle) { return grabIn ((::Window) (pointer_sized_uint) handle, {}, 0); }

} // namespace kal::pictures
