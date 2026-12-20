/*
    kf::ui::WindowsWindow - see WindowWin.h. JUCE's HWNDComponentPeer
    (juce_Windowing_windows.cpp) read for its rules: WM_KEYDOWN for the keys
    that type nothing, WM_CHAR for those that do (a number pad's digits by
    their scan code; with Ctrl or Alt, the key's own character and none
    typed), the wheel half WM_MOUSEWHEEL's amount over 256 (sideways, the
    other way), buttons 1 to 3 and the side buttons.
*/

#include "WindowWin.h"
#include "AccessWin.h"
#include "Controls.h"
#include "DrawWin.h"
#include "Messages.h"
#include "Screens.h"   // askForSharpScreens

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef _WIN32_WINNT
 #define _WIN32_WINNT 0x0A00   // Windows 10: GetDpiForWindow
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <ole2.h>
#include <shellapi.h>
#include <imm.h>
#include <uiautomation.h>
#include <d2d1.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#pragma comment (lib, "user32.lib")
#pragma comment (lib, "gdi32.lib")
#pragma comment (lib, "ole32.lib")
#pragma comment (lib, "shell32.lib")
#pragma comment (lib, "imm32.lib")

using Microsoft::WRL::ComPtr;

namespace kf::ui
{
namespace
{
WindowsWindow::MenuShower& menuShower()
{
    static WindowsWindow::MenuShower s;
    return s;
}

std::wstring wide (const std::string& u)
{
    if (u.empty()) return {};
    const int n = MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), n);
    return w;
}

String utf8Of (char32_t c)
{
    std::string u;
    if (c < 0x80) u += (char) c;
    else if (c < 0x800) { u += (char) (0xc0 | (c >> 6)); u += (char) (0x80 | (c & 0x3f)); }
    else if (c < 0x10000) { u += (char) (0xe0 | (c >> 12)); u += (char) (0x80 | ((c >> 6) & 0x3f)); u += (char) (0x80 | (c & 0x3f)); }
    else { u += (char) (0xf0 | (c >> 18)); u += (char) (0x80 | ((c >> 12) & 0x3f)); u += (char) (0x80 | ((c >> 6) & 0x3f)); u += (char) (0x80 | (c & 0x3f)); }
    return String (u);
}

int characterCount (const String& s)
{
    int n = 0;
    for (unsigned char c : s.toStdString()) if ((c & 0xc0) != 0x80) ++n;
    return n;
}

String readComposition (HIMC c, DWORD which)
{
    const LONG bytes = ImmGetCompositionStringW (c, which, nullptr, 0);
    if (bytes <= 0) return {};
    std::wstring w ((size_t) bytes / sizeof (wchar_t), L'\0');
    ImmGetCompositionStringW (c, which, w.data(), (DWORD) bytes);
    const int n = WideCharToMultiByte (CP_UTF8, 0, w.data(), (int) w.size(), nullptr, 0, nullptr, nullptr);
    std::string u ((size_t) n, '\0');
    WideCharToMultiByte (CP_UTF8, 0, w.data(), (int) w.size(), u.data(), n, nullptr, nullptr);
    return String (u);
}

int keysNow()
{
    int m = 0;
    if (GetKeyState (VK_SHIFT) & 0x8000) m |= Modifiers::shift;
    if (GetKeyState (VK_CONTROL) & 0x8000) m |= Modifiers::ctrl;   // Command, on Windows
    if (GetKeyState (VK_MENU) & 0x8000) m |= Modifiers::alt;
    return m;
}

// The keys held with a mouse message: Shift and Ctrl as it says (MK_SHIFT, MK_CONTROL), Alt as the keyboard is.
int keysWith (WPARAM w)
{
    int m = 0;
    if (w & MK_SHIFT) m |= Modifiers::shift;
    if (w & MK_CONTROL) m |= Modifiers::ctrl;
    if (GetKeyState (VK_MENU) & 0x8000) m |= Modifiers::alt;
    return m;
}

int buttonsOf (WPARAM w)
{
    int m = 0;
    if (w & MK_LBUTTON) m |= Modifiers::leftButton;
    if (w & MK_RBUTTON) m |= Modifiers::rightButton;
    if (w & MK_MBUTTON) m |= Modifiers::middleButton;
    if (w & MK_XBUTTON1) m |= Modifiers::back;
    if (w & MK_XBUTTON2) m |= Modifiers::forward;
    return m;
}

// The keys that type nothing, by their virtual key (JUCE's extendedKeyModifier codes).
int namedKey (WPARAM vk);

// The key's code as a held key: a named one's, else the character it types
// unshifted (a letter in upper case); none for the modifiers themselves.
int heldCodeOf (WPARAM vk)
{
    switch (vk)
    {
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        case VK_MENU: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN: case VK_CAPITAL: return 0;
        case VK_ESCAPE: return Key::escape;
        case VK_RETURN: return Key::enter;
        case VK_TAB: return Key::tab;
        case VK_BACK: return Key::backspace;
        default: break;
    }
    if (const int named = namedKey (vk)) return named;
    const UINT plain = LOWORD (MapVirtualKeyW ((UINT) vk, MAPVK_VK_TO_CHAR));
    return (plain >= 'a' && plain <= 'z') ? (int) (plain - 'a' + 'A') : (int) plain;
}

