/*
    kf::ui's screens - see Screens.h. What's every system's: laying screens out
    in points and finding one; then Windows' and Linux's own (the Mac's is
    ScreensMac.mm).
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
bool contains (draw::Rect r, draw::Point p) { return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h; }
draw::Point centre (draw::Rect r) { return { r.x + r.w / 2.0f, r.y + r.h / 2.0f }; }
float distance (draw::Point a, draw::Point b) { return std::hypot (a.x - b.x, a.y - b.y); }

// To whole numbers, each rounded to the nearest (halves to even); and where two meet.
draw::IntRect nearest (draw::Rect r) { return { (int) std::nearbyint (r.x), (int) std::nearbyint (r.y), (int) std::nearbyint (r.w), (int) std::nearbyint (r.h) }; }
draw::IntRect intersect (draw::IntRect a, draw::IntRect b)
{
    const int x = std::max (a.x, b.x), y = std::max (a.y, b.y);
    const int right = std::min (a.x + a.w, b.x + b.w), bottom = std::min (a.y + a.h, b.y + b.h);
    return { x, y, std::max (0, right - x), std::max (0, bottom - y) };
}

// A rectangle in doubles, for the layout's sums.
struct Area
{
    double x = 0, y = 0, w = 0, h = 0;
    double right() const { return x + w; }
    double bottom() const { return y + h; }
    Area over (double k) const { return { x / k, y / k, w / k, h / k }; }
};
Area areaOf (draw::IntRect r) { return { (double) r.x, (double) r.y, (double) r.w, (double) r.h }; }
Area areaOf (draw::Rect r) { return { (double) r.x, (double) r.y, (double) r.w, (double) r.h }; }
draw::Rect rectOf (Area a) { return { (float) a.x, (float) a.y, (float) a.w, (float) a.h }; }

// Screens of different densities laid side by side in points. The first (the one at 0, 0,
// or else the nearest it) is simply its pixels over its scale; each screen touching one
// already placed goes beside it (left, right, above or below, whichever edge they share),
// the same size in points as its own pixels over its own scale; then the ones touching
// those, and so on. One touching none, or one at 0, 0 itself, is its pixels over its
// scale where it is.
class Layout
{
public:
    explicit Layout (std::vector<Screen>& screens)
    {
        for (auto& s : screens) slots.push_back ({ &s, s.area.x == 0.0f && s.area.y == 0.0f, false, {} });
    }

    void place (size_t first)
    {
        auto& s = slots[first];
        s.points = areaOf (s.screen->pixels).over (s.screen->scale);
        s.placed = true;
        placeAround (first);
        for (auto& left : slots)
            if (! left.placed)
            {
                left.points = areaOf (left.screen->pixels).over (left.screen->scale);
                left.placed = true;
            }
    }

    Area pointsOf (size_t i) const { return slots[i].points; }

private:
    struct Slot
    {
        Screen* screen = nullptr;
        bool atOrigin = false;
        bool placed = false;
        Area points;
    };
    std::vector<Slot> slots;

    // Every screen not yet placed that shares an edge with this one claimed first, then
    // each placed beside it in turn (and the ones beside those).
    void placeAround (size_t i)
    {
        const auto pixels = areaOf (slots[i].screen->pixels);
        std::vector<size_t> beside;
        for (size_t j = 0; j < slots.size(); ++j)
        {
            if (slots[j].placed) continue;
            const auto other = areaOf (slots[j].screen->pixels);
            if (other.x == pixels.right() || other.right() == pixels.x || other.y == pixels.bottom() || other.bottom() == pixels.y)
            {
                slots[j].placed = true;
                beside.push_back (j);
            }
        }
        for (auto j : beside)
        {
            if (slots[j].atOrigin) slots[j].points = areaOf (slots[j].screen->pixels).over (slots[j].screen->scale);
            else placeBeside (j, i);
            placeAround (j);
        }
    }

    // Screen j beside screen i. Which edge they share is found from j's pixels and i's
    // area as the system gave it (still in pixels at this point); along that edge, j's
    // place is its own pixels over i's scale.
    void placeBeside (size_t j, size_t i)
    {
        const auto& screen = *slots[j].screen;
        const auto pixels = areaOf (screen.pixels);
        const double w = pixels.w / screen.scale, h = pixels.h / screen.scale;
        const auto neighbour = areaOf (slots[i].screen->area);
        const auto there = slots[i].points;
        const double theirScale = slots[i].screen->scale;
        Area a { 0, 0, w, h };
        if (pixels.right() == neighbour.x)        { a.x = there.x - w;              a.y = pixels.y / theirScale; }
        else if (pixels.x == neighbour.right())   { a.x = there.right();            a.y = pixels.y / theirScale; }
        else if (pixels.bottom() == neighbour.y)  { a.x = pixels.x / theirScale;    a.y = there.y - h; }
        else if (pixels.y == neighbour.bottom())  { a.x = pixels.x / theirScale;    a.y = there.bottom(); }
        slots[j].points = a;
    }
};

// The screen to start from: the one at 0, 0, or else the nearest to it.
size_t firstScreen (const std::vector<Screen>& d)
{
    for (size_t i = 0; i < d.size(); ++i)
        if (d[i].area.x == 0.0f && d[i].area.y == 0.0f) return i;
    float least = std::numeric_limits<float>::max();
    size_t found = 0;
    for (size_t i = 0; i < d.size(); ++i)
    {
        const float dist = distance ({ d[i].area.x, d[i].area.y }, {});
        if (dist < least) { least = dist; found = i; }
    }
    return found;
}
} // namespace

std::vector<Screen> inPoints (std::vector<Screen> d)
{
    if (d.empty()) return d;
    if (d.size() == 1)
    {
        auto& s = d.front();
        s.area = rectOf (areaOf (s.area).over (s.scale));
        s.userArea = rectOf (areaOf (s.userArea).over (s.scale));
        return d;
    }
    Layout layout (d);
    layout.place (firstScreen (d));
    // Each screen's usable part kept where it was on it, scaled.
    for (size_t i = 0; i < d.size(); ++i)
    {
        auto& s = d[i];
        const auto points = layout.pointsOf (i);
        const Area user { (double) s.userArea.x - s.area.x, (double) s.userArea.y - s.area.y, s.userArea.w, s.userArea.h };
        const auto scaled = user.over (s.scale);
        s.area = rectOf (points);
        s.userArea = rectOf ({ scaled.x + points.x, scaled.y + points.y, scaled.w, scaled.h });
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
    // The screen it's on in pixels, or the one whose middle is nearest; then into its points.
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
        // The monitor's dots per inch over 96 (Windows' own 100%); none known, the system's.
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
// over 96, rounded.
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
    for (auto& s : out) s.userArea = s.area;   // the whole screen usable on Linux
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
