/*
    kf::ui's screens - see Screens.h. What's every system's: laying screens out
    in points (JUCE's Displays::updateToLogical) and finding one; then Windows'
    and Linux's own (the Mac's is ScreensMac.mm).
*/

#include "Screens.h"
#include "BuiltFor.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <limits>

#if KF_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <shellscalingapi.h>
 #pragma comment (lib, "shcore.lib")
 #pragma comment (lib, "user32.lib")
 #pragma comment (lib, "gdi32.lib")
#elif KF_LINUX && KF_HAS_OWN_WINDOW_LINUX
 #include <X11/Xatom.h>
 #include <X11/Xlib.h>
 #if KF_HAS_XRANDR
  #include <X11/extensions/Xrandr.h>
 #endif
 #include <mutex>
#endif

namespace kf::ui
{
namespace
{
// JUCE's Rectangle<float>::contains and getCentre.
bool contains (draw::Rect r, draw::Point p) { return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h; }
draw::Point centre (draw::Rect r) { return { r.x + r.w / 2.0f, r.y + r.h / 2.0f }; }
float distance (draw::Point a, draw::Point b) { return std::hypot (a.x - b.x, a.y - b.y); }

// JUCE's Rectangle<float>::toNearestInt, and Rectangle<int>'s getIntersection.
draw::IntRect nearest (draw::Rect r) { return { (int) std::nearbyint (r.x), (int) std::nearbyint (r.y), (int) std::nearbyint (r.w), (int) std::nearbyint (r.h) }; }
draw::IntRect intersect (draw::IntRect a, draw::IntRect b)
{
    const int x = std::max (a.x, b.x), y = std::max (a.y, b.y);
    const int r = std::min (a.x + a.w, b.x + b.w), bottom = std::min (a.y + a.h, b.y + b.h);
    return { x, y, std::max (0, r - x), std::max (0, bottom - y) };
}

struct Area { double x = 0, y = 0, w = 0, h = 0; double right() const { return x + w; } double bottom() const { return y + h; } };
Area areaOf (draw::IntRect r) { return { (double) r.x, (double) r.y, (double) r.w, (double) r.h }; }
Area areaOf (draw::Rect r) { return { (double) r.x, (double) r.y, (double) r.w, (double) r.h }; }
draw::Rect rectOf (Area a) { return { (float) a.x, (float) a.y, (float) a.w, (float) a.h }; }

// A screen in JUCE's graph of screens side by side (its DisplayNode).
struct Node
{
    Screen* screen = nullptr;
    bool root = false;
    Node* parent = nullptr;
    Area logical;
};

// JUCE's processDisplay: this one's place in points, from the one it touches, then theirs.
void place (Node* current, std::vector<Node>& all)
{
    const auto physical = areaOf (current->screen->pixels);
    const double scale = current->screen->scale;
    if (! current->root)
    {
        const double w = physical.w / scale, h = physical.h / scale;
        // The parent's area still in pixels here (as JUCE reads its logicalBounds before they're set).
        const auto parentPixels = areaOf (current->parent->screen->area);
        const auto parentPoints = current->parent->logical;
        const double parentScale = current->parent->screen->scale;
        Area a { 0, 0, w, h };
        if (physical.right() == parentPixels.x)       { a.x = parentPoints.x - w;        a.y = physical.y / parentScale; }   // on the left
        else if (physical.x == parentPixels.right())  { a.x = parentPoints.right();      a.y = physical.y / parentScale; }   // on the right
        else if (physical.bottom() == parentPixels.y) { a.x = physical.x / parentScale;  a.y = parentPoints.y - h; }         // above
        else if (physical.y == parentPixels.bottom()) { a.x = physical.x / parentScale;  a.y = parentPoints.bottom(); }      // below
        current->logical = a;
    }
    else
    {
        current->logical = { physical.x / scale, physical.y / scale, physical.w / scale, physical.h / scale };
        current->parent = current;
    }
    std::vector<Node*> children;
    for (auto& n : all)
    {
        if (n.parent != nullptr) continue;
        const auto other = areaOf (n.screen->pixels);
        if (other.x == physical.right() || other.right() == physical.x || other.y == physical.bottom() || other.bottom() == physical.y)
        {
            n.parent = current;
            children.push_back (&n);
        }
    }
    for (auto* c : children) place (c, all);
}
} // namespace

std::vector<Screen> inPoints (std::vector<Screen> d)
{
    if (d.empty()) return d;
    if (d.size() == 1)
    {
        auto& s = d.front();
        const double k = s.scale;
        s.area = rectOf ({ s.area.x / k, s.area.y / k, s.area.w / k, s.area.h / k });
        s.userArea = rectOf ({ s.userArea.x / k, s.userArea.y / k, s.userArea.w / k, s.userArea.h / k });
        return d;
    }
    std::vector<Node> nodes;
    for (auto& s : d)
    {
        Node n;
        n.screen = &s;
        n.root = s.area.x == 0.0f && s.area.y == 0.0f;
        nodes.push_back (n);
    }
    Node* root = nullptr;
    for (auto& n : nodes) if (n.root) { root = &n; break; }
    if (root == nullptr)
    {
        float least = std::numeric_limits<float>::max();
        for (auto& n : nodes)
        {
            const float dist = distance ({ n.screen->area.x, n.screen->area.y }, {});
            if (dist < least) { least = dist; root = &n; }
        }
        if (root != nullptr) root->root = true;
    }
    if (root == nullptr) return d;
    place (root, nodes);
    // A screen touching none (each scaled alone, as a thread that isn't aware of each
    // screen's density sees them): scaled where it is.
    for (auto& n : nodes)
        if (n.parent == nullptr)
        {
            const auto p = areaOf (n.screen->pixels);
            n.logical = { p.x / n.screen->scale, p.y / n.screen->scale, p.w / n.screen->scale, p.h / n.screen->scale };
            n.parent = &n;
        }
    for (auto& n : nodes)
    {
        auto& s = *n.screen;
        const Area user { (double) s.userArea.x - s.area.x, (double) s.userArea.y - s.area.y, s.userArea.w, s.userArea.h };
        const Area relative { user.x / s.scale, user.y / s.scale, user.w / s.scale, user.h / s.scale };
        s.area = rectOf (n.logical);
        s.userArea = rectOf ({ relative.x + n.logical.x, relative.y + n.logical.y, relative.w, relative.h });
    }
    return d;
}

std::optional<Screen> screenAt (draw::Point p, const std::vector<Screen>& all)
{
    float least = std::numeric_limits<float>::max();
    const Screen* found = nullptr;
    for (auto& s : all)
    {
        if (contains (s.area, p)) return s;
        const float dist = distance (centre (s.area), p);
        if (dist <= least) { least = dist; found = &s; }
    }
    if (found == nullptr) return std::nullopt;
    return *found;
}

std::optional<Screen> screenFor (draw::IntRect r, const std::vector<Screen>& all)
{
    int most = -1;
    const Screen* found = nullptr;
    for (auto& s : all)
    {
        const auto shared = intersect (nearest (s.area), r);
        const int area = shared.w * shared.h;
        if (area >= most) { most = area; found = &s; }
    }
    if (found == nullptr) return std::nullopt;
    return *found;
}

draw::Point pointsOf (draw::Point p, const std::vector<Screen>& all)
{
    // The screen it's on in pixels (JUCE's getDisplayForPoint with isPhysical).
    float least = std::numeric_limits<float>::max();
    const Screen* on = nullptr;
    for (auto& s : all)
    {
        const draw::Rect px { (float) s.pixels.x, (float) s.pixels.y, (float) s.pixels.w, (float) s.pixels.h };
        if (contains (px, p)) { on = &s; break; }
        const float dist = distance (centre (px), p);
        if (dist <= least) { least = dist; on = &s; }
    }
    if (on == nullptr) return p;
    return { (float) ((p.x - (float) on->pixels.x) / on->scale) + on->area.x,
             (float) ((p.y - (float) on->pixels.y) / on->scale) + on->area.y };
}

std::optional<Screen> mainScreen()
{
    for (auto& s : screens()) if (s.main) return s;
    return std::nullopt;
}
std::optional<Screen> screenAt (draw::Point p) { return screenAt (p, screens()); }
std::optional<Screen> screenFor (draw::IntRect r) { return screenFor (r, screens()); }

namespace
{
std::atomic<bool>& active() { static std::atomic<bool> a { false }; return a; }
}
void noteActive (bool now) { active() = now; }

#if KF_WINDOWS
namespace
{
struct Monitor
{
    bool main = false;
    RECT total {}, work {};
    double dpi = 0;
};

BOOL CALLBACK eachMonitor (HMONITOR m, HDC, LPRECT, LPARAM user)
{
    MONITORINFOEXW info {};
    info.cbSize = sizeof (info);
    GetMonitorInfoW (m, &info);
    Monitor out;
    out.main = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
    out.total = info.rcMonitor;
    out.work = info.rcWork;
    UINT x = 0, y = 0;
    if (SUCCEEDED (GetDpiForMonitor (m, MDT_DEFAULT, &x, &y))) out.dpi = (x + y) / 2.0;
    reinterpret_cast<std::vector<Monitor>*> (user)->push_back (out);
    return TRUE;
}

double systemDpi()
{
    HDC dc = GetDC (nullptr);
    const double d = (GetDeviceCaps (dc, LOGPIXELSX) + GetDeviceCaps (dc, LOGPIXELSY)) / 2.0;
    ReleaseDC (nullptr, dc);
    return d;
}

draw::IntRect rectOf (RECT r) { return { (int) r.left, (int) r.top, (int) (r.right - r.left), (int) (r.bottom - r.top) }; }
} // namespace

void askForSharpScreens()
{
    static const bool asked = []
    {
        // Per monitor, version 2 (Windows 10 1703 on); else version 1; else the whole system's.
        // Refused when it's set already (a manifest, or a host's): left as it is.
        if (SetProcessDpiAwarenessContext (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return true;
        if (GetLastError() == ERROR_ACCESS_DENIED) return true;
        if (SetProcessDpiAwarenessContext (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE)) return true;
        return SUCCEEDED (SetProcessDpiAwareness (PROCESS_PER_MONITOR_DPI_AWARE));
    }();
    (void) asked;
}

std::vector<Screen> screens()
{
    askForSharpScreens();
    std::vector<Monitor> monitors;
    EnumDisplayMonitors (nullptr, nullptr, &eachMonitor, (LPARAM) &monitors);
    const double global = systemDpi();
    if (monitors.empty())
    {
        Monitor m;
        m.main = true;
        GetWindowRect (GetDesktopWindow(), &m.total);
        m.work = m.total;
        m.dpi = global;
        monitors.push_back (m);
    }
    for (size_t i = 1; i < monitors.size(); ++i)
        if (monitors[i].main) std::swap (monitors[i], monitors[0]);
    std::vector<Screen> out;
    for (auto& m : monitors)
    {
        Screen s;
        s.main = m.main;
        s.dpi = m.dpi;
        // JUCE's: the monitor's dots per inch over 96 (a standalone app's master scale cancels out).
        if (s.dpi == 0.0) { s.dpi = global; s.scale = global / USER_DEFAULT_SCREEN_DPI; }
        else s.scale = s.dpi / USER_DEFAULT_SCREEN_DPI;
        s.pixels = rectOf (m.total);
        s.area = { (float) s.pixels.x, (float) s.pixels.y, (float) s.pixels.w, (float) s.pixels.h };
        const auto w = rectOf (m.work);
        s.userArea = { (float) w.x, (float) w.y, (float) w.w, (float) w.h };
        out.push_back (s);
    }
    return inPoints (std::move (out));
}

draw::Point pointerNow()
{
    POINT p {};
    GetCursorPos (&p);
    return pointsOf ({ (float) p.x, (float) p.y }, screens());
}

bool buttonsHeldNow()
{
    return ((GetAsyncKeyState (VK_LBUTTON) | GetAsyncKeyState (VK_RBUTTON) | GetAsyncKeyState (VK_MBUTTON)) & 0x8000) != 0;
}

bool inFront()
{
    if (HWND front = GetForegroundWindow())
    {
        DWORD process = 0;
        GetWindowThreadProcessId (front, &process);
        return process == GetCurrentProcessId();
    }
    return true;
}

#elif KF_LINUX && KF_HAS_OWN_WINDOW_LINUX
namespace
{
// Kalibre's own connection to the X server for these questions, made once.
Display* x()
{
    static Display* d = XOpenDisplay (nullptr);
    return d;
}
std::mutex& xLock() { static std::mutex m; return m; }

// Kalibre's own window's scale (WindowLinux's scaleOf): GDK_SCALE, else the dots per inch
// over 96, rounded; JUCE's reads GNOME's settings where Kalibre reads GDK_SCALE.
double scaleFor (double dpi)
{
    if (const char* g = std::getenv ("GDK_SCALE"); g != nullptr && std::atof (g) > 0) return std::atof (g);
    const double s = std::round (dpi / 96.0);
    return s <= 0.1 ? 1.0 : s;
}

double screenDpi (Display* d, int index)
{
    const int wmm = DisplayWidthMM (d, index), hmm = DisplayHeightMM (d, index);
    if (wmm > 0 && hmm > 0) return ((DisplayWidth (d, index) * 25.4) / wmm + (DisplayHeight (d, index) * 25.4) / hmm) / 2.0;
    return 96.0;
}

// _NET_WORKAREA on a root window, if the window manager gave it (four numbers).
bool workArea (Display* d, ::Window root, Atom hints, draw::IntRect* out)
{
    Atom type = None;
    int format = 0;
    unsigned long count = 0, left = 0;
    unsigned char* data = nullptr;
    const bool ok = XGetWindowProperty (d, root, hints, 0, 4, False, XA_CARDINAL, &type, &format, &count, &left, &data) == Success
                    && type == XA_CARDINAL && format == 32 && count == 4 && data != nullptr;
    if (ok && out != nullptr)
    {
        const long* p = (const long*) data;
        *out = { (int) p[0], (int) p[1], (int) p[2], (int) p[3] };
    }
    if (data != nullptr) XFree (data);
    return ok;
}
} // namespace

std::vector<Screen> screens()
{
    std::vector<Screen> out;
    const std::lock_guard<std::mutex> g (xLock());
    Display* d = x();
    if (d == nullptr) return out;
    const Atom hints = XInternAtom (d, "_NET_WORKAREA", True);
   #if KF_HAS_XRANDR
    int opcode = 0, event = 0, error = 0;
    if (XQueryExtension (d, "RANDR", &opcode, &event, &error))
    {
        const int count = ScreenCount (d);
        RROutput primary = XRRGetOutputPrimary (d, RootWindow (d, 0));
        for (int i = 0; i < count; ++i)
        {
            const ::Window root = RootWindow (d, i);
            if (hints != None && ! workArea (d, root, hints, nullptr)) continue;
            XRRScreenResources* res = XRRGetScreenResources (d, root);
            if (res == nullptr) continue;
            for (int j = 0; j < res->noutput; ++j)
            {
                if (! res->outputs[j]) continue;
                if (! primary) primary = res->outputs[j];
                XRROutputInfo* output = XRRGetOutputInfo (d, res, res->outputs[j]);
                if (output == nullptr) continue;
                if (output->crtc)
                    if (XRRCrtcInfo* crtc = XRRGetCrtcInfo (d, res, output->crtc))
                    {
                        Screen s;
                        s.pixels = { crtc->x, crtc->y, (int) crtc->width, (int) crtc->height };
                        s.area = { (float) s.pixels.x, (float) s.pixels.y, (float) s.pixels.w, (float) s.pixels.h };
                        s.main = primary == res->outputs[j] && i == 0;
                        s.dpi = screenDpi (d, 0);
                        if (output->mm_width > 0 && output->mm_height > 0)
                            s.dpi = ((double) crtc->width * 25.4 * 0.5) / (double) output->mm_width
                                    + ((double) crtc->height * 25.4 * 0.5) / (double) output->mm_height;
                        s.scale = scaleFor (s.dpi);
                        if (s.main) out.insert (out.begin(), s);
                        else out.push_back (s);
                        XRRFreeCrtcInfo (crtc);
                    }
                XRRFreeOutputInfo (output);
            }
            XRRFreeScreenResources (res);
        }
        if (! out.empty() && ! out.front().main) out.front().main = true;
    }
   #endif
    if (out.empty() && hints != None)
        for (int i = 0; i < ScreenCount (d); ++i)
        {
            draw::IntRect r;
            if (workArea (d, RootWindow (d, i), hints, &r) && r.w > 0 && r.h > 0)
            {
                Screen s;
                s.pixels = r;
                s.area = { (float) r.x, (float) r.y, (float) r.w, (float) r.h };
                s.main = out.empty();
                s.dpi = screenDpi (d, i);
                s.scale = 1;
                out.push_back (s);
            }
        }
    if (out.empty())
    {
        Screen s;
        const int i = DefaultScreen (d);
        s.pixels = { 0, 0, DisplayWidth (d, i), DisplayHeight (d, i) };
        s.area = { 0, 0, (float) s.pixels.w, (float) s.pixels.h };
        s.main = true;
        s.dpi = screenDpi (d, 0);
        s.scale = 1;
        out.push_back (s);
    }
    for (auto& s : out) s.userArea = s.area;   // the whole screen usable, as JUCE's on Linux
    return inPoints (std::move (out));
}

namespace
{
bool pointer (int& x0, int& y0, unsigned& mask)
{
    const std::lock_guard<std::mutex> g (xLock());
    Display* d = x();
    if (d == nullptr) return false;
    ::Window root = 0, child = 0;
    int wx = 0, wy = 0;
    return XQueryPointer (d, RootWindow (d, DefaultScreen (d)), &root, &child, &x0, &y0, &wx, &wy, &mask) != 0;
}
} // namespace

draw::Point pointerNow()
{
    int px = 0, py = 0;
    unsigned mask = 0;
    if (! pointer (px, py, mask)) return {};
    return pointsOf ({ (float) px, (float) py }, screens());
}

bool buttonsHeldNow()
{
    int px = 0, py = 0;
    unsigned mask = 0;
    return pointer (px, py, mask) && (mask & (Button1Mask | Button2Mask | Button3Mask)) != 0;
}

bool inFront() { return active(); }

#elif ! KF_MAC
// No screens to ask (Linux without X's headers): one of 1920 by 1080, as Kalibre's own
// windows' stand-in.
std::vector<Screen> screens()
{
    Screen s;
    s.area = s.userArea = { 0, 0, 1920, 1080 };
    s.pixels = { 0, 0, 1920, 1080 };
    s.main = true;
    return { s };
}
draw::Point pointerNow() { return {}; }
bool buttonsHeldNow() { return false; }
bool inFront() { return active(); }
#endif

#if ! KF_WINDOWS
void askForSharpScreens() {}   // the Mac and Linux draw sharp on every screen as they are
#endif
} // namespace kf::ui
