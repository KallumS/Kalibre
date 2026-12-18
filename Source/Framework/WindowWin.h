/*
    kf::ui::WindowsWindow - a window of Kalibre's own on Windows (stage 5b,
    layer 6, decision 0197): a Win32 window whose content Kalibre draws with
    Windows' own drawing (kf::draw::D2DCanvas: Direct2D and DirectWrite) and
    tells kf::ui::Window of the mouse, the wheel, the keys and the typing as
    JUCE's HWNDComponentPeer did (a wheel's notch half the system's 120 over
    256, a key's character from WM_CHAR, Ctrl as Command). Its tip is a
    window of its own beside the pointer, where JUCE put it.

    Files dragged in from Explorer through OLE (IDropTarget); the system's
    input methods through IMM32, composed in the text box as JUCE's peer did.
    The screen reader through UI Automation (WindowsAccess, AccessWin.h).
    docs/framework/ui.md explains it.

    No JUCE. Windows only; the message thread only.
*/

#pragma once

#include "Window.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace kf::ui
{
class WindowsWindow : public WindowSystem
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
    WindowsWindow (View& content, Options);
    ~WindowsWindow() override;

    Window& window() { return own; }
    void show (bool takeKeys);
    void hide();
    bool isVisible() const;
    void setTitle (const String&);
    void setFrame (draw::Rect contentOnScreen);
    draw::Rect frame() const;
    float scale() const;   // pixels a point
    void setFullScreen (bool);
    bool isFullScreen() const;
    // The close button: what's done then; by default, hidden.
    std::function<void()> onClose;
    void* hwnd() const;
    void* dropTarget() const;   // its IDropTarget: what Explorer's drags are told (a test's)
    // Draws what's waiting now (a test's, before reading the pixels).
    void drawNow() override;
    // What it shows: its pixels, premultiplied 0xAARRGGBB, row by row (a test's look).
    std::vector<uint32_t> picture() const;
    void* tipWindow() const;   // the tip's HWND while one shows, else null
    // The input method's steps (WM_IME_COMPOSITION's composing and result strings;
    // a test's too): composed text typed in place and underlined, then set.
    void imeComposing (const String& text, int caretInText = -1);
    void imeDone (const String& text);
    bool isComposing() const;
    // The screen reader's way in (UI Automation): the window's provider
    // (IRawElementProviderFragmentRoot*) and a view's (IRawElementProviderFragment*),
    // not counted; WM_GETOBJECT answers with the first.
    void* accessibilityRoot();
    void* accessibilityElementFor (View&);

    using MenuShower = std::function<void (const Menu&, draw::Rect screenArea, const MenuShape&, std::function<void (int)>)>;
    static void setMenuShower (MenuShower);

    // WindowSystem
    void redraw (draw::Rect) override;
    void cursorChanged (const Cursor&) override;
    bool onScreen() const override;
    float pixelScale() const override { return scale(); }
    void* nativeParent() const override { return hwnd(); }
    void typingChanged() override;
    void endComposing() override;
    void showMenu (const Menu&, draw::Rect beside, const MenuShape&, std::function<void (int)> answer) override;
    void framesWanted (bool) override;
    draw::Point screenOrigin() const override;
    void movePointerTo (draw::Point) override;
    void showTip (const String&, draw::Point pointer) override;
    void hideTip() override;
    bool pointerHere() const override;
    void heard (View&, Heard) override;
    void viewGone (View&) override;

    struct Native;
    // One of the system's messages for the window (its window procedure's).
    intptr_t handle (unsigned int message, uintptr_t wParam, intptr_t lParam);

private:
    Window own;
    std::unique_ptr<Native> native;
    void paintWaiting();
    void placeInputMethod();
};

} // namespace kf::ui