int namedKey (WPARAM vk)
{
    switch (vk)
    {
        case VK_LEFT: return Key::left;
        case VK_RIGHT: return Key::right;
        case VK_UP: return Key::up;
        case VK_DOWN: return Key::down;
        case VK_PRIOR: return Key::pageUp;
        case VK_NEXT: return Key::pageDown;
        case VK_HOME: return Key::home;
        case VK_END: return Key::end;
        case VK_DELETE: return Key::deleteForward;
        case VK_INSERT: return Key::insert;
        case VK_MEDIA_PLAY_PAUSE: return Key::play;
        case VK_MEDIA_STOP: return Key::stop;
        case VK_MEDIA_NEXT_TRACK: return Key::fastForward;
        case VK_MEDIA_PREV_TRACK: return Key::rewind;
        default: break;
    }
    if (vk >= VK_F1 && vk <= VK_F24) return Key::F1 + (int) (vk - VK_F1);
    return 0;
}

// The system's own pointers (IDC_ARROW and the rest, by number, whatever UNICODE says).
HCURSOR cursorFor (Cursor::Kind k)
{
    using K = Cursor::Kind;
    int id = 32512;   // IDC_ARROW
    switch (k)
    {
        case K::crosshair: id = 32515; break;         // IDC_CROSS
        case K::draggingHand: id = 32646; break;      // IDC_SIZEALL
        case K::iBeam: id = 32513; break;             // IDC_IBEAM
        case K::leftRightResize: id = 32644; break;   // IDC_SIZEWE
        case K::upDownResize: id = 32645; break;      // IDC_SIZENS
        case K::bottomRightCornerResize: id = 32642; break;   // IDC_SIZENWSE
        case K::pointingHand: id = 32649; break;      // IDC_HAND
        case K::picture: case K::normal: break;
    }
    return LoadCursorW (nullptr, MAKEINTRESOURCEW (id));
}

draw::Rect unite (draw::Rect a, draw::Rect b)
{
    if (a.empty()) return b;
    if (b.empty()) return a;
    const float x = std::min (a.x, b.x), y = std::min (a.y, b.y);
    return { x, y, std::max (a.right(), b.right()) - x, std::max (a.bottom(), b.bottom()) - y };
}

LRESULT CALLBACK windowProc (HWND h, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_NCCREATE)
    {
        auto* made = (CREATESTRUCTW*) l;
        SetWindowLongPtrW (h, GWLP_USERDATA, (LONG_PTR) made->lpCreateParams);
    }
    // Until CreateWindowExW returns, the system's own way.
    if (auto* owner = (WindowsWindow*) GetWindowLongPtrW (h, GWLP_USERDATA))
        if (owner->hwnd() == h)
            return (LRESULT) owner->handle (message, (uintptr_t) w, (intptr_t) l);
    return DefWindowProcW (h, message, w, l);
}

// The tip's window: drawn by the look, never taking the keys.
struct TipState
{
    String words;
    float scale = 1;
};

LRESULT CALLBACK tipProc (HWND h, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_NCCREATE)
        SetWindowLongPtrW (h, GWLP_USERDATA, (LONG_PTR) ((CREATESTRUCTW*) l)->lpCreateParams);
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (message == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint (h, &ps);
        auto* tip = (TipState*) GetWindowLongPtrW (h, GWLP_USERDATA);
        RECT r;
        GetClientRect (h, &r);
        ComPtr<ID2D1DCRenderTarget> rt;
        const auto props = D2D1::RenderTargetProperties (D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                         D2D1::PixelFormat (DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f, 96.0f);
        if (tip != nullptr && SUCCEEDED (((ID2D1Factory*) draw::direct2D())->CreateDCRenderTarget (&props, &rt)) && SUCCEEDED (rt->BindDC (dc, &r)))
            if (auto* look = ui::look())
            {
                rt->BeginDraw();
                rt->SetTransform (D2D1::Matrix3x2F::Scale (tip->scale, tip->scale));
                {
                    draw::D2DCanvas canvas (rt.Get());
                    look->drawTip (canvas, tip->words, { 0, 0, (float) (r.right - r.left) / tip->scale, (float) (r.bottom - r.top) / tip->scale });
                }
                rt->EndDraw();
            }
        EndPaint (h, &ps);
        return 0;
    }
    return DefWindowProcW (h, message, w, l);
}

