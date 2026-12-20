// A window of Kalibre's own on Linux (0197, layer 6): kf::ui::LinuxWindow, sent
// X11's own mouse and key events (XSendEvent to its window) and read as the
// message thread reads them, never shown. Under xvfb on CI; with no X server
// (DISPLAY unset) it says so and stops.

#include "Check.h"
#include "TextBox.h"
#include "Theme.h"
#include "TheLook.h"
#include "References.h"
#include "Uikf.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "UiJuce.h"
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#if KF_HAS_OWN_WINDOW_LINUX
#include "DrawLinux.h"
#include "WindowLinux.h"

#include <string>
#include <vector>

// X11's own names last.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>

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

// X11's events, sent to the window's own program (an empty mask: the one that made it).
struct Sender
{
    kf::ui::LinuxWindow& w;
    Display* d = (Display*) w.xDisplay();
    ::Window win = (::Window) w.xWindow();
    float s = w.scale();   // the places below are points; X11's are pixels
    ::Time time = 1000;
    int px (int points) const { return (int) std::lround ((float) points * s); }

    void send (XEvent& e)
    {
        e.xany.window = win;
        e.xany.display = d;
        e.xany.send_event = True;
        XSendEvent (d, win, False, 0, &e);
        w.dispatchPending();
    }
    void button (int type, unsigned int which, int x, int y, unsigned int state, ::Time t)
    {
        XEvent e {};
        e.type = type;
        e.xbutton.button = which;
        e.xbutton.x = px (x);
        e.xbutton.y = px (y);
        e.xbutton.state = state;
        e.xbutton.time = t;
        e.xbutton.same_screen = True;
        send (e);
    }
    void motion (int x, int y, unsigned int state, ::Time t)
    {
        XEvent e {};
        e.type = MotionNotify;
        e.xmotion.x = px (x);
        e.xmotion.y = px (y);
        e.xmotion.state = state;
        e.xmotion.time = t;
        e.xmotion.same_screen = True;
        send (e);
    }
    void key (KeySym sym, unsigned int state)
    {
        XEvent e {};
        e.type = KeyPress;
        e.xkey.keycode = XKeysymToKeycode (d, sym);
        e.xkey.state = state;
        e.xkey.time = ++time;
        e.xkey.same_screen = True;
        send (e);
    }
};
} // namespace

TEST ("ui (0197, layer 6): a window of Kalibre's own on Linux takes X11's mouse, wheel, keys and typing to its views, and draws them as Linux's own drawing does")
{
    std::vector<std::string> log;
    Logged root ("root", log), a ("a", log);
    root.colour = 0xff202830;
    kf::ui::TextBox box;
    root.add (a);
    root.add (box);
    a.setBounds ({ 20, 30, 100, 40 });
    box.setBounds ({ 20, 100, 200, 24 });
    kf::ui::LinuxWindow::Options o;
    o.title = "Kalibre's own";
    o.frame = { 200, 200, 320, 160 };
    kf::ui::LinuxWindow xw (root, o);   // never shown
    if (! xw.isConnected())
    {
        std::printf ("    no X server (DISPLAY unset): not tried\n");
        return;
    }
    CHECK (xw.window().width() == 320.0f && xw.window().height() == 160.0f);
    Sender s { xw };

    // The mouse: X11's places are the view's own, from the window's top left.
    s.button (ButtonPress, Button1, 30, 40, ShiftMask, 1000);
    s.motion (60, 55, Button1Mask, 1100);
    s.button (ButtonRelease, Button1, 60, 55, Button1Mask, 1200);
    s.button (ButtonPress, Button3, 25, 35, 0, 2000);
    s.button (ButtonRelease, Button3, 25, 35, Button3Mask, 2100);
    const std::vector<std::string> want { "down a 10,10 shift", "drag a 40,25", "up a 40,25", "down a 5,5 right", "up a 5,5" };
    CHECK_EQ (log.size(), want.size());
    for (size_t i = 0; i < std::min (log.size(), want.size()); ++i) CHECK_EQ (log[i], want[i]);

    // A wheel's notch, as JUCE sized it on Linux (50/256), up; and down.
    log.clear();
    s.button (ButtonPress, Button4, 30, 140, 0, 2500);
    s.button (ButtonRelease, Button4, 30, 140, 0, 2501);
    s.button (ButtonPress, Button5, 30, 140, 0, 2600);
    CHECK_EQ (log.size(), (size_t) 2);
    if (log.size() == 2)
    {
        CHECK_EQ (log[0], std::string ("wheel root 30,140 50"));
        CHECK_EQ (log[1], std::string ("wheel root 30,140 -50"));
    }

    // The keys: a click on the text box gives it them; X11's keys type into it
    // (through the input method when one answers, as plain keys are).
    std::printf ("    an input method: %s\n", xw.hasInputMethod() ? "yes" : "no");
    s.button (ButtonPress, Button1, 30, 110, 0, 3000);
    s.button (ButtonRelease, Button1, 30, 110, Button1Mask, 3050);
    CHECK (xw.window().focused() == &box);
    CHECK (xw.window().typingTarget() == &box);
    s.key (XK_c, ShiftMask);
    for (KeySym k : { XK_e, XK_l, XK_l, XK_o }) s.key (k, 0);
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (box.getText(), kf::String ("Cello"));
    // A key that types nothing goes to the box as a key: the caret left.
    s.key (XK_Left, 0);
    CHECK_EQ (box.getCaretPosition(), 4);
    // Ctrl-A, Command on Linux: everything chosen.
    s.key (XK_a, ControlMask);
    CHECK (box.getHighlightedRegion() == (kf::ui::TextInput::Range { 0, 5 }));

    // Drawn: what the window keeps is Linux's own drawing of the window, pixel for pixel.
    xw.window().content().repaint();
    xw.drawNow();
    const auto shown = xw.picture();
    const auto want2 = kf::draw::linuxPicture (320, 160, xw.scale(), [&] (kf::draw::Canvas& c) { xw.window().paint (c, { 0, 0, 320, 160 }); });
    int apart = 0;
    for (size_t i = 0; i < std::min (shown.size(), want2.size()); ++i)
        if (shown[i] != want2[i]) ++apart;
    std::printf ("    drawn 320x160 at %.2f pixels a point: %d pixels apart from Linux's own drawing of the window\n", xw.scale(), apart);
    CHECK_EQ (shown.size(), want2.size());
    CHECK (apart < (int) shown.size() / 200);
}

