/*
    kf::ui::LinuxWindow - see WindowLinux.h. JUCE's LinuxComponentPeer and
    XWindowSystem (juce_XWindowSystem_linux.cpp) read for its rules: buttons
    1 to 3 and 8, 9 (back, forward), 4 and 5 the wheel (50/256 a notch, up
    and down only), a press brings the window to the front; keys by their
    KeySym, the letters' codes in capitals, Ctrl as Command.
*/

#include "WindowLinux.h"
#include "Controls.h"
#include "DrawLinux.h"
#include "Messages.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <clocale>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <map>
#include <mutex>
#include <thread>

#include <poll.h>
#include <unistd.h>

// X11's own names (Window, Cursor, None, KeyPress...) come last, after Kalibre's.
#include <cairo.h>
#include <cairo-xlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>

namespace kf::ui
{
namespace
{
LinuxWindow::MenuShower& menuShower()
{
    static LinuxWindow::MenuShower s;
    return s;
}

// One connection to the X server for the process, shared by Kalibre's windows.
// A thread of its own waits for the server's messages; the message thread reads them.
struct Connection
{
    Display* display = nullptr;
    std::map<::Window, LinuxWindow*> windows;
    Atom wmProtocols = 0, wmDelete = 0, netWmName = 0, utf8 = 0, netActive = 0;
    // Files dragged in: the XDND protocol's names (freedesktop.org's XDND, version 5).
    Atom xdndAware = 0, xdndEnter = 0, xdndPosition = 0, xdndStatus = 0, xdndLeave = 0, xdndDrop = 0, xdndFinished = 0,
         xdndSelection = 0, xdndActionCopy = 0, xdndTypeList = 0, uriList = 0, dropped = 0;
    int users = 0;
    XIM im = nullptr;   // the system's input method (IBus, fcitx, or X11's own for accents), if one answers

    std::thread reader;
    std::mutex lock;
    std::condition_variable told;
    bool posted = false, stopping = false;
    int wake[2] { -1, -1 };
    std::shared_ptr<bool> alive;
    // The clipboard's window (systemClipboard, below): what's asked of it goes there.
    ::Window clipWindow = 0;
    std::function<void (const XEvent&)> clipEvents;

    ~Connection()
    {
        // A window left open at the end: the reader stopped, not left running.
        if (! reader.joinable()) return;
        {
            std::lock_guard<std::mutex> l (lock);
            stopping = true;
        }
        told.notify_all();
        if (wake[1] >= 0) { const char c = 0; (void) ::write (wake[1], &c, 1); }
        reader.join();
    }

    static Connection& get()
    {
        static Connection c;
        return c;
    }

    void use()
    {
        if (users++ > 0) return;
        display = XOpenDisplay (nullptr);
        if (display == nullptr) return;
        wmProtocols = XInternAtom (display, "WM_PROTOCOLS", False);
        wmDelete = XInternAtom (display, "WM_DELETE_WINDOW", False);
        netWmName = XInternAtom (display, "_NET_WM_NAME", False);
        utf8 = XInternAtom (display, "UTF8_STRING", False);
        netActive = XInternAtom (display, "_NET_ACTIVE_WINDOW", False);
        xdndAware = XInternAtom (display, "XdndAware", False);
        xdndEnter = XInternAtom (display, "XdndEnter", False);
        xdndPosition = XInternAtom (display, "XdndPosition", False);
        xdndStatus = XInternAtom (display, "XdndStatus", False);
        xdndLeave = XInternAtom (display, "XdndLeave", False);
        xdndDrop = XInternAtom (display, "XdndDrop", False);
        xdndFinished = XInternAtom (display, "XdndFinished", False);
        xdndSelection = XInternAtom (display, "XdndSelection", False);
        xdndActionCopy = XInternAtom (display, "XdndActionCopy", False);
        xdndTypeList = XInternAtom (display, "XdndTypeList", False);
        uriList = XInternAtom (display, "text/uri-list", False);
        dropped = XInternAtom (display, "KALIBRE_DROPPED_FILES", False);
        openInputMethod();
        alive = std::make_shared<bool> (true);
        stopping = false;
        posted = false;
        if (::pipe (wake) != 0) wake[0] = wake[1] = -1;
        reader = std::thread ([this] { waitForServer(); });
    }

    void release()
    {
        if (--users > 0 || display == nullptr) return;
        {
            std::lock_guard<std::mutex> l (lock);
            stopping = true;
        }
        told.notify_all();
        if (wake[1] >= 0) { const char c = 0; (void) ::write (wake[1], &c, 1); }
        if (reader.joinable()) reader.join();
        if (wake[0] >= 0) ::close (wake[0]);
        if (wake[1] >= 0) ::close (wake[1]);
        wake[0] = wake[1] = -1;
        *alive = false;
        if (im != nullptr) { XCloseIM (im); im = nullptr; }
        XCloseDisplay (display);
        display = nullptr;
    }

    // In the user's own language's character set only while it opens (the
    // numbers' and the rest of the program's locale untouched): XMODIFIERS names it.
    void openInputMethod()
    {
        const std::string was = ::setlocale (LC_CTYPE, nullptr) != nullptr ? ::setlocale (LC_CTYPE, nullptr) : "C";
        if (::setlocale (LC_CTYPE, "") != nullptr && XSupportsLocale())
        {
            XSetLocaleModifiers ("");
            im = XOpenIM (display, nullptr, nullptr, nullptr);
            if (im == nullptr) { XSetLocaleModifiers ("@im=none"); im = XOpenIM (display, nullptr, nullptr, nullptr); }
        }
        ::setlocale (LC_CTYPE, was.c_str());
    }

    // The reader: waits for the server's messages (no X11 calls here), then asks
    // the message thread to read them, and waits until it has.
    void waitForServer()
    {
        const int fd = ConnectionNumber (display);
        for (;;)
        {
            {
                std::unique_lock<std::mutex> l (lock);
                told.wait (l, [this] { return ! posted || stopping; });
                if (stopping) return;
            }
            pollfd fds[2] { { fd, POLLIN, 0 }, { wake[0], POLLIN, 0 } };
            if (::poll (fds, wake[0] >= 0 ? 2 : 1, -1) < 0) continue;
            if (wake[0] >= 0 && (fds[1].revents & POLLIN) != 0)
            {
                char c;
                (void) ::read (wake[0], &c, 1);
                std::lock_guard<std::mutex> l (lock);
                if (stopping) return;
                continue;
            }
            if ((fds[0].revents & (POLLIN | POLLHUP | POLLERR)) == 0) continue;
            {
                std::lock_guard<std::mutex> l (lock);
                posted = true;
            }
            auto still = alive;
            if (! messages::post ([this, still] { if (*still) read(); }))
            {
                std::lock_guard<std::mutex> l (lock);
                posted = false;
                return;
            }
        }
    }

