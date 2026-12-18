/*
    kf::ui::DrawnMenu - a menu Kalibre draws itself, in pop-up windows of
    Kalibre's own (stage 6, layer 5, decision 0199): Windows' and Linux's
    menus, in place of JUCE's PopupMenu; on the Mac the Mac's own menus stay
    (this one is there for the tests). docs/framework/ui.md explains it.

    It is JUCE's PopupMenu, ported rule for rule (juce_PopupMenu.cpp's
    MenuWindow and MouseSourceState): where it opens (below or above an area,
    beside a submenu's item, at a point, kept on the screen), its columns and
    sizes as the look says (Look::menuItemSize, the keys' words beside an
    item's), its scrolling when taller than the screen, a list's chosen item
    over its box; the pointer followed wherever it is (every window of
    Kalibre's own tells it, Window::setPointerWatch, and it looks itself 20
    times a second), submenus opening after 100 ms on an item and the
    pointer's path toward one kept to, the keys (Up and Down past what can't
    be chosen, Right and Left into and out of submenus, Return or Space,
    Escape), a press elsewhere closing it (Window::addModal: each of its
    windows on top while open); and once chosen, the answer after its windows
    have gone, then the item's action, each a message later, as JUCE's.

    One at a time: a menu opening lets go of the one open (answered 0).

    No JUCE. The message thread only.
*/

#pragma once

#include "Menu.h"
#include "Window.h"

#include <functional>
#include <memory>
#include <vector>

namespace kf::ui
{
class DrawnMenu
{
public:
    // Where and how it opens (JUCE's PopupMenu::Options).
    struct Options
    {
        draw::Rect target;   // on the screen, in points; empty (no width or height): at that point
        int minimumWidth = 0, minimumColumns = 1, maximumColumns = 0, itemHeight = 0;
        int visibleId = 0;    // this item shown, over the target's top if there's room (a list's chosen)
        int selectedId = 0;   // this item lit at first, under the keys
        // What it was opened for, when that's a part on the screen (JUCE's target
        // component): gone, the menu goes; a press on it closes the menu a moment
        // later rather than at once (so it doesn't open again); Left and Right
        // with no submenu to go into are its.
        std::function<bool()> targetGone;
        std::function<bool (draw::Point screen)> overTarget;
        std::function<bool (const Key&)> targetKey;
        // Told of the pointer wherever it is while the menu is open, before the
        // menu is (JUCE's menu bar, a global mouse listener while its menu's open).
        std::function<void (const Window::Pointer&)> heardToo;
    };

    // What it needs of the system around it (the app's; a test may change parts).
    struct System
    {
        // A small window of Kalibre's own showing the view, with no frame, over
        // the others, a shadow under it, never taking the keys (JUCE's menu window).
        struct Holder
        {
            virtual ~Holder() = default;
            virtual Window& window() = 0;
            virtual void setFrame (draw::Rect onScreen) = 0;
            virtual void show() = 0;
            virtual void hide() = 0;
        };
        std::function<std::unique_ptr<Holder> (View&, draw::Rect onScreen)> makeWindow;   // none: a window with no screen
        std::function<draw::Point()> pointer;                  // where the pointer is on the screen
        std::function<bool()> buttonsDown;                     // a mouse button held now
        std::function<draw::Rect (draw::Point)> screenArea;    // the usable part of the screen that holds a point
        std::function<bool()> inFront;                         // the app is the one in front (JUCE's isForegroundProcess)
        std::function<uint32_t()> now;                         // milliseconds (JUCE's getMillisecondCounter)
        // The system's other windows (JUCE's) to tell of the pointer from now on, or
        // not: on while a menu is open, off once it's gone (none: only Kalibre's own).
        std::function<void (bool on)> watchOthers;
    };
    static void setSystem (System);
    static System& system();

    // Shown; answered once with the chosen item's id (0: none) a moment after
    // its windows have gone, the item's action a moment after that.
    static void show (const Menu&, Options, std::function<void (int)> answer);
    static bool isOpen();       // shown, or chosen in and not yet answered
    static void dismissAll();   // let go of, answering 0 (JUCE's dismissAllActiveMenus)

    // The pointer, from what tells of it outside Kalibre's own windows (JUCE's).
    static void pointerEvent (const Window::Pointer&);
    // A press outside the menus (JUCE's inputAttemptWhenModal), and whether a
    // point is over one of its windows.
    static void pressElsewhere();
    static bool overAnyMenu (draw::Point screen);

    // What's open now, for the tests: the menu, then each submenu open from it.
    static int levels();
    static draw::Rect frameOf (int level);                  // its window, on the screen
    static std::vector<draw::Rect> itemsOf (int level);     // each item's place in its window (JUCE's item components')
    static int litOf (int level);                           // the item drawn lit (a heading or separator never is), or -1
    static int currentOf (int level);                       // the item under the keys or the pointer, or -1
    static int scrolledOf (int level);                      // how far its items are scrolled up
    static Window* windowOf (int level);

    struct Level;
};

} // namespace kf::ui