TEST ("ui (0197, layer 6): the tip in a window of Kalibre's own on Linux: a window of its own after the pointer rests, its size the look's, gone on a press")
{
    kal::testing::TheLook the;
    auto& look = the.look;
    {
        std::vector<std::string> log;
        Logged root ("root", log), a ("a", log);
        root.add (a);
        a.setBounds ({ 20, 30, 100, 40 });
        a.setTooltip ("Plays from the start of the arrangement.");
        kf::ui::LinuxWindow::Options o;
        o.frame = { 200, 200, 320, 160 };
        kf::ui::LinuxWindow xw (root, o);   // never shown, so nor is its tip
        if (! xw.isConnected())
        {
            std::printf ("    no X server (DISPLAY unset): not tried\n");
        }
        else
        {
            Sender s { xw };
            s.motion (40, 50, 0, 1000);
            uint32_t t = 100000;
            xw.window().tipCheck (t);
            CHECK (xw.tipWindow() == 0);
            xw.window().tipCheck (t += 700);
            CHECK (xw.tipWindow() != 0);
            if (const auto tip = (::Window) xw.tipWindow())
            {
                XWindowAttributes at {};
                XGetWindowAttributes ((Display*) xw.xDisplay(), tip, &at);
                const auto size = look.tipSize ("Plays from the start of the arrangement.");
                CHECK_EQ (at.width, (int) std::ceil (size.x));
                CHECK_EQ (at.height, (int) std::ceil (size.y));
                CHECK (at.override_redirect);
                CHECK (at.map_state == IsUnmapped);
            }
            s.button (ButtonPress, Button1, 40, 50, 0, 2000);
            xw.window().tipCheck (t += 123);
            CHECK (xw.window().tipShowing().isEmpty());
            CHECK (xw.tipWindow() == 0);
            s.button (ButtonRelease, Button1, 40, 50, Button1Mask, 2100);
        }
    }
}

