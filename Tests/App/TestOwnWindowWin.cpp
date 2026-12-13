// A window of Kalibre's own on Windows (0197, layer 6): kf::ui::WindowsWindow,
// sent Windows' own mouse, key and character messages (SendMessage to its
// window, as the system's message loop hands them on), never shown, so nothing
// on the screen moves or loses the keys.

#include "Check.h"
#include "TextBox.h"
#include "Theme.h"
#include "UiJuce.h"

#if JUCE_WINDOWS
#include "DrawWin.h"
#include "WindowWin.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <ole2.h>
#include <shlobj.h>

#include <cmath>

#include <cstring>
#include <string>
#include <vector>

namespace
{
struct Logged : kf::ui::View
{
    Logged (std::string n, std::vector<std::string>& l) : name (std::move (n)), log (l) {}
    std::string name;
    std::vector<std::string>& log;
    std::string at (const kf::ui::Mouse& m) { return name + " " + std::to_string ((int) std::lround (m.position.x)) + "," + std::to_string ((int) std::lround (m.position.y)); }
    void mouseDown (const kf::ui::Mouse& m) override { log.push_back ("down " + at (m) + (m.mods.isRightButtonDown() ? " right" : "") + (m.mods.isShiftDown() ? " shift" : "")); }
    void mouseDrag (const kf::ui::Mouse& m) override { log.push_back ("drag " + at (m)); }
    void mouseUp (const kf::ui::Mouse& m) override { log.push_back ("up " + at (m)); }
    void mouseWheel (const kf::ui::Mouse& m, const kf::ui::Wheel& w) override
    {
        log.push_back ("wheel " + at (m) + " " + std::to_string ((int) std::lround (w.deltaY * 256)));
    }
    void paint (kf::draw::Canvas& c) override { c.setColour (kf::draw::Colour (colour)); c.fillRect (localBounds()); }
    uint32_t colour = 0xff336699;
};

struct Sender
{
    kf::ui::WindowsWindow& w;
    HWND h = (HWND) w.hwnd();
    float s = w.scale();

    LPARAM at (float x, float y) const { return MAKELPARAM ((int) std::lround (x * s), (int) std::lround (y * s)); }
    void mouse (UINT message, WPARAM keys, float x, float y) { SendMessageW (h, message, keys, at (x, y)); }
    void wheel (short amount, float x, float y)
    {
        POINT p { (LONG) std::lround (x * s), (LONG) std::lround (y * s) };
        ClientToScreen (h, &p);
        SendMessageW (h, WM_MOUSEWHEEL, MAKEWPARAM (0, (WORD) amount), MAKELPARAM (p.x, p.y));
    }
    void typed (wchar_t c) { SendMessageW (h, WM_CHAR, (WPARAM) c, 1); }
    void key (WPARAM vk) { SendMessageW (h, WM_KEYDOWN, vk, 1); }
};
} // namespace

