// Kalibre Test Plugin's window on Linux (View.h): an X11 child of the host's
// window, on a connection of its own, its events read by a thread of its own
// (every Xlib call under one lock, so the host's thread can resize it).
#include "View.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <atomic>
#include <mutex>
#include <poll.h>
#include <thread>

namespace kaltest
{
namespace
{
struct X11View final : NativeView
{
    Display* display = nullptr;
    Window window = 0;
    std::mutex lock;
    std::atomic<bool> stop { false };
    std::thread events;
    int width, height;

    X11View (Window parent, int w, int h) : width (w), height (h)
    {
        display = XOpenDisplay (nullptr);
        if (display == nullptr) return;
        const int screen = DefaultScreen (display);
        window = XCreateSimpleWindow (display, parent, 0, 0, (unsigned) w, (unsigned) h, 0, 0, colour (0x2b5f8a));
        XSelectInput (display, window, ExposureMask | StructureNotifyMask);
        XMapRaised (display, window);
        XFlush (display);
        (void) screen;
        events = std::thread ([this] { run(); });
    }
    ~X11View() override
    {
        stop = true;
        if (events.joinable()) events.join();
        if (display != nullptr)
        {
            if (window != 0) XDestroyWindow (display, window);
            XCloseDisplay (display);
        }
    }

    unsigned long colour (unsigned rgb) const
    {
        XColor c {};
        c.red = (unsigned short) (((rgb >> 16) & 0xff) * 257);
        c.green = (unsigned short) (((rgb >> 8) & 0xff) * 257);
        c.blue = (unsigned short) ((rgb & 0xff) * 257);
        c.flags = DoRed | DoGreen | DoBlue;
        XAllocColor (display, DefaultColormap (display, DefaultScreen (display)), &c);
        return c.pixel;
    }

    void draw()
    {
        GC gc = XCreateGC (display, window, 0, nullptr);
        XSetForeground (display, gc, colour (0x2b5f8a));
        XFillRectangle (display, window, gc, 0, 0, (unsigned) width, (unsigned) height);
        XSetForeground (display, gc, colour (0xe8b04a));
        XFillRectangle (display, window, gc, 0, 0, (unsigned) width, 40);
        XFillRectangle (display, window, gc, 0, 0, (unsigned) width, 3);
        XFillRectangle (display, window, gc, 0, height - 3, (unsigned) width, 3);
        XFillRectangle (display, window, gc, 0, 0, 3, (unsigned) height);
        XFillRectangle (display, window, gc, width - 3, 0, 3, (unsigned) height);
        XSetForeground (display, gc, colour (0xffffff));
        auto centred = [&] (const std::string& s, int top, int h)
        {
            XFontStruct* font = XQueryFont (display, XGContextFromGC (gc));
            const int textWidth = font != nullptr ? XTextWidth (font, s.c_str(), (int) s.size()) : (int) s.size() * 6;
            const int ascent = font != nullptr ? font->ascent : 10, descent = font != nullptr ? font->descent : 2;
            if (font != nullptr) XFreeFontInfo (nullptr, font, 0);
            XDrawString (display, window, gc, (width - textWidth) / 2, top + (h + ascent - descent) / 2, s.c_str(), (int) s.size());
        };
        centred ("Kalibre Test Plugin", 0, height);
        centred (std::to_string (width) + " x " + std::to_string (height), height - 40, 40);
        XFreeGC (display, gc);
        XFlush (display);
    }

    void run()
    {
        pollfd fd { ConnectionNumber (display), POLLIN, 0 };
        while (! stop)
        {
            poll (&fd, 1, 50);
            std::lock_guard<std::mutex> g (lock);
            bool redraw = false;
            while (XPending (display) > 0)
            {
                XEvent e;
                XNextEvent (display, &e);
                if (e.type == Expose && e.xexpose.count == 0) redraw = true;
                if (e.type == ConfigureNotify) { width = e.xconfigure.width; height = e.xconfigure.height; redraw = true; }
                if (e.type == MapNotify) redraw = true;
            }
            if (redraw) draw();
        }
    }

    void* handle() const override { return (void*) (uintptr_t) window; }
    void setSize (int w, int h) override
    {
        std::lock_guard<std::mutex> g (lock);
        if (display == nullptr) return;
        XResizeWindow (display, window, (unsigned) w, (unsigned) h);
        XFlush (display);
    }
};
} // namespace

std::unique_ptr<NativeView> makeNativeView (void* parent, int width, int height, TestPlugin&)
{
    auto v = std::make_unique<X11View> ((Window) (uintptr_t) parent, width, height);
    if (v->display == nullptr) return nullptr;
    return v;
}
} // namespace kaltest