// Another program dragging files in: a source window of its own, on a
// connection of its own, answering as a file manager does (XDND, version 5).
TEST ("ui (0197, layer 6): files dragged from a file manager onto a window of Kalibre's own on Linux go to the view that takes them, as JUCE's peer sent them")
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
    kf::ui::LinuxWindow::Options o;
    o.frame = { 200, 200, 320, 160 };
    kf::ui::LinuxWindow xw (root, o);   // never shown
    if (! xw.isConnected())
    {
        std::printf ("    no X server (DISPLAY unset): not tried\n");
        return;
    }
    Display* fm = XOpenDisplay (nullptr);   // the file manager's own connection
    CHECK (fm != nullptr);
    if (fm == nullptr) return;
    const auto target = (::Window) xw.xWindow();
    const ::Window root0 = RootWindow (fm, DefaultScreen (fm));
    const ::Window source = XCreateSimpleWindow (fm, root0, 0, 0, 10, 10, 0, 0, 0);
    auto atom = [&] (const char* n) { return XInternAtom (fm, n, False); };
    const Atom selection = atom ("XdndSelection"), uriList = atom ("text/uri-list");
    {
        Atom actual = 0;
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        XGetWindowProperty (fm, target, atom ("XdndAware"), 0, 1, False, XA_ATOM, &actual, &format, &count, &left, &data);
        CHECK (data != nullptr && count == 1 && *(Atom*) data == 5);
        if (data != nullptr) XFree (data);
    }
    XSetSelectionOwner (fm, selection, source, CurrentTime);
    std::string files = "file:///Music/kick%20drum.wav\r\n";
    int status = -1, finished = -1;
    // Each side takes its turn: Kalibre reads its messages, the file manager answers its own.
    auto turns = [&]
    {
        for (int i = 0; i < 6; ++i)
        {
            XSync (fm, False);
            xw.dispatchPending();
            XSync (fm, False);
            while (XPending (fm) > 0)
            {
                XEvent e;
                XNextEvent (fm, &e);
                if (e.type == SelectionRequest)
                {
                    const auto& r = e.xselectionrequest;
                    XChangeProperty (fm, r.requestor, r.property, r.target, 8, PropModeReplace, (const unsigned char*) files.data(), (int) files.size());
                    XEvent n {};
                    n.xselection.type = SelectionNotify;
                    n.xselection.requestor = r.requestor;
                    n.xselection.selection = r.selection;
                    n.xselection.target = r.target;
                    n.xselection.property = r.property;
                    n.xselection.time = r.time;
                    XSendEvent (fm, r.requestor, False, NoEventMask, &n);
                }
                else if (e.type == ClientMessage && e.xclient.message_type == atom ("XdndStatus")) status = (int) (e.xclient.data.l[1] & 1);
                else if (e.type == ClientMessage && e.xclient.message_type == atom ("XdndFinished")) finished = (int) (e.xclient.data.l[1] & 1);
            }
        }
    };
    auto send = [&] (const char* what, long l1, long l2)
    {
        XEvent e {};
        e.xclient.type = ClientMessage;
        e.xclient.display = fm;
        e.xclient.window = target;
        e.xclient.message_type = atom (what);
        e.xclient.format = 32;
        e.xclient.data.l[0] = (long) source;
        e.xclient.data.l[1] = l1;
        e.xclient.data.l[2] = l2;
        XSendEvent (fm, target, False, NoEventMask, &e);
        turns();
    };
    auto rootPlace = [&] (int x, int y)
    {
        int rx = 0, ry = 0;
        ::Window child = 0;
        XTranslateCoordinates (fm, target, root0, (int) std::lround (x * xw.scale()), (int) std::lround (y * xw.scale()), &rx, &ry, &child);
        return (long) (((unsigned long) rx << 16) | (unsigned long) ry);
    };
    send ("XdndEnter", 5L << 24, (long) uriList);
    send ("XdndPosition", 0, rootPlace (50, 50));
    CHECK_EQ (status, 1);
    send ("XdndPosition", 0, rootPlace (300, 150));   // past the lane: nothing takes it
    CHECK_EQ (status, 0);
    send ("XdndPosition", 0, rootPlace (60, 55));
    CHECK_EQ (status, 1);
    send ("XdndDrop", 0, CurrentTime);
    CHECK_EQ (finished, 1);
    kf::messages::runDispatchLoopUntil (20);
    const std::vector<std::string> want { "enter 30,20", "left", "enter 40,25", "dropped /Music/kick drum.wav 40,25" };
    CHECK_EQ (log.size(), want.size());
    for (size_t i = 0; i < std::min (log.size(), want.size()); ++i) CHECK_EQ (log[i], want[i]);
    // Not a sound: refused.
    log.clear();
    files = "file:///Music/notes.txt\r\n";
    send ("XdndEnter", 5L << 24, (long) uriList);
    send ("XdndPosition", 0, rootPlace (50, 50));
    CHECK_EQ (status, 0);
    send ("XdndLeave", 0, 0);
    CHECK (log.empty());
    XDestroyWindow (fm, source);
    XCloseDisplay (fm);
}