TEST ("ui (0197, layer 6): a window of Kalibre's own on Windows takes Windows' mouse, wheel, keys and typing to its views, and draws them as Windows' own drawing does")
{
    std::vector<std::string> log;
    Logged root ("root", log), a ("a", log);
    root.colour = 0xff202830;
    kf::ui::TextBox box;
    root.add (a);
    root.add (box);
    a.setBounds ({ 20, 30, 100, 40 });
    box.setBounds ({ 20, 100, 200, 24 });
    kf::ui::WindowsWindow::Options o;
    o.title = "Kalibre's own";
    o.frame = { 200, 200, 320, 160 };
    kf::ui::WindowsWindow win (root, o);   // never shown
    CHECK (win.hwnd() != nullptr);
    if (win.hwnd() == nullptr) return;
    CHECK (std::abs (win.window().width() - 320.0f) < 1.0f && std::abs (win.window().height() - 160.0f) < 1.0f);
    Sender s { win };

    // The mouse: the window's pixels become the view's points (from its top left).
    s.mouse (WM_LBUTTONDOWN, MK_LBUTTON | MK_SHIFT, 30, 40);
    s.mouse (WM_MOUSEMOVE, MK_LBUTTON, 60, 55);
    s.mouse (WM_LBUTTONUP, 0, 60, 55);
    s.mouse (WM_RBUTTONDOWN, MK_RBUTTON, 25, 35);
    s.mouse (WM_RBUTTONUP, 0, 25, 35);
    const std::vector<std::string> want { "down a 10,10 shift", "drag a 40,25", "up a 40,25", "down a 5,5 right", "up a 5,5" };
    CHECK_EQ (log.size(), want.size());
    for (size_t i = 0; i < std::min (log.size(), want.size()); ++i) CHECK_EQ (log[i], want[i]);

    // A wheel's notch (the system's 120), as JUCE sized it: half of it, over 256.
    log.clear();
    s.wheel (120, 30, 140);
    s.wheel (-120, 30, 140);
    CHECK_EQ (log.size(), (size_t) 2);
    if (log.size() == 2)
    {
        CHECK_EQ (log[0], std::string ("wheel root 30,140 60"));
        CHECK_EQ (log[1], std::string ("wheel root 30,140 -60"));
    }

    // The keys: a click on the text box gives it them; the system's characters type into it.
    s.mouse (WM_LBUTTONDOWN, MK_LBUTTON, 30, 110);
    s.mouse (WM_LBUTTONUP, 0, 30, 110);
    CHECK (win.window().focused() == &box);
    CHECK (win.window().typingTarget() == &box);
    for (wchar_t c : std::wstring (L"Cello")) s.typed (c);
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (box.getText(), kf::String ("Cello"));
    // A key that types nothing goes to the box as a key: the caret left.
    s.key (VK_LEFT);
    CHECK_EQ (box.getCaretPosition(), 4);
    // Ctrl-A, Command on Windows: everything chosen. Ctrl held for this thread only.
    BYTE keys[256] {}, held[256] {};
    GetKeyboardState (keys);
    std::memcpy (held, keys, sizeof (held));
    held[VK_CONTROL] = 0x80;
    SetKeyboardState (held);
    s.key ('A');
    SetKeyboardState (keys);
    CHECK (box.getHighlightedRegion() == (kf::ui::TextInput::Range { 0, 5 }));

    // The input method (Japanese here): what it composes typed in place of what's
    // chosen and underlined, then what it settles on put in its place.
    const kf::String ka (std::string ("\xe3\x81\x8b")), kan (std::string ("\xe3\x81\x8b\xe3\x82\x93")), kanji (std::string ("\xe6\xbc\xa2"));
    win.imeComposing (ka);
    CHECK_EQ (box.getText(), ka);
    win.imeComposing (kan, 2);
    CHECK_EQ (box.getText(), kan);
    CHECK (win.isComposing());
    CHECK_EQ (box.underlined().size(), (size_t) 1);
    if (box.underlined().size() == 1) CHECK (box.underlined()[0] == (kf::ui::TextInput::Range { 0, 2 }));
    CHECK_EQ (box.getCaretPosition(), 2);
    win.imeDone (kanji);
    CHECK_EQ (box.getText(), kanji);
    CHECK (box.underlined().empty());
    CHECK (! win.isComposing());
    // Typing after it goes on from it, as ever.
    s.typed (L'!');
    CHECK_EQ (box.getText(), kanji + kf::String ("!"));

    // Drawn: what the window keeps is Windows' own drawing of the window, pixel for pixel.
    win.window().content().repaint();
    win.drawNow();
    const auto shown = win.picture();
    const float scale = win.scale();
    const auto want2 = kf::draw::windowsPicture (320, 160, scale, [&] (kf::draw::Canvas& c) { win.window().paint (c, { 0, 0, 320, 160 }); });
    int apart = 0;
    for (size_t i = 0; i < std::min (shown.size(), want2.size()); ++i)
    {
        int most = 0;
        for (int sh = 0; sh < 32; sh += 8) most = std::max (most, std::abs ((int) ((shown[i] >> sh) & 0xff) - (int) ((want2[i] >> sh) & 0xff)));
        if (most > 8) ++apart;
    }
    std::printf ("    drawn at %.2f pixels a point: %d pixels apart from Windows' own drawing of the window\n", scale, apart);
    CHECK_EQ (shown.size(), want2.size());
    CHECK (apart < (int) shown.size() / 200);
}

