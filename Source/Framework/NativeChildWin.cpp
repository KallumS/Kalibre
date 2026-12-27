// kf::ui::NativeChild on Windows: a child window of its own, in the window's
// (0199 layer 4), made the first time it's shown in one; parked in a hidden
// window of its own when it's taken out, so the plug-in's window in it isn't
// destroyed with the window it was in.
#ifndef _WIN32_WINNT
 #define _WIN32_WINNT 0x0A00   // Windows 10: GetDpiForWindow
#endif
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "NativeChild.h"

#include <algorithm>
#include <cmath>

namespace kf::ui
{
namespace
{
HWND parking()
{
    static HWND p = CreateWindowExW (WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
    return p;
}
} // namespace

struct NativeChild::Native
{
    HWND hwnd = nullptr;
    HWND parent = nullptr;
    float scale = 0;
    draw::Rect at, part;   // where it is and the part that shows, as last told
    bool partTold = false;
    bool cutNow = false;   // a region given

    // Only the part that shows (0199 layer 7, piece 6, as the rack's PluginClip
    // did, 0058): a region in the window's own pixels, from its top left.
    void cut (float s)
    {
        if (hwnd == nullptr) return;
        const auto whole = ! partTold || (part.x <= at.x && part.y <= at.y && part.right() >= at.right() && part.bottom() >= at.bottom());
        if (whole)
        {
            if (cutNow) SetWindowRgn (hwnd, nullptr, TRUE);
            cutNow = false;
            return;
        }
        const int x = (int) std::lround (at.x * s), y = (int) std::lround (at.y * s);
        const int l = (int) std::lround (part.x * s) - x, t = (int) std::lround (part.y * s) - y;
        const int r = (int) std::lround (part.right() * s) - x, b = (int) std::lround (part.bottom() * s) - y;
        SetWindowRgn (hwnd, CreateRectRgn (l, t, std::max (l, r), std::max (t, b)), TRUE);   // Windows owns the region now
        cutNow = true;
    }
};

NativeChild::NativeChild() : native (std::make_unique<Native>()) {}

NativeChild::~NativeChild()
{
    if (auto* p = parent()) p->remove (*this);   // its window told while it's still whole
    if (native->hwnd != nullptr) DestroyWindow (native->hwnd);
}

void* NativeChild::handle() const { return native->hwnd; }
bool NativeChild::inWindow() const { return native->hwnd != nullptr && native->parent != nullptr; }

void NativeChild::setPixelsPerPoint (float s) { native->scale = s; }

float NativeChild::pixelsPerPoint() const
{
    if (native->scale > 0) return native->scale;
    if (native->parent != nullptr)
        if (const auto dpi = GetDpiForWindow (native->parent); dpi > 0) return (float) dpi / 96.0f;
    return 1;
}

void NativeChild::cutTo (draw::Rect shown, float)
{
    native->part = shown;
    native->partTold = true;
    native->cut (pixelsPerPoint());
}

bool NativeChild::hadRoomBelow (int) const { return false; }
bool NativeChild::stayBehind() { return false; }
float NativeChild::shrunkTo() const { return 1; }
void NativeChild::resized() {}   // as its window next places it
void NativeChild::hostIn (void* parentHandle, draw::Rect r, bool showing)
{
    auto* p = (HWND) parentHandle;
    auto& n = *native;
    n.at = r;
    if (p == nullptr)
    {
        if (n.hwnd != nullptr)
        {
            ShowWindow (n.hwnd, SW_HIDE);
            SetParent (n.hwnd, parking());
        }
        n.parent = nullptr;
        return;
    }
    const bool made = n.hwnd == nullptr;
    n.parent = p;
    if (made && ! showing) return;   // made once it shows, as JUCE's hosting attached a plug-in once it showed
    const float s = pixelsPerPoint();
    const int x = (int) std::lround (r.x * s), y = (int) std::lround (r.y * s);
    const int w = std::max (1, (int) std::lround ((r.x + r.w) * s) - x), h = std::max (1, (int) std::lround ((r.y + r.h) * s) - y);
    if (made)
        n.hwnd = CreateWindowExW (0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, x, y, w, h, p, nullptr,
                                  GetModuleHandleW (nullptr), nullptr);
    else if (GetParent (n.hwnd) != p)
        SetParent (n.hwnd, p);
    if (n.hwnd == nullptr) return;
    SetWindowPos (n.hwnd, HWND_TOP, x, y, w, h, SWP_NOACTIVATE | (showing ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    n.cut (s);
    if (made && onMade) onMade();
    if (made && onFirstPlaced) onFirstPlaced();
}

} // namespace kf::ui