TEST ("ui (0197, layer 6): a window of Kalibre's own on Linux goes full screen and back, and shows its menus beside the view, where the app's menus are shown")
{
    std::vector<std::string> log;
    Logged root ("root", log);
    kf::ui::LinuxWindow::Options o;
    o.frame = { 200, 200, 320, 160 };
    kf::ui::LinuxWindow xw (root, o);   // never shown
    if (! xw.isConnected())
    {
        std::printf ("    no X server (DISPLAY unset): not tried\n");
        return;
    }
    auto* d = (Display*) xw.xDisplay();
    const int screen = DefaultScreen (d);
    const float sw = (float) DisplayWidth (d, screen) / xw.scale(), sh = (float) DisplayHeight (d, screen) / xw.scale();
    xw.setFullScreen (true);
    xw.dispatchPending();
    CHECK (xw.isFullScreen());
    CHECK_EQ (xw.window().width(), sw);
    CHECK_EQ (xw.window().height(), sh);
    {
        // The window manager told, as JUCE told it.
        Atom actual = 0;
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        XGetWindowProperty (d, (::Window) xw.xWindow(), XInternAtom (d, "_NET_WM_STATE", False), 0, 8, False, XA_ATOM, &actual, &format, &count, &left, &data);
        CHECK (data != nullptr && count == 1 && *(Atom*) data == XInternAtom (d, "_NET_WM_STATE_FULLSCREEN", False));
        if (data != nullptr) XFree (data);
    }
    xw.setFullScreen (false);
    xw.dispatchPending();
    CHECK (! xw.isFullScreen());
    CHECK_EQ (xw.window().width(), 320.0f);
    CHECK_EQ (xw.window().height(), 160.0f);
    const auto f = xw.frame();
    CHECK_EQ (f.x, 200.0f);
    CHECK_EQ (f.y, 200.0f);

    // A menu beside a view: on the screen, the window's place added, answered once.
    kf::draw::Rect shownAt;
    int answered = -1;
    kf::ui::LinuxWindow::setMenuShower ([&] (const kf::ui::Menu& m, kf::draw::Rect area, const kf::ui::MenuShape&, std::function<void (int)> answer)
    {
        shownAt = area;
        CHECK_EQ (m.getNumItems(), 2);
        answer (2);
    });
    kf::ui::Menu menu;
    menu.addItem (1, "Cut");
    menu.addItem (2, "Copy");
    xw.showMenu (menu, { 10, 20, 30, 40 }, {}, [&] (int r) { answered = r; });
    CHECK_EQ (answered, 2);
    CHECK_EQ (shownAt.x, 210.0f);
    CHECK_EQ (shownAt.y, 220.0f);
    CHECK_EQ (shownAt.w, 30.0f);
    // The app's again, as Theme.cpp sets it.
    kf::ui::LinuxWindow::setMenuShower ([] (const kf::ui::Menu& m, kf::draw::Rect area, const kf::ui::MenuShape&, std::function<void (int)> answer)
    {
        kal::uikf::showAt (m, area.getSmallestIntegerContainer(), std::move (answer));
    });
}

TEST ("ui (0197, layer 7): a window of Kalibre's own on Linux can be kept in front of the others, as JUCE's setAlwaysOnTop (a plug-in's picture being taken)")
{
    std::vector<std::string> log;
    Logged root ("root", log), other ("other", log);
    kf::ui::LinuxWindow::Options o;
    o.frame = { 200, 200, 320, 160 };
    kf::ui::LinuxWindow usual (root, o);   // never shown
    o.inFront = true;
    kf::ui::LinuxWindow inFront (other, o);
    if (! inFront.isConnected())
    {
        std::printf ("    no X server (DISPLAY unset): not tried\n");
        return;
    }
    auto* d = (Display*) inFront.xDisplay();
    // The window manager asked, as JUCE asks it: _NET_WM_STATE_ABOVE.
    auto above = [d] (unsigned long w)
    {
        Atom actual = 0;
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        XGetWindowProperty (d, (::Window) w, XInternAtom (d, "_NET_WM_STATE", False), 0, 8, False, XA_ATOM, &actual, &format, &count, &left, &data);
        bool found = false;
        for (unsigned long i = 0; data != nullptr && i < count; ++i)
            if (((Atom*) data)[i] == XInternAtom (d, "_NET_WM_STATE_ABOVE", False)) found = true;
        if (data != nullptr) XFree (data);
        return found;
    };
    CHECK (! above (usual.xWindow()));
    CHECK (above (inFront.xWindow()));
}


