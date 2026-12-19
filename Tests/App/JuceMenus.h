// JUCE's PopupMenu for Kalibre's menus (0199 layer 7, piece 6): what
// KALIBRE_JUCE_MENUS=on gave before JUCE's menus left Kalibre. The tests that
// compare Kalibre's drawn menu with JUCE's show JUCE's here, until piece 8:
// `testing::JuceMenus juce;` and every menu shown meanwhile is JUCE's PopupMenu,
// with the options Kalibre's bridge gave it.
#pragma once

#include "UiJuce.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace kal::testing
{
struct JuceMenus
{
    explicit JuceMenus (bool on = true) { set (on); }
    ~JuceMenus() { set (false); }

    // JUCE's options for where a menu was asked for, as the bridge made them before.
    static juce::PopupMenu::Options optionsFor (const uikf::MenuPlace& place)
    {
        auto o = juce::PopupMenu::Options();
        if (place.attached != nullptr) o = o.withTargetComponent (static_cast<juce::Component*> (place.attached));
        else if (place.area) o = o.withTargetScreenArea (uikf::toJuce (*place.area));
        if (place.atPointer) o = o.withMousePosition();
        if (auto* shape = place.list)
        {
            o = o.withItemThatMustBeVisible (shape->chosen)
                 .withInitiallySelectedItem (shape->chosen)
                 .withMinimumWidth (shape->minimumWidth);
            if (shape->oneColumn) o = o.withMaximumNumColumns (1);
            if (shape->itemHeight > 0) o = o.withStandardItemHeight (shape->itemHeight);
        }
        return o;
    }
    static int& open() { static int n = 0; return n; }   // shown and not yet answered

    static void set (bool on)
    {
        auto& other = uikf::otherMenusForTests();
        if (! on) { other = {}; return; }
        other.show = [] (const kf::ui::Menu& menu, const uikf::MenuPlace& place, uikf::Answer answer)
        {
            ++open();
            uikf::toJuce (menu).showMenuAsync (optionsFor (place), [answer = std::move (answer)] (int r) { --open(); if (answer) answer (r); });
        };
        other.open = [] { return open() > 0; };
        other.dismiss = [] { juce::PopupMenu::dismissAllActiveMenus(); };
    }
};
} // namespace kal::testing
