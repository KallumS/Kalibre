// Stage 5b (decision 0197): the window's own views, menus, controls, text and
// windows, held to JUCE's. Layer 1: what a screen reader finds, counted.

#include "Check.h"
#include "Demo.h"
#include "MainComponent.h"
#include "Theme.h"

#include <map>

using namespace kal;
using namespace juce;

namespace
{
struct ReaderView
{
    int controls = 0, named = 0, all = 0;
    std::map<String, int> byRole, unnamedByRole;
    StringArray unnamed;
};

String roleName (AccessibilityRole r)
{
    switch (r)
    {
        case AccessibilityRole::button: return "button";
        case AccessibilityRole::toggleButton: return "toggle";
        case AccessibilityRole::radioButton: return "radio";
        case AccessibilityRole::comboBox: return "combo box";
        case AccessibilityRole::slider: return "slider";
        case AccessibilityRole::editableText: return "text box";
        case AccessibilityRole::list: return "list";
        case AccessibilityRole::listItem: return "list item";
        case AccessibilityRole::menuItem: return "menu item";
        case AccessibilityRole::tree: return "tree";
        case AccessibilityRole::treeItem: return "tree item";
        case AccessibilityRole::table: return "table";
        case AccessibilityRole::scrollBar: return "scroll bar";
        default: return {};
    }
}

// Every element a screen reader can reach from the handler, and which of the
// controls among them it can say a name for.
void walk (AccessibilityHandler& h, ReaderView& v, int depth = 0)
{
    ++v.all;
    const auto role = roleName (h.getRole());
    if (role.isNotEmpty() && h.isVisibleWithinParent())
    {
        ++v.controls;
        ++v.byRole[role];
        if (h.getTitle().trim().isNotEmpty()) ++v.named;
        else
        {
            ++v.unnamedByRole[role];
            v.unnamed.add (role + " in " + h.getComponent().getParentComponent()->getComponentID()
                           + " " + String (typeid (*h.getComponent().getParentComponent()).name()));
        }
    }
    if (depth < 40)
        for (auto* child : h.getChildren())
            if (child != nullptr) walk (*child, v, depth + 1);
}
}

TEST ("ui (0197, layer 1): a screen reader finds the window's controls, and can say a name for at least as many as with JUCE's")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = demo::song();
        c.refresh();
        MainComponent w (c);
        w.setSize (1600, 1000);
        // JUCE gives a view's screen-reader side only once it's in a window on screen.
        w.addToDesktop (ComponentPeer::windowAppearsOnTaskbar);
        w.setVisible (true);
        MessageManager::getInstance()->runDispatchLoopUntil (100);
        ReaderView v;
        if (auto* h = w.getAccessibilityHandler()) walk (*h, v);
        String roles;
        for (auto& [role, n] : v.byRole)
            roles << role << " " << n << (v.unnamedByRole.count (role) ? " (" + String (v.unnamedByRole[role]) + " unnamed)" : String()) << ", ";
        std::printf ("    %d elements; %d controls, %d with a name a screen reader says\n    %s\n", v.all, v.controls, v.named,
                     roles.dropLastCharacters (2).toRawUTF8());
        for (int i = 0; i < jmin (12, v.unnamed.size()); ++i) std::printf ("    unnamed: %s\n", v.unnamed[i].toRawUTF8());
        // JUCE's, counted on 13 December (layer 1), the demo song: 98 elements, 72
        // controls (50 buttons, 11 radio buttons, 8 text boxes, a list, 2 scroll
        // bars), 70 named: only the arrangement's two scroll bars weren't. Kalibre's
        // own is held to as many controls and no more unnamed.
        CHECK (v.controls >= 72);
        CHECK (v.controls - v.named <= 2);
        w.removeFromDesktop();
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}
