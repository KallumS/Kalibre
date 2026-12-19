// Kalibre Test Plugin's window on Windows (View.h): a child window of the host's, drawn with GDI.
#include "View.h"

#include <windows.h>
#include <shellapi.h>

#ifndef KT_VIEW_CLASS
 #define KT_VIEW_CLASS KalibreTestPluginView
#endif
#define KT_WIDEN2(x) L ## #x
#define KT_WIDEN(x) KT_WIDEN2(x)

namespace kaltest
{
HMODULE thisModule();

namespace
{
std::string utf8 (const wchar_t* w)
{
    const int n = WideCharToMultiByte (CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s ((size_t) std::max (0, n - 1), '\0');
    if (n > 1) WideCharToMultiByte (CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

LRESULT CALLBACK viewProc (HWND h, UINT message, WPARAM w, LPARAM l)
{
    auto* plugin = reinterpret_cast<TestPlugin*> (GetWindowLongPtrW (h, GWLP_USERDATA));
    switch (message)
    {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint (h, &ps);
            RECT all;
            GetClientRect (h, &all);
            auto fill = [&] (RECT r, COLORREF c) { HBRUSH b = CreateSolidBrush (c); FillRect (dc, &r, b); DeleteObject (b); };
            const COLORREF blue = RGB (0x2b, 0x5f, 0x8a), orange = RGB (0xe8, 0xb0, 0x4a);
            fill (all, blue);
            fill ({ 0, 0, all.right, 40 }, orange);
            fill ({ 0, 0, all.right, 3 }, orange);
            fill ({ 0, all.bottom - 3, all.right, all.bottom }, orange);
            fill ({ 0, 0, 3, all.bottom }, orange);
            fill ({ all.right - 3, 0, all.right, all.bottom }, orange);
            SetBkMode (dc, TRANSPARENT);
            SetTextColor (dc, RGB (255, 255, 255));
            HFONT font = CreateFontW (-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            HGDIOBJ old = SelectObject (dc, font);
            DrawTextW (dc, L"Kalibre Test Plugin", -1, &all, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            wchar_t size[64];
            wsprintfW (size, L"%d x %d", (int) all.right, (int) all.bottom);
            RECT bottom { 0, all.bottom - 40, all.right, all.bottom };
            DrawTextW (dc, size, -1, &bottom, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject (dc, old);
            DeleteObject (font);
            EndPaint (h, &ps);
            return 0;
        }
        case WM_SIZE: InvalidateRect (h, nullptr, FALSE); return 0;
        case WM_DROPFILES:
        {
            auto drop = reinterpret_cast<HDROP> (w);
            wchar_t path[32768];
            if (plugin != nullptr && DragQueryFileW (drop, 0, path, 32768) > 0)
            {
                const auto file = utf8 (path);
                later ([plugin, file] { plugin->dropped = file; });
            }
            DragFinish (drop);
            return 0;
        }
        default: break;
    }
    return DefWindowProcW (h, message, w, l);
}

struct WinView final : NativeView
{
    HWND window = nullptr;
    WinView (HWND parent, int w, int h, TestPlugin& p)
    {
        static const auto registered = []
        {
            WNDCLASSEXW c {};
            c.cbSize = sizeof c;
            c.style = CS_HREDRAW | CS_VREDRAW;
            c.lpfnWndProc = viewProc;
            c.hInstance = thisModule();
            c.hCursor = LoadCursorW (nullptr, (LPCWSTR) IDC_ARROW);
            c.lpszClassName = KT_WIDEN (KT_VIEW_CLASS);
            return RegisterClassExW (&c) != 0;
        }();
        (void) registered;
        window = CreateWindowExW (WS_EX_ACCEPTFILES, KT_WIDEN (KT_VIEW_CLASS), L"Kalibre Test Plugin", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                  0, 0, w, h, parent, nullptr, thisModule(), nullptr);
        if (window != nullptr)
        {
            SetWindowLongPtrW (window, GWLP_USERDATA, reinterpret_cast<LONG_PTR> (&p));
            DragAcceptFiles (window, TRUE);
        }
    }
    ~WinView() override
    {
        if (window != nullptr)
        {
            SetWindowLongPtrW (window, GWLP_USERDATA, 0);
            DestroyWindow (window);
        }
    }
    void* handle() const override { return (void*) window; }
    void setSize (int w, int h) override
    {
        if (window != nullptr) SetWindowPos (window, nullptr, 0, 0, w, h, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
    }
};
} // namespace

std::unique_ptr<NativeView> makeNativeView (void* parent, int width, int height, TestPlugin& p)
{
    auto v = std::make_unique<WinView> ((HWND) parent, width, height, p);
    if (v->window == nullptr) return nullptr;
    return v;
}
} // namespace kaltest