TEST ("stage 6 (0199, layer 7, piece 6): a bare window of Kalibre's own on Linux is JUCE's window with no flags: the same type, not in the taskbar, no frame (a plug-in apart's window)")
{
    std::vector<std::string> log;
    Logged root ("root", log);
    kf::ui::LinuxWindow::Options o;
    o.frame = { 200, 200, 320, 160 };
    o.bare = true;
    kf::ui::LinuxWindow bare (root, o);   // never shown
    if (! bare.isConnected())
    {
        std::printf ("    no X server (DISPLAY unset): not tried\n");
        return;
    }
    auto* d = (Display*) bare.xDisplay();
    auto property = [d] (unsigned long w, const char* name)
    {
        std::vector<long> out;
        const Atom a = XInternAtom (d, name, True);
        if (a == None) return out;
        Atom actual = 0;
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        XGetWindowProperty (d, (::Window) w, a, 0, 16, False, AnyPropertyType, &actual, &format, &count, &left, &data);
        for (unsigned long i = 0; data != nullptr && i < count; ++i) out.push_back (((long*) data)[i]);
        if (data != nullptr) XFree (data);
        return out;
    };
    // An X server numbers its names its own way: the hints kept by name (0199 layer 7, piece 8).
    auto names = [d] (const std::vector<long>& atoms)
    {
        std::string s;
        for (auto a : atoms)
        {
            char* n = XGetAtomName (d, (Atom) a);
            s += std::string (" ") + (n != nullptr ? n : "?");
            if (n != nullptr) XFree (n);
        }
        return s;
    };
    auto motif = [] (const std::vector<long>& hints)
    {
        return hints.size() >= 3 ? "motif " + std::to_string (hints[0]) + " " + std::to_string (hints[2]) : std::string ("motif none");
    };
    const auto mine = std::vector<std::string> { "type" + names (property (bare.xWindow(), "_NET_WM_WINDOW_TYPE")),
                                                 "state" + names (property (bare.xWindow(), "_NET_WM_STATE")),
                                                 motif (property (bare.xWindow(), "_MOTIF_WM_HINTS")) };
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        struct Plain : juce::Component {} juceOne;
        juceOne.setBounds (200, 200, 320, 160);
        juceOne.addToDesktop (0);   // as the helper's window was
        // JUCE's window is made on JUCE's own connection to the X server, its properties still
        // waiting in it: a question asked on it (where the pointer is) sends them first.
        juce::Desktop::getMousePosition();
        const auto theirs = juceOne.getPeer() != nullptr ? (unsigned long) (uintptr_t) juceOne.getPeer()->getNativeHandle() : 0ul;
        CHECK (theirs != 0);
        // JUCE writes these only where the X server knew their names when JUCE started (a window
        // manager makes them): with none (CI's Xvfb, Build 902) its window has none to compare,
        // and Kalibre's is held to JUCE's rule for a window with no flags instead
        // (XWindowSystem::setWindowType and removeWindowDecorations).
        auto atom = [d] (const char* name) { return (long) XInternAtom (d, name, False); };
        const bool juceWrote = ! property (theirs, "_NET_WM_WINDOW_TYPE").empty();
        std::printf ("    JUCE's window %s\n", juceWrote ? "has its hints: compared" : "has no hints (no window manager): JUCE's rule instead");
        const std::vector<long> typeByRule { atom (juce::Desktop::canUseSemiTransparentWindows() ? "_NET_WM_WINDOW_TYPE_COMBO" : "_NET_WM_WINDOW_TYPE_NORMAL") };
        const std::vector<long> stateByRule { atom ("_NET_WM_STATE_SKIP_TASKBAR") };
        // Motif's hints: no decorations, as JUCE's (it writes the first four of the five: flags 2, decorations 0),
        // and only where the X server knows their name (JUCE's getIfExists): with no window
        // manager, none (Build 903).
        const bool motifKnown = XInternAtom (d, "_MOTIF_WM_HINTS", True) != None;
        juces = { "type" + names (juceWrote ? property (theirs, "_NET_WM_WINDOW_TYPE") : typeByRule),
                  "state" + names (juceWrote ? property (theirs, "_NET_WM_STATE") : stateByRule),
                  motif (juceWrote ? property (theirs, "_MOTIF_WM_HINTS") : motifKnown ? std::vector<long> { 2, 0, 0, 0 } : std::vector<long> {}) };
        juceOne.removeFromDesktop();
    }
   #endif
    const auto kept = kal::testing::references::juceWordsOnThisSystem ("linux-window/bare", juces);
    CHECK_EQ (mine.size(), kept.size());
    for (size_t i = 0; i < std::min (mine.size(), kept.size()); ++i) CHECK_EQ (mine[i], kept[i]);
}

#endif