TEST ("ui (0197, layer 6): the tip in a window of Kalibre's own on Windows: a window of its own after the pointer rests, its size the look's, gone on a press")
{
    kal::theme::LookAndFeel look;
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    {
        std::vector<std::string> log;
        Logged root ("root", log), a ("a", log);
        root.add (a);
        a.setBounds ({ 20, 30, 100, 40 });
        a.setTooltip ("Plays from the start of the arrangement.");
        kf::ui::WindowsWindow::Options o;
        o.frame = { 200, 200, 320, 160 };
        kf::ui::WindowsWindow win (root, o);   // never shown, so nor is its tip
        Sender s { win };
        s.mouse (WM_MOUSEMOVE, 0, 40, 50);
        uint32_t t = 100000;
        win.window().tipCheck (t);
        CHECK (win.tipWindow() == nullptr);
        win.window().tipCheck (t += 700);
        CHECK_EQ (win.window().tipShowing(), kf::String ("Plays from the start of the arrangement."));
        CHECK (win.tipWindow() == nullptr);   // made, but not shown: its window isn't
        s.mouse (WM_LBUTTONDOWN, MK_LBUTTON, 40, 50);
        win.window().tipCheck (t += 123);
        CHECK (win.window().tipShowing().isEmpty());
        s.mouse (WM_LBUTTONUP, 0, 40, 50);
    }
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}
namespace
{
// What Explorer hands a drop target: files, as CF_HDROP (the test's own, never the clipboard's).
struct DraggedFiles : IDataObject
{
    LONG refs = 1;
    std::wstring names;   // each ending in 0, the list in another
    explicit DraggedFiles (std::initializer_list<const wchar_t*> files)
    {
        for (auto* f : files) { names += f; names += L'\0'; }
        names += L'\0';
    }
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        if (id == __uuidof (IUnknown) || id == __uuidof (IDataObject)) { *out = static_cast<IDataObject*> (this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG) InterlockedIncrement (&refs); }
    ULONG STDMETHODCALLTYPE Release() override { return (ULONG) InterlockedDecrement (&refs); }   // on the test's stack
    HRESULT STDMETHODCALLTYPE GetData (FORMATETC* f, STGMEDIUM* m) override
    {
        if (f->cfFormat != CF_HDROP || ! (f->tymed & TYMED_HGLOBAL)) return DV_E_FORMATETC;
        const SIZE_T bytes = sizeof (DROPFILES) + names.size() * sizeof (wchar_t);
        HGLOBAL g = GlobalAlloc (GHND, bytes);
        auto* d = (DROPFILES*) GlobalLock (g);
        d->pFiles = sizeof (DROPFILES);
        d->fWide = TRUE;
        std::memcpy ((char*) d + sizeof (DROPFILES), names.data(), names.size() * sizeof (wchar_t));
        GlobalUnlock (g);
        m->tymed = TYMED_HGLOBAL;
        m->hGlobal = g;
        m->pUnkForRelease = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDataHere (FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE QueryGetData (FORMATETC* f) override { return f->cfFormat == CF_HDROP ? S_OK : DV_E_FORMATETC; }
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc (FORMATETC*, FORMATETC* out) override { out->ptd = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetData (FORMATETC*, STGMEDIUM*, BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc (DWORD, IEnumFORMATETC**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DAdvise (FORMATETC*, DWORD, IAdviseSink*, DWORD*) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE DUnadvise (DWORD) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE EnumDAdvise (IEnumSTATDATA**) override { return OLE_E_ADVISENOTSUPPORTED; }
};
} // namespace

TEST ("ui (0197, layer 6): files dragged from Explorer onto a window of Kalibre's own on Windows go to the view that takes them, as JUCE's peer sent them")
{
    std::vector<std::string> log;
    struct Files : Logged, kf::ui::FileDropTarget
    {
        using Logged::Logged;
        bool interestedInFiles (const std::vector<kf::String>& f) override { return ! f.empty() && f[0].endsWithIgnoreCase (".wav"); }
        void fileDragEnter (const std::vector<kf::String>&, kf::draw::Point p) override { log.push_back ("enter " + std::to_string ((int) p.x) + "," + std::to_string ((int) p.y)); }
        void fileDragExit (const std::vector<kf::String>&) override { log.push_back ("left"); }
        void filesDropped (const std::vector<kf::String>& f, kf::draw::Point p) override
        {
            log.push_back ("dropped " + f[0].toStdString() + " " + std::to_string ((int) p.x) + "," + std::to_string ((int) p.y));
        }
    };
    Logged root ("root", log);
    Files lane ("lane", log);
    root.add (lane);
    lane.setBounds ({ 20, 30, 200, 60 });
    kf::ui::WindowsWindow::Options o;
    o.frame = { 200, 200, 320, 160 };
    kf::ui::WindowsWindow win (root, o);   // never shown
    auto* target = (IDropTarget*) win.dropTarget();
    CHECK (target != nullptr);
    if (target == nullptr) return;
    const float s = win.scale();
    auto at = [&] (float x, float y)
    {
        POINT p { (LONG) std::lround (x * s), (LONG) std::lround (y * s) };
        ClientToScreen ((HWND) win.hwnd(), &p);
        return POINTL { p.x, p.y };
    };
    DraggedFiles kick { L"C:\\Music\\kick.wav" };
    DWORD effect = DROPEFFECT_COPY;
    CHECK (SUCCEEDED (target->DragEnter (&kick, 0, at (50, 50), &effect)));
    CHECK_EQ (effect, (DWORD) DROPEFFECT_COPY);
    effect = DROPEFFECT_COPY;
    target->DragOver (0, at (300, 150), &effect);   // past the lane: nothing takes it
    CHECK_EQ (effect, (DWORD) DROPEFFECT_NONE);
    effect = DROPEFFECT_COPY;
    target->DragOver (0, at (60, 55), &effect);
    CHECK_EQ (effect, (DWORD) DROPEFFECT_COPY);
    effect = DROPEFFECT_COPY;
    target->Drop (&kick, 0, at (60, 55), &effect);
    CHECK_EQ (effect, (DWORD) DROPEFFECT_COPY);
    kf::messages::runDispatchLoopUntil (20);
    const std::vector<std::string> want { "enter 30,20", "left", "enter 40,25", "dropped C:\\Music\\kick.wav 40,25" };
    CHECK_EQ (log.size(), want.size());
    for (size_t i = 0; i < std::min (log.size(), want.size()); ++i) CHECK_EQ (log[i], want[i]);
    // Not a sound: refused.
    log.clear();
    DraggedFiles notes { L"C:\\Music\\notes.txt" };
    effect = DROPEFFECT_COPY;
    target->DragEnter (&notes, 0, at (50, 50), &effect);
    CHECK_EQ (effect, (DWORD) DROPEFFECT_NONE);
    target->DragLeave();
    CHECK (log.empty());
}

TEST ("ui (0197, layer 6): a window of Kalibre's own on Windows goes full screen and back, and shows its menus beside the view, where the app's menus are shown")
{
    std::vector<std::string> log;
    Logged root ("root", log);
    kf::ui::WindowsWindow::Options o;
    o.frame = { 200, 200, 320, 160 };
    kf::ui::WindowsWindow win (root, o);   // never shown
    auto* h = (HWND) win.hwnd();
    MONITORINFO m {};
    m.cbSize = sizeof (m);
    GetMonitorInfoW (MonitorFromWindow (h, MONITOR_DEFAULTTONEAREST), &m);
    const float s = win.scale();
    win.setFullScreen (true);
    CHECK (win.isFullScreen());
    CHECK (std::abs (win.window().width() - (float) (m.rcMonitor.right - m.rcMonitor.left) / s) < 1.0f);
    CHECK (std::abs (win.window().height() - (float) (m.rcMonitor.bottom - m.rcMonitor.top) / s) < 1.0f);
    CHECK ((GetWindowLongPtrW (h, GWL_STYLE) & WS_CAPTION) != WS_CAPTION);   // no frame
    win.setFullScreen (false);
    CHECK (! win.isFullScreen());
    CHECK (std::abs (win.window().width() - 320.0f) < 1.0f && std::abs (win.window().height() - 160.0f) < 1.0f);
    const auto f = win.frame();
    CHECK (std::abs (f.x - 200.0f) < 1.0f && std::abs (f.y - 200.0f) < 1.0f);

    // A menu beside a view: on the screen, the window's place added, answered once.
    kf::draw::Rect shownAt;
    int answered = -1;
    kf::ui::WindowsWindow::setMenuShower ([&] (const kf::ui::Menu& menu, kf::draw::Rect area, const kf::ui::MenuShape&, std::function<void (int)> answer)
    {
        shownAt = area;
        CHECK_EQ (menu.getNumItems(), 2);
        answer (2);
    });
    kf::ui::Menu menu;
    menu.addItem (1, "Cut");
    menu.addItem (2, "Copy");
    win.showMenu (menu, { 10, 20, 30, 40 }, {}, [&] (int r) { answered = r; });
    CHECK_EQ (answered, 2);
    CHECK (std::abs (shownAt.x - (f.x + 10.0f)) < 1.0f && std::abs (shownAt.y - (f.y + 20.0f)) < 1.0f);
    CHECK_EQ (shownAt.w, 30.0f);
    // The app's again, as Theme.cpp sets it.
    kf::ui::WindowsWindow::setMenuShower ([] (const kf::ui::Menu& m, kf::draw::Rect area, const kf::ui::MenuShape&, std::function<void (int)> answer)
    {
        kal::uikf::showAt (m, juce::Rectangle<float> (area.x, area.y, area.w, area.h).getSmallestIntegerContainer(), std::move (answer));
    });
}
#endif