    // On the message thread: every message waiting, to its window.
    void read()
    {
        if (display == nullptr) return;
        while (XPending (display) > 0)
        {
            XEvent e;
            XNextEvent (display, &e);
            if (XFilterEvent (&e, None)) continue;   // the input method's: what it composes comes back as keys
            route (e);
        }
        {
            std::lock_guard<std::mutex> l (lock);
            posted = false;
        }
        told.notify_all();
    }

    void route (const XEvent& e)
    {
        if (clipWindow != 0 && e.xany.window == clipWindow) { if (clipEvents) clipEvents (e); return; }
        for (auto& [w, owner] : windows)
            if (w == e.xany.window || owner->tipWindow() == e.xany.window) { owner->handle (&e); return; }
    }
};

// A key as Kalibre's codes have it, from its KeySym (JUCE's way on Linux).
char32_t unicodeOf (KeySym s)
{
    if ((s >= 0x20 && s <= 0x7e) || (s >= 0xa0 && s <= 0xff)) return (char32_t) s;
    if ((s & 0xff000000) == 0x01000000) return (char32_t) (s & 0x00ffffff);
    return 0;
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

Modifiers keysOf (unsigned int state)
{
    int m = 0;
    if (state & ShiftMask) m |= Modifiers::shift;
    if (state & ControlMask) m |= Modifiers::ctrl;   // Command, on Linux
    if (state & Mod1Mask) m |= Modifiers::alt;
    return Modifiers (m);
}

int buttonsOf (unsigned int state)
{
    int m = 0;
    if (state & Button1Mask) m |= Modifiers::leftButton;
    if (state & Button2Mask) m |= Modifiers::middleButton;
    if (state & Button3Mask) m |= Modifiers::rightButton;
    return m;
}

// A modifier key's own flag (JUCE's updateKeyModifiersFromSym), or 0.
int modifierOf (XKeyEvent& ev)
{
    switch (XLookupKeysym (&ev, 0))
    {
        case XK_Shift_L: case XK_Shift_R: return Modifiers::shift;
        case XK_Control_L: case XK_Control_R: return Modifiers::ctrl;
        case XK_Alt_L: case XK_Alt_R: case XK_Meta_L: case XK_Meta_R: return Modifiers::alt;
        default: return 0;
    }
}

Key keyOf (XKeyEvent& ev);

// Held or let go: noted, and told unless it was a modifier (JUCE's handleKeyPressEvent
// and handleKeyReleaseEvent).
bool noteHeld (XKeyEvent& ev, bool down)
{
    const auto mods = keysOf (ev.state);   // as they were before this key
    if (const int m = modifierOf (ev))
    {
        kf::ui::noteKeyHeld (0, down, Modifiers (down ? (mods.flags | m) : (mods.flags & ~m)));
        return false;
    }
    kf::ui::noteKeyHeld (keyOf (ev).code(), down, mods);
    return true;
}

Key keyOf (XKeyEvent& ev)
{
    char typed[32] = {};
    KeySym sym = 0;
    XLookupString (&ev, typed, (int) sizeof (typed) - 1, &sym, nullptr);
    const auto mods = keysOf (ev.state);
    int code = 0;
    char32_t character = 0;
    switch (sym)
    {
        case XK_Up: case XK_KP_Up: code = Key::up; break;
        case XK_Down: case XK_KP_Down: code = Key::down; break;
        case XK_Left: case XK_KP_Left: code = Key::left; break;
        case XK_Right: case XK_KP_Right: code = Key::right; break;
        case XK_Prior: case XK_KP_Prior: code = Key::pageUp; break;
        case XK_Next: case XK_KP_Next: code = Key::pageDown; break;
        case XK_Home: case XK_KP_Home: code = Key::home; break;
        case XK_End: case XK_KP_End: code = Key::end; break;
        case XK_Insert: case XK_KP_Insert: code = Key::insert; break;
        case XK_Delete: code = Key::deleteForward; break;
        case XK_KP_Delete: code = Key::numberPadDelete; break;
        case XK_BackSpace: code = Key::backspace; break;
        case XK_Return: case XK_KP_Enter: code = Key::enter; break;
        case XK_Tab: case XK_ISO_Left_Tab: code = Key::tab; break;
        case XK_Escape: code = Key::escape; break;
        case XK_KP_Add: code = Key::numberPadAdd; character = '+'; break;
        case XK_KP_Subtract: code = Key::numberPadSubtract; character = '-'; break;
        case XK_KP_Multiply: code = Key::numberPadMultiply; character = '*'; break;
        case XK_KP_Divide: code = Key::numberPadDivide; character = '/'; break;
        case XK_KP_Separator: code = Key::numberPadSeparator; break;
        case XK_KP_Decimal: code = Key::numberPadDecimalPoint; character = '.'; break;
        case XK_KP_Equal: code = Key::numberPadEquals; character = '='; break;
        default:
            if (sym >= XK_KP_0 && sym <= XK_KP_9) { code = Key::numberPad0 + (int) (sym - XK_KP_0); character = (char32_t) ('0' + (sym - XK_KP_0)); }
            else if (sym >= XK_F1 && sym <= XK_F35) code = Key::F1 + (int) (sym - XK_F1);
            else if (const auto u = unicodeOf (sym); u != 0)
            {
                character = u;
                code = (u >= 'a' && u <= 'z') ? (int) (u - 'a' + 'A') : (int) u;
            }
            break;
    }
    return Key (code, mods, character);
}

unsigned int fontCursorFor (Cursor::Kind k)
{
    using K = Cursor::Kind;
    switch (k)
    {
        case K::crosshair: return XC_crosshair;
        case K::draggingHand: return XC_fleur;
        case K::iBeam: return XC_xterm;
        case K::leftRightResize: return XC_sb_h_double_arrow;
        case K::upDownResize: return XC_sb_v_double_arrow;
        case K::bottomRightCornerResize: return XC_bottom_right_corner;
        case K::pointingHand: return XC_hand2;
        case K::picture: case K::normal: break;
    }
    return XC_left_ptr;
}

// A text/uri-list's files (file:// only), as JUCE's XDND reader took them.
std::vector<String> filesOf (const std::string& list)
{
    std::vector<String> out;
    size_t at = 0;
    while (at < list.size())
    {
        auto end = list.find_first_of ("\r\n", at);
        if (end == std::string::npos) end = list.size();
        std::string line = list.substr (at, end - at);
        at = list.find_first_not_of ("\r\n", end);
        if (at == std::string::npos) at = list.size();
        if (line.empty() || line[0] == '#' || line.rfind ("file://", 0) != 0) continue;
        line = line.substr (7);
        line = line.substr (std::min (line.find ('/'), line.size()));   // past the host, if one's named
        std::string path;
        for (size_t i = 0; i < line.size(); ++i)
        {
            const auto hex = [] (char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
            if (line[i] == '%' && i + 2 < line.size() && hex (line[i + 1]) >= 0 && hex (line[i + 2]) >= 0)
            {
                path += (char) (hex (line[i + 1]) * 16 + hex (line[i + 2]));
                i += 2;
            }
            else path += line[i];
        }
        if (! path.empty()) out.push_back (String (path));
    }
    return out;
}

// JUCE's scale for a screen: the desktop's own (GDK_SCALE, as GNOME's setting is
// read), else its dots per inch over 96, rounded, as Chromium and JUCE do.
float scaleOf (Display* d)
{
    if (const char* g = std::getenv ("GDK_SCALE"); g != nullptr && std::atof (g) > 0) return (float) std::atof (g);
    if (d == nullptr) return 1;
    const int s = DefaultScreen (d);
    const int wmm = DisplayWidthMM (d, s), hmm = DisplayHeightMM (d, s);
    if (wmm <= 0 || hmm <= 0) return 1;
    const double dpi = ((DisplayWidth (d, s) * 25.4) / wmm + (DisplayHeight (d, s) * 25.4) / hmm) / 2.0;
    return (float) std::max (1.0, std::round (dpi / 96.0));
}

draw::Rect unite (draw::Rect a, draw::Rect b)
{
    if (a.empty()) return b;
    if (b.empty()) return a;
    const float x = std::min (a.x, b.x), y = std::min (a.y, b.y);
    return { x, y, std::max (a.right(), b.right()) - x, std::max (a.bottom(), b.bottom()) - y };
}
// The keys taken straight (a pop-up: no window manager to ask), only while it's on
// screen: a pop-up closed before the server mapped it would be refused (BadMatch),
// and Xlib's own answer to a refusal ends the program (CI's Linux, the toolbox).
// Any refusal still is caught here, not left to end it.
int ignoreXError (Display*, XErrorEvent*) { return 0; }

void focusPopup (Display* d, ::Window w)
{
    XWindowAttributes a {};
    if (XGetWindowAttributes (d, w, &a) == 0 || a.map_state != IsViewable) return;
    XSync (d, False);
    const auto before = XSetErrorHandler (ignoreXError);
    XSetInputFocus (d, w, RevertToParent, CurrentTime);
    XSync (d, False);
    XSetErrorHandler (before);
}

// The system's clipboard (Ui.h), as JUCE's XWindowSystem held it: the words
// Kalibre copied kept here, CLIPBOARD and PRIMARY owned by a window of no size
// that's never shown, and another program's asking answered as Kalibre's
// messages are read (UTF8_STRING, STRING or TARGETS; up to 1,000,000 bytes,
// as JUCE: no INCR). Reading another's: CLIPBOARD, else PRIMARY, as UTF-8,
// else as STRING, each waited for up to 200 ms.
// One difference: STRING is ISO Latin-1 (X11's ICCCM), each way; JUCE wrote
// UTF-8's bytes as STRING, so "é" reached a program asking for STRING as "Ã©".
// Its reading was already Latin-1 (a byte a character).
struct XClipboard : Clipboard
{
    String local;
    Atom clipboard = 0, targets = 0, property = 0;
    bool owning = false;

    Display* display()
    {
        auto& c = Connection::get();
        if (c.clipWindow != 0) return c.display;
        c.use();   // kept while the program runs, as JUCE's message window
        if (c.display == nullptr) return nullptr;
        c.clipWindow = XCreateSimpleWindow (c.display, DefaultRootWindow (c.display), 0, 0, 1, 1, 0, 0, 0);
        clipboard = XInternAtom (c.display, "CLIPBOARD", False);
        targets = XInternAtom (c.display, "TARGETS", False);
        property = XInternAtom (c.display, "KALIBRE_CLIPBOARD", False);
        c.clipEvents = [this] (const XEvent& e)
        {
            if (e.type == SelectionRequest) answer (e.xselectionrequest);
            else if (e.type == SelectionClear && e.xselectionclear.selection == clipboard) owning = false;
        };
        return c.display;
    }

    void copyText (const String& t) override
    {
        local = t;
        Display* d = display();
        if (d == nullptr) return;
        const auto w = Connection::get().clipWindow;
        XSetSelectionOwner (d, XA_PRIMARY, w, CurrentTime);
        XSetSelectionOwner (d, clipboard, w, CurrentTime);
        owning = true;
        XFlush (d);
    }

    String text() override
    {
        Display* d = display();
        if (d == nullptr) return local;
        String content = from (d, clipboard);
        if (content.isEmpty()) content = from (d, XA_PRIMARY);
        return content;
    }

    String from (Display* d, Atom selection)
    {
        const auto owner = XGetSelectionOwner (d, selection);
        if (owner == None) return {};
        if (owner == Connection::get().clipWindow) return local;
        String content;
        if (! ask (d, selection, Connection::get().utf8, content)) ask (d, selection, XA_STRING, content);
        return content;
    }

    // Asks the owner to put it in our window's property, and waits up to 200 ms
    // (JUCE's 50 looks 4 ms apart).
    bool ask (Display* d, Atom selection, Atom format, String& out)
    {
        auto& c = Connection::get();
        XConvertSelection (d, selection, format, property, c.clipWindow, CurrentTime);
        XFlush (d);
        bool got = false;
        for (int tries = 50; --tries >= 0;)
        {
            XEvent e;
            if (XCheckTypedWindowEvent (d, c.clipWindow, SelectionNotify, &e))
            {
                if (e.xselection.property == property)
                {
                    out = read (d, c.clipWindow, property);
                    got = true;
                }
                break;   // the format asked for refused (property None)
            }
            std::this_thread::sleep_for (std::chrono::milliseconds (4));
        }
        // What came for Kalibre's windows while it waited is read now: the
        // server's reader saw it arrive, but Xlib holds it.
        if (XQLength (d) > 0) c.read();
        return got;
    }

    static String latin1 (const unsigned char* bytes, unsigned long n)
    {
        std::u16string u (bytes, bytes + n);
        return String::fromUTF16 (u.c_str(), (int) u.size());
    }

    static String read (Display* d, ::Window w, Atom what)
    {
        Atom type = None;
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        String out;
        if (XGetWindowProperty (d, w, what, 0, 100000, False, AnyPropertyType, &type, &format, &count, &left, &data) == Success
            && data != nullptr && format == 8)
        {
            if (type == Connection::get().utf8) out = String::fromUTF8 ((const char*) data, (int) count);
            else if (type == XA_STRING) out = latin1 (data, count);
        }
        if (data != nullptr) XFree (data);
        return out;
    }

    void answer (const XSelectionRequestEvent& r)
    {
        XSelectionEvent reply {};
        reply.type = SelectionNotify;
        reply.display = r.display;
        reply.requestor = r.requestor;
        reply.selection = r.selection;
        reply.target = r.target;
        reply.property = None;   // refused
        reply.time = r.time;
        auto& c = Connection::get();
        if (r.selection == XA_PRIMARY || r.selection == clipboard)
        {
            if (r.target == c.utf8 || r.target == XA_STRING)
            {
                std::string bytes;
                if (r.target == c.utf8) bytes = local.toStdString();
                else
                {
                    std::u16string u (local.copyToUTF16 (nullptr, 0) / 2, u'\0');
                    local.copyToUTF16 (u.data(), u.size() * 2);
                    for (auto ch : u)
                        if (ch != 0) bytes += ch <= 0xff ? (char) ch : '?';
                }
                if (r.property != None && bytes.size() < 1000000)
                {
                    XChangeProperty (r.display, r.requestor, r.property, r.target, 8, PropModeReplace,
                                     (const unsigned char*) bytes.data(), (int) bytes.size());
                    reply.property = r.property;
                }
            }
            else if (r.target == targets && r.property != None)
            {
                const long can[] = { (long) c.utf8, (long) XA_STRING };   // format 32 is a long each
                XChangeProperty (r.display, r.requestor, r.property, XA_ATOM, 32, PropModeReplace, (const unsigned char*) can, 2);
                reply.property = r.property;   // the reply's target still TARGETS, as JUCE's
            }
        }
        XSendEvent (r.display, r.requestor, False, NoEventMask, (XEvent*) &reply);
        XFlush (r.display);
    }
};

} // namespace

Clipboard& systemClipboard()
{
    static XClipboard c;
    return c;
}

struct LinuxWindow::Native
{
    Connection* c = nullptr;
    Display* d = nullptr;
    ::Window win = 0;
    bool mapped = false;   // on screen: the X server's MapNotify, a moment after asking
    bool shown = false;    // asked to show (show, until hide): what isVisible says, as JUCE's
    bool closable = true;
    bool popup = false;   // Options::popup: override-redirect, keys taken straight
    bool keysWhenMapped = false;   // a pop-up shown taking the keys, not on screen yet
    cairo_surface_t* back = nullptr;   // what's drawn, kept: the window copies from it
    cairo_surface_t* onScreen = nullptr;
    int width = 0, height = 0;   // pixels
    float scale = 1;             // pixels a point (JUCE's: the desktop's own, else the screen's dpi over 96)
    bool fullScreen = false;
    draw::Rect beforeFullScreen;
    draw::Rect dirty;
    bool paintPosted = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    ::Cursor cursor = 0;
    XIC ic = nullptr;   // this window's input context: the system shows what it composes, then types it in
    ::Window tip = 0;
    String tipWords;
    int tipW = 0, tipH = 0;
    // A drag from another program (XDND): its source, its files once read, where it is.
    struct Dragged
    {
        ::Window source = 0;
        bool hasFiles = false, read = false, asked = false, dropWaiting = false, placed = false;
        std::vector<String> files;
        draw::Point at;
    } dragged;
    struct Frames : Timer
    {
        LinuxWindow* owner = nullptr;
        void timerCallback() override { owner->window().eachFrame(); }
    } frames;

    void sizeTo (int w, int h)
    {
        w = std::max (1, w);
        h = std::max (1, h);
        if (back != nullptr && w == width && h == height) return;
        if (back != nullptr) cairo_surface_destroy (back);
        if (onScreen != nullptr) { cairo_surface_destroy (onScreen); onScreen = nullptr; }
        back = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, w, h);
        width = w;
        height = h;
    }

    draw::Point pointOf (int x, int y) const { return { (float) x / scale, (float) y / scale }; }

    // What's drawn, copied to the window (r in points).
    void show (draw::Rect r)
    {
        r = { r.x * scale, r.y * scale, r.w * scale, r.h * scale };
        if (! mapped || d == nullptr || win == 0) return;
        if (onScreen == nullptr)
        {
            XWindowAttributes a;
            XGetWindowAttributes (d, win, &a);
            onScreen = cairo_xlib_surface_create (d, win, a.visual, width, height);
        }
        auto* cr = cairo_create (onScreen);
        cairo_set_operator (cr, CAIRO_OPERATOR_SOURCE);
        cairo_set_source_surface (cr, back, 0, 0);
        cairo_rectangle (cr, std::floor (r.x), std::floor (r.y), std::ceil (r.w) + 1, std::ceil (r.h) + 1);
        cairo_fill (cr);
        cairo_destroy (cr);
        cairo_surface_flush (onScreen);
        XFlush (d);
    }

    // Messages the server sent while Kalibre talked to it: read soon.
    void readLeftovers()
    {
        if (d == nullptr || XQLength (d) == 0) return;
        auto still = alive;
        auto* conn = c;
        messages::post ([still, conn] { if (*still) conn->read(); });
    }
};

LinuxWindow::LinuxWindow (View& content, Options o) : own (content), native (std::make_unique<Native>())
{
    auto& conn = Connection::get();
    conn.use();
    native->c = &conn;
    native->d = conn.display;
    native->closable = o.closable;
    native->frames.owner = this;
    native->scale = scaleOf (native->d);
    const float sc = native->scale;
    const int w = std::max (1, (int) std::lround (o.frame.w * sc)), h = std::max (1, (int) std::lround (o.frame.h * sc));
    native->sizeTo (w, h);
    if (native->d != nullptr)
    {
        auto* d = native->d;
        const int screen = DefaultScreen (d);
        XSetWindowAttributes a {};
        a.background_pixmap = None;
        a.bit_gravity = NorthWestGravity;
        a.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask
                     | EnterWindowMask | LeaveWindowMask | StructureNotifyMask | FocusChangeMask;
        // A pop-up: the window manager leaves it be, no frame (JUCE's windowIsTemporary).
        a.override_redirect = o.popup ? True : False;
        native->popup = o.popup;
        native->win = XCreateWindow (d, RootWindow (d, screen), (int) std::lround (o.frame.x * sc), (int) std::lround (o.frame.y * sc), (unsigned) w, (unsigned) h, 0,
                                     CopyFromParent, InputOutput, CopyFromParent, CWBackPixmap | CWBitGravity | CWEventMask | CWOverrideRedirect, &a);
        XSetWMProtocols (d, native->win, &conn.wmDelete, 1);
        if (o.inFront)
        {
            // Asked of the window manager before it's shown, as JUCE asks: _NET_WM_STATE_ABOVE.
            const Atom above = XInternAtom (d, "_NET_WM_STATE_ABOVE", False);
            XChangeProperty (d, native->win, XInternAtom (d, "_NET_WM_STATE", False), XA_ATOM, 32, PropModeReplace, (const unsigned char*) &above, 1);
        }
        if (o.bare)
        {
            // As JUCE's peer with no flags (setWindowType, then removeWindowDecorations):
            // a combo's type where windows can be see-through (a compositing window manager
            // and a 32-bit visual, as JUCE asks), else a normal one; not in the taskbar; no frame.
            const std::string cm = "_NET_WM_CM_S" + std::to_string (screen);
            XVisualInfo want {};
            want.screen = screen;
            want.depth = 32;
            int found = 0;
            XVisualInfo* deep = XGetVisualInfo (d, VisualScreenMask | VisualDepthMask, &want, &found);
            if (deep != nullptr) XFree (deep);
            const bool seeThrough = XGetSelectionOwner (d, XInternAtom (d, cm.c_str(), False)) != None && found > 0;
            if (const Atom type = XInternAtom (d, seeThrough ? "_NET_WM_WINDOW_TYPE_COMBO" : "_NET_WM_WINDOW_TYPE_NORMAL", True); type != None)
                XChangeProperty (d, native->win, XInternAtom (d, "_NET_WM_WINDOW_TYPE", False), XA_ATOM, 32, PropModeReplace, (const unsigned char*) &type, 1);
            if (const Atom skip = XInternAtom (d, "_NET_WM_STATE_SKIP_TASKBAR", True); skip != None)
                XChangeProperty (d, native->win, XInternAtom (d, "_NET_WM_STATE", False), XA_ATOM, 32, PropModeReplace, (const unsigned char*) &skip, 1);
            if (const Atom motif = XInternAtom (d, "_MOTIF_WM_HINTS", True); motif != None)
            {
                const long hints[5] { 2 /* decorations */, 0, 0 /* none */, 0, 0 };
                XChangeProperty (d, native->win, motif, motif, 32, PropModeReplace, (const unsigned char*) hints, 5);
            }
            if (const Atom kde = XInternAtom (d, "_KDE_NET_WM_WINDOW_TYPE_OVERRIDE", True); kde != None)
                XChangeProperty (d, native->win, XInternAtom (d, "_NET_WM_WINDOW_TYPE", False), XA_ATOM, 32, PropModeReplace, (const unsigned char*) &kde, 1);
        }
        const Atom xdndVersion = 5;   // files may be dragged in (XDND)
        XChangeProperty (d, native->win, conn.xdndAware, XA_ATOM, 32, PropModeReplace, (const unsigned char*) &xdndVersion, 1);
        XSizeHints* hints = XAllocSizeHints();
        hints->flags = PPosition | USPosition;
        hints->x = (int) std::lround (o.frame.x * sc);
        hints->y = (int) std::lround (o.frame.y * sc);
        if (! o.resizable)
        {
            hints->flags |= PMinSize | PMaxSize;
            hints->min_width = hints->max_width = w;
            hints->min_height = hints->max_height = h;
        }
        else if (o.smallest.x > 0 || o.smallest.y > 0)
        {
            hints->flags |= PMinSize;   // JUCE's setResizeLimits
            hints->min_width = (int) std::lround (o.smallest.x * sc);
            hints->min_height = (int) std::lround (o.smallest.y * sc);
        }
        XSetWMNormalHints (d, native->win, hints);
        XFree (hints);
        conn.windows[native->win] = this;
        if (conn.im != nullptr)
        {
            XIMStyles* styles = nullptr;
            bool rootStyle = false;
            if (XGetIMValues (conn.im, XNQueryInputStyle, &styles, nullptr) == nullptr && styles != nullptr)
            {
                for (unsigned short i = 0; i < styles->count_styles; ++i)
                    if (styles->supported_styles[i] == (XIMPreeditNothing | XIMStatusNothing)) rootStyle = true;
                XFree (styles);
            }
            if (rootStyle)
                native->ic = XCreateIC (conn.im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                                        XNClientWindow, native->win, XNFocusWindow, native->win, nullptr);
            if (native->ic != nullptr)
            {
                long wanted = 0;   // the events the input method needs, added to the window's
                XGetICValues (native->ic, XNFilterEvents, &wanted, nullptr);
                XSelectInput (d, native->win, a.event_mask | wanted);
            }
        }
        setTitle (o.title);
        XFlush (d);
    }
    own.setSize ((float) w / sc, (float) h / sc);
    own.setSystem (this);
}

LinuxWindow::~LinuxWindow()
{
    *native->alive = false;
    hideTip();
    framesWanted (false);
    own.setSystem (nullptr);
    if (native->d != nullptr)
    {
        if (native->tip != 0) XDestroyWindow (native->d, native->tip);
        if (native->ic != nullptr) XDestroyIC (native->ic);
        native->c->windows.erase (native->win);
        if (native->onScreen != nullptr) cairo_surface_destroy (native->onScreen);
        XDestroyWindow (native->d, native->win);
        if (native->cursor != 0) XFreeCursor (native->d, native->cursor);
        XFlush (native->d);
    }
    if (native->back != nullptr) cairo_surface_destroy (native->back);
    native->c->release();
}

float LinuxWindow::scale() const { return native->scale; }
bool LinuxWindow::hasInputMethod() const { return native->ic != nullptr; }

// Full screen as JUCE's: the window manager told (_NET_WM_STATE_FULLSCREEN) and
// the window set to the screen's size itself; back to where it was after.
void LinuxWindow::setFullScreen (bool on)
{
    if (on == native->fullScreen || ! isConnected()) return;
    auto* d = native->d;
    const Atom state = XInternAtom (d, "_NET_WM_STATE", False), full = XInternAtom (d, "_NET_WM_STATE_FULLSCREEN", False);
    if (on) native->beforeFullScreen = frame();
    native->fullScreen = on;
    if (native->mapped)
    {
        XEvent e {};
        e.xclient.type = ClientMessage;
        e.xclient.window = native->win;
        e.xclient.message_type = state;
        e.xclient.format = 32;
        e.xclient.data.l[0] = on ? 1 : 0;   // _NET_WM_STATE_ADD, _REMOVE
        e.xclient.data.l[1] = (long) full;
        e.xclient.data.l[3] = 1;
        XSendEvent (d, RootWindow (d, DefaultScreen (d)), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
    }
    else if (on) XChangeProperty (d, native->win, state, XA_ATOM, 32, PropModeReplace, (const unsigned char*) &full, 1);
    else XDeleteProperty (d, native->win, state);
    const int s = DefaultScreen (d);
    if (on) setFrame ({ 0, 0, (float) DisplayWidth (d, s) / native->scale, (float) DisplayHeight (d, s) / native->scale });
    else setFrame (native->beforeFullScreen);
    XFlush (d);
}

bool LinuxWindow::isFullScreen() const { return native->fullScreen; }

bool LinuxWindow::isConnected() const { return native->d != nullptr && native->win != 0; }
unsigned long LinuxWindow::xWindow() const { return (unsigned long) native->win; }
void* LinuxWindow::xDisplay() const { return native->d; }
unsigned long LinuxWindow::tipWindow() const { return native->tip != 0 && ! native->tipWords.isEmpty() ? (unsigned long) native->tip : 0; }

void LinuxWindow::show (bool takeKeys)
{
    if (! isConnected()) return;
    native->shown = true;
    XMapRaised (native->d, native->win);
    if (takeKeys && native->popup)
    {
        // No window manager to ask: the keys taken straight, as JUCE's for its temporary
        // windows, once it's on screen (before, the server would refuse).
        if (native->mapped) focusPopup (native->d, native->win);
        else native->keysWhenMapped = true;
    }
    else if (takeKeys)
    {
        // Asked of the window manager, as JUCE's toFront: _NET_ACTIVE_WINDOW.
        XEvent e {};
        e.xclient.type = ClientMessage;
        e.xclient.window = native->win;
        e.xclient.message_type = native->c->netActive;
        e.xclient.format = 32;
        e.xclient.data.l[0] = 2;
        e.xclient.data.l[1] = CurrentTime;
        XSendEvent (native->d, RootWindow (native->d, DefaultScreen (native->d)), False,
                    SubstructureRedirectMask | SubstructureNotifyMask, &e);
    }
    XFlush (native->d);
}

void LinuxWindow::hide()
{
    if (! isConnected()) return;
    native->shown = false;
    native->keysWhenMapped = false;   // closed before it was on screen: nothing to take
    XUnmapWindow (native->d, native->win);
    XFlush (native->d);
}

// Shown once asked, as JUCE's Component::isVisible and the Mac's and Windows' own
// (the window manager maps it a moment later: onScreen says when it has).
bool LinuxWindow::isVisible() const { return native->shown; }

void LinuxWindow::setTitle (const String& t)
{
    if (! isConnected()) return;
    const auto& u = t.toStdString();
    XStoreName (native->d, native->win, u.c_str());
    XChangeProperty (native->d, native->win, native->c->netWmName, native->c->utf8, 8, PropModeReplace,
                     (const unsigned char*) u.data(), (int) u.size());
}

void LinuxWindow::setFrame (draw::Rect r)
{
    if (! isConnected()) return;
    const float sc = native->scale;
    const int w = (int) std::max (1L, std::lround (r.w * sc)), h = (int) std::max (1L, std::lround (r.h * sc));
    XMoveResizeWindow (native->d, native->win, (int) std::lround (r.x * sc), (int) std::lround (r.y * sc), (unsigned) w, (unsigned) h);
    XFlush (native->d);
    // Its new size at once, as JUCE's peer sets its component's bounds: the server's
    // ConfigureNotify comes later (and says so again, or what a window manager chose).
    if (w != native->width || h != native->height)
    {
        native->sizeTo (w, h);
        own.setSize ((float) w / sc, (float) h / sc);
        redraw ({ 0, 0, own.width(), own.height() });
    }
}

draw::Rect LinuxWindow::frame() const
{
    const float sc = native->scale;
    if (! isConnected()) return { 0, 0, (float) native->width / sc, (float) native->height / sc };
    int x = 0, y = 0;
    ::Window child = 0;
    XTranslateCoordinates (native->d, native->win, RootWindow (native->d, DefaultScreen (native->d)), 0, 0, &x, &y, &child);
    native->readLeftovers();
    return { (float) x / sc, (float) y / sc, (float) native->width / sc, (float) native->height / sc };
}

// In this window and no child window of it (a hosted view's): X tells no more
// cheaply (which top window is above it is the window manager's).
bool LinuxWindow::pointerHere() const
{
    if (! isConnected() || ! native->mapped) return true;   // not on screen: only what it's told
    ::Window root = 0, child = 0;
    int rx = 0, ry = 0, x = 0, y = 0;
    unsigned int mask = 0;
    if (! XQueryPointer (native->d, native->win, &root, &child, &rx, &ry, &x, &y, &mask)) return false;
    return child == 0 && x >= 0 && y >= 0 && x < native->width && y < native->height;
}

void LinuxWindow::setMenuShower (MenuShower s) { menuShower() = std::move (s); }

void LinuxWindow::redraw (draw::Rect r)
{
    native->dirty = unite (native->dirty, r);
    if (native->paintPosted) return;
    native->paintPosted = true;
    auto still = native->alive;
    messages::post ([this, still] { if (*still) paintWaiting(); });
}

void LinuxWindow::paintWaiting()
{
    native->paintPosted = false;
    auto area = native->dirty;
    native->dirty = {};
    if (area.empty() || native->back == nullptr) return;
    auto* cr = cairo_create (native->back);
    cairo_scale (cr, native->scale, native->scale);   // points
    cairo_rectangle (cr, area.x, area.y, area.w, area.h);
    cairo_clip (cr);
    cairo_save (cr);
    cairo_set_operator (cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint (cr);
    cairo_restore (cr);
    {
        draw::CairoCanvas canvas (cr);
        own.paint (canvas, area);
    }
    cairo_destroy (cr);
    cairo_surface_flush (native->back);
    native->show (area);
    native->readLeftovers();
}

void LinuxWindow::drawNow()
{
    paintWaiting();
    dispatchPending();
}

void LinuxWindow::dispatchPending()
{
    if (native->d == nullptr) return;
    XSync (native->d, False);
    native->c->read();
}

std::vector<uint32_t> LinuxWindow::picture() const
{
    std::vector<uint32_t> out ((size_t) native->width * (size_t) native->height, 0);
    if (native->back == nullptr) return out;
    cairo_surface_flush (native->back);
    const auto* data = cairo_image_surface_get_data (native->back);
    const int stride = cairo_image_surface_get_stride (native->back);
    for (int y = 0; y < native->height; ++y)
        std::memcpy (out.data() + (size_t) y * (size_t) native->width, data + (size_t) y * (size_t) stride, (size_t) native->width * 4);
    return out;
}

void LinuxWindow::cursorChanged (const Cursor& c)
{
    if (! isConnected()) return;
    if (native->cursor != 0) XFreeCursor (native->d, native->cursor);
    native->cursor = XCreateFontCursor (native->d, fontCursorFor (c.kind));
    XDefineCursor (native->d, native->win, native->cursor);
    XFlush (native->d);
}

bool LinuxWindow::onScreen() const { return native->mapped; }

void LinuxWindow::showMenu (const Menu& menu, draw::Rect beside, const MenuShape& shape, std::function<void (int)> answer)
{
    if (! menuShower()) { if (answer) answer (0); return; }
    const auto o = screenOrigin();
    menuShower() (menu, { beside.x + o.x, beside.y + o.y, beside.w, beside.h }, shape, std::move (answer));
}

void LinuxWindow::framesWanted (bool on)
{
    if (on) native->frames.startTimerHz (60);
    else native->frames.stopTimer();
}

draw::Point LinuxWindow::screenOrigin() const
{
    const auto f = frame();
    return { f.x, f.y };
}

void LinuxWindow::movePointerTo (draw::Point p)
{
    if (! isConnected()) return;
    XWarpPointer (native->d, None, native->win, 0, 0, 0, 0, (int) std::lround (p.x * native->scale), (int) std::lround (p.y * native->scale));
    XFlush (native->d);
}

// JUCE's getTooltipBounds: beside the pointer, to its right and below unless
// past the screen's middle, kept on the screen. A window of its own the window
// manager leaves alone (override-redirect), drawn by the look.
void LinuxWindow::showTip (const String& words, draw::Point pointer)
{
    auto* look = ui::look();
    if (look == nullptr || words.isEmpty() || ! isConnected()) { hideTip(); return; }
    const auto size = look->tipSize (words);
    const auto o = screenOrigin();
    const float px = pointer.x + o.x, py = pointer.y + o.y;
    auto* d = native->d;
    const int screen = DefaultScreen (d);
    const float sc = native->scale;
    const float sw = (float) DisplayWidth (d, screen) / sc, sh = (float) DisplayHeight (d, screen) / sc;
    float x = px > sw / 2 ? px - (size.x + 12) : px + 24;
    float y = py > sh / 2 ? py - (size.y + 6) : py + 6;
    x = std::clamp (x, 0.0f, std::max (0.0f, sw - size.x));
    y = std::clamp (y, 0.0f, std::max (0.0f, sh - size.y));
    native->tipW = std::max (1, (int) std::ceil (size.x * sc));
    native->tipH = std::max (1, (int) std::ceil (size.y * sc));
    x *= sc;
    y *= sc;
    native->tipWords = words;
    if (native->tip == 0)
    {
        XSetWindowAttributes a {};
        a.override_redirect = True;
        a.background_pixmap = None;
        a.event_mask = ExposureMask;
        native->tip = XCreateWindow (d, RootWindow (d, screen), (int) x, (int) y, (unsigned) native->tipW, (unsigned) native->tipH, 0,
                                     CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect | CWBackPixmap | CWEventMask, &a);
    }
    else XMoveResizeWindow (d, native->tip, (int) x, (int) y, (unsigned) native->tipW, (unsigned) native->tipH);
    if (onScreen()) XMapRaised (d, native->tip);
    XFlush (d);
}

void LinuxWindow::hideTip()
{
    native->tipWords = {};
    if (native->tip != 0 && native->d != nullptr)
    {
        XUnmapWindow (native->d, native->tip);
        XFlush (native->d);
    }
}

void LinuxWindow::handle (const void* raw)
{
    const auto& e = *(const XEvent*) raw;
    auto* d = native->d;
    if (native->tip != 0 && e.xany.window == native->tip)
    {
        if (e.type == Expose && e.xexpose.count == 0 && ! native->tipWords.isEmpty())
            if (auto* look = ui::look())
            {
                XWindowAttributes a;
                XGetWindowAttributes (d, native->tip, &a);
                auto* s = cairo_xlib_surface_create (d, native->tip, a.visual, native->tipW, native->tipH);
                auto* cr = cairo_create (s);
                {
                    cairo_scale (cr, native->scale, native->scale);
                    draw::CairoCanvas canvas (cr);
                    look->drawTip (canvas, native->tipWords, { 0, 0, (float) native->tipW / native->scale, (float) native->tipH / native->scale });
                }
                cairo_destroy (cr);
                cairo_surface_flush (s);
                cairo_surface_destroy (s);
                XFlush (d);
            }
        return;
    }
    const auto seconds = [] (::Time t) { return (double) t / 1000.0; };
    switch (e.type)
    {
        case Expose:
        {
            const float sc = native->scale;
            redraw ({ (float) e.xexpose.x / sc, (float) e.xexpose.y / sc, (float) e.xexpose.width / sc, (float) e.xexpose.height / sc });
        }
            break;
        case ConfigureNotify:
            if (e.xconfigure.width != native->width || e.xconfigure.height != native->height)
            {
                native->sizeTo (e.xconfigure.width, e.xconfigure.height);
                own.setSize ((float) native->width / native->scale, (float) native->height / native->scale);
                redraw ({ 0, 0, own.width(), own.height() });
            }
            break;
        case MapNotify:
            native->mapped = true;
            if (native->keysWhenMapped) { native->keysWhenMapped = false; if (native->shown) focusPopup (native->d, native->win); }
            redraw ({ 0, 0, own.width(), own.height() });
            break;
        case UnmapNotify:
            native->mapped = false;
            hideTip();
            break;
        case FocusIn: if (native->ic != nullptr) XSetICFocus (native->ic); own.activeChanged (true); break;
        case FocusOut: if (native->ic != nullptr) XUnsetICFocus (native->ic); own.activeChanged (false); break;
        case ClientMessage:
        {
            auto& c = *native->c;
            const auto type = e.xclient.message_type;
            if (type == c.wmProtocols && (Atom) e.xclient.data.l[0] == c.wmDelete && native->closable)
            {
                if (onClose) onClose(); else hide();
            }
            else if (type == c.xdndEnter) dragEntered (&e);
            else if (type == c.xdndPosition) dragMoved (&e);
            else if (type == c.xdndLeave) dragLeft();
            else if (type == c.xdndDrop) { native->dragged.dropWaiting = true; if (native->dragged.read || ! native->dragged.hasFiles) dropNow(); }
            break;
        }
        case SelectionNotify:
            if (e.xselection.property == native->c->dropped && native->dragged.asked) filesArrived();
            else if (e.xselection.property == None && native->dragged.asked) { native->dragged.read = true; if (native->dragged.dropWaiting) dropNow(); }
            break;
        case EnterNotify:
            own.mouseMove (native->pointOf (e.xcrossing.x, e.xcrossing.y), keysOf (e.xcrossing.state), seconds (e.xcrossing.time));
            break;
        case LeaveNotify:
            if (e.xcrossing.mode == NotifyNormal && (e.xcrossing.state & (Button1Mask | Button2Mask | Button3Mask)) == 0)
                own.mouseLeft (seconds (e.xcrossing.time));
            break;
        case MotionNotify:
        {
            const draw::Point p = native->pointOf (e.xmotion.x, e.xmotion.y);
            const int buttons = buttonsOf (e.xmotion.state);
            if (buttons != 0) own.mouseDrag (p, Modifiers (keysOf (e.xmotion.state).flags | buttons), seconds (e.xmotion.time));
            else own.mouseMove (p, keysOf (e.xmotion.state), seconds (e.xmotion.time));
            break;
        }
        case ButtonPress:
        {
            const draw::Point p = native->pointOf (e.xbutton.x, e.xbutton.y);
            const auto keys = keysOf (e.xbutton.state);
            const double t = seconds (e.xbutton.time);
            if (e.xbutton.button == Button4 || e.xbutton.button == Button5)
            {
                Wheel w;
                w.deltaY = e.xbutton.button == Button4 ? 50.0f / 256.0f : -50.0f / 256.0f;
                own.wheel (p, w, keys, t);
                break;
            }
            int button = 0;
            switch (e.xbutton.button)
            {
                case Button1: button = Modifiers::leftButton; break;
                case Button2: button = Modifiers::middleButton; break;
                case Button3: button = Modifiers::rightButton; break;
                case 8: button = Modifiers::back; break;
                case 9: button = Modifiers::forward; break;
                default: break;
            }
            if (button == 0) break;
            own.mouseDown (p, Modifiers (keys.flags | buttonsOf (e.xbutton.state) | button), t);
            break;
        }
        case ButtonRelease:
            if (e.xbutton.button >= Button4 && e.xbutton.button <= 7) break;   // the wheel's notches come as presses
            own.mouseUp (native->pointOf (e.xbutton.x, e.xbutton.y), keysOf (e.xbutton.state), seconds (e.xbutton.time));
            break;
        case KeyRelease:
        {
            // A release the server repeats a held key with is followed at once by a press
            // of the same key at the same time: not a release (JUCE's).
            if (XPending (native->d))
            {
                XEvent next;
                XPeekEvent (native->d, &next);
                if (next.type == KeyPress && next.xkey.keycode == e.xkey.keycode && next.xkey.time == e.xkey.time) break;
            }
            auto copy = e.xkey;
            if (noteHeld (copy, false)) own.keyState (false);
            break;
        }
        case KeyPress:
        {
            auto copy = e.xkey;
            {
                auto held = e.xkey;
                if (noteHeld (held, true)) own.keyState (true);
            }
            // What the input method typed (its composing done, or a letter it made of
            // several keys): UTF-8, straight to the text box, as the Mac's insertText.
            if (native->ic != nullptr)
            {
                char typed[256] = {};
                KeySym sym = 0;
                Status status = 0;
                auto ev = e.xkey;
                const int n = Xutf8LookupString (native->ic, &ev, typed, (int) sizeof (typed) - 1, &sym, &status);
                const bool chars = status == XLookupChars || status == XLookupBoth;
                const auto mods = keysOf (ev.state);
                if (chars && n > 0 && (e.xkey.keycode == 0 || n > 1 || (unsigned char) typed[0] >= 0x80)
                    && ! mods.isCtrlDown() && ! mods.isAltDown())
                {
                    if (auto* t = own.typingTarget()) { t->type (String (std::string (typed, (size_t) n))); break; }
                }
                if (e.xkey.keycode == 0) break;   // nothing more in it than what it typed
            }
            const auto k = keyOf (copy);
            // The system's typing first for a text box (unless it's a command), then the views, as the Mac's.
            if (auto* t = own.typingTarget(); t != nullptr && ! k.modifiers().isCtrlDown() && ! k.modifiers().isAltDown()
                                                && k.character() >= 0x20 && k.character() != 0x7f)
            {
                t->type (utf8Of (k.character()));
                break;
            }
            if (k.isValid()) own.key (k);
            break;
        }
        default: break;
    }
}

// ---- files dragged in from other programs (XDND, as JUCE's XWindowSystem read it) ----

void LinuxWindow::dragEntered (const void* raw)
{
    const auto& e = *(const XEvent*) raw;
    auto& c = *native->c;
    auto& g = native->dragged;
    g = {};
    g.source = (::Window) e.xclient.data.l[0];
    std::vector<Atom> types;
    if ((e.xclient.data.l[1] & 1) != 0)
    {
        // More than three kinds: listed on the source's XdndTypeList.
        Atom actual = 0;
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        if (XGetWindowProperty (native->d, g.source, c.xdndTypeList, 0, 1024, False, XA_ATOM, &actual, &format, &count, &left, &data) == Success && data != nullptr)
        {
            for (unsigned long i = 0; i < count; ++i) types.push_back (((Atom*) data)[i]);
            XFree (data);
        }
    }
    else
        for (int i = 2; i <= 4; ++i) if (e.xclient.data.l[i] != 0) types.push_back ((Atom) e.xclient.data.l[i]);
    g.hasFiles = std::find (types.begin(), types.end(), c.uriList) != types.end();
    if (g.hasFiles)
    {
        // Asked for at once (JUCE asked on the first move), read when the source answers.
        g.asked = true;
        XConvertSelection (native->d, c.xdndSelection, c.uriList, c.dropped, native->win, CurrentTime);
        XFlush (native->d);
    }
}

void LinuxWindow::dragMoved (const void* raw)
{
    const auto& e = *(const XEvent*) raw;
    auto& c = *native->c;
    auto& g = native->dragged;
    if ((::Window) e.xclient.data.l[0] != g.source) return;
    const int rx = (int) ((unsigned long) e.xclient.data.l[2] >> 16), ry = (int) (e.xclient.data.l[2] & 0xffff);
    int x = 0, y = 0;
    ::Window child = 0;
    XTranslateCoordinates (native->d, RootWindow (native->d, DefaultScreen (native->d)), native->win, rx, ry, &x, &y, &child);
    g.at = native->pointOf (x, y);
    g.placed = true;
    const bool taken = g.read && ! g.files.empty() && own.filesDragMove (g.files, g.at);
    XEvent reply {};
    reply.xclient.type = ClientMessage;
    reply.xclient.display = native->d;
    reply.xclient.window = g.source;
    reply.xclient.message_type = c.xdndStatus;
    reply.xclient.format = 32;
    reply.xclient.data.l[0] = (long) native->win;
    reply.xclient.data.l[1] = (taken ? 1 : 0) | 2;   // taken; and tell each move
    reply.xclient.data.l[4] = taken ? (long) c.xdndActionCopy : 0;
    XSendEvent (native->d, g.source, False, NoEventMask, &reply);
    XFlush (native->d);
}

void LinuxWindow::dragLeft()
{
    auto& g = native->dragged;
    if (g.read && ! g.files.empty()) own.filesDragExit (g.files);
    g = {};
}

void LinuxWindow::filesArrived()
{
    auto& c = *native->c;
    auto& g = native->dragged;
    Atom actual = 0;
    int format = 0;
    unsigned long count = 0, left = 0;
    unsigned char* data = nullptr;
    std::string list;
    if (XGetWindowProperty (native->d, native->win, c.dropped, 0, 1 << 20, True, AnyPropertyType, &actual, &format, &count, &left, &data) == Success && data != nullptr)
    {
        if (format == 8) list.assign ((const char*) data, count);
        XFree (data);
    }
    g.files = filesOf (list);
    g.read = true;
    if (g.dropWaiting) { dropNow(); return; }
    if (g.placed && ! g.files.empty()) own.filesDragMove (g.files, g.at);
}

void LinuxWindow::dropNow()
{
    auto& c = *native->c;
    auto& g = native->dragged;
    const auto source = g.source;
    const bool taken = g.read && ! g.files.empty() && own.filesDropped (g.files, g.at);
    g = {};
    if (source == 0) return;
    XEvent reply {};
    reply.xclient.type = ClientMessage;
    reply.xclient.display = native->d;
    reply.xclient.window = source;
    reply.xclient.message_type = c.xdndFinished;
    reply.xclient.format = 32;
    reply.xclient.data.l[0] = (long) native->win;
    reply.xclient.data.l[1] = taken ? 1 : 0;
    reply.xclient.data.l[2] = taken ? (long) c.xdndActionCopy : 0;
    XSendEvent (native->d, source, False, NoEventMask, &reply);
    XFlush (native->d);
}

} // namespace kf::ui
