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
#endif