// The files in what's dragged (CF_HDROP), as JUCE's peer read them.
std::vector<String> filesIn (IDataObject* d)
{
    std::vector<String> out;
    if (d == nullptr) return out;
    FORMATETC format { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM medium {};
    if (FAILED (d->GetData (&format, &medium))) return out;
    if (auto drop = (HDROP) GlobalLock (medium.hGlobal))
    {
        const UINT count = DragQueryFileW (drop, 0xffffffff, nullptr, 0);
        for (UINT i = 0; i < count; ++i)
        {
            std::wstring name (DragQueryFileW (drop, i, nullptr, 0) + 1, L'\0');
            DragQueryFileW (drop, i, name.data(), (UINT) name.size());
            name.resize (wcslen (name.c_str()));
            const int n = WideCharToMultiByte (CP_UTF8, 0, name.data(), (int) name.size(), nullptr, 0, nullptr, nullptr);
            std::string u ((size_t) n, '\0');
            WideCharToMultiByte (CP_UTF8, 0, name.data(), (int) name.size(), u.data(), n, nullptr, nullptr);
            out.push_back (String (u));
        }
        GlobalUnlock (medium.hGlobal);
    }
    ReleaseStgMedium (&medium);
    return out;
}

// Files dragged in from Explorer: OLE's drop target, telling the window as JUCE's peer told it.
struct FileDrop : IDropTarget
{
    WindowsWindow* owner = nullptr;
    LONG refs = 1;
    std::vector<String> files;

    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        if (id == __uuidof (IUnknown) || id == __uuidof (IDropTarget)) { *out = static_cast<IDropTarget*> (this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG) InterlockedIncrement (&refs); }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const auto r = InterlockedDecrement (&refs);
        if (r == 0) delete this;
        return (ULONG) r;
    }
    draw::Point local (POINTL p) const
    {
        POINT at { p.x, p.y };
        if (owner->hwnd() != nullptr) ScreenToClient ((HWND) owner->hwnd(), &at);
        return { (float) at.x / owner->scale(), (float) at.y / owner->scale() };
    }
    HRESULT STDMETHODCALLTYPE DragEnter (IDataObject* d, DWORD keys, POINTL p, DWORD* effect) override
    {
        files = filesIn (d);
        return DragOver (keys, p, effect);
    }
    HRESULT STDMETHODCALLTYPE DragOver (DWORD, POINTL p, DWORD* effect) override
    {
        const bool taken = ! files.empty() && owner->window().filesDragMove (files, local (p));
        *effect = taken ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override
    {
        if (! files.empty()) owner->window().filesDragExit (files);
        files.clear();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop (IDataObject* d, DWORD, POINTL p, DWORD* effect) override
    {
        if (files.empty()) files = filesIn (d);
        const bool taken = ! files.empty() && owner->window().filesDropped (files, local (p));
        *effect = taken ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        files.clear();
        return S_OK;
    }
};

constexpr const wchar_t* windowClass = L"KalibreOwnWindow";
constexpr const wchar_t* tipClass = L"KalibreOwnTip";
constexpr const wchar_t* popupClass = L"KalibreOwnPopup";   // a shadow under it (Options::popup)

void registerClasses()
{
    askForSharpScreens();   // before the first window, as JUCE asked
    static bool done = []
    {
        WNDCLASSEXW c {};
        c.cbSize = sizeof (c);
        c.lpfnWndProc = windowProc;
        c.hInstance = GetModuleHandleW (nullptr);
        c.hCursor = nullptr;   // the views' own, on WM_SETCURSOR
        c.lpszClassName = windowClass;
        RegisterClassExW (&c);
        WNDCLASSEXW pc = c;
        pc.style = CS_DROPSHADOW;
        pc.lpszClassName = popupClass;
        RegisterClassExW (&pc);
        WNDCLASSEXW t {};
        t.cbSize = sizeof (t);
        t.style = CS_DROPSHADOW;
        t.lpfnWndProc = tipProc;
        t.hInstance = GetModuleHandleW (nullptr);
        t.hCursor = cursorFor (Cursor::Kind::normal);
        t.lpszClassName = tipClass;
        RegisterClassExW (&t);
        return true;
    }();
    (void) done;
}
} // namespace

struct WindowsWindow::Native
{
    HWND h = nullptr;
    std::unique_ptr<WindowsAccess> access;   // the screen reader's way in, once one asks
    DWORD style = 0, exStyle = 0;
    bool closable = true;
    bool userSizing = false;   // between WM_ENTERSIZEMOVE and WM_EXITSIZEMOVE: resized by hand
    draw::Point smallest;   // in points
    float scale = 1;
    // What's drawn, kept: a bitmap of the window's pixels, Direct2D drawing into it.
    HDC memory = nullptr;
    HBITMAP bitmap = nullptr, was = nullptr;
    void* bits = nullptr;
    int width = 0, height = 0;   // pixels
    ComPtr<ID2D1DCRenderTarget> rt;
    draw::Rect dirty;
    bool paintPosted = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    HCURSOR cursor = cursorFor (Cursor::Kind::normal);
    bool tracking = false;   // asked for WM_MOUSELEAVE
    bool takesKeys = true;   // false: a click doesn't make it the active window (Options::takesKeys)
    char16_t highSurrogate = 0;
    HWND tip = nullptr;
    TipState tipState;
    FileDrop* drop = nullptr;
    bool ole = false;
    bool fullScreen = false;
    int composeStart = 0, composeLength = 0;   // what the input method is composing, in the text box
    DWORD styleBefore = 0;
    RECT placeBefore {};
    struct Frames : Timer
    {
        WindowsWindow* owner = nullptr;
        void timerCallback() override { owner->window().eachFrame(); }
    } frames;

    void sizeTo (int w, int hgt)
    {
        w = std::max (1, w);
        hgt = std::max (1, hgt);
        if (bitmap != nullptr && w == width && hgt == height) return;
        if (memory == nullptr) memory = CreateCompatibleDC (nullptr);
        if (bitmap != nullptr) { SelectObject (memory, was); DeleteObject (bitmap); }
        BITMAPINFO info {};
        info.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -hgt;   // top down
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        bitmap = CreateDIBSection (memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        was = (HBITMAP) SelectObject (memory, bitmap);
        width = w;
        height = hgt;
        if (rt == nullptr)
        {
            const auto props = D2D1::RenderTargetProperties (D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                             D2D1::PixelFormat (DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
            ((ID2D1Factory*) draw::direct2D())->CreateDCRenderTarget (&props, &rt);
        }
        if (rt != nullptr)
        {
            RECT r { 0, 0, w, hgt };
            rt->BindDC (memory, &r);
        }
    }

    ~Native()
    {
        if (memory != nullptr)
        {
            if (bitmap != nullptr) { SelectObject (memory, was); DeleteObject (bitmap); }
            DeleteDC (memory);
        }
    }

    draw::Point pointOf (LPARAM l) const { return { (float) GET_X_LPARAM (l) / scale, (float) GET_Y_LPARAM (l) / scale }; }
    static double now() { return (double) GetMessageTime() / 1000.0; }
};

WindowsWindow::WindowsWindow (View& content, Options o) : own (content), native (std::make_unique<Native>())
{
    registerClasses();
    native->closable = o.closable;
    native->smallest = o.smallest;
    native->frames.owner = this;
    native->style = WS_OVERLAPPEDWINDOW;
    if (! o.resizable) native->style &= ~(DWORD) (WS_THICKFRAME | WS_MAXIMIZEBOX);
    if (! o.closable) native->style &= ~(DWORD) WS_SYSMENU;
    native->exStyle = WS_EX_APPWINDOW;
    if (o.inFront) native->exStyle |= WS_EX_TOPMOST;   // as JUCE's setAlwaysOnTop
    if (o.popup)
    {
        // As JUCE's temporary windows: no frame, topmost, not in the taskbar.
        native->style = WS_POPUP;
        native->exStyle = WS_EX_TOOLWINDOW | WS_EX_TOPMOST;
        if (! o.takesKeys) native->exStyle |= WS_EX_NOACTIVATE;
    }
    if (o.bare)
    {
        // As JUCE's peer with no flags: a popup, no frame, a tool window (not in the taskbar).
        native->style = WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
        native->exStyle = WS_EX_TOOLWINDOW;
    }
    native->takesKeys = ! o.popup || o.takesKeys;
    const auto t = wide (o.title.toStdString());
    native->h = CreateWindowExW (native->exStyle, o.popup ? popupClass : windowClass, t.c_str(), native->style, CW_USEDEFAULT, CW_USEDEFAULT, 100, 100,
                                 nullptr, nullptr, GetModuleHandleW (nullptr), this);
    if (native->h != nullptr)
    {
        if (const UINT dpi = GetDpiForWindow (native->h); dpi > 0) native->scale = (float) dpi / 96.0f;
        setFrame (o.frame);
        // Files dragged in (OLE, as JUCE's peer: the message thread's apartment).
        native->ole = SUCCEEDED (OleInitialize (nullptr));
        native->drop = new FileDrop();
        native->drop->owner = this;
        RegisterDragDrop (native->h, native->drop);
    }
    const int pw = (int) std::lround (o.frame.w * native->scale), ph = (int) std::lround (o.frame.h * native->scale);
    native->sizeTo (pw, ph);
    own.setSize (o.frame.w, o.frame.h);
    own.setSystem (this);
}

WindowsWindow::~WindowsWindow()
{
    *native->alive = false;
    hideTip();
    framesWanted (false);
    own.setSystem (nullptr);
    if (native->access != nullptr && native->h != nullptr) UiaReturnRawElementProvider (native->h, 0, 0, nullptr);
    native->access.reset();
    if (native->tip != nullptr) DestroyWindow (native->tip);
    if (native->drop != nullptr)
    {
        if (native->h != nullptr) RevokeDragDrop (native->h);
        native->drop->Release();
    }
    if (native->ole) OleUninitialize();
    if (native->h != nullptr)
    {
        SetWindowLongPtrW (native->h, GWLP_USERDATA, 0);
        DestroyWindow (native->h);
    }
}

void* WindowsWindow::hwnd() const { return native->h; }
void* WindowsWindow::dropTarget() const { return static_cast<IDropTarget*> (native->drop); }
float WindowsWindow::scale() const { return native->scale; }

void* WindowsWindow::accessibilityRoot()
{
    if (native->access == nullptr) native->access = std::make_unique<WindowsAccess> (*this);
    return native->access->root();
}

void* WindowsWindow::accessibilityElementFor (View& v)
{
    if (native->access == nullptr) native->access = std::make_unique<WindowsAccess> (*this);
    return native->access->elementFor (v);
}

void WindowsWindow::heard (View& v, Heard what)
{
    if (native->access != nullptr) native->access->heard (v, what);
}

void WindowsWindow::viewGone (View& v)
{
    if (native->access != nullptr) native->access->gone (v);
}

// Full screen as JUCE's peer: no frame, the whole of its screen; back as it was after.
void WindowsWindow::setFullScreen (bool on)
{
    auto* h = native->h;
    if (h == nullptr || on == native->fullScreen) return;
    native->fullScreen = on;
    if (on)
    {
        native->styleBefore = (DWORD) GetWindowLongPtrW (h, GWL_STYLE);
        GetWindowRect (h, &native->placeBefore);
        MONITORINFO m {};
        m.cbSize = sizeof (m);
        GetMonitorInfoW (MonitorFromWindow (h, MONITOR_DEFAULTTONEAREST), &m);
        SetWindowLongPtrW (h, GWL_STYLE, (LONG_PTR) ((native->styleBefore & ~(DWORD) WS_OVERLAPPEDWINDOW) | WS_POPUP));
        SetWindowPos (h, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top,
                      SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    else
    {
        SetWindowLongPtrW (h, GWL_STYLE, (LONG_PTR) native->styleBefore);
        const auto& r = native->placeBefore;
        SetWindowPos (h, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);
    }
}

bool WindowsWindow::isFullScreen() const { return native->fullScreen; }

// What the input method composes, typed in its place and underlined, as JUCE's
// peer did and the Mac's own window does; the caret where the system puts it.
void WindowsWindow::imeComposing (const String& text, int caretInText)
{
    auto* t = own.typingTarget();
    if (t == nullptr) return;
    auto& n = *native;
    if (n.composeLength > 0) t->chooseText ({ n.composeStart, n.composeStart + n.composeLength });
    const int start = t->chosenText().isEmpty() ? t->caretIndex() : t->chosenText().start;
    t->type (text);
    const int length = characterCount (text);
    n.composeStart = start;
    n.composeLength = length;
    const int caret = caretInText < 0 ? length : std::min (caretInText, length);
    t->chooseText ({ start + caret, start + caret });
    if (length > 0) t->underline ({ { start, start + length } });
    else { t->underline ({}); n.composeLength = 0; }
}

// What it composed, set: in place of the composing, no longer underlined.
void WindowsWindow::imeDone (const String& text)
{
    auto* t = own.typingTarget();
    if (t == nullptr) return;
    auto& n = *native;
    if (n.composeLength > 0) t->chooseText ({ n.composeStart, n.composeStart + n.composeLength });
    if (n.composeLength > 0 || text.isNotEmpty()) t->type (text);
    t->underline ({});
    n.composeLength = 0;
}

bool WindowsWindow::isComposing() const { return native->composeLength > 0; }

// The system's list of choices beside the caret.
void WindowsWindow::placeInputMethod()
{
    auto* t = own.typingTarget();
    auto* v = own.focused();
    if (t == nullptr || v == nullptr || native->h == nullptr) return;
    HIMC c = ImmGetContext (native->h);
    if (c == nullptr) return;
    const auto r = t->caretArea (native->composeLength > 0 ? native->composeStart : t->caretIndex());
    const auto at = Window::toWindow (*v, { r.x, r.y });
    const float s = native->scale;
    COMPOSITIONFORM f {};
    f.dwStyle = CFS_POINT;
    f.ptCurrentPos = { (LONG) std::lround (at.x * s), (LONG) std::lround (at.y * s) };
    ImmSetCompositionWindow (c, &f);
    CANDIDATEFORM cf {};
    cf.dwIndex = 0;
    cf.dwStyle = CFS_EXCLUDE;
    cf.ptCurrentPos = { (LONG) std::lround (at.x * s), (LONG) std::lround ((at.y + r.h) * s) };
    cf.rcArea = { (LONG) std::lround (at.x * s), (LONG) std::lround (at.y * s), (LONG) std::lround ((at.x + std::max (1.0f, r.w)) * s), (LONG) std::lround ((at.y + r.h) * s) };
    ImmSetCandidateWindow (c, &cf);
    ImmReleaseContext (native->h, c);
}

void WindowsWindow::typingChanged()
{
    native->composeLength = 0;
    placeInputMethod();
}

void WindowsWindow::endComposing()
{
    if (native->h != nullptr)
        if (HIMC c = ImmGetContext (native->h))
        {
            ImmNotifyIME (c, NI_COMPOSITIONSTR, CPS_CANCEL, 0);
            ImmReleaseContext (native->h, c);
        }
    native->composeLength = 0;
}
// The window under the pointer this one, not another above it nor a native child of it.
bool WindowsWindow::pointerHere() const
{
    POINT at {};
    if (native->h == nullptr || ! IsWindowVisible (native->h)) return true;   // not on screen: only what it's told
    if (! GetCursorPos (&at)) return false;
    const HWND hit = WindowFromPoint (at);
    return hit == native->h || (native->tip != nullptr && hit == native->tip);
}

void* WindowsWindow::tipWindow() const { return native->tip != nullptr && IsWindowVisible (native->tip) ? native->tip : nullptr; }

void WindowsWindow::show (bool takeKeys)
{
    if (native->h == nullptr) return;
    ShowWindow (native->h, takeKeys ? SW_SHOW : SW_SHOWNOACTIVATE);
    if (takeKeys) SetForegroundWindow (native->h);
    UpdateWindow (native->h);
}

void WindowsWindow::hide()
{
    if (native->h != nullptr) ShowWindow (native->h, SW_HIDE);
}

bool WindowsWindow::isVisible() const { return native->h != nullptr && IsWindowVisible (native->h); }

void WindowsWindow::setTitle (const String& t)
{
    if (native->h != nullptr) SetWindowTextW (native->h, wide (t.toStdString()).c_str());
}

void WindowsWindow::setFrame (draw::Rect r)
{
    if (native->h == nullptr) return;
    const float s = native->scale;
    RECT outer { (LONG) std::lround (r.x * s), (LONG) std::lround (r.y * s), (LONG) std::lround (r.right() * s), (LONG) std::lround (r.bottom() * s) };
    AdjustWindowRectExForDpi (&outer, native->style, FALSE, native->exStyle, (UINT) std::lround (s * 96.0f));
    SetWindowPos (native->h, nullptr, outer.left, outer.top, outer.right - outer.left, outer.bottom - outer.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

draw::Rect WindowsWindow::frame() const
{
    if (native->h == nullptr) return { 0, 0, (float) native->width / native->scale, (float) native->height / native->scale };
    POINT origin { 0, 0 };
    ClientToScreen (native->h, &origin);
    RECT c;
    GetClientRect (native->h, &c);
    const float s = native->scale;
    return { (float) origin.x / s, (float) origin.y / s, (float) (c.right - c.left) / s, (float) (c.bottom - c.top) / s };
}

void WindowsWindow::setMenuShower (MenuShower s) { menuShower() = std::move (s); }

void WindowsWindow::redraw (draw::Rect r)
{
    native->dirty = unite (native->dirty, r);
    if (native->paintPosted) return;
    native->paintPosted = true;
    auto still = native->alive;
    messages::post ([this, still] { if (*still) paintWaiting(); });
}

void WindowsWindow::paintWaiting()
{
    native->paintPosted = false;
    auto area = native->dirty;
    native->dirty = {};
    if (area.empty() || native->rt == nullptr) return;
    auto* rt = native->rt.Get();
    const float s = native->scale;
    rt->BeginDraw();
    rt->SetTransform (D2D1::Matrix3x2F::Scale (s, s));
    // Whole pixels, so nothing is half cleared.
    const float x0 = std::floor (area.x * s) / s, y0 = std::floor (area.y * s) / s;
    const float x1 = std::ceil (area.right() * s) / s, y1 = std::ceil (area.bottom() * s) / s;
    rt->PushAxisAlignedClip (D2D1::RectF (x0, y0, x1, y1), D2D1_ANTIALIAS_MODE_ALIASED);
    rt->Clear (D2D1::ColorF (0, 0, 0, 0));
    {
        draw::D2DCanvas canvas (rt);
        own.paint (canvas, { x0, y0, x1 - x0, y1 - y0 });
    }
    rt->PopAxisAlignedClip();
    if (rt->EndDraw() == D2DERR_RECREATE_TARGET)
    {
        native->rt.Reset();
        const int w = native->width, h = native->height;
        native->width = native->height = 0;
        if (native->bitmap != nullptr) { SelectObject (native->memory, native->was); DeleteObject (native->bitmap); native->bitmap = nullptr; }
        native->sizeTo (w, h);
        redraw ({ 0, 0, (float) w / s, (float) h / s });
        return;
    }
    if (native->h != nullptr)
    {
        RECT r { (LONG) std::floor (area.x * s), (LONG) std::floor (area.y * s), (LONG) std::ceil (area.right() * s), (LONG) std::ceil (area.bottom() * s) };
        InvalidateRect (native->h, &r, FALSE);
    }
}

void WindowsWindow::drawNow() { paintWaiting(); }

std::vector<uint32_t> WindowsWindow::picture() const
{
    std::vector<uint32_t> out ((size_t) native->width * (size_t) native->height, 0);
    if (native->bits == nullptr) return out;
    GdiFlush();
    std::memcpy (out.data(), native->bits, out.size() * 4);   // BGRA bytes: 0xAARRGGBB words
    return out;
}

void WindowsWindow::cursorChanged (const Cursor& c)
{
    native->cursor = cursorFor (c.kind);
    POINT p;
    if (native->h != nullptr && GetCursorPos (&p) && WindowFromPoint (p) == native->h) SetCursor (native->cursor);
}

bool WindowsWindow::onScreen() const { return isVisible() && ! IsIconic (native->h); }

void WindowsWindow::showMenu (const Menu& menu, draw::Rect beside, const MenuShape& shape, std::function<void (int)> answer)
{
    if (! menuShower()) { if (answer) answer (0); return; }
    const auto o = screenOrigin();
    menuShower() (menu, { beside.x + o.x, beside.y + o.y, beside.w, beside.h }, shape, std::move (answer));
}

void WindowsWindow::framesWanted (bool on)
{
    if (on) native->frames.startTimerHz (60);
    else native->frames.stopTimer();
}

draw::Point WindowsWindow::screenOrigin() const
{
    const auto f = frame();
    return { f.x, f.y };
}

void WindowsWindow::movePointerTo (draw::Point p)
{
    if (native->h == nullptr) return;
    POINT at { (LONG) std::lround (p.x * native->scale), (LONG) std::lround (p.y * native->scale) };
    ClientToScreen (native->h, &at);
    SetCursorPos (at.x, at.y);
}

// JUCE's getTooltipBounds: beside the pointer, to its right and below unless
// past the screen's middle, kept on the screen.
void WindowsWindow::showTip (const String& words, draw::Point pointer)
{
    auto* look = ui::look();
    if (look == nullptr || words.isEmpty() || native->h == nullptr) { hideTip(); return; }
    const auto size = look->tipSize (words);
    const auto o = screenOrigin();
    const float s = native->scale;
    const float px = pointer.x + o.x, py = pointer.y + o.y;
    MONITORINFO m {};
    m.cbSize = sizeof (m);
    GetMonitorInfoW (MonitorFromWindow (native->h, MONITOR_DEFAULTTONEAREST), &m);
    const float sx = (float) m.rcWork.left / s, sy = (float) m.rcWork.top / s;
    const float sw = (float) (m.rcWork.right - m.rcWork.left) / s, sh = (float) (m.rcWork.bottom - m.rcWork.top) / s;
    float x = px > sx + sw / 2 ? px - (size.x + 12) : px + 24;
    float y = py > sy + sh / 2 ? py - (size.y + 6) : py + 6;
    x = std::clamp (x, sx, std::max (sx, sx + sw - size.x));
    y = std::clamp (y, sy, std::max (sy, sy + sh - size.y));
    native->tipState.words = words;
    native->tipState.scale = s;
    if (native->tip == nullptr)
        native->tip = CreateWindowExW (WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, tipClass, L"", WS_POPUP, 0, 0, 1, 1,
                                       native->h, nullptr, GetModuleHandleW (nullptr), &native->tipState);
    if (native->tip == nullptr) return;
    SetWindowPos (native->tip, HWND_TOPMOST, (int) std::lround (x * s), (int) std::lround (y * s),
                  (int) std::ceil (size.x * s), (int) std::ceil (size.y * s), SWP_NOACTIVATE | (onScreen() ? SWP_SHOWWINDOW : 0));
    InvalidateRect (native->tip, nullptr, FALSE);
}

void WindowsWindow::hideTip()
{
    native->tipState.words = {};
    if (native->tip != nullptr) ShowWindow (native->tip, SW_HIDE);
}

intptr_t WindowsWindow::handle (unsigned int message, uintptr_t wp, intptr_t lp)
{
    const auto w = (WPARAM) wp;
    const auto l = (LPARAM) lp;
    auto* h = native->h;
    switch (message)
    {
        case WM_GETOBJECT:
        {
            // A screen reader asking for the window: UI Automation's root, as JUCE's peer answered.
            if (native->access == nullptr) native->access = std::make_unique<WindowsAccess> (*this);
            intptr_t result = 0;
            if (native->access->answer (wp, lp, result)) return result;
            break;
        }
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint (h, &ps);
            if (native->memory != nullptr)
                BitBlt (dc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
                        native->memory, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
            EndPaint (h, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_SIZE:
        {
            const int pw = LOWORD (l), ph = HIWORD (l);
            if (pw > 0 && ph > 0 && (pw != native->width || ph != native->height))
            {
                native->sizeTo (pw, ph);
                own.setSize ((float) pw / native->scale, (float) ph / native->scale);
                redraw ({ 0, 0, (float) pw / native->scale, (float) ph / native->scale });
            }
            return 0;
        }
        case WM_ENTERSIZEMOVE: native->userSizing = true; break;
        case WM_EXITSIZEMOVE: native->userSizing = false; break;
        case WM_GETMINMAXINFO:
        {
            // As JUCE's: Kalibre may make a window any size, larger than the screen too
            // (Windows would keep it to the screen's); the least the content may be,
            // as its frame, holds only while it's resized by hand (JUCE's setResizeLimits).
            auto* info = (MINMAXINFO*) l;
            info->ptMaxTrackSize.x = info->ptMaxTrackSize.y = 32000;
            if (native->userSizing && (native->smallest.x > 0 || native->smallest.y > 0))
            {
                RECT outer { 0, 0, (LONG) std::lround (native->smallest.x * native->scale), (LONG) std::lround (native->smallest.y * native->scale) };
                AdjustWindowRectExForDpi (&outer, native->style, FALSE, native->exStyle, (UINT) std::lround (native->scale * 96.0f));
                info->ptMinTrackSize.x = outer.right - outer.left;
                info->ptMinTrackSize.y = outer.bottom - outer.top;
            }
            return 0;
        }
        case WM_DPICHANGED:
        {
            native->scale = (float) HIWORD (w) / 96.0f;
            const auto* r = (const RECT*) l;
            SetWindowPos (h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD (l) == HTCLIENT) { SetCursor (native->cursor); return TRUE; }
            break;
        case WM_MOUSEACTIVATE:
            if (! native->takesKeys) return MA_NOACTIVATE;
            break;
        case WM_SETFOCUS: own.activeChanged (true); return 0;
        case WM_KILLFOCUS: own.activeChanged (false); return 0;
        case WM_CLOSE:
            if (native->closable) { if (onClose) onClose(); else hide(); }
            return 0;
        case WM_SHOWWINDOW:
            if (w == FALSE) hideTip();
            break;
        case WM_MOUSEMOVE:
        {
            if (! native->tracking && h != nullptr)
            {
                TRACKMOUSEEVENT t { sizeof (t), TME_LEAVE, h, 0 };
                native->tracking = TrackMouseEvent (&t) != FALSE;
            }
            const int buttons = buttonsOf (w);
            if (buttons != 0) own.mouseDrag (native->pointOf (l), Modifiers (keysWith (w) | buttons), Native::now());
            else own.mouseMove (native->pointOf (l), Modifiers (keysWith (w)), Native::now());
            return 0;
        }
        case WM_MOUSELEAVE:
            native->tracking = false;
            if (GetCapture() != h) own.mouseLeft (Native::now());
            return 0;
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
        {
            int button = message == WM_LBUTTONDOWN ? Modifiers::leftButton : message == WM_RBUTTONDOWN ? Modifiers::rightButton
                       : message == WM_MBUTTONDOWN ? Modifiers::middleButton : (HIWORD (w) == XBUTTON1 ? Modifiers::back : Modifiers::forward);
            if (h != nullptr) SetCapture (h);
            own.mouseDown (native->pointOf (l), Modifiers (keysWith (w) | buttonsOf (w) | button), Native::now());
            return message == WM_XBUTTONDOWN ? TRUE : 0;
        }
        case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: case WM_XBUTTONUP:
        {
            if ((buttonsOf (w) == 0) && GetCapture() == h) ReleaseCapture();
            own.mouseUp (native->pointOf (l), Modifiers (keysWith (w)), Native::now());
            return message == WM_XBUTTONUP ? TRUE : 0;
        }
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
        {
            // JUCE's doMouseWheel: half the amount, over 256; sideways the other way.
            const float amount = std::clamp (0.5f * (float) (short) HIWORD (w), -1000.0f, 1000.0f);
            Wheel wh;
            if (message == WM_MOUSEWHEEL) wh.deltaY = amount / 256.0f;
            else wh.deltaX = amount / -256.0f;
            POINT p { GET_X_LPARAM (l), GET_Y_LPARAM (l) };   // on the screen
            if (h != nullptr) ScreenToClient (h, &p);
            own.wheel ({ (float) p.x / native->scale, (float) p.y / native->scale }, wh, Modifiers (keysWith (w)), Native::now());
            return 0;
        }
        case WM_KEYUP: case WM_SYSKEYUP:
            // Let go (JUCE's doKeyUp: handleKeyUpOrDown).
            kf::ui::noteKeyHeld (heldCodeOf (w), false, Modifiers (keysNow()));
            own.keyState (false);
            break;
        case WM_KEYDOWN: case WM_SYSKEYDOWN:
        {
            const int mods = keysNow();
            // Held, and told first (JUCE's doKeyDown: handleKeyUpOrDown, then the key).
            kf::ui::noteKeyHeld (heldCodeOf (w), true, Modifiers (mods));
            own.keyState (true);
            if (const int named = namedKey (w))
            {
                own.key (Key (named, Modifiers (mods)));
                return 0;
            }
            int code = 0;
            switch (w)
            {
                case VK_ESCAPE: code = Key::escape; break;
                case VK_RETURN: code = Key::enter; break;
                case VK_TAB: code = Key::tab; break;
                case VK_BACK: code = Key::backspace; break;
                default: break;
            }
            if (code != 0) { own.key (Key (code, Modifiers (mods))); return 0; }
            // With Ctrl or Alt, the key's own character and none typed (WM_CHAR's would be a control code).
            if ((mods & (Modifiers::ctrl | Modifiers::alt)) != 0 && ! ((mods & Modifiers::ctrl) && (mods & Modifiers::alt)))
            {
                const UINT plain = LOWORD (MapVirtualKeyW ((UINT) w, MAPVK_VK_TO_CHAR));
                if (plain != 0)
                {
                    const int c = (plain >= 'a' && plain <= 'z') ? (int) (plain - 'a' + 'A') : (int) plain;
                    if (own.key (Key (c, Modifiers (mods)))) return 0;
                }
            }
            break;
        }
        case WM_IME_SETCONTEXT:
            // What's composed is drawn in the text box, not in the system's own little window.
            if (own.typingTarget() != nullptr) return (intptr_t) DefWindowProcW (h, message, w, l & ~(LPARAM) ISC_SHOWUICOMPOSITIONWINDOW);
            break;
        case WM_IME_STARTCOMPOSITION:
            if (own.typingTarget() == nullptr) break;
            placeInputMethod();
            return 0;
        case WM_IME_COMPOSITION:
        {
            if (own.typingTarget() == nullptr) break;
            HIMC c = ImmGetContext (h);
            if (c == nullptr) break;
            if ((l & GCS_RESULTSTR) != 0) imeDone (readComposition (c, GCS_RESULTSTR));
            if ((l & GCS_COMPSTR) != 0)
            {
                const int caret = (l & GCS_CURSORPOS) != 0 ? (int) LOWORD (ImmGetCompositionStringW (c, GCS_CURSORPOS, nullptr, 0)) : -1;
                imeComposing (readComposition (c, GCS_COMPSTR), caret);
            }
            ImmReleaseContext (h, c);
            placeInputMethod();
            return 0;
        }
        case WM_IME_ENDCOMPOSITION:
            if (own.typingTarget() == nullptr) break;
            if (auto* t = own.typingTarget()) t->underline ({});
            native->composeLength = 0;
            return 0;
        case WM_SYSCHAR:
            if ((keysNow() & Modifiers::alt) != 0) return 0;   // already sent as a key, as JUCE's
            break;
        case WM_CHAR:
        {
            const int mods = keysNow();
            char32_t c = (char32_t) w;
            if (c >= 0xd800 && c <= 0xdbff) { native->highSurrogate = (char16_t) c; return 0; }
            if (c >= 0xdc00 && c <= 0xdfff && native->highSurrogate != 0)
            {
                c = 0x10000 + (((char32_t) native->highSurrogate - 0xd800) << 10) + (c - 0xdc00);
                native->highSurrogate = 0;
            }
            if (c < 0x20 || c == 0x7f) return 0;   // Escape, Return, Tab, Backspace and Ctrl's codes came as keys
            if ((mods & Modifiers::ctrl) && ! (mods & Modifiers::alt)) return 0;
            // The system's typing first for a text box, then the views, as the Mac's.
            if (auto* t = own.typingTarget()) { t->type (utf8Of (c)); return 0; }
            int code = (c >= 'a' && c <= 'z') ? (int) (c - 'a' + 'A') : (int) c;
            if (c >= '0' && c <= '9')
                switch ((l >> 16) & 0xff)   // a number pad's, by its scan code (JUCE's doKeyChar)
                {
                    case 0x52: case 0x4f: case 0x50: case 0x51: case 0x4b: case 0x4c: case 0x4d: case 0x47: case 0x48: case 0x49:
                        code = Key::numberPad0 + (int) (c - '0');
                        break;
                    default: break;
                }
            own.key (Key (code, Modifiers (mods), c));
            return 0;
        }
        default: break;
    }
    return (intptr_t) DefWindowProcW (h, message, w, l);
}

} // namespace kf::ui
