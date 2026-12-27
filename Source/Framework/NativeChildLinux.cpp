// kf::ui::NativeChild on Linux: an X11 window of its own, a child of the
// window's (0199 layer 4), made the first time it's put in one; parked on the
// root, unmapped and left alone by the window manager, when it's taken out.
// Its own connection to the X server (a window's id is the server's, any
// connection can use it). With no X11 here (a core build without its
// headers): no window, a null handle.
#include "NativeChild.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#if KF_HAS_OWN_WINDOW_LINUX
 #include <X11/Xlib.h>
 #include <X11/Xutil.h>
 #include <X11/extensions/shape.h>
#endif

namespace kf::ui
{
#if KF_HAS_OWN_WINDOW_LINUX
namespace
{
Display* display()
{
    static Display* d = XOpenDisplay (nullptr);
    return d;
}
// As Kalibre's own window on Linux counts its points (WindowLinux's scaleOf).
float systemScale (Display* d)
{
    if (const char* g = std::getenv ("GDK_SCALE"); g != nullptr && std::atof (g) > 0) return (float) std::atof (g);
    if (d == nullptr) return 1;
    const int s = DefaultScreen (d);
    const int wmm = DisplayWidthMM (d, s), hmm = DisplayHeightMM (d, s);
    if (wmm <= 0 || hmm <= 0) return 1;
    const double dpi = ((DisplayWidth (d, s) * 25.4) / wmm + (DisplayHeight (d, s) * 25.4) / hmm) / 2.0;
    return (float) std::max (1.0, std::round (dpi / 96.0));
}
int quiet (Display*, XErrorEvent*) { return 0; }   // a parent gone first: no exit
} // namespace

struct NativeChild::Native
{
    ::Window window = 0;
    ::Window parent = 0;
    float scale = 0;
    draw::Rect at, part;   // where it is and the part that shows, as last told
    bool partTold = false;
    bool cutNow = false;   // a shape given

    // Only the part that shows (0199 layer 7, piece 6, as the rack's PluginClip
    // did, 0139): X's SHAPE extension, in the window's own pixels.
    void cut (Display* d, float s)
    {
        if (window == 0) return;
        int event = 0, error = 0;
        if (! XShapeQueryExtension (d, &event, &error)) return;
        const auto whole = ! partTold || (part.x <= at.x && part.y <= at.y && part.right() >= at.right() && part.bottom() >= at.bottom());
        if (whole)
        {
            if (cutNow) XShapeCombineMask (d, window, ShapeBounding, 0, 0, None, ShapeSet);
            cutNow = false;
            return;
        }
        const int x = (int) std::lround (at.x * s), y = (int) std::lround (at.y * s);
        const int l = (int) std::lround (part.x * s) - x, t = (int) std::lround (part.y * s) - y;
        const int r = (int) std::lround (part.right() * s) - x, b = (int) std::lround (part.bottom() * s) - y;
        XRectangle rect { (short) l, (short) t, (unsigned short) std::max (0, r - l), (unsigned short) std::max (0, b - t) };
        XShapeCombineRectangles (d, window, ShapeBounding, 0, 0, &rect, rect.width > 0 && rect.height > 0 ? 1 : 0, ShapeSet, Unsorted);
        cutNow = true;
    }
};

NativeChild::NativeChild() : native (std::make_unique<Native>()) {}

NativeChild::~NativeChild()
{
    if (auto* p = parent()) p->remove (*this);   // its window told while it's still whole
    if (auto* d = display(); d != nullptr && native->window != 0)
    {
        auto* before = XSetErrorHandler (quiet);
        XDestroyWindow (d, native->window);
        XSync (d, False);
        XSetErrorHandler (before);
    }
}

void* NativeChild::handle() const { return (void*) (uintptr_t) native->window; }
bool NativeChild::inWindow() const { return native->window != 0 && native->parent != 0; }

void NativeChild::setPixelsPerPoint (float s) { native->scale = s; }
float NativeChild::pixelsPerPoint() const { return native->scale > 0 ? native->scale : systemScale (display()); }

void NativeChild::cutTo (draw::Rect shown, float)
{
    native->part = shown;
    native->partTold = true;
    if (auto* d = display(); d != nullptr && native->window != 0)
    {
        auto* before = XSetErrorHandler (quiet);
        native->cut (d, pixelsPerPoint());
        XSync (d, False);
        XSetErrorHandler (before);
    }
}

bool NativeChild::hadRoomBelow (int) const { return false; }
bool NativeChild::stayBehind() { return false; }
float NativeChild::shrunkTo() const { return 1; }
void NativeChild::resized() {}   // as its window next places it
void NativeChild::hostIn (void* parentHandle, draw::Rect r, bool showing)
{
    auto* d = display();
    if (d == nullptr) return;
    auto& n = *native;
    n.at = r;
    const auto p = (::Window) (uintptr_t) parentHandle;
    auto* before = XSetErrorHandler (quiet);
    if (p == 0)
    {
        if (n.window != 0)
        {
            XUnmapWindow (d, n.window);
            XReparentWindow (d, n.window, DefaultRootWindow (d), 0, 0);
        }
        n.parent = 0;
        XSync (d, False);
        XSetErrorHandler (before);
        return;
    }
    const float s = pixelsPerPoint();
    const int x = (int) std::lround (r.x * s), y = (int) std::lround (r.y * s);
    const int w = std::max (1, (int) std::lround ((r.x + r.w) * s) - x), h = std::max (1, (int) std::lround ((r.y + r.h) * s) - y);
    const bool made = n.window == 0;
    if (made)
    {
        XSetWindowAttributes a {};
        a.override_redirect = True;   // never the window manager's, parked or not
        a.background_pixel = BlackPixel (d, DefaultScreen (d));
        a.event_mask = 0;
        n.window = XCreateWindow (d, p, x, y, (unsigned) w, (unsigned) h, 0, CopyFromParent, InputOutput, CopyFromParent,
                                  CWOverrideRedirect | CWBackPixel | CWEventMask, &a);
    }
    else if (n.parent != p)
        XReparentWindow (d, n.window, p, x, y);
    n.parent = p;
    if (n.window != 0)
    {
        XMoveResizeWindow (d, n.window, x, y, (unsigned) w, (unsigned) h);
        n.cut (d, s);
        if (showing) { XMapRaised (d, n.window); }
        else XUnmapWindow (d, n.window);
    }
    XSync (d, False);
    XSetErrorHandler (before);
    if (made && n.window != 0 && onMade) onMade();
    if (made && n.window != 0 && onFirstPlaced) onFirstPlaced();
}
#else
struct NativeChild::Native {};
NativeChild::NativeChild() : native (std::make_unique<Native>()) {}
NativeChild::~NativeChild() { if (auto* p = parent()) p->remove (*this); }
void* NativeChild::handle() const { return nullptr; }
bool NativeChild::inWindow() const { return false; }
void NativeChild::setPixelsPerPoint (float) {}
float NativeChild::pixelsPerPoint() const { return 1; }
void NativeChild::hostIn (void*, draw::Rect, bool) {}
bool NativeChild::hadRoomBelow (int) const { return false; }
bool NativeChild::stayBehind() { return false; }
float NativeChild::shrunkTo() const { return 1; }
void NativeChild::resized() {}
void NativeChild::cutTo (draw::Rect, float) {}
#endif

} // namespace kf::ui
