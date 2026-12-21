/*
    kf::ui::LinuxWindow - a window of Kalibre's own on Linux (stage 5b, layer
    6, decision 0197): an X11 window whose content Kalibre draws with Linux's
    own drawing (kf::draw::CairoCanvas: Cairo and Pango) and tells
    kf::ui::Window of the mouse, the wheel and the keys as JUCE's
    LinuxComponentPeer did (a wheel's notch 50/256 a step, Ctrl as Command).
    Its tip is a window of its own beside the pointer, where JUCE put it.

    The X server's messages are read on the message thread: a small thread
    only waits for them to arrive and asks the message thread to read them.

    Files dragged in from other programs by the XDND protocol (a file
    manager's text/uri-list). The system's input method through XIM (IBus,
    fcitx, or X11's own for accents), which JUCE's had not: what it composes
    shown by it, then typed in. Points, not pixels: the screen's scale as
    JUCE worked it out. Full screen as JUCE's. Not yet: the screen reader
    (AT-SPI). docs/framework/ui.md explains it.

    No JUCE. Linux only (built where X11, Cairo and Pango's headers are); the
    message thread only.
*/

#pragma once

#include "Window.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace kf::ui
{
class LinuxWindow : public WindowSystem
{
public:
    struct Options
    {
        String title;
        draw::Rect frame { 100, 100, 640, 480 };   // its content, on the screen, in points
        bool resizable = true, closable = true;
        bool inFront = false;   // kept in front of other windows (JUCE's setAlwaysOnTop)
        draw::Point smallest;   // the least its content may be resized to, in points (0: any)
        // A small window with no frame or title, a shadow, over the others, taking the keys
        // (JUCE's windowIsTemporary with a drop shadow: the toolbox). See Window::setPopup.
        bool popup = false;
        // A pop-up that never takes the keys, nor the app's focus when clicked (a menu's
        // window, JUCE's windowIgnoresKeyPresses): the keys stay with the window they're in.
        bool takesKeys = true;
        // Bare: no frame, title, shadow or place in the taskbar, not over the others, taking
        // the keys; a window that sits over a place in another program's (JUCE's addToDesktop
        // with no flags: a plug-in apart's window, 0192 layer 3; 0199 layer 7, piece 6).
        bool bare = false;
    };
    LinuxWindow (View& content, Options);
    ~LinuxWindow() override;

    // False if there's no X server to show it on (DISPLAY unset): then it does nothing.
    bool isConnected() const;

    Window& window() { return own; }
    void show (bool takeKeys);
    void hide();
    bool isVisible() const;
    void setTitle (const String&);
    void setFrame (draw::Rect contentOnScreen);
    draw::Rect frame() const;   // in points: pixels over scale()
    float scale() const;        // pixels a point (GDK_SCALE, else the screen's dpi over 96, as JUCE)
    void setFullScreen (bool);
    bool isFullScreen() const;
    // The window manager's close button: what's done then; by default, hidden.
    std::function<void()> onClose;
    unsigned long xWindow() const;   // X11's Window (files may be dragged onto it: XdndAware)
    void* xDisplay() const;          // X11's Display*
    // Draws what's waiting now, and reads what the X server has sent (a test's).
    void drawNow() override;
    void dispatchPending();
    // What it shows: its pixels, premultiplied 0xAARRGGBB, row by row (a test's look).
    std::vector<uint32_t> picture() const;
    unsigned long tipWindow() const;   // the tip's X11 window while one shows, else 0
    bool hasInputMethod() const;       // an input method answered (XIM)

    using MenuShower = std::function<void (const Menu&, draw::Rect screenArea, const MenuShape&, std::function<void (int)>)>;
    static void setMenuShower (MenuShower);

    // WindowSystem
    void redraw (draw::Rect) override;
    void cursorChanged (const Cursor&) override;
    bool onScreen() const override;
    float pixelScale() const override { return scale(); }
    void* nativeParent() const override { return (void*) (uintptr_t) xWindow(); }
    void showMenu (const Menu&, draw::Rect beside, const MenuShape&, std::function<void (int)> answer) override;
    void framesWanted (bool) override;
    draw::Point screenOrigin() const override;
    void movePointerTo (draw::Point) override;
    void showTip (const String&, draw::Point pointer) override;
    void hideTip() override;
    bool pointerHere() const override;

    struct Native;
    void handle (const void* xEvent);   // one of the X server's events (the reader's)

private:
    Window own;
    std::unique_ptr<Native> native;
    void paintWaiting();
    void dragEntered (const void* xEvent);
    void dragMoved (const void* xEvent);
    void dragLeft();
    void filesArrived();
    void dropNow();
};

} // namespace kf::ui
