// Lv2Ui on Linux (0199 layer 4): the window of the host's own that an LV2
// plug-in's window is made in, as JUCE's XEmbedComponent made and kept it
// (JUCE's LV2 editor used one, wanting the keys' focus, a plug-in's own
// resizing undone). Its own connection to the X server: a window's id is the
// server's, any connection can use it, so it's put in the window Kalibre's
// view gives (NativeChild's, on a connection of its own) by its id.
// Not ported from JUCE's: the keys' focus through XEmbed (JUCE's shared key
// window, its focus messages), which Kalibre's own window doesn't do for any
// plug-in yet.
#include "Lv2Ui.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <algorithm>
#include <cstring>
#include <utility>

namespace kal::lv2::native
{
namespace
{
Display* display()
{
    static Display* d = XOpenDisplay (nullptr);
    return d;
}
int quiet (Display*, XErrorEvent*) { return 0; }   // a window gone first (the plug-in's, its parent): no exit

// XEmbed's words, as JUCE's.
constexpr long embeddedNotify = 0;
constexpr long mappedFlag = 1 << 0;
constexpr int maxVersion = 0;

struct QuietErrors
{
    QuietErrors() : before (XSetErrorHandler (quiet)) {}
    ~QuietErrors() { XSetErrorHandler (before); }
    int (*before) (Display*, XErrorEvent*);
};
} // namespace

bool windowSize (unsigned long window, int& width, int& height)
{
    width = height = 0;
    auto* d = display();
    if (d == nullptr || window == 0) return false;
    const QuietErrors q;
    ::Window root = 0;
    int x = 0, y = 0;
    unsigned int w = 0, h = 0, border = 0, depth = 0;
    if (! XGetGeometry (d, (::Drawable) window, &root, &x, &y, &w, &h, &border, &depth)) return false;
    width = (int) w;
    height = (int) h;
    return true;
}

bool windowOnScreen (unsigned long window, int& x, int& y, int& width, int& height, bool& viewable)
{
    x = y = width = height = 0;
    viewable = false;
    auto* d = display();
    if (d == nullptr || window == 0) return false;
    const QuietErrors q;
    XWindowAttributes a;
    if (! XGetWindowAttributes (d, (::Window) window, &a)) return false;
    ::Window child = 0;
    if (! XTranslateCoordinates (d, (::Window) window, a.root, 0, 0, &x, &y, &child)) return false;
    width = a.width;
    height = a.height;
    viewable = a.map_state == IsViewable;
    return true;
}

struct HostWindow::Impl
{
    Display* dpy = display();
    ::Window host = 0, client = 0, parent = 0;
    int width = 1, height = 1;
    bool hostMapped = false, clientMapped = false, supportsXembed = false;
    int xembedVersion = maxVersion;
    Atom infoAtom = 0, messageTypeAtom = 0;

    ::Window root() const { return XRootWindow (dpy, XDefaultScreen (dpy)); }

    // Whether the plug-in's window says it wants to be seen (no XEmbed: yes), as JUCE's getXEmbedMappedFlag.
    bool xembedMapped()
    {
        if (client == 0) return false;
        Atom actualType = 0;
        int actualFormat = 0;
        unsigned long items = 0, after = 0;
        unsigned char* data = nullptr;
        const auto got = XGetWindowProperty (dpy, client, infoAtom, 0, 2, False, infoAtom, &actualType, &actualFormat, &items, &after, &data);
        bool mapped = true;
        supportsXembed = false;
        xembedVersion = maxVersion;
        if (got == Success && actualFormat == 32 && items >= 2 && data != nullptr)
        {
            long version = 0, flags = 0;
            std::memcpy (&version, data, sizeof (long));
            std::memcpy (&flags, data + sizeof (long), sizeof (long));
            supportsXembed = true;
            xembedVersion = (int) std::min ((long) maxVersion, version);
            mapped = (flags & mappedFlag) != 0;
        }
        if (data != nullptr) XFree (data);
        return mapped;
    }

    // JUCE's WindowMappers: both seen once the host's in a window (and the plug-in's wants to be).
    void updateMapping()
    {
        const bool placed = parent != 0;
        if (host != 0 && std::exchange (hostMapped, placed) != placed)
        {
            if (placed) XMapWindow (dpy, host);
            else XUnmapWindow (dpy, host);
        }
        const bool clientShown = client != 0 && placed && xembedMapped();
        if (client != 0 && std::exchange (clientMapped, clientShown) != clientShown)
        {
            if (clientShown) XMapWindow (dpy, client);
            else XUnmapWindow (dpy, client);
        }
        XFlush (dpy);
    }

    void sendXEmbed (long opcode, long minor, long data1, long data2)
    {
        XClientMessageEvent msg;
        std::memset (&msg, 0, sizeof msg);
        msg.window = client;
        msg.type = ClientMessage;
        msg.message_type = messageTypeAtom;
        msg.format = 32;
        msg.data.l[0] = (long) CurrentTime;
        msg.data.l[1] = opcode;
        msg.data.l[2] = minor;
        msg.data.l[3] = data1;
        msg.data.l[4] = data2;
        XSendEvent (dpy, client, False, NoEventMask, (XEvent*) &msg);
        XSync (dpy, False);
    }

