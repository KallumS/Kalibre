/*
    kf::ui::MenuBar - the row of menu names along the top of Kalibre's window on
    Windows and Linux (stage 6, layer 7, decision 0199): File, Edit, Track...,
    each opening its menu (a kf::ui::DrawnMenu) below it. On the Mac the menu
    bar is the Mac's own (MenusMac.mm).

    It is JUCE's MenuBarComponent, ported rule for rule
    (juce_MenuBarComponent.cpp): each name as wide as the look says, from the
    left; a press on one opens its menu under it, at least as wide as the
    name; while a menu is open the pointer over another name opens that one
    instead, Left and Right open the next one round, and a press on the bar
    where there's no name closes it; the names lit under the pointer and while
    open; and once a menu has gone, the name under the pointer looked for
    again, a message later. A screen reader hears each name as a menu item.

    The menus come from what holds it (`Model`), asked as each opens, so they
    show what's true then.

    No JUCE. The message thread only. docs/framework/drawn-menu.md.
*/

#pragma once

#include "Menu.h"
#include "Ui.h"
#include "Window.h"

#include <functional>
#include <memory>
#include <vector>

namespace kf::ui
{
class MenuBar : public View
{
public:
    // What it shows: the names, and each one's menu (JUCE's MenuBarModel);
    // `activated` is told when a menu first opens and when the last has gone.
    struct Model
    {
        std::function<std::vector<String>()> names;
        std::function<Menu (int index)> menu;
        std::function<void (bool)> activated;
    };
    explicit MenuBar (Model);
    ~MenuBar() override;

    // The names asked for again (JUCE's menuBarItemsChanged): laid out again if they changed.
    void itemsChanged();

    // Its menu opened (-1: none open), as a press on the name does.
    void showMenu (int index);
    int openIndex() const { return currentPopupIndex; }      // the one whose menu is open, or -1
    int indexUnderPointer() const { return itemUnderMouse; }  // the name lit under the pointer, or -1
    int numItems() const { return (int) names.size(); }
    draw::IntRect itemBounds (int index) const;               // a name's place in the bar
    int itemAt (draw::IntPoint) const;

    void paint (draw::Canvas&) override;
    void resized() override;
    void mouseEnter (const Mouse&) override;
    void mouseExit (const Mouse&) override;
    void mouseDown (const Mouse&) override;
    void mouseDrag (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    void mouseMove (const Mouse&) override;
    bool keyPressed (const Key&) override;
    void themeChanged() override { resized(); repaint(); }

private:
    struct Item;
    Model model;
    std::vector<String> names;
    std::vector<std::unique_ptr<Item>> items;
    std::vector<draw::IntRect> places;
    int itemUnderMouse = -1, currentPopupIndex = -1, topLevelIndexDismissed = 0, numActiveMenus = 0;
    draw::IntPoint lastMousePos;
    bool pointerOver = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    void setItemUnderMouse (int);
    void setOpenItem (int);
    void updateItemUnderMouse (draw::IntPoint);
    void repaintMenuItem (int);
    void menuDismissed (int topLevelIndex, int itemId);
    void handleCommandMessage (int);
    void pointerElsewhere (const Window::Pointer&);
    draw::IntPoint pointerHere() const;
};
} // namespace kf::ui
