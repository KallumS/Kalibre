/*
    kf::ui::MacWindow - a window of Kalibre's own on the Mac (stage 5b, layer
    6, decision 0197): an NSWindow whose view draws Kalibre's views with the
    Mac's own drawing (kf::draw::MacCanvas) and tells kf::ui::Window of the
    mouse, the keys and the system's typing (accents held, Japanese and
    Chinese input, dictation: NSTextInputClient), as JUCE's NSView peer did.
    docs/framework/ui.md explains it.

    No JUCE. The Mac only; the message thread only.
*/

#pragma once

#include "Window.h"

#include <functional>
#include <memory>

namespace kf::ui
{
class MacWindow : public WindowSystem
{
public:
    struct Options
    {
        String title;
        draw::Rect frame { 100, 100, 640, 480 };   // its content, on the screen, y down from the top of the main screen
        bool resizable = true, closable = true, minimisable = true;
        bool titled = true;
        bool inFront = false;   // kept in front of other windows (JUCE's setAlwaysOnTop: the floating level)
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
        // On the Mac a panel that doesn't make its app the active one when clicked (the
        // other's menus stay at the top of the screen), on every Space, never in the
        // Window menu's cycle.
        bool bare = false;
    };
    MacWindow (View& content, Options);
    ~MacWindow() override;

    Window& window() { return own; }
    // Shown in front; taking the keys from other apps' windows only if asked.
    void show (bool takeKeys);
    void hide();
    bool isVisible() const;
    void setTitle (const String&);
    void setFrame (draw::Rect contentOnScreen);
    draw::Rect frame() const;
    void setFullScreen (bool);
    bool isFullScreen() const;
    // The red button (or Command-W): what's done then; by default, hidden.
    std::function<void()> onClose;
    void* nsWindow() const;
    void* nsView() const;
    // Draws what's waiting now (a test's, before reading the pixels).
    void drawNow() override;

    // A menu on the Mac, shown for the window (set by the app: its NSMenu maker).
    using MenuShower = std::function<void (const Menu&, draw::Rect screenArea, const MenuShape&, std::function<void (int)>)>;
    static void setMenuShower (MenuShower);

    // WindowSystem
    void redraw (draw::Rect) override;
    void cursorChanged (const Cursor&) override;
    bool onScreen() const override;
    float pixelScale() const override;
    void* nativeParent() const override { return nsView(); }
    void typingChanged() override;
    void endComposing() override;
    void showMenu (const Menu&, draw::Rect beside, const MenuShape&, std::function<void (int)> answer) override;
    void framesWanted (bool) override;
    draw::Point screenOrigin() const override;
    void movePointerTo (draw::Point) override;
    void heard (View&, Heard) override;
    void viewGone (View&) override;
    void showTip (const String&, draw::Point pointer) override;
    void hideTip() override;
    bool pointerHere() const override;
    // A view as the Mac's screen reader finds it (an NSAccessibilityElement), made when first asked.
    void* accessibilityElementFor (View&);
    // The tip's window while one shows (a test's look), else null.
    void* tipWindow() const;

    struct Native;

private:
    Window own;
    std::unique_ptr<Native> native;
};

} // namespace kf::ui