    // The plug-in's window found in the host's (JUCE's setClient, not reparented: it made it there).
    void setClient (::Window w)
    {
        removeClient();
        if (w == 0) return;
        client = w;
        XResizeWindow (dpy, client, (unsigned int) width, (unsigned int) height);   // the host's size, not its own
        const long mask = StructureNotifyMask | PropertyChangeMask | FocusChangeMask;
        XWindowAttributes attr;
        if (XGetWindowAttributes (dpy, client, &attr) && (mask & attr.your_event_mask) != mask)
            XSelectInput (dpy, client, attr.your_event_mask | mask);
        xembedMapped();
        updateMapping();
        if (supportsXembed) sendXEmbed (embeddedNotify, 0, (long) host, xembedVersion);
    }

    void removeClient()
    {
        if (client == 0) return;
        XSelectInput (dpy, client, 0);
        if (hostMapped) XUnmapWindow (dpy, host);
        hostMapped = false;
        if (clientMapped) XUnmapWindow (dpy, client);
        clientMapped = false;
        XReparentWindow (dpy, client, root(), 0, 0);
        client = 0;
        XSync (dpy, False);
    }

    // The host this size, the plug-in's window with it (JUCE's componentMovedOrResized).
    void fitNow()
    {
        if (host == 0 || parent == 0) return;
        XWindowAttributes attr;
        if (XGetWindowAttributes (dpy, host, &attr) && (attr.x != 0 || attr.y != 0 || attr.width != width || attr.height != height))
            XMoveResizeWindow (dpy, host, 0, 0, (unsigned int) width, (unsigned int) height);
        if (client != 0 && XGetWindowAttributes (dpy, client, &attr) && (attr.width != width || attr.height != height))
            XMoveResizeWindow (dpy, client, 0, 0, (unsigned int) width, (unsigned int) height);
        XFlush (dpy);
    }
};

HostWindow::HostWindow() : impl (std::make_unique<Impl>())
{
    auto& i = *impl;
    if (i.dpy == nullptr) return;
    const QuietErrors q;
    i.infoAtom = XInternAtom (i.dpy, "_XEMBED_INFO", False);
    i.messageTypeAtom = XInternAtom (i.dpy, "_XEMBED", False);
    XSetWindowAttributes swa;
    std::memset (&swa, 0, sizeof swa);
    swa.border_pixel = 0;
    swa.background_pixmap = None;
    swa.override_redirect = True;
    swa.event_mask = SubstructureNotifyMask | StructureNotifyMask | FocusChangeMask;
    i.host = XCreateWindow (i.dpy, i.root(), 0, 0, 1, 1, 0, CopyFromParent, InputOutput, CopyFromParent,
                            CWEventMask | CWBorderPixel | CWBackPixmap | CWOverrideRedirect, &swa);
    // The plug-in makes its window in this one, perhaps on another connection: it's on the server before its id is given.
    XSync (i.dpy, False);
}

HostWindow::~HostWindow()
{
    auto& i = *impl;
    if (i.dpy == nullptr || i.host == 0) return;
    const QuietErrors q;
    i.removeClient();
    XDestroyWindow (i.dpy, i.host);
    XSync (i.dpy, False);
    XEvent event;
    while (XCheckWindowEvent (i.dpy, i.host, ~0L, &event) == True) {}
    i.host = 0;
}

unsigned long HostWindow::id() const { return (unsigned long) impl->host; }

void HostWindow::placeIn (unsigned long parent, int width, int height)
{
    auto& i = *impl;
    if (i.dpy == nullptr || i.host == 0) return;
    const QuietErrors q;
    i.width = std::max (1, width);
    i.height = std::max (1, height);
    const auto p = (::Window) parent;
    if (p == i.parent) { i.fitNow(); return; }
    if (p == 0 && i.hostMapped) { XUnmapWindow (i.dpy, i.host); i.hostMapped = false; }
    XReparentWindow (i.dpy, i.host, p != 0 ? p : i.root(), 0, 0);
    i.parent = p;
    i.fitNow();
    i.updateMapping();
    XSync (i.dpy, False);
}

void HostWindow::fit (int width, int height)
{
    auto& i = *impl;
    if (i.dpy == nullptr) return;
    const QuietErrors q;
    i.width = std::max (1, width);
    i.height = std::max (1, height);
    i.fitNow();
}

void HostWindow::poll()
{
    auto& i = *impl;
    if (i.dpy == nullptr || i.host == 0) return;
    const QuietErrors q;
    bool refit = false;
    while (XPending (i.dpy) > 0)
    {
        XEvent e;
        XNextEvent (i.dpy, &e);
        if (e.xany.window == i.client && i.client != 0)
        {
            if (e.type == PropertyNotify && e.xproperty.atom == i.infoAtom) i.updateMapping();
            else if (e.type == ConfigureNotify) refit = true;   // its own resizing undone (JUCE's, later too)
            else if (e.type == DestroyNotify) { i.client = 0; i.clientMapped = false; }
        }
        else if (e.xany.window == i.host)
        {
            if (e.type == ReparentNotify && e.xreparent.parent == i.host && e.xreparent.window != i.client)
                i.setClient (e.xreparent.window);
            else if (e.type == CreateNotify && e.xcreatewindow.parent != e.xcreatewindow.window
                     && e.xcreatewindow.parent == i.host && e.xcreatewindow.window != i.client)
                i.setClient (e.xcreatewindow.window);
            else if (e.type == GravityNotify) refit = true;
        }
    }
    if (refit) i.fitNow();
}

void HostWindow::removeClient()
{
    if (impl->dpy == nullptr) return;
    const QuietErrors q;
    impl->removeClient();
}
} // namespace kal::lv2::native
