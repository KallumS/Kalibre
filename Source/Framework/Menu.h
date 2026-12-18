/*
    kf::ui::Menu - Kalibre's own menu (stage 5b, layer 3, decision 0197):
    what a right-click, a button's menu or the menu bar offers, as a list of
    items, separators, headings and submenus. docs/framework/ui.md explains it.

    It's only what the menu holds; it's shown by the window's side
    (Source/App/UiJuce.h, uikf::show): the Mac's own menu (NSMenu) there, drawn
    by Kalibre on Windows and Linux (kf::ui::DrawnMenu), and the menu bar's by
    kf::ui::MenuBar (0199 layers 5 and 7). Its rules are JUCE's, so a menu built either way holds
    the same: a separator never first nor twice running, a submenu with
    nothing in it greyed, the number of items not counting separators.

    An item does something when chosen (its action), or is answered by its
    number (its id) to the call that showed the menu; 0 is "nothing chosen",
    and an item made with only its words and an action answers -1, as JUCE's.

    No JUCE. The message thread only.
*/

#pragma once

#include "Text.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace kf::ui
{

class Menu
{
public:
    struct Item
    {
        Item() = default;
        explicit Item (const String& t) : text (t), id (-1) {}   // -1, as JUCE's: chosen, it isn't "nothing"

        enum class Kind { item, separator, header };
        Kind kind = Kind::item;
        String text;
        int id = 0;                      // answered when chosen: 0 is "nothing chosen", -1 an item with only an action
        std::function<void()> action;    // done when chosen, after the menu has gone
        bool enabled = true, ticked = false;
        String keys;                     // its key, written beside it ("⌘J")
        bool coloured = false;
        uint32_t colour = 0;             // its words' colour (ARGB), if coloured
        std::shared_ptr<const Menu> sub; // a submenu, if it opens one

        Item& setAction (std::function<void()> a) { action = std::move (a); return *this; }
        Item& setEnabled (bool e) { enabled = e; return *this; }
        Item& setTicked (bool t = true) { ticked = t; return *this; }
        Item& setID (int i) { id = i; return *this; }
        Item& setKeys (const String& k) { keys = k; return *this; }
        Item& setColour (uint32_t argb) { coloured = true; colour = argb; return *this; }

        bool isSeparator() const { return kind == Kind::separator; }
        bool isHeader() const { return kind == Kind::header; }
    };

    // As JUCE's PopupMenu's calls of the same names.
    void addItem (Item);
    void addItem (const String& text, std::function<void()> action);
    void addItem (const String& text, bool enabled, bool ticked, std::function<void()> action);
    void addItem (int id, const String& text, bool enabled = true, bool ticked = false);
    // Greyed if it holds nothing (and has no id of its own).
    void addSubMenu (const String& text, Menu sub, bool enabled = true, bool ticked = false, int id = 0);
    // Not first, and not after another.
    void addSeparator();
    void addSectionHeader (const String& text);
    void clear() { list.clear(); }

    // Its items, separators not counted.
    int getNumItems() const;
    bool isEmpty() const { return list.empty(); }
    const std::vector<Item>& items() const { return list; }

    // The item answered by this id, in it or its submenus (nullptr if none).
    const Item* find (int id) const;
    // An item's place, as JUCE's PopupMenu would number them for a screen
    // reader: the text of each, submenus as "Parent > Child", for tests.
    std::vector<String> describe() const;

private:
    std::vector<Item> list;
};

} // namespace kf::ui
