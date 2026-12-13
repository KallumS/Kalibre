/*
    kf::ui::WindowsWindow - a window of Kalibre's own on Windows (stage 5b,
    layer 6, decision 0197): a Win32 window whose content Kalibre draws with
    Windows' own drawing (kf::draw::D2DCanvas: Direct2D and DirectWrite) and
    tells kf::ui::Window of the mouse, the wheel, the keys and the typing as
    JUCE's HWNDComponentPeer did (a wheel's notch half the system's 120 over
    256, a key's character from WM_CHAR, Ctrl as Command). Its tip is a
    window of its own beside the pointer, where JUCE put it.

    Files dragged in from Explorer through OLE (IDropTarget). Not yet: the
    system's input methods (IME) and the screen reader (UI Automation).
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
    // The close button: what's done then; by default, hidden.
    std::function<void()> onClose;
    void* hwnd() const;
    void* dropTarget() const;   // its IDropTarget: what Explorer's drags are told (a test's)
    // Draws what's waiting now (a test's, before reading the pixels).
    void drawNow();
    // What it shows: its pixels, premultiplied 0xAARRGGBB, row by row (a test's look).
    std::vector<uint32_t> picture() const;
    void* tipWindow() const;   // the tip's HWND while one shows, else null

    using MenuShower = std::function<void (const Menu&, draw::Rect screenArea, const MenuShape&, std::function<void (int)>)>;
    static void setMenuShower (MenuShower);

    // WindowSystem
    void redraw (draw::Rect) override;
    void cursorChanged (const Cursor&) override;
    bool onScreen() const override;
    void showMenu (const Menu&, draw::Rect beside, const MenuShape&, std::function<void (int)> answer) override;
    void framesWanted (bool) override;
    draw::Point screenOrigin() const override;
    void movePointerTo (draw::Point) override;
    void showTip (const String&, draw::Point pointer) override;
    void hideTip() override;

    struct Native;
    // One of the system's messages for the window (its window procedure's).
    intptr_t handle (unsigned int message, uintptr_t wParam, intptr_t lParam);

private:
    Window own;
    std::unique_ptr<Native> native;
    void paintWaiting();
};

} // namespace kf::ui
