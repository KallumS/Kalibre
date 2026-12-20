// Stage 5b (decision 0197): the window's own views, menus, controls, text and
// windows, held to JUCE's. Layer 1: what a screen reader finds, counted.

#include "Check.h"
#include "Clock.h"
#include "Messages.h"
#include "OwnTypesJuce.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Demo.h"
#include "MainComponent.h"
#include "MainHeld.h"   // the main view in a window of Kalibre's own (0199 layer 7, piece 8, step c)
#include "Theme.h"
#include "JuceLook.h"
#include "Window.h"
#include "KeptUi.h"   // JUCE's answers kept, for Kalibre's own controls (0199 layer 7, piece 8, step c)
#if KALIBRE_TESTS_ASK_JUCE
 #include "UiJuce.h"   // JUCE's keys and modifiers, for JUCE's side
#endif

#include <map>
#include <set>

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

// The controls a screen reader is told of, by Kalibre's own roles (JUCE's
// AccessibilityRole's names, as this test counted them with JUCE's).
String roleName (kf::ui::Role r)
{
    switch (r)
    {
        case kf::ui::Role::button: return "button";
        case kf::ui::Role::toggle: return "toggle";
        case kf::ui::Role::radio: return "radio";
        case kf::ui::Role::comboBox: return "combo box";
        case kf::ui::Role::slider: return "slider";
        case kf::ui::Role::textBox: return "text box";
        case kf::ui::Role::list: return "list";
        case kf::ui::Role::listItem: return "list item";
        case kf::ui::Role::menuItem: return "menu item";
        case kf::ui::Role::tree: return "tree";
        case kf::ui::Role::treeItem: return "tree item";
        case kf::ui::Role::table: return "table";
        case kf::ui::Role::scrollBar: return "scroll bar";
        default: return {};
    }
}

// Every view a screen reader is told of in a window of Kalibre's own, and which of the
// controls among them it can say a name for (counted where it and its parents are
// visible, as JUCE's isVisibleWithinParent), as Kalibre's own reader hears them: a view
// the window doesn't tell of (a list's holder of rows, JUCE's IgnoredComponent) skipped,
// and each its name as heard now (a list's row asks its list).
void walk (kf::ui::View& view, ReaderView& v, bool visible = true, int depth = 0)
{
    ++v.all;
    visible = visible && view.isVisible();
    const auto role = roleName (view.role());
    if (role.isNotEmpty() && visible && kf::ui::Window::isHeard (view))
    {
        ++v.controls;
        ++v.byRole[role];
        const String title (toJuce (view.heardTitle()));
        if (std::getenv ("KALIBRE_UI_LIST") != nullptr)
            std::printf ("      %s \"%s\" in %s\n", role.toRawUTF8(), title.toRawUTF8(),
                         view.parent() != nullptr ? typeid (*view.parent()).name() : "");
        if (title.trim().isNotEmpty()) ++v.named;
        else
        {
            ++v.unnamedByRole[role];
            v.unnamed.add (role + " in " + String (view.parent() != nullptr ? typeid (*view.parent()).name() : ""));
        }
    }
    if (depth < 40)
        for (auto* child : view.children()) walk (*child, v, visible, depth + 1);
}
}

TEST ("ui (0197, layer 1): a screen reader finds the window's controls, and can say a name for at least as many as with JUCE's")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = demo::song();
        c.refresh();
        testing::MainHeld w (c);   // (Kalibre's own window, 0199 layer 7, piece 8, step c)
        w.setSize (1600, 1000);
        // The same window every time, whatever an earlier test left in the settings:
        // the browser on its Plug-ins tab, the lower zone on Devices.
        w->showBrowser (Browser::Tab::Plugins);
        c.zoneTab = ZoneTab::Devices;
        c.hiddenInTopBar.clear();   // everything on the top bar
        w->resized();
        c.viewChanged();
        kf::messages::runDispatchLoopUntil (100);
        ReaderView v;
        walk (*w, v);
        String roles;
        for (auto& [role, n] : v.byRole)
            roles << role << " " << n << (v.unnamedByRole.count (role) ? " (" + String (v.unnamedByRole[role]) + " unnamed)" : String()) << ", ";
        std::printf ("    %d elements; %d controls, %d with a name a screen reader says\n    %s\n", v.all, v.controls, v.named,
                     roles.dropLastCharacters (2).toRawUTF8());
        for (int i = 0; i < jmin (12, v.unnamed.size()); ++i) std::printf ("    unnamed: %s\n", v.unnamed[i].toRawUTF8());
        // JUCE's, counted on 13 December (layer 1), the demo song: 100 elements, 74
        // controls (52 buttons, 11 radio buttons, 8 text boxes, a list, 2 scroll
        // bars), 72 named: only the arrangement's two scroll bars weren't. Kalibre's
        // own is held to as many controls and no more unnamed.
        CHECK (v.controls >= 74);
        CHECK (v.controls - v.named <= 2);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

// ---- Layer 2: kf::ui's keys and views, against JUCE's ----

#include "UiJuce.h"
#include "DrawnMenu.h"

TEST ("ui (0197, layer 2): every key is written and read as JUCE's KeyPress writes and reads it, and matches as it does")
{
    std::vector<int> codes { KeyPress::spaceKey, KeyPress::escapeKey, KeyPress::returnKey, KeyPress::tabKey, KeyPress::deleteKey,
                             KeyPress::backspaceKey, KeyPress::insertKey, KeyPress::upKey, KeyPress::downKey, KeyPress::leftKey,
                             KeyPress::rightKey, KeyPress::pageUpKey, KeyPress::pageDownKey, KeyPress::homeKey, KeyPress::endKey,
                             KeyPress::playKey, KeyPress::stopKey, KeyPress::fastForwardKey, KeyPress::rewindKey,
                             KeyPress::numberPadAdd, KeyPress::numberPadSubtract, KeyPress::numberPadMultiply, KeyPress::numberPadDivide,
                             KeyPress::numberPadSeparator, KeyPress::numberPadDecimalPoint, KeyPress::numberPadEquals, KeyPress::numberPadDelete };
    for (int i = 0; i < 16; ++i) codes.push_back (KeyPress::F1Key + i);
    for (int i = 0; i < 8; ++i) codes.push_back (KeyPress::F17Key + i);
    for (int i = 0; i < 11; ++i) codes.push_back (KeyPress::F25Key + i);
    for (int i = 0; i < 10; ++i) codes.push_back (KeyPress::numberPad0 + i);
    for (int c = 33; c < 127; ++c) codes.push_back (c);
    const int mods[] = { 0, ModifierKeys::shiftModifier, ModifierKeys::commandModifier, ModifierKeys::altModifier, ModifierKeys::ctrlModifier,
                         ModifierKeys::commandModifier | ModifierKeys::shiftModifier,
                         ModifierKeys::ctrlModifier | ModifierKeys::altModifier | ModifierKeys::shiftModifier };
    int checked = 0, differ = 0;
    for (int code : codes)
        for (int m : mods)
            for (juce_wchar typed : { (juce_wchar) 0, (juce_wchar) '/' })
            {
                const KeyPress juce (code, ModifierKeys (m), typed);
                const auto own = uikf::toKf (juce);
                const auto text = juce.getTextDescription();
                const auto ownText = own.description();
                const auto back = KeyPress::createFromDescription (text);
                const auto ownBack = uikf::toJuce (kf::ui::Key::fromDescription (ownText));
                const bool same = ownText == kf::String (text.toStdString())
                               && ownBack.getKeyCode() == back.getKeyCode()
                               && ownBack.getModifiers() == back.getModifiers()
                               && uikf::toJuce (own) == juce;
                if (! same && ++differ <= 8)
                    std::printf ("    %s: JUCE's \"%s\" -> %d %d, Kalibre's \"%s\" -> %d %d\n", text.toRawUTF8(), text.toRawUTF8(),
                                 back.getKeyCode(), back.getModifiers().getRawFlags(), ownText.toRawUTF8(), ownBack.getKeyCode(),
                                 ownBack.getModifiers().getRawFlags());
                ++checked;
            }
    std::printf ("    %d keys written and read, %d differ from JUCE's\n", checked, differ);
    CHECK (checked > 2000);
    CHECK_EQ (differ, 0);

    // Matching: Kalibre's answer is JUCE's, for pairs of keys alike and not.
    const KeyPress pairs[][2] = {
        { KeyPress ('a'), KeyPress ('A') }, { KeyPress ('a', {}, 'a'), KeyPress ('A', {}, 'A') }, { KeyPress ('a', {}, 'a'), KeyPress ('A') },
        { KeyPress ('S', ModifierKeys::commandModifier, 0), KeyPress ('S') }, { KeyPress (KeyPress::F1Key), KeyPress (KeyPress::F2Key) },
        { KeyPress (KeyPress::spaceKey, ModifierKeys::shiftModifier, 0), KeyPress (KeyPress::spaceKey, ModifierKeys::shiftModifier, ' ') },
    };
    for (auto& p : pairs)
        CHECK ((uikf::toKf (p[0]) == uikf::toKf (p[1])) == (p[0] == p[1]));
}

namespace
{
struct Clicked : kf::ui::View
{
    int downs = 0, ups = 0, keys = 0, presses = 0, paints = 0;
    kf::ui::Mouse last;
    void mouseDown (const kf::ui::Mouse& m) override { ++downs; last = m; }
    void mouseUp (const kf::ui::Mouse& m) override { ++ups; last = m; }
    bool keyPressed (const kf::ui::Key& k) override { ++keys; return k == kf::ui::Key::space; }
    bool activate() override { ++presses; return true; }
    void paint (kf::draw::Canvas& c) override
    {
        ++paints;
        c.setColour (kf::draw::Colour (0xff336699));
        c.fillAll();
    }
};
}

TEST ("ui (0197, layer 2): a Kalibre view carried by JUCE is placed, drawn, clicked, given keys and named as a JUCE one is")
{
    kf::ui::View root;
    Clicked button;
    root.setBounds (0, 0, 300, 200);
    button.setBounds (20, 30, 80, 24);
    button.setWantsKeyboardFocus (true);
    button.describe (kf::ui::Role::button, "Play", "Starts the song");
    button.setHelp ("Space");
    root.add (button);
    uikf::JuceView carrier (root);
    auto* b = carrier.carrierOf (button);
    CHECK (b != nullptr);
    if (b == nullptr) return;
    CHECK (b->getBounds() == Rectangle<int> (20, 30, 80, 24));
    CHECK (b->getWantsKeyboardFocus());
    // The view moved: its carrier too. JUCE moved the carrier: the view too.
    button.setBounds (25, 30, 80, 24);
    CHECK_EQ (b->getX(), 25);
    b->setBounds (40, 50, 60, 20);
    CHECK (button.bounds() == (kf::draw::Rect { 40, 50, 60, 20 }));
    // Drawn as it draws.
    const auto picture = carrier.createComponentSnapshot (carrier.getLocalBounds(), true, 1.0f);
    CHECK (button.paints >= 1);
    CHECK (picture.getPixelAt (45, 55) == Colour (0xff336699));
    CHECK (picture.getPixelAt (10, 10).getAlpha() == 0);
    // A click, in the view's own place.
    auto source = Desktop::getInstance().getMainMouseSource();
    const MouseEvent down (source, { 5.0f, 6.0f }, ModifierKeys (ModifierKeys::leftButtonModifier), 0, 0, 0, 0, 0, b, b,
                           Time::getCurrentTime(), { 5.0f, 6.0f }, Time::getCurrentTime(), 1, false);
    b->mouseDown (down);
    CHECK_EQ (button.downs, 1);
    CHECK (button.last.position == (kf::draw::Point { 5.0f, 6.0f }) && button.last.mods.isLeftButtonDown() && ! button.last.isPopupMenu());
    CHECK (b->keyPressed (KeyPress (KeyPress::spaceKey)));
    CHECK (! b->keyPressed (KeyPress ('x')));
    CHECK_EQ (button.keys, 2);
    // What a screen reader is told, and its press (JUCE tells it only of what's on screen).
    carrier.addToDesktop (0);
    carrier.setVisible (true);
    auto* h = b->getAccessibilityHandler();
    CHECK (h != nullptr);
    if (h != nullptr)
    {
        CHECK (h->getRole() == AccessibilityRole::button);
        CHECK_EQ (h->getTitle(), String ("Play"));
        CHECK_EQ (h->getDescription(), String ("Starts the song"));
        CHECK_EQ (h->getHelp(), String ("Space"));
        CHECK (h->getActions().invoke (AccessibilityActionType::press));
        CHECK_EQ (button.presses, 1);
    }
    button.describe (kf::ui::Role::toggle, "Loop");
    h = b->getAccessibilityHandler();
    CHECK (h != nullptr && h->getRole() == AccessibilityRole::toggleButton && h->getTitle() == "Loop");
    // Taken out: its carrier goes.
    root.remove (button);
    CHECK (carrier.carrierOf (button) == nullptr && carrier.getNumChildComponents() == 0);
}

#include "Folders.h"
#include "Keys.h"

TEST ("ui (0197, layer 2): the keys the musician chose are kept in Keys.json as JUCE kept them, and read back the same")
{
    auto folder = kf::folders::support().getChildFile ("keys-0197");   // under KALIBRE_FOLDERS in tests
    folder.deleteRecursively();
    Keys keys;
    const int cmd = kf::ui::Modifiers::command, shift = kf::ui::Modifiers::shift;
    keys.add ("play", "Play or Stop", kf::ui::Key (kf::ui::Key::space), [] {});
    keys.add ("undo", "Undo", kf::ui::Key ('z', cmd), [] {});
    keys.add ("mixer", "Mixer", kf::ui::Key ('x'), [] {});
    keys.add ("left", "Left", kf::ui::Key (kf::ui::Key::left, shift), [] {});
    keys.file = folder.getChildFile ("Keys.json");
    keys.set ("mixer", kf::ui::Key ('m'));
    keys.set ("left", kf::ui::Key (kf::ui::Key::F1 + 4, cmd | shift));
    keys.set ("play", {});
    // JUCE's way, as Keys was before: a DynamicObject of descriptions through JSON::toString.
    DynamicObject::Ptr o = new DynamicObject();
    o->setProperty ("play", String());
    o->setProperty ("mixer", KeyPress ('m').getTextDescription());
    o->setProperty ("left", KeyPress (KeyPress::F5Key, ModifierKeys (ModifierKeys::commandModifier | ModifierKeys::shiftModifier), 0).getTextDescription());
    const auto juceText = JSON::toString (var (o.get()));
    const auto written = keys.file.loadFileAsString();
    std::printf ("    %s\n", written.replace ("\n", " ").toRawUTF8());
    CHECK_EQ (String (written.toStdString()), juceText);
    // Read back, and a file JUCE wrote with its other spellings.
    Keys again;
    again.add ("play", "Play or Stop", kf::ui::Key (kf::ui::Key::space), [] {});
    again.add ("undo", "Undo", kf::ui::Key ('z', cmd), [] {});
    again.add ("mixer", "Mixer", kf::ui::Key ('x'), [] {});
    again.add ("left", "Left", kf::ui::Key (kf::ui::Key::left, shift), [] {});
    again.file = keys.file;
    again.load();
    CHECK (! again.keyFor ("play").isValid());
    CHECK (again.keyFor ("undo") == kf::ui::Key ('Z', cmd));
    CHECK (again.keyFor ("mixer") == uikf::toKf (KeyPress ('m')));
    CHECK (uikf::toJuce (again.keyFor ("left")) == KeyPress::createFromDescription (o->getProperty ("left").toString()));
    folder.getChildFile ("Keys.json").replaceWithText ("{\"undo\": \"Cmd+Option+U\", \"mixer\": \"shift + cursor up\"}");
    again.load();
    CHECK (uikf::toJuce (again.keyFor ("undo")) == KeyPress::createFromDescription ("Cmd+Option+U"));
    CHECK (uikf::toJuce (again.keyFor ("mixer")) == KeyPress::createFromDescription ("shift + cursor up"));
    folder.deleteRecursively();
}

TEST ("ui (0197, layer 2): a view's carrier is found from the view, its children's too, so a menu opens beside the view and not at the pointer")
{
    struct Child : kf::ui::View {};
    struct Parent : kf::ui::View
    {
        Child child;
        Parent() { add (child); }
    };
    uikf::Carried<Parent> carried;
    carried.setSize (300, 200);
    CHECK (uikf::componentOf (carried.get()) == &carried);
    auto* childCarrier = uikf::componentOf (carried->child);
    CHECK (childCarrier != nullptr);
    CHECK (childCarrier != nullptr && childCarrier->getParentComponent() == &carried);
    Parent alone;
    CHECK (uikf::componentOf (alone) == nullptr);   // carried by nothing
}

TEST ("ui (0197, layer 2): a view and the views inside it hear of another theme, so what keeps a colour of its own takes the new one")
{
    struct Heard : kf::ui::View
    {
        int times = 0;
        void themeChanged() override { ++times; }
    };
    struct Parent : Heard
    {
        Heard child;
        Parent() { add (child); }
    };
    uikf::Carried<Parent> carried;
    carried.setSize (300, 200);
    CHECK_EQ (carried->times, 0);
    // As a theme is chosen (theme::usePalette): JUCE tells every window's views.
    carried.sendLookAndFeelChange();
    CHECK_EQ (carried->times, 1);
    CHECK_EQ (carried->child.times, 1);
}

TEST ("ui (0197, layer 3): a menu of Kalibre's own, shown by JUCE, holds what the same calls on JUCE's PopupMenu hold; the Mac's own menu holds it too")
{
    // The same menu made both ways: words, numbers, greyed and ticked, keys,
    // a colour, a heading, separators, a submenu and an empty one.
    int done = 0;
    kf::ui::Menu own;
    PopupMenu juce;
    own.addSeparator();                                juce.addSeparator();
    own.addItem ("Cut", [&] { ++done; });              juce.addItem ("Cut", [&] { ++done; });
    own.addSeparator(); own.addSeparator();            juce.addSeparator(); juce.addSeparator();
    own.addItem (7, "Paste", false, true);             juce.addItem (7, "Paste", false, true);
    own.addSectionHeader ("Colours");                  juce.addSectionHeader ("Colours");
    {
        kf::ui::Menu::Item i ("Red");
        i.setColour (0xffcc2222).setTicked().setID (3).setKeys (ui::u8 ("\xe2\x87\xa7\xe2\x8c\x98R"));
        own.addItem (i);
        PopupMenu::Item j ("Red");
        j.setColour (Colour (0xffcc2222)).setTicked (true).setID (3);
        j.shortcutKeyDescription = toJuce (ui::u8 ("\xe2\x87\xa7\xe2\x8c\x98R"));
        juce.addItem (j);
    }
    kf::ui::Menu ownSub, ownEmpty;
    PopupMenu juceSub, juceEmpty;
    ownSub.addItem (9, "Deep");                        juceSub.addItem (9, "Deep");
    own.addSubMenu ("More", ownSub);                   juce.addSubMenu ("More", juceSub);
    own.addSubMenu ("None", ownEmpty);                 juce.addSubMenu ("None", juceEmpty);

    std::function<StringArray (const PopupMenu&)> said = [&] (const PopupMenu& m)
    {
        StringArray out;
        for (PopupMenu::MenuItemIterator it (m); it.next();)
        {
            const auto& i = it.getItem();
            out.add (i.text + "|" + String (i.itemID) + "|" + (i.isEnabled ? "on" : "off") + "|" + (i.isTicked ? "ticked" : "")
                     + "|" + (i.isSeparator ? "sep" : "") + "|" + (i.isSectionHeader ? "head" : "") + "|" + i.shortcutKeyDescription
                     + "|" + (i.colour.isTransparent() ? String() : i.colour.toDisplayString (true)) + "|" + (i.action ? "acts" : ""));
            if (i.subMenu != nullptr) out.addArray (said (*i.subMenu));
        }
        return out;
    };
    const auto made = uikf::toJuce (own);
    CHECK_EQ (said (made).joinIntoString ("\n"), said (juce).joinIntoString ("\n"));
    CHECK_EQ (made.getNumItems(), juce.getNumItems());
    CHECK_EQ (own.getNumItems(), juce.getNumItems());
   #if KF_MAC
    const auto mac = uikf::describeMacMenu (own);
    const auto mine = own.describe();
    CHECK_EQ (mac.size(), mine.size());
    for (size_t i = 0; i < std::min (mac.size(), mine.size()); ++i) CHECK_EQ (String (mac[i]), String (mine[i]));
   #endif

    // Shown (the Mac's own, held in the tests, or JUCE's on top); let go of, the answer is 0, nothing done.
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        Component beside;
        beside.setBounds (100, 100, 80, 24);
        beside.addToDesktop (0);
        beside.setVisible (true);
        int answered = -1;
        uikf::show (own, &beside, [&] (int r) { answered = r; });
        for (int i = 0; i < 40 && ! uikf::menuOpen(); ++i)
            kf::messages::runDispatchLoopUntil (25);
        CHECK (uikf::menuOpen());
        uikf::dismissMenus();
        for (int i = 0; i < 40 && answered < 0; ++i) kf::messages::runDispatchLoopUntil (25);
        CHECK_EQ (answered, 0);
        CHECK_EQ (done, 0);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

#if KF_MAC
TEST ("ui (0197, layer 3): the Mac's own menu, chosen in, does the item's action and then answers its number, as JUCE's; let go of, answers 0")
{
    std::vector<String> said;
    kf::ui::Menu m;
    m.addItem ("Act", [&] { said.push_back ("acted"); });
    m.addItem (5, "Five");
    auto open = [&] (int index)
    {
        said.clear();
        bool answered = false;
        uikf::chooseInMacMenu (index, 150);
        uikf::showMacMenu (m, std::nullopt, [&] (int r) { said.push_back ("answered " + String (r)); answered = true; });
        for (int i = 0; i < 80 && ! answered; ++i) kf::messages::runDispatchLoopUntil (25);
        kf::messages::runDispatchLoopUntil (50);
        return StringArray (said.data(), (int) said.size()).joinIntoString (", ");
    };
    CHECK_EQ (open (0), String ("acted, answered -1"));
    CHECK_EQ (open (1), String ("answered 5"));
    CHECK_EQ (open (-1), String ("answered 0"));
}
#endif

TEST ("ui (0197, layer 3): a question of Kalibre's own is JUCE's AlertWindow built by the same calls, part for part, and answers what was typed, chosen and ticked")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        kf::ui::Question q ("Track Delay", "Milliseconds. Negative plays the track early.");
        q.addText ("ms", "12", "Delay")
         .addChoice ("Scale", { "Major", "Minor", "Dorian" }, "Scale", 1)
         .addTick ("Record the Tail", true, 420)
         .addButton ("OK", 1, kf::ui::Question::Key::returnKey)
         .addButton ("Other", 2)
         .addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        q.setEnabled (2, false);
        auto mine = uikf::toJuce (q);

        AlertWindow theirs ("Track Delay", "Milliseconds. Negative plays the track early.", MessageBoxIconType::NoIcon);
        theirs.addTextEditor ("ms", "12", "Delay");
        theirs.addComboBox ("Scale", { "Major", "Minor", "Dorian" }, "Scale");
        theirs.getComboBoxComponent ("Scale")->setSelectedItemIndex (1, dontSendNotification);
        ToggleButton tick ("Record the Tail");
        tick.setName ({});
        tick.setTitle ("Record the Tail");
        tick.setToggleState (true, dontSendNotification);
        tick.setSize (420, 24);
        theirs.addCustomComponent (&tick);
        theirs.addButton ("OK", 1, KeyPress (KeyPress::returnKey));
        theirs.addButton ("Other", 2);
        theirs.addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
        theirs.getButton (1)->setEnabled (false);

        auto parts = [] (AlertWindow& w)
        {
            StringArray out;
            out.add (w.getName() + " " + w.getBounds().toString());
            for (auto* c : w.getChildren())
            {
                String what = c->getBounds().toString() + " " + c->getTitle() + " " + (c->isEnabled() ? "on" : "off");
                if (auto* b = dynamic_cast<Button*> (c)) what << " button " << b->getButtonText() << (b->getToggleState() ? " ticked" : "");
                if (auto* t = dynamic_cast<TextEditor*> (c)) what << " text " << t->getText();
                if (auto* cb = dynamic_cast<ComboBox*> (c)) what << " choice " << cb->getText();
                out.add (what);
            }
            return out.joinIntoString ("\n");
        };
        CHECK_EQ (parts (*mine), parts (theirs));
        theirs.removeCustomComponent (0);
    }
    {
        // Asked in the window: typed, chosen and ticked, then OK.
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);   // (Kalibre's own window, 0199 layer 7, piece 8, step c)
        w.setSize (1440, 900);
        kf::ui::Question q ("Track Delay", {});
        q.addText ("ms", "12").addChoice ("Scale", { "Major", "Minor" }).addTick ("Tail", false)
         .addButton ("OK", 1, kf::ui::Question::Key::returnKey).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        int result = -1;
        kf::ui::Question answered;
        uikf::ask (q, [&] (int r, const kf::ui::Question& a) { result = r; answered = a; });
        auto* asked = uikf::askedOnScreen();
        CHECK (asked != nullptr);
        if (asked != nullptr)
        {
            asked->textBox ("ms")->setText ("-40");
            asked->choice ("Scale")->setSelectedItemIndex (1);
            asked->tick ("Tail")->setToggleState (true, false);
            asked->answer (1);
        }
        for (int i = 0; i < 100 && result < 0; ++i) kf::messages::runDispatchLoopUntil (20);
        CHECK_EQ (result, 1);
        CHECK_EQ (String (answered.text ("ms")), String ("-40"));
        CHECK_EQ (answered.chosen ("Scale"), 1);
        CHECK (answered.ticked ("Tail"));

        // A panel's own button closes it (the closer), and the question asked first is untouched.
        result = -1;
        uikf::ask (q, [&] (int r, const kf::ui::Question&) { result = r; });
        q.closer() (7);
        for (int i = 0; i < 100 && result < 0; ++i) kf::messages::runDispatchLoopUntil (20);
        CHECK_EQ (result, 7);
        CHECK_EQ (String (q.text ("ms")), String ("12"));
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("ui (0197, layer 3): a file panel of Kalibre's own asks the system for what JUCE's FileChooser was asked: open, several, a folder, save")
{
    using F = FileBrowserComponent;
    using P = kf::ui::FilePanel;
    CHECK_EQ (uikf::FilePanels::flagsFor ({ P::Kind::open, "Open", {}, "*.kalibre" }), F::openMode | F::canSelectFiles);
    CHECK_EQ (uikf::FilePanels::flagsFor ({ P::Kind::open, "Import", {}, "*.wav", true }), F::openMode | F::canSelectFiles | F::canSelectMultipleItems);
    CHECK_EQ (uikf::FilePanels::flagsFor ({ P::Kind::folder, "Where" }), F::openMode | F::canSelectDirectories);
    CHECK_EQ (uikf::FilePanels::flagsFor ({ P::Kind::folder, "Folders", {}, {}, true }), F::openMode | F::canSelectDirectories | F::canSelectMultipleItems);
    CHECK_EQ (uikf::FilePanels::flagsFor ({ P::Kind::save, "Save" }), F::saveMode | F::warnAboutOverwriting);

    // Nothing chosen (cancelled) reads as JUCE's did: an empty file, no files.
    P::Chosen none;
    CHECK (none.getResult() == kf::File());
    CHECK (none.getResult() == juce::File());
    CHECK (none.getResults().empty());
    P::Chosen two { { kf::File ("/tmp/a.wav"), kf::File ("/tmp/b.wav") } };
    CHECK_EQ (String (two.getResult().getFullPathName()), juce::File ("/tmp/a.wav").getFullPathName());   // on Windows, the current drive's, as JUCE's
    CHECK_EQ ((int) two.getResults().size(), 2);
}

#if KF_MAC
TEST ("ui (0197, layer 3): the Mac's own menu bar holds Kalibre's menus, made again as each opens, its keys written beside them, its items doing what they say")
{
    int made = 0, opened = 0;
    bool looping = false;
    uikf::MacMenuBar bar;
    bar.names = [] { return std::vector<kf::String> { "File", "Transport" }; };
    bar.menu = [&] (int index)
    {
        ++made;
        kf::ui::Menu m;
        if (index == 0)
        {
            kf::ui::Menu::Item open ("Open");
            open.setAction ([&] { ++opened; }).setKeys (ui::u8 ("\xe2\x8c\x98O"));
            m.addItem (open);
            m.addSeparator();
            m.addItem ("Close", false, false, [] {});
        }
        else
            m.addItem ("Loop", true, looping, [&] { looping = ! looping; });
        return m;
    };
    bar.app.addItem ("About Kalibre", [] {});
    uikf::setMacMenuBar (&bar);

    auto said = uikf::describeMacMenuBar();
    auto has = [&] (const char* line) { return std::find (said.begin(), said.end(), kf::String (ui::u8 (line))) != said.end(); };
    const kf::String app (uikf::macAppName());
    CHECK (has ("File > Open (\xe2\x8c\x98O)"));
    CHECK (has ("File > -"));
    CHECK (has ("File > Close [greyed]"));
    CHECK (has ("Transport > Loop"));
    CHECK (std::find (said.begin(), said.end(), app + " > About Kalibre") != said.end());   // Kalibre's own, first, no keys
    CHECK (std::find (said.begin(), said.end(), app + " > Quit " + app + ui::u8 (" (\xe2\x8c\x98Q)")) != said.end());

    // Chosen: its action, after; opened again, its tick is as it is now.
    CHECK (uikf::chooseInMacMenuBar ("File", "Open"));
    CHECK (uikf::chooseInMacMenuBar ("Transport", "Loop"));
    for (int i = 0; i < 20 && (opened == 0 || ! looping); ++i) kf::messages::runDispatchLoopUntil (10);
    CHECK_EQ (opened, 1);
    CHECK (looping);
    said = uikf::describeMacMenuBar();
    CHECK (has ("Transport > Loop [ticked]"));
    CHECK (made >= 4);

    uikf::setMacMenuBar (nullptr);
    said = uikf::describeMacMenuBar();
    CHECK (std::none_of (said.begin(), said.end(), [] (auto& l) { return l.startsWith ("File"); }));
}

namespace
{
// Stands in for Kalibre the app while a test runs: JUCE makes its own menu bar only for one.
struct StandInApp : JUCEApplication
{
    const String getApplicationName() override { return "Kalibre"; }
    const String getApplicationVersion() override { return "0"; }
    void initialise (const String&) override {}
    void shutdown() override {}
};
JUCEApplicationBase* makeStandInApp() { return new StandInApp(); }
} // namespace

TEST ("stage 6 (0199, layer 2): the Mac's menu bar Kalibre puts up as it starts is still there once JUCE has finished starting (Build 890: only the Kalibre menu was left)")
{
    // As the app starts: Kalibre's initialise puts its menu bar up; then JUCE, finishing
    // its own start (JUCEApplication::initialiseApp), makes its menu bar the first time it's
    // asked for one, and that took Kalibre's place. Its public way in, setMacMainMenu
    // (nullptr), does the same as JUCE's start does.
    const auto before = JUCEApplicationBase::createInstance;
    JUCEApplicationBase::createInstance = &makeStandInApp;
    {
        StandInApp app;
        uikf::MacMenuBar bar;
        bar.names = [] { return std::vector<kf::String> { "File", "Track" }; };
        bar.menu = [] (int) { kf::ui::Menu m; m.addItem ("New", [] {}); return m; };
        uikf::setMacMenuBar (&bar);
        MenuBarModel::setMacMainMenu (nullptr);   // JUCE's start, after Kalibre's initialise

        const auto said = uikf::describeMacMenuBar();
        CHECK (std::find (said.begin(), said.end(), kf::String ("File > New")) != said.end());
        CHECK (std::find (said.begin(), said.end(), kf::String ("Track > New")) != said.end());
        uikf::setMacMenuBar (nullptr);
    }
    JUCEApplicationBase::createInstance = before;
}
#endif

// ---- Layer 4: controls ----
namespace
{
namespace kept = testing::keptUi;

#if KALIBRE_TESTS_ASK_JUCE
// HouseButton as it was, on JUCE's TextButton (before 0197 layer 4), to hold Kalibre's own to.
struct JuceHouseButton : TextButton
{
    JuceHouseButton (const String& label, const String& tip = {}, bool toggles = false) : TextButton (label)
    {
        setMouseClickGrabsKeyboardFocus (false);
        setWantsKeyboardFocus (true);
        setClickingTogglesState (toggles);
        const auto t = tip.isEmpty() ? label : tip;
        setTooltip (toJuce (theme::wrapTip (t)));
        setDescription (t);
        setTitle (getButtonText().length() <= 2 ? t.upToFirstOccurrenceOf (".", false, false) : getButtonText());
    }
    std::function<void()> onRightClick;
    bool byKeyboard = false;
    void focusGained (FocusChangeType how) override { byKeyboard = how == focusChangedByTabKey; TextButton::focusGained (how); }
    void focusLost (FocusChangeType how) override { byKeyboard = false; TextButton::focusLost (how); }
    void mouseDown (const MouseEvent& e) override { if (e.mods.isPopupMenu() && onRightClick) { onRightClick(); return; } TextButton::mouseDown (e); }
    void mouseUp (const MouseEvent& e) override { if (e.mods.isPopupMenu() && onRightClick) return; TextButton::mouseUp (e); }
    bool keyPressed (const KeyPress& key) override
    {
        if (key == KeyPress::spaceKey || key == KeyPress::returnKey)
        {
            if (byKeyboard && isEnabled()) { triggerClick(); return true; }
            return false;
        }
        if (key == KeyPress::escapeKey && hasKeyboardFocus (false)) { giveAwayKeyboardFocus(); return true; }
        return TextButton::keyPressed (key);
    }
};
#endif

// A mouse's steps, from a view's top left: down, drags, up, with the buttons and keys held.
enum Step { down, drag, up };
struct At { Step step; kf::draw::Point p; int mods; };

// Kalibre's own view told a gesture as its window is told it by the system, at points
// from the view's top left: moved over it, then down, drags and up.
void gestureIn (kf::ui::Window& window, kf::ui::View& v, const std::vector<At>& steps)
{
    const auto origin = window.areaOf (v);
    const double t = kf::time::msCounterHiRes() / 1000.0;
    for (auto& s : steps)
    {
        const kf::draw::Point w { origin.x + s.p.x, origin.y + s.p.y };
        if (s.step == down)
        {
            window.mouseMove (w, kf::ui::Modifiers (s.mods).withoutButtons(), t);
            window.mouseDown (w, s.mods, t);
        }
        else if (s.step == drag) window.mouseDrag (w, s.mods, t);
        else window.mouseUp (w, s.mods, t);
    }
}

#if KALIBRE_TESTS_ASK_JUCE
// A JUCE component told the same gesture, as the tests told it before (its own events).
void gestureIn (Component& comp, const std::vector<At>& steps)
{
    Point<int> from;
    for (auto& s : steps)
    {
        const Point<int> p ((int) s.p.x, (int) s.p.y);
        if (s.step == down) from = p;
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), p.toFloat(), uikf::toJuce (kf::ui::Modifiers (s.mods)), MouseInputSource::defaultPressure,
                            0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time::getCurrentTime(), from.toFloat(), Time::getCurrentTime(), 1,
                            s.step == drag);
        if (s.step == down) { comp.mouseEnter (e); comp.mouseDown (e); }
        else if (s.step == drag) comp.mouseDrag (e);
        else comp.mouseUp (e);
    }
}
#endif

std::string joinedSaid (const std::vector<std::string>& said)
{
    std::string s;
    for (auto& l : said) s += (s.empty() ? "" : ", ") + l;
    return s;
}

// Three of Kalibre's own buttons in a window of its own (on no screen) and, while JUCE
// is here to ask, three of JUCE's on the desktop, each writing down what it was told, so
// the same hands give the same story; JUCE's kept (Tests/App/References/ui/).
struct ButtonRig
{
    kf::ui::View ownParent;
    kf::ui::Window window { ownParent };
    std::vector<std::unique_ptr<theme::HouseButton>> own;
    std::vector<std::string> juceSaid, ownSaid;
    // The story told so far, a line a step, either side's.
    std::vector<std::string> juceStory, ownStory;
   #if KALIBRE_TESTS_ASK_JUCE
    Component holder;
    OwnedArray<JuceHouseButton> juce;
   #endif

    ButtonRig (bool toggles, int group = 0)
    {
        // Kalibre's own radio group is among its siblings: one view holds the three.
        ownParent.setBounds (kf::draw::Rect { 0, 0, 400, 120 });
        window.setSize (400, 120);
       #if KALIBRE_TESTS_ASK_JUCE
        holder.setBounds (0, 0, 400, 120);
        holder.addToDesktop (0);
        holder.setVisible (true);
       #endif
        for (int i = 0; i < 3; ++i)
        {
            const std::string name = "B" + std::to_string (i);
            const std::string tip = "Button " + name + ". Does a thing.";
           #if KALIBRE_TESTS_ASK_JUCE
            auto* j = juce.add (new JuceHouseButton (name, tip, toggles));
            j->onClick = [this, j, name] { juceSaid.push_back ("click " + name + (j->getToggleState() ? " on" : " off")); };
            j->onRightClick = [this, name] { juceSaid.push_back ("right " + name); };
            if (group != 0) j->setRadioGroupId (group);
            holder.addAndMakeVisible (j);
            j->setBounds (10 + i * 120, 10, 100, 28);
           #endif
            own.push_back (std::make_unique<theme::HouseButton> (name, tip, toggles));
            auto* o = own.back().get();
            o->onClick = [this, o, name] { ownSaid.push_back ("click " + name + (o->getToggleState() ? " on" : " off")); };
            o->onRightClick = [this, name] { ownSaid.push_back ("right " + name); };
            if (group != 0) o->setRadioGroupId (group);
            o->setBounds (kf::draw::Rect { 10.0f + (float) i * 120.0f, 60, 100, 28 });
            o->setVisible (true);
            ownParent.add (*o);
        }
    }
   #if KALIBRE_TESTS_ASK_JUCE
    ~ButtonRig() { holder.removeFromDesktop(); }
   #endif

    // JUCE's own asks whether the screen's real pointer is over it when it's dragged,
    // so only gestures that stay on it are sent to JUCE's (juceToo); Kalibre's is held
    // to JUCE's rule as its code writes it.
    void gesture (int i, const std::vector<At>& steps, bool juceToo = true)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        if (juceToo) { gestureIn (*juce[i], steps); settle(); }
       #else
        (void) juceToo;
       #endif
        gestureIn (window, *own[(size_t) i], steps);
        settle();
    }
    void settle() { kf::messages::runDispatchLoopUntil (150); }
    // A step of the story: what each side was told since the last.
    void same (const std::string& what)
    {
        settle();
        juceStory.push_back (what + ": " + joinedSaid (juceSaid));
        ownStory.push_back (what + ": " + joinedSaid (ownSaid));
        forget();
    }
    void forget() { juceSaid.clear(); ownSaid.clear(); }
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own button takes clicks, drags off, keys, toggles and radio groups as JUCE's did")
{
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
   #endif
    using M = kf::ui::Modifiers;
    const int left = M::leftButton, right = M::rightButton;
    std::vector<std::string> juceStory, ownStory;
    {
        ButtonRig rig (false);
        // A click: down and up inside.
        rig.gesture (0, { { down, { 50, 14 }, left }, { up, { 50, 14 }, left } });
        rig.same ("click");
        // Dragged off and let go outside: nothing (JUCE's rule: a click only if
        // it went down on the button and comes up over it).
        rig.gesture (0, { { down, { 50, 14 }, left }, { drag, { 150, 60 }, left }, { up, { 150, 60 }, left } }, false);
        rig.settle();
        CHECK (rig.ownSaid.empty());
        rig.forget();
        // Dragged off and back: a click.
        rig.gesture (1, { { down, { 50, 14 }, left }, { drag, { 150, 14 }, left }, { drag, { 60, 10 }, left }, { up, { 60, 10 }, left } }, false);
        rig.settle();
        CHECK_EQ (joinedSaid (rig.ownSaid), std::string ("click B1 off"));
        rig.forget();
        // A right-click with onRightClick: that, not a click.
        rig.gesture (2, { { down, { 50, 14 }, right }, { up, { 50, 14 }, right } });
        rig.same ("right-click");
        // Greyed: nothing.
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce[0]->setEnabled (false);
       #endif
        rig.own[0]->setEnabled (false);
        rig.gesture (0, { { down, { 50, 14 }, left }, { up, { 50, 14 }, left } });
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce[0]->triggerClick();
       #endif
        rig.own[0]->triggerClick();
        rig.same ("greyed");
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce[0]->setEnabled (true);
       #endif
        rig.own[0]->setEnabled (true);
        // triggerClick: after, not now.
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce[1]->triggerClick();
       #endif
        rig.own[1]->triggerClick();
        CHECK (rig.juceSaid.empty() && rig.ownSaid.empty());
        rig.same ("triggerClick");
        // Keys: Space and Return are the window's unless Tab brought the focus.
        auto keys = [&] (int i, bool byTab, kf::ui::Key k)
        {
           #if KALIBRE_TESTS_ASK_JUCE
            auto& j = *rig.juce[i];
            j.grabKeyboardFocus();
            if (byTab) j.focusGained (Component::focusChangedByTabKey);
            rig.holder.getPeer()->handleKeyPress (uikf::toJuce (k));
            rig.settle();
           #endif
            auto& o = *rig.own[(size_t) i];
            o.grabKeyboardFocus();
            if (byTab) { o.setFocusCause (kf::ui::View::Focus::tab); o.focusGained(); }
            rig.window.key (k);
            rig.settle();
        };
        const kf::ui::Key space (kf::ui::Key::space, {}, U' '), enter (kf::ui::Key::enter, {}, U'\r');
        keys (1, false, space);
        keys (1, false, enter);
        rig.same ("keys, clicked into");
        keys (1, true, space);
        keys (1, true, enter);
        rig.same ("keys, by Tab");
        keys (1, true, kf::ui::Key (kf::ui::Key::enter, M::shift, 0));
        rig.same ("Shift-Return, by Tab");
        // Escape lets the keys go.
        keys (2, true, kf::ui::Key (kf::ui::Key::escape));
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juceSaid.push_back (rig.juce[2]->hasKeyboardFocus (false) ? "keys kept" : "keys let go");
       #endif
        rig.ownSaid.push_back (rig.own[2]->hasKeyboardFocus() ? "keys kept" : "keys let go");
        rig.same ("Escape");
        // Set by the code: as though clicked only when asked.
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce[0]->setToggleState (true, dontSendNotification);
        rig.juce[0]->setToggleState (false, sendNotification);
       #endif
        rig.own[0]->setToggleState (true, dontSendNotification);
        rig.own[0]->setToggleState (false, sendNotification);
        rig.same ("set by the code");
        juceStory.insert (juceStory.end(), rig.juceStory.begin(), rig.juceStory.end());
        ownStory.insert (ownStory.end(), rig.ownStory.begin(), rig.ownStory.end());
    }
    {
        ButtonRig rig (true);
        for (int k = 0; k < 2; ++k)
            rig.gesture (0, { { down, { 50, 14 }, left }, { up, { 50, 14 }, left } });
        rig.same ("toggles");
        juceStory.insert (juceStory.end(), rig.juceStory.begin(), rig.juceStory.end());
        ownStory.insert (ownStory.end(), rig.ownStory.begin(), rig.ownStory.end());
    }
    {
        ButtonRig rig (true, 7);
        for (int i : { 0, 2, 2, 1 })
            rig.gesture (i, { { down, { 50, 14 }, left }, { up, { 50, 14 }, left } });
        rig.same ("a radio group");
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce[0]->setToggleState (true, dontSendNotification);
        for (int i = 0; i < 3; ++i) rig.juceSaid.push_back (rig.juce[i]->getToggleState() ? "on" : "off");
       #endif
        rig.own[0]->setToggleState (true, dontSendNotification);
        for (int i = 0; i < 3; ++i) rig.ownSaid.push_back (rig.own[(size_t) i]->getToggleState() ? "on" : "off");
        rig.same ("a radio group, set by the code");
        juceStory.insert (juceStory.end(), rig.juceStory.begin(), rig.juceStory.end());
        ownStory.insert (ownStory.end(), rig.ownStory.begin(), rig.ownStory.end());
    }
    // What JUCE's said, as this test checked it said it.
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK_EQ (juceStory.size(), (size_t) 12);
    if (juceStory.size() == 12)
    {
        CHECK_EQ (juceStory[0], std::string ("click: click B0 off"));
        CHECK_EQ (juceStory[1], std::string ("right-click: right B2"));
        CHECK_EQ (juceStory[2], std::string ("greyed: "));
        CHECK_EQ (juceStory[4], std::string ("keys, clicked into: "));
        CHECK_EQ (juceStory[5], std::string ("keys, by Tab: click B1 off, click B1 off"));
        CHECK_EQ (juceStory[9], std::string ("toggles: click B0 on, click B0 off"));
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
   #endif
    CHECK_EQ (kept::linesApart ("ui/button", ownStory, juceStory), 0);
}

TEST ("ui (0197, layer 4): a screen reader hears Kalibre's own button as JUCE's, and it's drawn as JUCE's was")
{
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
   #endif
    std::vector<std::string> juceHeard, ownHeard;
    int far = 0;
    for (bool toggles : { false, true })
    {
        ButtonRig rig (toggles);
        auto picture = [&] (int i, const std::string& name)
        {
            auto& o = *rig.own[(size_t) i];
            const auto area = rig.window.areaOf (o);
            // As its window draws it, by the system's own drawing; it alone, as JUCE's snapshot.
            const auto ours = kf::draw::Image::drawn (400, 120, 1.0f, [&] (kf::draw::Canvas& c) { rig.window.paint (c, { 0, 0, 400, 120 }); })
                                  .clipped ((int) area.x, (int) area.y, 100, 28);
            kf::draw::Image juces;
           #if KALIBRE_TESTS_ASK_JUCE
            juces = kept::kfPicture (rig.juce[i]->createComponentSnapshot ({ 0, 0, 100, 28 }, true, 1.0f));
           #endif
            far += kept::offFromJuce ("ui/button-" + name + (toggles ? "-toggles" : ""), ours, juces);
        };
        for (int i = 0; i < 3; ++i)
        {
            auto& o = *rig.own[(size_t) i];
            if (i == 1) o.setToggleState (true, dontSendNotification);
            if (i == 2) o.setEnabled (false);
           #if KALIBRE_TESTS_ASK_JUCE
            auto& j = *rig.juce[i];
            if (i == 1) j.setToggleState (true, dontSendNotification);
            if (i == 2) j.setEnabled (false);
            juceHeard.push_back (kept::juceHeardLine (j));
           #endif
            ownHeard.push_back (kept::heardLine (o));
            // Drawn: the same, off, on, greyed.
            picture (i, i == 0 ? "off" : i == 1 ? "on" : "greyed");
        }
        // Armed for audio and MIDI: its own colours, left and right.
        rig.own[0]->setOnColour (theme::armAudio, theme::armMidi);
        rig.own[0]->setToggleState (true, dontSendNotification);
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce[0]->getProperties().set ("onColour", (int64) theme::armAudio.getARGB());
        rig.juce[0]->getProperties().set ("onColour2", (int64) theme::armMidi.getARGB());
        rig.juce[0]->setToggleState (true, dontSendNotification);
       #endif
        picture (0, "armed");
    }
   #if KALIBRE_TESTS_ASK_JUCE
    LookAndFeel::setDefaultLookAndFeel (nullptr);
   #endif
    CHECK_EQ (kept::linesApart ("ui/button-heard", ownHeard, juceHeard), 0);
    CHECK_EQ (far, 0);
}

TEST ("ui (0197, layer 4): Kalibre's own tick box clicks, takes Return, is heard by a screen reader and is drawn as JUCE's ToggleButton was")
{
    const int left = kf::ui::Modifiers::leftButton;
    std::vector<std::string> juceStory, ownStory;
    int far = 0;
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
   #endif
    {
       #if KALIBRE_TESTS_ASK_JUCE
        Component holder;
        holder.setBounds (0, 0, 300, 100);
        holder.addToDesktop (0);
        holder.setVisible (true);
        ToggleButton juce ("Send Clock");
        juce.setTooltip ("Send clock to the ports ticked.");
        holder.addAndMakeVisible (juce);
        juce.setBounds (10, 10, 200, 24);
       #endif
        // Kalibre's own in a window of its own (on no screen), told as its system tells it.
        theme::TickBox own ("Send Clock");
        own.setTooltip ("Send clock to the ports ticked.");
        kf::ui::View ownParent;
        ownParent.setBounds (kf::draw::Rect { 0, 0, 300, 100 });
        own.setBounds (kf::draw::Rect { 10, 50, 200, 24 });
        own.setVisible (true);
        ownParent.add (own);
        kf::ui::Window window (ownParent);
        window.setSize (300, 100);
        std::vector<std::string> juceSaid, ownSaid;
       #if KALIBRE_TESTS_ASK_JUCE
        juce.onClick = [&] { juceSaid.push_back (juce.getToggleState() ? "on" : "off"); };
       #endif
        own.onClick = [&] { ownSaid.push_back (own.getToggleState() ? "on" : "off"); };
        auto settle = [] { kf::messages::runDispatchLoopUntil (150); };
        auto click = [&] (kf::draw::Point at)
        {
           #if KALIBRE_TESTS_ASK_JUCE
            gestureIn (juce, { { down, at, left }, { up, at, left } });
           #endif
            gestureIn (window, own, { { down, at, left }, { up, at, left } });
        };
        auto same = [&] (const std::string& what)
        {
            settle();
            juceStory.push_back (what + ": " + joinedSaid (juceSaid));
            ownStory.push_back (what + ": " + joinedSaid (ownSaid));
            juceSaid.clear();
            ownSaid.clear();
        };
        // Clicked twice: on, then off; Return: on; greyed, nothing.
        click ({ 8, 12 });
        click ({ 100, 12 });
       #if KALIBRE_TESTS_ASK_JUCE
        static_cast<Component&> (juce).keyPressed (KeyPress (KeyPress::returnKey));
       #endif
        own.keyPressed (kf::ui::Key (kf::ui::Key::enter, {}, U'\r'));
        settle();
       #if KALIBRE_TESTS_ASK_JUCE
        juce.setEnabled (false);
       #endif
        own.setEnabled (false);
        click ({ 8, 12 });
        same ("clicked, Return, greyed");
        // Set by the code: told only when asked.
       #if KALIBRE_TESTS_ASK_JUCE
        juce.setEnabled (true);
        juce.setToggleState (false, dontSendNotification);
        juce.setToggleState (true, sendNotificationSync);
       #endif
        own.setEnabled (true);
        own.setToggleState (false, dontSendNotification);
        own.setToggleState (true, sendNotificationSync);
        same ("set by the code");

        // A screen reader: the same role, name, help, tick, actions.
        for (bool on : { false, true })
        {
           #if KALIBRE_TESTS_ASK_JUCE
            juce.setToggleState (on, dontSendNotification);
            juceStory.push_back (kept::juceHeardLine (juce));
           #endif
            own.setToggleState (on, dontSendNotification);
            ownStory.push_back (kept::heardLine (own));
        }

        // Drawn: the same, off, on, greyed.
        for (int k = 0; k < 4; ++k)
        {
            const bool on = k == 1 || k == 3, greyed = k >= 2;
            own.setToggleState (on, dontSendNotification);
            own.setEnabled (! greyed);
            kf::draw::Image juces;
           #if KALIBRE_TESTS_ASK_JUCE
            juce.setToggleState (on, dontSendNotification);
            juce.setEnabled (! greyed);
            juces = kept::kfPicture (juce.createComponentSnapshot (juce.getLocalBounds(), true, 1.0f));
           #endif
            const auto ours = kf::draw::Image::drawn (300, 100, 1.0f, [&] (kf::draw::Canvas& c) { window.paint (c, { 0, 0, 300, 100 }); })
                                  .clipped (10, 50, 200, 24);
            far += kept::offFromJuce ("ui/tick-box-" + std::to_string (k), ours, juces);
        }
       #if KALIBRE_TESTS_ASK_JUCE
        holder.removeFromDesktop();
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    LookAndFeel::setDefaultLookAndFeel (nullptr);
    CHECK_EQ (juceStory.size(), (size_t) 4);
    if (! juceStory.empty()) CHECK_EQ (juceStory[0], std::string ("clicked, Return, greyed: on, off, on"));
   #endif
    CHECK_EQ (kept::linesApart ("ui/tick-box", ownStory, juceStory), 0);
    CHECK_EQ (far, 0);
}

TEST ("ui (0197, layer 4): a wheel over a view that doesn't use it scrolls what holds it, as over a JUCE Component")
{
    // Kalibre's own scroll view holding a view of its own, in a window of Kalibre's own
    // (JUCE's Viewport holding it, carried, before 0199 layer 7, piece 8), the wheel told
    // as the system tells it; JUCE's Viewport holding a JUCE Component, its answer kept.
    std::vector<std::string> juceSaid, ownSaid;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        Viewport port;
        port.setBounds (0, 0, 200, 100);
        Component inside;
        inside.setBounds (0, 0, 200, 1000);
        port.setViewedComponent (&inside, false);
        port.setViewPosition (0, 0);
        MouseWheelDetails wheel;
        wheel.deltaX = 0.0f;
        wheel.deltaY = -0.5f;
        wheel.isReversed = false;
        wheel.isSmooth = false;
        wheel.isInertial = false;
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 50.0f, 50.0f }, ModifierKeys(), MouseInputSource::defaultPressure,
                            0.0f, 0.0f, 0.0f, 0.0f, &inside, &inside, Time::getCurrentTime(), { 50.0f, 50.0f }, Time::getCurrentTime(), 0, false);
        inside.mouseWheelMove (e, wheel);
        CHECK (port.getViewPositionY() > 0);
        juceSaid.push_back ("scrolled to " + std::to_string (port.getViewPositionY()));
        port.setViewedComponent (nullptr, false);
    }
   #endif
    {
        kf::ui::Viewport port;
        port.setBounds (kf::draw::Rect { 0, 0, 200, 100 });
        kf::ui::View inside;
        inside.setBounds (kf::draw::Rect { 0, 0, 200, 1000 });
        port.setViewedComponent (&inside);
        port.setViewPosition (0, 0);
        kf::ui::Window window (port);
        window.setSize (200, 100);
        kf::ui::Wheel wheel;
        wheel.deltaY = -0.5f;
        CHECK (window.viewAt ({ 50, 50 }) == &inside);
        window.wheel ({ 50, 50 }, wheel, {}, kf::time::msCounterHiRes() / 1000.0);
        ownSaid.push_back ("scrolled to " + std::to_string (port.getViewPositionY()));
        port.setViewedComponent (nullptr);
    }
    CHECK_EQ (kept::linesApart ("ui/wheel-passed-on", ownSaid, juceSaid), 0);
}

namespace
{
// A solid ground for comparing pictures: what isn't painted shows it.
struct OwnGround : kf::ui::View
{
    OwnGround() { setOpaque (true); }
    void paint (kf::draw::Canvas& c) override { c.setColour (kf::draw::Colour (theme::ground.getARGB())); c.fillAll(); }
};
#if KALIBRE_TESTS_ASK_JUCE
struct SolidGround : Component
{
    SolidGround() { setOpaque (true); }
    void paint (Graphics& g) override { g.fillAll (juceColour (theme::ground)); }
};

Slider::SliderStyle juceStyleOf (theme::Slider::Style s)
{
    using S = theme::Slider::Style;
    switch (s)
    {
        case S::linearHorizontal: return Slider::LinearHorizontal;
        case S::linearVertical: return Slider::LinearVertical;
        case S::rotary: return Slider::Rotary;
        case S::rotaryHorizontalDrag: return Slider::RotaryHorizontalDrag;
        case S::rotaryVerticalDrag: return Slider::RotaryVerticalDrag;
        case S::rotaryHorizontalVerticalDrag: return Slider::RotaryHorizontalVerticalDrag;
    }
    return Slider::LinearHorizontal;
}
Slider::TextEntryBoxPosition juceBoxOf (theme::Slider::Box b)
{
    using B = theme::Slider::Box;
    switch (b)
    {
        case B::none: return Slider::NoTextBox;
        case B::left: return Slider::TextBoxLeft;
        case B::right: return Slider::TextBoxRight;
        case B::above: return Slider::TextBoxAbove;
        case B::below: return Slider::TextBoxBelow;
    }
    return Slider::NoTextBox;
}
#endif

std::string number (double v)
{
    char s[64];
    std::snprintf (s, sizeof (s), "%.17g", v);
    return s;
}

// Kalibre's own slider in a window of its own (on no screen, on a solid ground), told as
// its system tells it, and while JUCE is here to ask, a JUCE Slider set up alike on the
// desktop; each writing down what it was told, JUCE's story kept.
struct SliderRig
{
    OwnGround ownParent;
    theme::Slider own;
    kf::ui::Window window { ownParent };
    std::vector<std::string> juceSaid, ownSaid;
    kf::draw::Rect place;
    double clock = 1000;   // each gesture's moments its own, so none is counted a double-click
   #if KALIBRE_TESTS_ASK_JUCE
    SolidGround holder;   // painted solid, so every pixel counts
    Slider juce;
   #endif

    SliderRig (theme::Slider::Style os, theme::Slider::Box ob, kf::draw::Rect where)
        : own (os, ob), place (where)
       #if KALIBRE_TESTS_ASK_JUCE
          , juce (juceStyleOf (os), juceBoxOf (ob))
       #endif
    {
        ownParent.setBounds (kf::draw::Rect { 0, 0, 600, 400 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (where);
        window.setSize (600, 400);
        own.onValueChange = [this] { ownSaid.push_back ("value " + own.getTextFromValue (own.getValue()).toStdString()); };
        own.onDragStart = [this] { ownSaid.push_back ("start"); };
        own.onDragEnd = [this] { ownSaid.push_back ("end " + own.getTextFromValue (own.getValue()).toStdString()); };
       #if KALIBRE_TESTS_ASK_JUCE
        holder.setBounds (0, 0, 600, 400);
        holder.addToDesktop (0);
        holder.setVisible (true);
        holder.addAndMakeVisible (juce);
        juce.setBounds ((int) where.x, (int) where.y, (int) where.w, (int) where.h);
        juce.onValueChange = [this] { juceSaid.push_back ("value " + juce.getTextFromValue (juce.getValue()).toStdString()); };
        juce.onDragStart = [this] { juceSaid.push_back ("start"); };
        juce.onDragEnd = [this] { juceSaid.push_back ("end " + juce.getTextFromValue (juce.getValue()).toStdString()); };
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    ~SliderRig() { holder.removeFromDesktop(); }
   #endif

    enum Step { down, drag, up, dbl };
    struct Did { Step step; kf::draw::Point p; int mods; };
    void gesture (const std::vector<Did>& steps)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        {
            Component& comp = juce;
            Point<float> from;
            int n = 0;
            for (auto& s : steps)
            {
                const Point<float> p (s.p.x, s.p.y);
                if (s.step == down) from = p;
                const auto t = Time (1000000 + ++n * 10);
                const MouseEvent e (Desktop::getInstance().getMainMouseSource(), p, uikf::toJuce (kf::ui::Modifiers (s.mods)), MouseInputSource::defaultPressure,
                                    0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, t, from, t, s.step == dbl ? 2 : 1, s.step == drag && p != from);
                if (s.step == down) { comp.mouseEnter (e); comp.mouseDown (e); }
                else if (s.step == drag) comp.mouseDrag (e);
                else if (s.step == up) { comp.mouseUp (e); comp.mouseExit (e); }
                else comp.mouseDoubleClick (e);
            }
        }
       #endif
        // Kalibre's told the same, straight to the slider, as JUCE's is (as its JUCE
        // carrier told it before; a window's own telling has a test of its own, layer 6).
        kf::draw::Point from;
        int n = 0;
        for (auto& s : steps)
        {
            if (s.step == down) from = s.p;
            kf::ui::Mouse e;
            e.position = s.p;
            e.screenPosition = { place.x + s.p.x, place.y + s.p.y };
            e.downPosition = from;
            e.mods = s.mods;
            e.clicks = s.step == dbl ? 2 : 1;
            e.movedSinceDown = s.step == drag && (s.p.x != from.x || s.p.y != from.y);
            e.time = e.downTime = clock + ++n * 0.01;
            if (s.step == down) { own.mouseEnter (e); own.mouseDown (e); }
            else if (s.step == drag) own.mouseDrag (e);
            else if (s.step == up) { own.mouseUp (e); own.mouseExit (e); }
            else own.mouseDoubleClick (e);
        }
        clock += 10;
        settle();
    }
    void wheel (float dy, int when)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        {
            MouseWheelDetails w;
            w.deltaX = 0.0f; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
            Component& comp = juce;
            const auto t = Time (5000000 + when * 1000);
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 10.0f }, ModifierKeys(), MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, t, { 10.0f, 10.0f }, t, 0, false);
            comp.mouseWheelMove (e, w);
        }
       #endif
        kf::ui::Wheel w;
        w.deltaY = dy;
        window.wheel ({ place.x + 10, place.y + 10 }, w, {}, 5000.0 + when);
        settle();
    }
   #if KALIBRE_TESTS_ASK_JUCE
    static TextEditor* editorIn (Component& c)
    {
        if (auto* e = dynamic_cast<TextEditor*> (&c)) return e;
        for (auto* ch : c.getChildren()) if (auto* e = editorIn (*ch)) return e;
        return nullptr;
    }
   #endif
    void type (const std::string& words, bool escape)
    {
        const kf::ui::Key key (escape ? kf::ui::Key::escape : kf::ui::Key::enter);
       #if KALIBRE_TESTS_ASK_JUCE
        juce.showTextBox();
        if (auto* ed = editorIn (juce))
        {
            ed->setText (String::fromUTF8 (words.c_str()), false);
            ed->keyPressed (uikf::toJuce (key));
        }
       #endif
        // The box typed into over Kalibre's own slider: a text box of its own (0197 layer 5).
        own.showTextBox();
        if (auto* box = window.typingBox())
        {
            box->setText (kf::String (words), false);
            box->keyPressed (key);
        }
        settle();
    }
    void settle() { kf::messages::runDispatchLoopUntil (60); }
    // Each drawn alone on a solid ground; 1 if Kalibre's is off from JUCE's.
    int drawnOff (const std::string& name)
    {
        window.mouseLeft (clock);   // the pointer away, as from JUCE's (its wheel left it there)
        const auto ours = kf::draw::Image::drawn (600, 400, 1.0f, [&] (kf::draw::Canvas& c) { window.paint (c, { 0, 0, 600, 400 }); })
                              .clipped ((int) place.x, (int) place.y, (int) place.w, (int) place.h);
        kf::draw::Image juces;
       #if KALIBRE_TESTS_ASK_JUCE
        juces = testing::keptUi::kfPicture (holder.createComponentSnapshot ({ (int) place.x, (int) place.y, (int) place.w, (int) place.h }, true, 1.0f));
       #endif
        return testing::keptUi::offFromJuce (kf::String (name), ours, juces);
    }
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own slider is dragged, wheeled, typed into, reset and keyed as JUCE's, heard and drawn the same")
{
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
   #endif
    using M = kf::ui::Modifiers;
    const int left = M::leftButton, altLeft = M::leftButton | M::alt;
    using R = SliderRig;
    struct Kind
    {
        const char* name;
        theme::Slider::Style os; theme::Slider::Box ob;
        kf::draw::Rect where; int boxW, boxH;
        double lo, hi, step, skewMid, dflt; const char* suffix;
    };
    const Kind kinds[] {
        { "the mixer's fader", theme::Slider::LinearVertical, theme::Slider::TextBoxBelow,
          { 20, 20, 60, 220 }, 60, 16, -60.0, 6.0, 0.1, -12.0, 0.0, " dB" },
        { "a pan knob", theme::Slider::RotaryHorizontalVerticalDrag, theme::Slider::NoTextBox,
          { 20, 20, 40, 40 }, 0, 0, -1.0, 1.0, 0.01, 0.0, 0.0, "" },
        { "a step's swing", theme::Slider::LinearHorizontal, theme::Slider::NoTextBox,
          { 20, 20, 150, 24 }, 0, 0, 0.0, 100.0, 1.0, 0.0, 50.0, "" },
        { "a modulator's knob", theme::Slider::RotaryHorizontalVerticalDrag, theme::Slider::TextBoxBelow,
          { 20, 20, 56, 64 }, 48, 14, 0.0, 1.0, 0.001, 0.0, 0.5, "" },
        { "a JSFX slider", theme::Slider::LinearHorizontal, theme::Slider::TextBoxRight,
          { 20, 20, 300, 24 }, 64, 20, 0.0, 20000.0, 0.0, 1000.0, 440.0, " Hz" },
    };
    std::vector<std::string> juceStory, ownStory;
    int off = 0, kindNumber = 0;
    for (auto& k : kinds)
    {
        SliderRig rig (k.os, k.ob, k.where);
        auto& own = rig.own;
        own.setTextBoxStyle (k.ob, false, k.boxW, k.boxH);
        own.setRange (k.lo, k.hi, k.step);
        if (k.skewMid != 0.0) own.setSkewFactorFromMidPoint (k.skewMid);
        own.setDoubleClickReturnValue (true, k.dflt);
        own.setTextValueSuffix (k.suffix);
        own.setTitle ("Level");
        own.setTooltip ("The level.");
        own.setValue (k.dflt, kf::ui::Slider::Notify::none);
       #if KALIBRE_TESTS_ASK_JUCE
        auto& juce = rig.juce;
        juce.setTextBoxStyle (juceBoxOf (k.ob), false, k.boxW, k.boxH);
        juce.setRange (k.lo, k.hi, k.step);
        if (k.skewMid != 0.0) juce.setSkewFactorFromMidPoint (k.skewMid);
        juce.setDoubleClickReturnValue (true, k.dflt);
        juce.setTextValueSuffix (k.suffix);
        juce.setTitle ("Level");
        juce.setTooltip ("The level.");
        juce.setValue (k.dflt, dontSendNotification);
       #endif
        // A step of the story: what each was told since the last, and its value.
        auto same = [&] (const std::string& what)
        {
           #if KALIBRE_TESTS_ASK_JUCE
            juceStory.push_back (std::string (k.name) + ", " + what + ": " + joinedSaid (rig.juceSaid) + " (" + number (juce.getValue()) + ")");
           #endif
            ownStory.push_back (std::string (k.name) + ", " + what + ": " + joinedSaid (rig.ownSaid) + " (" + number (own.getValue()) + ")");
            rig.juceSaid.clear();
            rig.ownSaid.clear();
        };
        same ("set up");
       #if KALIBRE_TESTS_ASK_JUCE
        juceStory.push_back ("its box: " + juce.getTextFromValue (juce.getValue()).toStdString());
       #endif
        ownStory.push_back ("its box: " + own.boxText().toStdString());

        const auto w = k.where.w, h = k.where.h;
        // A click, then a drag across and back, and let go off it.
        rig.gesture ({ { R::down, { w * 0.3f, h * 0.3f }, left }, { R::up, { w * 0.3f, h * 0.3f }, left } });
        same ("a click");
        rig.gesture ({ { R::down, { w * 0.5f, h * 0.5f }, left }, { R::drag, { w * 0.7f, h * 0.2f }, left }, { R::drag, { w * 0.1f, h * 0.9f }, left },
                       { R::drag, { w * 2.0f, -h }, left }, { R::up, { w * 2.0f, -h }, left } });
        same ("a drag, off it");
        // Option-click and double-click: back to its default.
        rig.gesture ({ { R::down, { w * 0.9f, h * 0.1f }, left }, { R::drag, { w * 0.95f, h * 0.05f }, left }, { R::up, { w * 0.95f, h * 0.05f }, left } });
        rig.juceSaid.clear(); rig.ownSaid.clear();
        rig.gesture ({ { R::down, { w * 0.2f, h * 0.8f }, altLeft }, { R::up, { w * 0.2f, h * 0.8f }, altLeft } });
        same ("Option-click");
       #if KALIBRE_TESTS_ASK_JUCE
        juce.setValue (juce.getMaximum(), dontSendNotification);
       #endif
        own.setValue (own.getMaximum(), kf::ui::Slider::Notify::none);
        rig.gesture ({ { R::dbl, { w * 0.5f, h * 0.5f }, left } });
        same ("a double-click");
        // The wheel, up and down, and the same moment twice (once).
        rig.wheel (0.5f, 1);
        rig.wheel (-0.25f, 2);
        rig.wheel (-0.25f, 2);
        same ("the wheel");
        // The arrow keys.
        for (int key : { (int) kf::ui::Key::up, (int) kf::ui::Key::up, (int) kf::ui::Key::left })
        {
           #if KALIBRE_TESTS_ASK_JUCE
            static_cast<Component&> (juce).keyPressed (uikf::toJuce (kf::ui::Key (key)));
           #endif
            own.keyPressed (kf::ui::Key (key));
        }
        rig.settle();
        same ("arrow keys");
        // Set by the code: told when asked, at once or a moment later.
       #if KALIBRE_TESTS_ASK_JUCE
        juce.setValue (juce.getMinimum(), sendNotificationSync);
        juce.setValue (juce.getMaximum());
       #endif
        own.setValue (own.getMinimum(), kf::ui::Slider::Notify::sync);
        own.setValue (own.getMaximum());
        rig.settle();
        same ("set by the code");
        // Typed into its box: Return keeps it, Escape doesn't.
        if (k.ob != theme::Slider::NoTextBox)
        {
            rig.type ((String (k.lo + (k.hi - k.lo) * 0.25) + k.suffix).toStdString(), false);
            same ("typed");
            rig.type ("1", true);
            same ("typed, Escape");
            CHECK (own.getValue() != 1.0 || k.lo + (k.hi - k.lo) * 0.25 == 1.0);
        }
        // A screen reader: what it hears, its number and range; and it sets it.
       #if KALIBRE_TESTS_ASK_JUCE
        juceStory.push_back (testing::keptUi::juceHeardLine (juce));
        if (auto* vj = juce.getAccessibilityHandler() != nullptr ? juce.getAccessibilityHandler()->getValueInterface() : nullptr)
        {
            juceStory.push_back ("number " + number (vj->getCurrentValue()) + " \"" + vj->getCurrentValueAsString().toStdString() + "\" from "
                                 + number (vj->getRange().getMinimumValue()) + " to " + number (vj->getRange().getMaximumValue())
                                 + " by " + number (vj->getRange().getInterval()));
            vj->setValue (k.dflt);
        }
       #endif
        ownStory.push_back (testing::keptUi::heardLine (own));
        if (const auto n = own.number())
        {
            ownStory.push_back ("number " + number (n->value) + " \"" + n->text.toStdString() + "\" from " + number (n->minimum) + " to "
                                + number (n->maximum) + " by " + number (n->step));
            own.setNumber (k.dflt);
        }
        rig.settle();
        same ("a screen reader set it");
        // Drawn: the same at a few values, and greyed.
        for (double p : { 0.0, 0.37, 0.5, 1.0 })
        {
            const auto v = own.proportionOfLengthToValue (p);
           #if KALIBRE_TESTS_ASK_JUCE
            juce.setValue (v, dontSendNotification);
           #endif
            own.setValue (v, kf::ui::Slider::Notify::none);
            off += rig.drawnOff ("ui/slider-" + std::to_string (kindNumber) + "-" + number (p));
        }
       #if KALIBRE_TESTS_ASK_JUCE
        juce.setEnabled (false);
       #endif
        own.setEnabled (false);
        off += rig.drawnOff ("ui/slider-" + std::to_string (kindNumber) + "-greyed");
        ++kindNumber;
    }
   #if KALIBRE_TESTS_ASK_JUCE
    LookAndFeel::setDefaultLookAndFeel (nullptr);
   #endif
    CHECK_EQ (testing::keptUi::linesApart ("ui/slider", ownStory, juceStory), 0);
    CHECK_EQ (off, 0);
}

namespace
{
// A combo box of Kalibre's own in a window of its own on the screen (its list opens where
// it is) and, while JUCE is here to ask, one of JUCE's on the desktop, each told the same
// and asked what it said; JUCE's story kept.
struct OwnCatcher : OwnGround
{
    int wheels = 0;
    void mouseWheel (const kf::ui::Mouse&, const kf::ui::Wheel&) override { ++wheels; }
};
#if KALIBRE_TESTS_ASK_JUCE
struct WheelCatcher : SolidGround
{
    int wheels = 0;
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override { ++wheels; }
};
#endif

std::string toText (int n) { return std::to_string (n); }

struct ComboRig
{
    testing::OnScreen<OwnCatcher> screen;
    theme::ComboBox own;
    std::vector<std::string> juceSaid, ownSaid;
    kf::draw::Rect place;
   #if KALIBRE_TESTS_ASK_JUCE
    WheelCatcher holder;   // painted solid, so every pixel counts
    ComboBox juce;
   #endif

    explicit ComboRig (kf::draw::Rect where) : screen (kf::draw::Rect { 100, 100, 600, 300 }), place (where)
    {
        screen->setBounds (kf::draw::Rect { 0, 0, 600, 300 });
        own.setVisible (true);
        screen->add (own);
        own.setBounds (where);
        own.onChange = [this] { ownSaid.push_back ("change " + own.getText().toStdString() + " " + toText (own.getSelectedId()) + " " + toText (own.getSelectedItemIndex())); };
       #if KALIBRE_TESTS_ASK_JUCE
        holder.setBounds (0, 0, 600, 300);
        holder.addToDesktop (0);
        holder.setVisible (true);
        holder.addAndMakeVisible (juce);
        juce.setBounds ((int) where.x, (int) where.y, (int) where.w, (int) where.h);
        juce.onChange = [this] { juceSaid.push_back ("change " + juce.getText().toStdString() + " " + toText (juce.getSelectedId()) + " " + toText (juce.getSelectedItemIndex())); };
       #endif
    }
    ~ComboRig()
    {
       #if KALIBRE_TESTS_ASK_JUCE
        PopupMenu::dismissAllActiveMenus();
        settle();
        holder.removeFromDesktop();
       #endif
    }
    void settle() { kf::messages::runDispatchLoopUntil (60); }
    void said (const std::string& what) { juceSaid.push_back (what); ownSaid.push_back (what); }

    void key (const kf::ui::Key& k)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        const bool j = static_cast<Component&> (juce).keyPressed (uikf::toJuce (k));
        juceSaid.push_back (k.description().toStdString() + (j ? " used" : " not used"));
       #endif
        const bool o = own.keyPressed (k);
        ownSaid.push_back (k.description().toStdString() + (o ? " used" : " not used"));
        settle();
    }
    static kf::ui::Mouse mouseAt (kf::draw::Point p, int mods, double time)
    {
        kf::ui::Mouse e;
        e.position = e.downPosition = p;
        e.mods = mods;
        e.time = e.downTime = time;
        return e;
    }
    void click (int mods)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        {
            Component& comp = juce;
            const auto t = Time (1000000);
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 8.0f }, uikf::toJuce (kf::ui::Modifiers (mods)), MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, t, { 10.0f, 8.0f }, t, 1, false);
            comp.mouseEnter (e);
            comp.mouseDown (e);
            comp.mouseUp (e.withNewPosition (Point<float> (10.0f, 8.0f)));
            comp.mouseExit (e);
        }
       #endif
        // Straight to Kalibre's, as JUCE's is told.
        const auto e = mouseAt ({ 10, 8 }, mods, 1000.0);
        own.mouseEnter (e);
        own.mouseDown (e);
        own.mouseUp (e);
        own.mouseExit (e);
        settle();
    }
    void wheel (float dy)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        {
            MouseWheelDetails w;
            w.deltaX = 0.0f; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
            Component& comp = juce;
            const auto before = holder.wheels;
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 8.0f }, ModifierKeys(), MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time (2000000), { 10.0f, 8.0f }, Time (2000000), 0, false);
            comp.mouseWheelMove (e, w);
            juceSaid.push_back (holder.wheels > before ? "wheel passed on" : "wheel kept");
        }
       #endif
        // Kalibre's by its window, which passes a wheel its view doesn't use to what holds it.
        kf::ui::Wheel w;
        w.deltaY = dy;
        const auto before = screen->wheels;
        screen.window().wheel ({ place.x + 10, place.y + 8 }, w, {}, 2000.0);
        ownSaid.push_back (screen->wheels > before ? "wheel passed on" : "wheel kept");
        settle();
    }
   #if KALIBRE_TESTS_ASK_JUCE
    // JUCE's menu showing (modal while it shows), waited for; chosen by the keys
    // (Down n times, Return) or Escape.
    static Component* menuWindow()
    {
        auto* mm = ModalComponentManager::getInstance();
        return mm->getNumModalComponents() > 0 ? mm->getModalComponent (0) : nullptr;
    }
    void waitForMenu (bool shown)
    {
        // Up to 3 s: on CI's Windows, JUCE's first menu in a list took longer than half a second to show.
        // Looked for every few milliseconds, and used at once: when the tests' app isn't in front (CI's
        // Windows always, CI's Mac now and then) JUCE's PopupMenu shuts itself on its first look
        // round, 50 ms after it opens (MenuWindow::checkButtonState), JUCE's menus and Kalibre's alike.
        const auto until = kf::time::msCounter() + 3000;
        while ((menuWindow() != nullptr) != shown && kf::time::msCounter() < until)
            kf::messages::runDispatchLoopUntil (2);
        if (! shown) settle();
    }
    void chooseFromJuceMenu (int downs, bool escape)
    {
        auto& log = juceSaid;
        Component& comp = juce;
        const auto m = ModifierKeys (ModifierKeys::leftButtonModifier);
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 8.0f }, m, MouseInputSource::defaultPressure,
                            0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time (3000000), { 10.0f, 8.0f }, Time (3000000), 1, false);
        comp.mouseDown (e);
        comp.mouseUp (e);
        waitForMenu (comp.isEnabled());
        auto* w = menuWindow();
        log.push_back (w != nullptr ? std::string ("a menu ") + (w->getWidth() >= comp.getWidth() ? "as wide" : "narrower") : "no menu");
        if (w == nullptr) return;
        for (int i = 0; i < downs; ++i) w->keyPressed (KeyPress (KeyPress::downKey));
        w->keyPressed (KeyPress (escape ? KeyPress::escapeKey : KeyPress::returnKey));
        waitForMenu (false);
        log.push_back (menuWindow() == nullptr ? "menu gone" : "menu still there");
        log.push_back (comp.hasKeyboardFocus (true) ? "has the keys" : "hasn't the keys");
    }
   #endif
    // Kalibre's own list clicked open: put on the screen for this click (the test program
    // holds Kalibre's menus otherwise, TestAppMain.cpp).
    void clickOwnOpen()
    {
        const auto e = mouseAt ({ 10, 8 }, kf::ui::Modifiers::leftButton, 3000.0);
        own.mouseDown (e);
        own.mouseUp (e);
    }
    // Kalibre's list as the Mac's own pop-up button's (0199 layer 5): answered as the
    // keys would (Down from the chosen item, past what can't be chosen, round at the
    // end; Return or Escape), its width and place read while it's open.
    void chooseFromMacList (int downs, bool escape)
    {
       #if KF_MAC
        auto& log = ownSaid;
        std::vector<int> ids;
        const auto menu = own.popupMenu();   // held: its items are read from it
        for (auto& item : menu.items())
            if (! item.isSeparator() && ! item.isHeader() && item.enabled && item.sub == nullptr) ids.push_back (item.id);
        bool opened = false, wide = false;
        const auto box = screen.window().screenAreaOf (own);
        kf::draw::Rect frame;
        uikf::answerMacMenuWhenOpen ([&]
        {
            opened = true;
            frame = uikf::openMacMenuFrame();
            wide = frame.w >= own.getWidth();
            // Written while it's open, before it's answered, as JUCE's side writes it.
            log.push_back (std::string ("a menu ") + (wide ? "as wide" : "narrower"));
            if (escape || ids.empty()) return 0;
            const auto at = std::find (ids.begin(), ids.end(), own.getSelectedId());
            const int from = at == ids.end() ? -1 : (int) (at - ids.begin());
            if (downs == 0) return at == ids.end() ? 0 : *at;
            return ids[(size_t) ((from + downs) % (int) ids.size())];
        });
        uikf::holdMenusForTests (false);
        clickOwnOpen();
        const auto until = kf::time::msCounter() + 3000;
        while (own.isEnabled() && ! opened && kf::time::msCounter() < until)
            kf::messages::runDispatchLoopUntil (2);
        if (! opened) uikf::dismissMacMenus();
        uikf::holdMenusForTests (true);
        if (! opened) { log.push_back ("no menu"); return; }
        // NSPopUpButton's place: the list over the box (its chosen item there, or with
        // nothing chosen its first), moved down where it can't fit above.
        macListPlaces.push_back (frame.y <= box.y + 1.0f && frame.y + frame.h >= box.y);
        settle();
        log.push_back ("menu gone");
        log.push_back (own.hasKeyboardFocus() ? "has the keys" : "hasn't the keys");
       #else
        (void) downs; (void) escape;
       #endif
    }
    std::vector<bool> macListPlaces;
    // Kalibre's own drawn list (0199 layer 5; Windows and Linux, and the Mac with
    // KALIBRE_DRAWN_MENUS=on): opened by the click, chosen in by the keys as JUCE's is.
    void chooseFromDrawnList (int downs, bool escape)
    {
        using kf::ui::DrawnMenu;
        auto& log = ownSaid;
        uikf::holdMenusForTests (false);
        clickOwnOpen();
        // Looked for every few milliseconds and used at once, as JUCE's is (waitForMenu):
        // with the tests' app not in front it shuts itself on its first look round.
        const auto until = kf::time::msCounter() + 3000;
        while (own.isEnabled() && DrawnMenu::levels() == 0 && kf::time::msCounter() < until)
            kf::messages::runDispatchLoopUntil (2);
        uikf::holdMenusForTests (true);
        const bool shown = DrawnMenu::levels() > 0;
        log.push_back (shown ? std::string ("a menu ") + (DrawnMenu::frameOf (0).w >= own.getWidth() ? "as wide" : "narrower") : "no menu");
        if (! shown) return;
        auto press = [] (int code)
        {
            if (auto* w = DrawnMenu::levels() > 0 ? DrawnMenu::windowOf (DrawnMenu::levels() - 1) : nullptr)
                w->key (kf::ui::Key (code, {}, 0));
        };
        for (int i = 0; i < downs; ++i) press (kf::ui::Key::down);
        press (escape ? kf::ui::Key::escape : kf::ui::Key::enter);
        // Gone, then answered (the answer comes once its windows are).
        const auto gone = kf::time::msCounter() + 3000;
        while (DrawnMenu::isOpen() && kf::time::msCounter() < gone)
            kf::messages::runDispatchLoopUntil (2);
        settle();
        log.push_back (DrawnMenu::levels() == 0 ? "menu gone" : "menu still there");
        log.push_back (own.hasKeyboardFocus() ? "has the keys" : "hasn't the keys");
    }
    void choose (int downs, bool escape)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        chooseFromJuceMenu (downs, escape);
        juceSaid.push_back (juce.isPopupActive() ? "open" : "shut");
       #endif
       #if KF_MAC
        if (! uikf::drawnMenus() && uikf::macMenusOn()) chooseFromMacList (downs, escape);
        else
       #endif
        chooseFromDrawnList (downs, escape);
        ownSaid.push_back (own.isPopupActive() ? "open" : "shut");
    }
    void state()
    {
       #if KALIBRE_TESTS_ASK_JUCE
        juceSaid.push_back ("now " + juce.getText().toStdString() + " " + toText (juce.getSelectedId()) + " " + toText (juce.getSelectedItemIndex()) + " of " + toText (juce.getNumItems()));
       #endif
        ownSaid.push_back ("now " + own.getText().toStdString() + " " + toText (own.getSelectedId()) + " " + toText (own.getSelectedItemIndex()) + " of " + toText (own.getNumItems()));
    }
    // What a screen reader hears, and whether it opens (as JUCE's ComboBox's handler).
    std::string heardOwn()
    {
        const int x = own.expandedState();
        return testing::keptUi::heardLine (own) + (x >= 0 ? " expandable" : "") + (x > 0 ? " open" : "") + (x == 0 ? " shut" : "")
             + (own.spokenValue() ? " read only" : "") + (own.role() == kf::ui::Role::comboBox ? " showMenu" : "");
    }
   #if KALIBRE_TESTS_ASK_JUCE
    std::string heardJuce()
    {
        auto* h = juce.getAccessibilityHandler();
        if (h == nullptr) return "nothing";
        const auto s = h->getCurrentState();
        auto* v = h->getValueInterface();
        return testing::keptUi::juceHeardLine (juce) + (s.isExpandable() ? " expandable" : "") + (s.isExpanded() ? " open" : "") + (s.isCollapsed() ? " shut" : "")
             + (v != nullptr && v->isReadOnly() ? " read only" : "") + (h->getActions().contains (AccessibilityActionType::showMenu) ? " showMenu" : "");
    }
   #endif
    // Each drawn alone on a solid ground; 1 if Kalibre's is off from JUCE's.
    int drawnOff (const std::string& name, bool focused = false)
    {
        if (focused) own.grabKeyboardFocus();
        // The pointer away, as from JUCE's: the Mac's own list, shut, tells Kalibre's window
        // where the real pointer is, and that may be over the box.
        screen.window().mouseLeft (4000.0);
        const auto ours = kf::draw::Image::drawn (600, 300, 1.0f, [&] (kf::draw::Canvas& c) { screen.window().paint (c, { 0, 0, 600, 300 }); })
                              .clipped ((int) place.x, (int) place.y, (int) place.w, (int) place.h);
        own.giveAwayKeyboardFocus();
        kf::draw::Image juces;
       #if KALIBRE_TESTS_ASK_JUCE
        Component::unfocusAllComponents();
        if (focused) juce.grabKeyboardFocus();
        juces = testing::keptUi::kfPicture (holder.createComponentSnapshot ({ (int) place.x, (int) place.y, (int) place.w, (int) place.h }, true, 1.0f));
        Component::unfocusAllComponents();
       #endif
        return testing::keptUi::offFromJuce (kf::String (name), ours, juces);
    }
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own combo box is clicked, chosen from, keyed, wheeled and set as JUCE's, heard and drawn the same")
{
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    #define BOTH(own, juce) do { juce; own; } while (false)   // JUCE's first, as this test always told them
   #else
    #define BOTH(own, juce) do { own; } while (false)
   #endif
    struct Kind { const char* name; kf::draw::Rect where; std::function<void (ComboRig&)> fill; };
    const Kind kinds[] {
        { "the Studio's timecode", { 20, 20, 140, 22 }, [] (ComboRig& r)
          {
              BOTH (r.own.addItemList ({ "24 fps", "25 fps", "29.97 fps drop", "30 fps" }, 1),
                    r.juce.addItemList ({ "24 fps", "25 fps", "29.97 fps drop", "30 fps" }, 1));
          } },
        { "a MIDI port", { 20, 20, 220, 26 }, [] (ComboRig& r)
          {
              BOTH (r.own.addItem ("None", 1), r.juce.addItem ("None", 1));
              BOTH (r.own.addSeparator(), r.juce.addSeparator());
              BOTH (r.own.addSectionHeading ("Ports"), r.juce.addSectionHeading ("Ports"));
              int id = 2;
              for (auto* n : { "IAC Bus 1", "Network Session", "Launchpad", "Keystep" }) { BOTH (r.own.addItem (n, id), r.juce.addItem (n, id)); ++id; }
              BOTH (r.own.setItemEnabled (3, false), r.juce.setItemEnabled (3, false));
          } },
        { "a JSFX list", { 20, 20, 220, 22 }, [] (ComboRig& r)
          {
              for (auto* n : { "Sine", "Triangle", "Saw", "Square", "Noise" })
                  BOTH (r.own.addItem (n, r.own.getNumItems() + 1), r.juce.addItem (n, r.juce.getNumItems() + 1));
          } },
    };
    std::vector<std::string> juceStory, ownStory;
    int off = 0, kindNumber = 0;
    for (auto& k : kinds)
    {
        std::printf ("  %s\n", k.name);
        ComboRig r (k.where);
        k.fill (r);
        BOTH (r.own.setTitle ("Timecode"), r.juce.setTitle ("Timecode"));
        BOTH (r.own.setTooltip ("Frames a second"), r.juce.setTooltip ("Frames a second"));
        r.state();
        // Set from code: at once, a moment later (once however many), or not told.
        BOTH (r.own.setSelectedId (2, kf::ui::ComboBox::Notify::sync), r.juce.setSelectedId (2, sendNotificationSync));
        r.said ("set sync");
        BOTH (r.own.setSelectedId (1, kf::ui::ComboBox::Notify::async), r.juce.setSelectedId (1, sendNotificationAsync));
        BOTH (r.own.setSelectedItemIndex (2), r.juce.setSelectedItemIndex (2));
        r.said ("set async twice");
        // Run twice: the first time a JUCE message and one of Kalibre's both wait, the
        // second waits for the loop's next pass (only while JUCE is asked beside it).
        r.settle();
        r.settle();
        BOTH (r.own.setSelectedId (4, kf::ui::ComboBox::Notify::none), r.juce.setSelectedId (4, dontSendNotification));
        BOTH (r.own.setSelectedId (4), r.juce.setSelectedId (4));
        r.settle();
        r.state();
        // Words that are an item's choose it; others leave nothing chosen.
        BOTH (r.own.kf::ui::ComboBox::setText ("25 fps"), r.juce.setText ("25 fps"));
        BOTH (r.own.kf::ui::ComboBox::setText ("Free words"), r.juce.setText ("Free words"));
        r.settle();
        r.state();
        // The keys: the next item that can be chosen, a modifier held not this box's.
        BOTH (r.own.setSelectedItemIndex (0, kf::ui::ComboBox::Notify::none), r.juce.setSelectedItemIndex (0, dontSendNotification));
        using K = kf::ui::Key;
        for (auto kp : { K (K::down), K (K::down), K (K::right), K (K::up), K (K::left), K (K::down, kf::ui::Modifiers::shift, 0), K (K::space, {}, U' ') })
            r.key (kp);
        for (int i = 0; i < 6; ++i) r.key (K (K::down));   // stops at the end
        r.state();
        // The wheel: passed on unless asked for; then a fifth of a notch an item.
        r.wheel (1.0f);
        BOTH (r.own.setScrollWheelEnabled (true), r.juce.setScrollWheelEnabled (true));
        for (auto d : { 0.1f, 0.15f, 0.5f, -0.3f, -1.0f }) { r.wheel (d); r.state(); }
        // A click: its menu, as wide as it, the chosen one under the keys; Down, Return chooses the next.
        r.choose (1, false);
        r.state();
        r.choose (0, true);   // Escape: nothing changes
        r.state();
        BOTH (r.own.setEnabled (false), r.juce.juce::Component::setEnabled (false));
        r.choose (1, false);   // greyed: no menu
        BOTH (r.own.setEnabled (true), r.juce.juce::Component::setEnabled (true));
        // Return shows the menu too. Read once JUCE's is on the screen, before its first look
        // round (50 ms on) shuts it because the tests' app isn't in front (waitForMenu): in the
        // app, in front, it stays open, as Kalibre's does (changed with the musician's OK,
        // 15 December, when lists became the Mac's own).
        {
            const K ret (K::enter);
           #if KALIBRE_TESTS_ASK_JUCE
            const bool j = static_cast<Component&> (r.juce).keyPressed (uikf::toJuce (ret));
            r.juceSaid.push_back (ret.description().toStdString() + (j ? " used" : " not used"));
           #endif
            const bool o = r.own.keyPressed (ret);
            r.ownSaid.push_back (ret.description().toStdString() + (o ? " used" : " not used"));
           #if KALIBRE_TESTS_ASK_JUCE
            r.waitForMenu (true);
            r.juceSaid.push_back (r.juce.isPopupActive() ? "open" : "shut");
           #endif
        }
        r.ownSaid.push_back (r.own.isPopupActive() ? "open" : "shut");
        BOTH (r.own.hidePopup(), r.juce.hidePopup());
        r.settle();
        // Cleared: nothing chosen; the menu says so.
        BOTH (r.own.clear (kf::ui::ComboBox::Notify::none), r.juce.clear (dontSendNotification));
        r.state();
        r.choose (0, true);
        // The Mac's own list, where it's shown: over the box, as a pop-up button's (0199 layer 5).
        for (bool overTheBox : r.macListPlaces) CHECK (overTheBox);
        for (auto& l : r.juceSaid) juceStory.push_back (std::string (k.name) + ": " + l);
        for (auto& l : r.ownSaid) ownStory.push_back (std::string (k.name) + ": " + l);

        // Heard by a screen reader the same.
        k.fill (r);
        BOTH (r.own.setSelectedId (2, kf::ui::ComboBox::Notify::none), r.juce.setSelectedId (2, dontSendNotification));
       #if KALIBRE_TESTS_ASK_JUCE
        juceStory.push_back (r.heardJuce());
       #endif
        ownStory.push_back (r.heardOwn());

        // Drawn: chosen, words not an item's, nothing chosen with words for that, greyed, the pointer over it.
        const auto name = "ui/combo-box-" + std::to_string (kindNumber++);
        off += r.drawnOff (name + "-chosen");
        BOTH (r.own.kf::ui::ComboBox::setText ("Free words"), r.juce.setText ("Free words"));
        off += r.drawnOff (name + "-words");
        BOTH (r.own.setSelectedId (0, kf::ui::ComboBox::Notify::none), r.juce.setSelectedId (0, dontSendNotification));
        BOTH (r.own.setTextWhenNothingSelected ("Choose..."), r.juce.setTextWhenNothingSelected ("Choose..."));
        off += r.drawnOff (name + "-none");
        BOTH (r.own.setSelectedId (3, kf::ui::ComboBox::Notify::none), r.juce.setSelectedId (3, dontSendNotification));
        off += r.drawnOff (name + "-keys", true);   // holding the keys
        BOTH (r.own.setEnabled (false), r.juce.juce::Component::setEnabled (false));
        off += r.drawnOff (name + "-greyed");
    }
    #undef BOTH
   #if KALIBRE_TESTS_ASK_JUCE
    LookAndFeel::setDefaultLookAndFeel (nullptr);
   #endif
    CHECK_EQ (testing::keptUi::linesApart ("ui/combo-box", ownStory, juceStory), 0);
    CHECK_EQ (off, 0);
}

TEST ("ui (0197, layer 4): Kalibre's own label draws its words as JUCE's did, squeezed, wrapped, greyed, and is heard the same")
{
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    #define ASKED(...) , __VA_ARGS__
   #else
    #define ASKED(...)
   #endif
    struct Kind
    {
        const char* name; kf::draw::Rect where; const char* words; std::function<void (theme::Label&)> set;
       #if KALIBRE_TESTS_ASK_JUCE
        std::function<void (Label&)> setJuce;
       #endif
    };
    const Kind kinds[] {
        { "the articulations' delay", { 10, 10, 90, 22 }, "Delay (ms):",
          [] (theme::Label& o) { o.setFont (theme::font (theme::smallPoints)); o.setJustificationType (kf::draw::centredRight); }
          ASKED ([] (Label& j) { j.setFont (kal::JuceCanvas::fontFor (theme::font (theme::smallPoints))); j.setJustificationType (Justification::centredRight); }) },
        { "an instrument knob's name", { 10, 10, 64, 14 }, "Filter Envelope Amount",
          [] (theme::Label& o) { o.setJustificationType (kf::draw::centred); o.setFont (theme::font (theme::smallPoints)); o.setTextColour (theme::textSecondary); }
          ASKED ([] (Label& j) { j.setJustificationType (Justification::centred); j.setFont (kal::JuceCanvas::fontFor (theme::font (theme::smallPoints))); j.setColour (Label::textColourId, juceColour (theme::textSecondary)); }) },
        { "a JSFX setting's name", { 10, 10, 140, 22 }, "Transition time (ms)",
          [] (theme::Label& o) { o.setTextColour (theme::textSecondary); o.setFont (theme::font (theme::smallPoints)); }
          ASKED ([] (Label& j) { j.setColour (Label::textColourId, juceColour (theme::textSecondary)); j.setFont (kal::JuceCanvas::fontFor (theme::font (theme::smallPoints))); }) },
        { "a JSFX's load error", { 10, 10, 360, 160 }, "This JSFX couldn't be loaded: line 12: unknown function 'gfx_blurt' in @gfx, and its "
                                                         "@init section refers to a file that isn't in its folder (Effects/Data/missing.wav).",
          [] (theme::Label& o) { o.setJustificationType (kf::draw::centred); o.setTextColour (theme::text); }
          ASKED ([] (Label& j) { j.setJustificationType (Justification::centred); j.setColour (Label::textColourId, juceColour (theme::text)); }) },
    };
    #undef ASKED
    std::vector<std::string> juceHeard, ownHeard;
    int off = 0, kindNumber = 0;
    for (auto& k : kinds)
    {
        std::printf ("  %s\n", k.name);
        // Kalibre's own in a window of its own, on a solid ground so every pixel counts (a
        // label is see-through); JUCE's on the desktop while JUCE is here to ask.
        OwnGround ownParent;
        theme::Label own ({}, k.words);
        ownParent.setBounds (kf::draw::Rect { 0, 0, 600, 300 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (k.where);
        kf::ui::Window window (ownParent);
        window.setSize (600, 300);
        k.set (own);
       #if KALIBRE_TESTS_ASK_JUCE
        SolidGround holder;
        holder.setBounds (0, 0, 600, 300);
        holder.addToDesktop (0);
        holder.setVisible (true);
        Label juce ({}, k.words);
        holder.addAndMakeVisible (juce);
        juce.setBounds ((int) k.where.x, (int) k.where.y, (int) k.where.w, (int) k.where.h);
        k.setJuce (juce);
       #endif
        const auto name = "ui/label-" + std::to_string (kindNumber++);
        auto drawnOff = [&] (const std::string& what)
        {
            const auto ours = kf::draw::Image::drawn (600, 300, 1.0f, [&] (kf::draw::Canvas& c) { window.paint (c, { 0, 0, 600, 300 }); })
                                  .clipped ((int) k.where.x, (int) k.where.y, (int) k.where.w, (int) k.where.h);
            kf::draw::Image juces;
           #if KALIBRE_TESTS_ASK_JUCE
            juces = testing::keptUi::kfPicture (holder.createComponentSnapshot ({ (int) k.where.x, (int) k.where.y, (int) k.where.w, (int) k.where.h }, true, 1.0f));
           #endif
            return testing::keptUi::offFromJuce (kf::String (name + "-" + what), ours, juces);
        };
        off += drawnOff ("words");
        own.setText ("Something else");
        CHECK_EQ (drawnOff ("words"), 1);   // the comparison sees the words
        own.setText (k.words);
       #if KALIBRE_TESTS_ASK_JUCE
        juce.setEnabled (false);
       #endif
        own.setEnabled (false);
        off += drawnOff ("greyed");
       #if KALIBRE_TESTS_ASK_JUCE
        juce.setEnabled (true);
        juce.setText ("Changed", dontSendNotification);
        juce.setTooltip ("A tip");
        juceHeard.push_back (testing::keptUi::juceHeardLine (juce));
       #endif
        own.setEnabled (true);
        own.setText ("Changed");
        off += drawnOff ("changed");
        own.setTooltip ("A tip");
        ownHeard.push_back (testing::keptUi::heardLine (own));
       #if KALIBRE_TESTS_ASK_JUCE
        holder.removeFromDesktop();
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    LookAndFeel::setDefaultLookAndFeel (nullptr);
   #endif
    CHECK_EQ (testing::keptUi::linesApart ("ui/label-heard", ownHeard, juceHeard), 0);
    CHECK_EQ (off, 0);
}

namespace
{
// Stripes, so where it's scrolled to shows.
kf::draw::Colour stripe (int x, int y)
{
    return ((x / 30 + y / 20) % 2) != 0 ? kf::draw::Colour (0xff5a6a7au) : kf::draw::Colour (0xffc0a060u).withRotatedHue ((float) y / 4000.0f);
}

struct OwnStripes : kf::ui::View
{
    void paint (kf::draw::Canvas& c) override
    {
        for (int y = 0; y < getHeight(); y += 20)
            for (int x = 0; x < getWidth(); x += 30)
            {
                c.setColour (stripe (x, y));
                c.fillRect ({ (float) x, (float) y, 30.0f, 20.0f });
            }
    }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceStripes : Component
{
    void paint (Graphics& g) override
    {
        for (int y = 0; y < getHeight(); y += 20)
            for (int x = 0; x < getWidth(); x += 30)
            {
                g.setColour (Colour (stripe (x, y).argb));
                g.fillRect (x, y, 30, 20);
            }
    }
};
#endif

// JUCE's words for a point and a rectangle (Point::toString, Rectangle::toString).
std::string pointWords (int x, int y) { return std::to_string (x) + ", " + std::to_string (y); }
std::string rectWords (int x, int y, int w, int h) { return std::to_string (x) + " " + std::to_string (y) + " " + std::to_string (w) + " " + std::to_string (h); }

// Kalibre's own scroll view in a window of its own; JUCE's beside it while JUCE is here.
struct ViewportRig
{
    OwnGround ownParent;
    theme::Viewport own;
    OwnStripes ownContent;
    std::unique_ptr<kf::ui::Window> window;
    std::vector<std::string> juceSaid, ownSaid;
    kf::draw::IntRect place;
    double clock = 1000;
   #if KALIBRE_TESTS_ASK_JUCE
    struct Port : Viewport
    {
        std::vector<std::string>* log = nullptr;
        void visibleAreaChanged (const Rectangle<int>& r) override { if (log) log->push_back ("seen " + rectWords (r.getX(), r.getY(), r.getWidth(), r.getHeight())); }
    };
    SolidGround holder;
    Port juce;
    JuceStripes juceContent;
   #endif

    ViewportRig (kf::draw::IntRect where, int w, int h, bool vertical, bool horizontal) : place (where)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        holder.setBounds (0, 0, 700, 500);
        holder.addToDesktop (0);
        holder.setVisible (true);
        holder.addAndMakeVisible (juce);
        juce.log = &juceSaid;
        juce.setBounds (where.x, where.y, where.w, where.h);
        juceContent.setSize (w, h);
        juce.setViewedComponent (&juceContent, false);
        juce.setScrollBarsShown (vertical, horizontal);
       #endif
        ownParent.setBounds ({ 0, 0, 700, 500 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (kf::draw::Rect { (float) where.x, (float) where.y, (float) where.w, (float) where.h });
        own.onVisibleAreaChanged = [this] (kf::draw::Rect r) { ownSaid.push_back ("seen " + rectWords ((int) r.x, (int) r.y, (int) r.w, (int) r.h)); };
        ownContent.setSize (w, h);
        own.setViewedComponent (&ownContent);
        own.setScrollBarsShown (vertical, horizontal);
        window = std::make_unique<kf::ui::Window> (ownParent);
        window->setSize (700, 500);
        juceSaid.clear(); ownSaid.clear();
    }
   #if KALIBRE_TESTS_ASK_JUCE
    ~ViewportRig() { holder.removeFromDesktop(); }
   #endif
    void settle (int ms = 60) { kf::messages::runDispatchLoopUntil (ms); }
    void said (std::vector<std::string>& log, const std::string& after, int px, int py, bool vb, bool hb, int vs, int vl, int hs, int hl, int ax, int ay, int aw, int ah)
    {
        log.push_back (after + ": at " + pointWords (px, py) + (vb ? " | bar " + std::to_string (vs) + "+" + std::to_string (vl) : std::string())
                       + (hb ? " _ bar " + std::to_string (hs) + "+" + std::to_string (hl) : std::string()) + " seeing " + rectWords (ax, ay, aw, ah));
    }
    void state (const std::string& after)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        {
            auto& jv = juce.getVerticalScrollBar(); auto& jh = juce.getHorizontalScrollBar();
            // JUCE's thumb, from the bar's own sums: where it starts and how long.
            auto thumbOf = [] (ScrollBar& b) -> std::pair<int, int>
            {
                const int len = b.isVertical() ? b.getHeight() : b.getWidth();
                const int minThumb = jmin (b.getWidth(), b.getHeight()) * 2;
                if (len < 32 + minThumb) return { 0, 0 };
                const double total = b.getRangeLimit().getLength(), seen = b.getCurrentRangeSize();
                int size = roundToInt (total > 0 ? (seen * len) / total : len);
                if (size < minThumb) size = jmin (minThumb, len - 1);
                if (size > len) size = len;
                int start = 0;
                if (total > seen) start += roundToInt (((b.getCurrentRangeStart() - b.getMinimumRangeLimit()) * (len - size)) / (total - seen));
                return { start, size };
            };
            const auto [jvs, jvl] = thumbOf (jv);
            const auto [jhs, jhl] = thumbOf (jh);
            const auto a = juce.getViewArea();
            said (juceSaid, after, juce.getViewPositionX(), juce.getViewPositionY(), jv.isVisible(), jh.isVisible(), jvs, jvl, jhs, jhl, a.getX(), a.getY(), a.getWidth(), a.getHeight());
        }
       #endif
        auto& ov = own.getVerticalScrollBar(); auto& oh = own.getHorizontalScrollBar();
        const auto a = own.getViewArea();
        said (ownSaid, after, own.getViewPositionX(), own.getViewPositionY(), ov.isVisible(), oh.isVisible(), ov.thumbStartPosition(), ov.thumbLength(),
              oh.thumbStartPosition(), oh.thumbLength(), a.x, a.y, a.w, a.h);
    }
    kf::ui::Mouse mouseAt (kf::draw::Point p, kf::draw::Point from, kf::ui::Modifiers mods, double time, bool moved)
    {
        kf::ui::Mouse e;
        e.position = p;
        e.downPosition = from;
        e.mods = mods;
        e.time = e.downTime = time;
        e.movedSinceDown = moved;
        return e;
    }
    // Over what's scrolled: JUCE's told straight, which passes it to its scroll view.
    void wheel (float dx, float dy, kf::ui::Modifiers m)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        {
            MouseWheelDetails w;
            w.deltaX = dx; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
            Component& comp = juceContent;
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 10.0f }, uikf::toJuce (m), MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time (2000000), { 10.0f, 10.0f }, Time (2000000), 0, false);
            comp.mouseWheelMove (e, w);
        }
       #endif
        kf::ui::Wheel w;
        w.deltaX = dx; w.deltaY = dy;
        // Kalibre's by its window, which passes on a wheel what's scrolled doesn't use.
        window->wheel ({ (float) place.x + 10.0f, (float) place.y + 10.0f }, w, m, clock);
        clock += 10;
        settle();
    }
    void key (const kf::ui::Key& k)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        juceSaid.push_back (uikf::toJuce (k).getTextDescription().toStdString() + (juce.keyPressed (uikf::toJuce (k)) ? " used" : " not used"));
       #endif
        ownSaid.push_back (k.description().toStdString() + (own.keyPressed (k) ? " used" : " not used"));
        settle();
    }
    // On a scroll bar: down at a point along it, dragged to another, held, let go.
    void onBar (bool vertical, int at, int to, int holdMs)
    {
        auto point = [vertical] (int p) { return vertical ? kf::draw::Point { 4.0f, (float) p } : kf::draw::Point { (float) p, 4.0f }; };
       #if KALIBRE_TESTS_ASK_JUCE
        Component& jb = vertical ? (Component&) juce.getVerticalScrollBar() : (Component&) juce.getHorizontalScrollBar();
        auto ev = [&] (int p, bool down)
        {
            const Point<float> pt (point (p).x, point (p).y), from (point (at).x, point (at).y);
            return MouseEvent (Desktop::getInstance().getMainMouseSource(), pt, down ? ModifierKeys (ModifierKeys::leftButtonModifier) : ModifierKeys(),
                               MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &jb, &jb, Time (3000000), from, Time (3000000), 1, p != at);
        };
        jb.mouseDown (ev (at, true));
       #endif
        kf::ui::View& ob = vertical ? (kf::ui::View&) own.getVerticalScrollBar() : (kf::ui::View&) own.getHorizontalScrollBar();
        const double t = clock;
        clock += 10;
        ob.mouseDown (mouseAt (point (at), point (at), kf::ui::Modifiers::leftButton, t, false));
        if (to != at)
        {
           #if KALIBRE_TESTS_ASK_JUCE
            jb.mouseDrag (ev (to, true));
           #endif
            ob.mouseDrag (mouseAt (point (to), point (at), kf::ui::Modifiers::leftButton, t, true));
        }
        settle (holdMs);
       #if KALIBRE_TESTS_ASK_JUCE
        jb.mouseUp (ev (to, false));
       #endif
        ob.mouseUp (mouseAt (point (to), point (at), {}, t, to != at));
        settle();
    }
    // Drawn on a solid ground, the whole and each bar that shows on its own (its thumb is
    // too small a part of the whole to be seen there); 1 if Kalibre's is off from JUCE's.
    int drawnOff (const std::string& name)
    {
        window->mouseLeft (clock);
        const auto all = kf::draw::Image::drawn (700, 500, 1.0f, [&] (kf::draw::Canvas& c) { window->paint (c, { 0, 0, 700, 500 }); });
        auto part = [&] (const std::string& what, kf::draw::IntRect r)
        {
            kf::draw::Image juces;
           #if KALIBRE_TESTS_ASK_JUCE
            juces = testing::keptUi::kfPicture (holder.createComponentSnapshot ({ r.x, r.y, r.w, r.h }, true, 1.0f));
           #endif
            return testing::keptUi::offFromJuce (kf::String (name + what), all.clipped (r.x, r.y, r.w, r.h), juces);
        };
        int off = part ("", place);
        for (bool vertical : { true, false })
        {
            const kf::ui::View& bar = vertical ? (kf::ui::View&) own.getVerticalScrollBar() : (kf::ui::View&) own.getHorizontalScrollBar();
            if (! bar.isVisible()) continue;
            const auto a = window->areaOf (bar);   // JUCE's is in the same place (the story holds it so)
            off += part (vertical ? "-vbar" : "-hbar", { (int) a.x, (int) a.y, (int) a.w, (int) a.h });
        }
        return off;
    }
   #if KALIBRE_TESTS_ASK_JUCE
    #define VIEWPORT_BOTH(own_, juce_) do { juce_; own_; } while (false)
   #else
    #define VIEWPORT_BOTH(own_, juce_) do { own_; } while (false)
   #endif
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own scroll view and scroll bars scroll by the wheel, the keys, dragging and clicking as JUCE's, told, heard and drawn the same")
{
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
   #endif
    #define BOTH VIEWPORT_BOTH
    using M = kf::ui::Modifiers;
    using K = kf::ui::Key;
    struct Kind { const char* name; kf::draw::IntRect where; int w, h; bool vertical, horizontal; };
    const Kind kinds[] {
        { "a tall editor (the Studio, the drum grid)", { 10, 10, 220, 160 }, 210, 900, true, false },
        { "a wide strip (the mixer, the rack)", { 10, 10, 400, 150 }, 1500, 140, false, true },
        { "both ways", { 10, 10, 300, 200 }, 900, 700, true, true },
    };
    std::vector<std::string> juceStory, ownStory;
    int off = 0, kindNumber = 0;
    for (auto& k : kinds)
    {
        std::printf ("  %s\n", k.name);
        ViewportRig r (k.where, k.w, k.h, k.vertical, k.horizontal);
        const auto name = "ui/scroll-view-" + std::to_string (kindNumber++) + "-";
        int picture = 0;
        auto drawnOff = [&] { return r.drawnOff (name + std::to_string (picture++)); };
        r.settle();
        r.state ("start");
        off += drawnOff();
        for (auto [x, y] : { std::pair (0, 130), std::pair (5000, 5000), std::pair (-40, -40), std::pair (77, 401) })
        {
            BOTH (r.own.setViewPosition (x, y), r.juce.setViewPosition (x, y));
            r.settle();
            r.state ("set " + std::to_string (x) + "," + std::to_string (y));
        }
        off += drawnOff();
        for (auto [dx, dy, m] : { std::tuple (0.0f, -0.25f, 0), std::tuple (0.0f, 0.001f, 0), std::tuple (-0.3f, 0.0f, 0), std::tuple (0.0f, -0.5f, (int) M::shift),
                                  std::tuple (0.2f, -0.2f, 0), std::tuple (0.0f, -1.0f, (int) M::alt), std::tuple (0.0f, 1.0f, (int) M::command), std::tuple (0.0f, 3.0f, 0) })
        {
            r.wheel (dx, dy, M (m));
            char words[96];
            std::snprintf (words, sizeof (words), "wheel %g,%g %d", (double) dx, (double) dy, m);
            r.state (words);
        }
        for (auto& kp : { K (K::down), K (K::pageDown), K (K::end), K (K::right), K (K::up, M (M::shift)), K (K::home), K (K::left), K ('A', {}, U'a') })
        {
            r.key (kp);
            r.state ("key");
        }
        off += drawnOff();
        // The bars: the thumb dragged, the track clicked (a page), held (page after page).
        for (bool vertical : { true, false })
        {
            if (! (vertical ? k.vertical : k.horizontal)) continue;
            const int end = vertical ? k.where.h - 20 : k.where.w - 20;
            r.onBar (vertical, 6, 46, 60);
            r.state ("thumb dragged");
            r.onBar (vertical, end, end, 60);
            r.state ("track clicked");
            BOTH (r.own.setViewPosition (0, 0), r.juce.setViewPosition (0, 0));
            r.onBar (vertical, end, end, 1500);
            r.state ("track held");
            off += drawnOff();
        }
        // A screen reader: its bars.
        ownStory.push_back (std::string (k.name) + ": heard " + testing::keptUi::heardLine (k.vertical ? (kf::ui::View&) r.own.getVerticalScrollBar() : (kf::ui::View&) r.own.getHorizontalScrollBar()));
       #if KALIBRE_TESTS_ASK_JUCE
        juceStory.push_back (std::string (k.name) + ": heard " + testing::keptUi::juceHeardLine (k.vertical ? (Component&) r.juce.getVerticalScrollBar() : (Component&) r.juce.getHorizontalScrollBar()));
       #endif
        // The content resized, then the view: the bars come and go, the place kept in range.
        BOTH (r.ownContent.setSize (k.w / 2, k.h / 2), r.juceContent.setSize (k.w / 2, k.h / 2));
        r.settle();
        r.state ("content halved");
        BOTH (r.ownContent.setSize (100, 100), r.juceContent.setSize (100, 100));
        r.settle();
        r.state ("content small");
        BOTH (r.ownContent.setSize (k.w, k.h), r.juceContent.setSize (k.w, k.h));
        BOTH (r.own.setViewPosition (k.w, k.h), r.juce.setViewPosition (k.w, k.h));
        BOTH (r.own.setSize (k.where.w + 60, k.where.h + 40), r.juce.setSize (k.where.w + 60, k.where.h + 40));
        r.settle();
        r.state ("view grown at the end");
        BOTH (r.own.setSingleStepSizes (5, 7), r.juce.setSingleStepSizes (5, 7));
        r.wheel (0.1f, 0.1f, {});
        r.state ("small steps");
        BOTH (r.own.setScrollBarThickness (14), r.juce.setScrollBarThickness (14));
        r.settle();
        r.state ("thicker bars");
        r.place = { k.where.x, k.where.y, k.where.w + 60, k.where.h + 40 };
        off += drawnOff();
        for (auto& l : r.juceSaid) juceStory.push_back (std::string (k.name) + ": " + l);
        for (auto& l : r.ownSaid) ownStory.push_back (std::string (k.name) + ": " + l);
    }
    #undef BOTH
   #if KALIBRE_TESTS_ASK_JUCE
    LookAndFeel::setDefaultLookAndFeel (nullptr);
   #endif
    CHECK_EQ (testing::keptUi::linesApart ("ui/scroll-view", ownStory, juceStory), 0);
    CHECK_EQ (off, 0);
}

namespace
{
// What both lists show: rows of words, drawn the same through JUCE's Graphics and Kalibre's Pen.
struct ListData
{
    int rows = 40;
    std::vector<std::string>* log = nullptr;
    static void paintOwnRow (Pen& g, int row, int w, int h, bool selected)
    {
        g.fillAll (selected ? theme::accent : ((row % 2) != 0 ? theme::raised : theme::sunken));
        g.setColour (selected ? theme::ground : theme::text);
        g.setFont (kf::draw::ofHeight (14.0f));
        g.drawText ("Row number " + std::to_string (row), 6, 0, w - 12, h, kf::draw::centredLeft, true);
    }
   #if KALIBRE_TESTS_ASK_JUCE
    static void paintJuceRow (Graphics& g, int row, int w, int h, bool selected)
    {
        g.fillAll (juceColour (selected ? theme::accent : ((row % 2) != 0 ? theme::raised : theme::sunken)));
        g.setColour (juceColour (selected ? theme::ground : theme::text));
        g.setFont (Font (FontOptions (14.0f)));
        g.drawText ("Row number " + String (row), 6, 0, w - 12, h, Justification::centredLeft, true);
    }
    static std::string rowsOf (const SparseSet<int>& s)
    {
        std::string out;
        for (int i = 0; i < s.getNumRanges(); ++i) out += std::to_string (s.getRange (i).getStart()) + "-" + std::to_string (s.getRange (i).getEnd()) + " ";
        return out.empty() ? out : out.substr (0, out.size() - 1);
    }
   #endif
    static std::string rowsOf (const kf::ui::RowSet& s)
    {
        std::string out;
        for (auto& r : s.ranges()) out += std::to_string (r.first) + "-" + std::to_string (r.second) + " ";
        return out.empty() ? out : out.substr (0, out.size() - 1);
    }
};

#if KALIBRE_TESTS_ASK_JUCE
struct JuceListModel : ListBoxModel, ListData
{
    int getNumRows() override { return rows; }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool s) override { paintJuceRow (g, row, w, h, s); }
    void listBoxItemClicked (int row, const MouseEvent& e) override { log->push_back ("clicked " + std::to_string (row) + " at " + pointWords (e.getPosition().x, e.getPosition().y)); }
    void listBoxItemDoubleClicked (int row, const MouseEvent&) override { log->push_back ("double-clicked " + std::to_string (row)); }
    void selectedRowsChanged (int last) override { log->push_back ("chosen, last " + std::to_string (last)); }
    void deleteKeyPressed (int row) override { log->push_back ("delete " + std::to_string (row)); }
    void returnKeyPressed (int row) override { log->push_back ("return " + std::to_string (row)); }
    void listWasScrolled() override { log->push_back ("scrolled"); }
    var getDragSourceDescription (const SparseSet<int>& r) override { log->push_back ("drag? " + rowsOf (r)); return {}; }
    String getTooltipForRow (int row) override { return row == 2 ? "The second's tip" : String(); }
    String getNameForRow (int row) override { return row == 1 ? String ("Called one") : ListBoxModel::getNameForRow (row); }
};
#endif

struct OwnListModel : theme::ListBoxModel, ListData
{
    int getNumRows() override { return rows; }
    void paintListBoxItem (int row, Pen& g, int w, int h, bool s) override { paintOwnRow (g, row, w, h, s); }
    void listBoxItemClicked (int row, const uikf::Event& e) override { log->push_back ("clicked " + std::to_string (row) + " at " + pointWords (e.getPosition().x, e.getPosition().y)); }
    void listBoxItemDoubleClicked (int row, const uikf::Event&) override { log->push_back ("double-clicked " + std::to_string (row)); }
    void selectedRowsChanged (int last) override { log->push_back ("chosen, last " + std::to_string (last)); }
    void deleteKeyPressed (int row) override { log->push_back ("delete " + std::to_string (row)); }
    void returnKeyPressed (int row) override { log->push_back ("return " + std::to_string (row)); }
    void listWasScrolled() override { log->push_back ("scrolled"); }
    kf::String getDragSourceDescription (const kf::ui::RowSet& r) override { log->push_back ("drag? " + rowsOf (r)); return {}; }
    kf::String getTooltipForRow (int row) override { return row == 2 ? kf::String ("The second's tip") : kf::String(); }
    kf::String getNameForRow (int row) override { return row == 1 ? kf::String ("Called one") : kf::ui::ListBoxModel::getNameForRow (row); }
};

// Kalibre's own list in a window of its own; JUCE's beside it while JUCE is here.
struct ListRig
{
    OwnGround ownParent;
    theme::ListBox own { "Sounds" };
    OwnListModel ownModel;
    std::unique_ptr<kf::ui::Window> window;
    std::vector<std::string> juceSaid, ownSaid;
    kf::draw::IntRect place { 10, 10, 220, 200 };
    double clock = 1000;
   #if KALIBRE_TESTS_ASK_JUCE
    SolidGround holder;
    ListBox juce { "Sounds" };
    JuceListModel juceModel;
   #endif

    ListRig()
    {
        ownModel.log = &ownSaid;
        own.setModel (&ownModel);
        ownParent.setBounds ({ 0, 0, 500, 400 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (kf::draw::Rect { (float) place.x, (float) place.y, (float) place.w, (float) place.h });
        window = std::make_unique<kf::ui::Window> (ownParent);
        window->setSize (500, 400);
       #if KALIBRE_TESTS_ASK_JUCE
        holder.setBounds (0, 0, 500, 400);
        holder.addToDesktop (0);
        holder.setVisible (true);
        juceModel.log = &juceSaid;
        juce.setModel (&juceModel);
        holder.addAndMakeVisible (juce);
        juce.setBounds (place.x, place.y, place.w, place.h);
       #endif
        settle();
        juceSaid.clear(); ownSaid.clear();
    }
    ~ListRig()
    {
        own.setModel (nullptr);
       #if KALIBRE_TESTS_ASK_JUCE
        juce.setModel (nullptr);
        holder.removeFromDesktop();
       #endif
    }
    void settle (int ms = 80) { kf::messages::runDispatchLoopUntil (ms); }
    // The same done to both (JUCE's first, as it always was), then where they stand.
    template <typename Own, typename Juce> void both (const std::string& what, Own&& o, [[maybe_unused]] Juce&& j)
    {
        juceSaid.push_back (what); ownSaid.push_back (what);
       #if KALIBRE_TESTS_ASK_JUCE
        j (juce);
       #endif
        o (own);
        settle();
        state();
    }
    void state()
    {
       #if KALIBRE_TESTS_ASK_JUCE
        juceSaid.push_back ("  " + ListData::rowsOf (juce.getSelectedRows()) + " last " + std::to_string (juce.getLastRowSelected()) + " row0 " + std::to_string (juce.getSelectedRow())
                            + " at " + std::to_string (juce.getViewport()->getViewPositionY()) + (juce.getVerticalScrollBar().isVisible() ? " bar" : "")
                            + " width " + std::to_string (juce.getVisibleRowWidth()) + " on screen " + std::to_string (juce.getNumRowsOnScreen()));
       #endif
        ownSaid.push_back ("  " + ListData::rowsOf (own.getSelectedRows()) + " last " + std::to_string (own.getLastRowSelected()) + " row0 " + std::to_string (own.getSelectedRow())
                           + " at " + std::to_string (own.getViewport().getViewPositionY()) + (own.getVerticalScrollBar().isVisible() ? " bar" : "")
                           + " width " + std::to_string (own.getVisibleRowWidth()) + " on screen " + std::to_string (own.getNumRowsOnScreen()));
    }
    void key (const kf::ui::Key& k)
    {
        both ("key " + k.description().toStdString(), [&] (theme::ListBox& l) { ownSaid.push_back (l.keyPressed (k) ? "  used" : "  not used"); },
              [&] ([[maybe_unused]] auto& l)
              {
                 #if KALIBRE_TESTS_ASK_JUCE
                  juceSaid.push_back (l.keyPressed (uikf::toJuce (k)) ? "  used" : "  not used");
                 #endif
              });
    }
    kf::ui::Mouse mouseAt (kf::draw::Point p, kf::draw::Point from, kf::ui::Modifiers mods, double time, bool moved, int clicks)
    {
        kf::ui::Mouse e;
        e.position = p;
        e.downPosition = from;
        e.mods = mods;
        e.time = e.downTime = time;
        e.movedSinceDown = moved;
        e.clicks = clicks;
        return e;
    }
    // Pressed on a row at a point in the list, let go there (or dragged to another, or a
    // double-click), sent to what's under it, as JUCE's is.
    void click (kf::draw::IntPoint at, kf::ui::Modifiers mods, kf::draw::IntPoint dragTo = {}, bool twice = false)
    {
        const bool dragged = dragTo.x != 0 || dragTo.y != 0;
        const auto down = mods.isPopupMenu() ? mods : kf::ui::Modifiers (mods.flags | kf::ui::Modifiers::leftButton);
        both ("click " + pointWords (at.x, at.y) + " mods " + std::to_string (mods.flags) + (dragged ? " to " + pointWords (dragTo.x, dragTo.y) : std::string()) + (twice ? " twice" : ""),
              [&] (theme::ListBox&)
              {
                  const kf::draw::Point inWindow { (float) (place.x + at.x), (float) (place.y + at.y) };
                  auto* hit = window->viewAt (inWindow);
                  if (hit == nullptr) return;
                  const auto area = window->areaOf (*hit);
                  const kf::draw::Point local { inWindow.x - area.x, inWindow.y - area.y };
                  const kf::draw::Point to = dragged ? kf::draw::Point { (float) (place.x + dragTo.x) - area.x, (float) (place.y + dragTo.y) - area.y } : local;
                  const double t = clock;
                  clock += 10;
                  hit->mouseDown (mouseAt (local, local, down, t, false, 1));
                  if (dragged) hit->mouseDrag (mouseAt (to, local, down, t, true, 1));
                  hit->mouseUp (mouseAt (to, local, mods.withoutButtons(), t, dragged, 1));
                  if (twice)
                  {
                      hit->mouseDown (mouseAt (local, local, down, t, false, 2));
                      hit->mouseUp (mouseAt (local, local, mods.withoutButtons(), t, false, 2));
                      hit->mouseDoubleClick (mouseAt (local, local, mods.withoutButtons(), t, false, 2));
                  }
              },
              [&] ([[maybe_unused]] auto& list)
              {
                 #if KALIBRE_TESTS_ASK_JUCE
                  auto* hit = list.getComponentAt (Point<int> (at.x, at.y));
                  if (hit == nullptr) return;
                  const auto local = hit->getLocalPoint (&list, Point<int> (at.x, at.y)).toFloat();
                  const auto to = dragged ? hit->getLocalPoint (&list, Point<int> (dragTo.x, dragTo.y)).toFloat() : local;
                  auto ev = [&] (Point<float> p, ModifierKeys m, bool moved, int clicks)
                  {
                      return MouseEvent (Desktop::getInstance().getMainMouseSource(), p, m, MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                         hit, hit, Time (4000000), local, Time (4000000), clicks, moved);
                  };
                  const auto jdown = uikf::toJuce (down), jup = uikf::toJuce (mods.withoutButtons());
                  hit->mouseDown (ev (local, jdown, false, 1));
                  if (dragged) hit->mouseDrag (ev (to, jdown, true, 1));
                  hit->mouseUp (ev (to, jup, dragged, 1));
                  if (twice)
                  {
                      hit->mouseDown (ev (local, jdown, false, 2));
                      hit->mouseUp (ev (local, jup, false, 2));
                      hit->mouseDoubleClick (ev (local, jup, false, 2));
                  }
                 #endif
              });
    }
    void wheel (float dy)
    {
        char what[64];
        std::snprintf (what, sizeof (what), "wheel %g", (double) dy);
        both (what,
              [&] (theme::ListBox&)
              {
                  // By its window, which passes on a wheel what's under it doesn't use.
                  kf::ui::Wheel w;
                  w.deltaY = dy;
                  window->wheel ({ (float) place.x + 40.0f, (float) place.y + 40.0f }, w, {}, clock);
                  clock += 10;
              },
              [&] ([[maybe_unused]] auto& list)
              {
                 #if KALIBRE_TESTS_ASK_JUCE
                  MouseWheelDetails w;
                  w.deltaX = 0.0f; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
                  auto* hit = list.getComponentAt (Point<int> (40, 40));
                  const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 40.0f, 40.0f }, ModifierKeys(), MouseInputSource::defaultPressure,
                                      0.0f, 0.0f, 0.0f, 0.0f, hit, hit, Time (5000000), { 40.0f, 40.0f }, Time (5000000), 0, false);
                  hit->mouseWheelMove (e, w);
                 #endif
              });
    }
    // What a screen reader finds: the list, and each row it can reach.
    std::string heardOwn()
    {
        namespace kept = testing::keptUi;
        std::string out = std::string (kept::roleName (own.role())) + " " + own.heardTitle().toStdString();
        const int rows = own.listRowCount();
        if (rows >= 0)
        {
            out += " rows " + std::to_string (rows) + " columns 1";
            for (int r = 0; r < rows; ++r)
                if (auto* rv = own.listRowView (r))
                {
                    // Written as JUCE's row handler says it: one that can be chosen alone, or
                    // one of several; reached through the list even out of sight (JUCE's
                    // accessibleOffscreen; Kalibre's list gives every row it has, WindowMac's
                    // accessibilityRows).
                    const int chosen = rv->chosenState();
                    const bool several = rv->choosesSeveral(), inList = own.listRowOf (*rv) >= 0;
                    out += " | " + std::to_string (r) + ": " + kept::roleName (rv->role()) + " " + rv->heardTitle().toStdString() + " / " + rv->heardHelp().toStdString()
                         + (rv->unheard() ? " ignored" : "") + (chosen >= 0 && ! several ? " selectable" : "") + (several ? " several" : "")
                         + (chosen > 0 ? " selected" : "") + (inList ? " offscreen" : "") + (chosen >= 0 ? " focus" : "") + (kf::ui::heard::pressable (*rv) ? " press" : "")
                         + (kf::ui::heard::togglable (*rv) ? " toggle" : "")
                         + " span " + (own.listRowOf (*rv) >= 0 ? std::to_string (own.listRowOf (*rv)) + "+1" : std::string ("none"))
                         + (own.listRowOf (*rv) == r ? " in it" : " not in it");
                }
        }
        return out;
    }
   #if KALIBRE_TESTS_ASK_JUCE
    std::string heardJuce()
    {
        namespace kept = testing::keptUi;
        auto* h = juce.getAccessibilityHandler();
        if (h == nullptr) return "nothing";
        std::string out = std::string (kept::roleName (h->getRole())) + " " + h->getTitle().toStdString();
        if (auto* t = h->getTableInterface())
        {
            out += " rows " + std::to_string (t->getNumRows()) + " columns " + std::to_string (t->getNumColumns());
            for (int r = 0; r < t->getNumRows(); ++r)
                if (auto* rh = t->getRowHandler (r))
                {
                    const auto s = rh->getCurrentState();
                    const auto& a = rh->getActions();
                    const auto span = t->getRowSpan (*rh);
                    auto* cell = rh->getCellInterface();
                    out += " | " + std::to_string (r) + ": " + kept::roleName (rh->getRole()) + " " + rh->getTitle().toStdString() + " / " + rh->getHelp().toStdString()
                         + (s.isIgnored() ? " ignored" : "") + (s.isSelectable() ? " selectable" : "") + (s.isMultiSelectable() ? " several" : "")
                         + (s.isSelected() ? " selected" : "") + (s.isAccessibleOffscreen() ? " offscreen" : "")
                         + (a.contains (AccessibilityActionType::focus) ? " focus" : "") + (a.contains (AccessibilityActionType::press) ? " press" : "")
                         + (a.contains (AccessibilityActionType::toggle) ? " toggle" : "")
                         + " span " + (span.hasValue() ? std::to_string (span->begin) + "+" + std::to_string (span->num) : std::string ("none"))
                         + (cell != nullptr && cell->getTableHandler() == h ? " in it" : " not in it");
                }
        }
        return out;
    }
   #endif
    void heard (const std::string& when)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        juceSaid.push_back ("heard " + when + ": " + heardJuce());
       #endif
        ownSaid.push_back ("heard " + when + ": " + heardOwn());
    }
    // Drawn on a solid ground; 1 if Kalibre's is off from JUCE's.
    int drawnOff (const std::string& name)
    {
        window->mouseLeft (clock);
        own.giveAwayKeyboardFocus();
        const auto all = kf::draw::Image::drawn (500, 400, 1.0f, [&] (kf::draw::Canvas& c) { window->paint (c, { 0, 0, 500, 400 }); });
        kf::draw::Image juces;
       #if KALIBRE_TESTS_ASK_JUCE
        Component::unfocusAllComponents();
        juces = testing::keptUi::kfPicture (holder.createComponentSnapshot ({ place.x, place.y, place.w, place.h }, true, 1.0f));
       #endif
        int off = testing::keptUi::offFromJuce (kf::String (name), all.clipped (place.x, place.y, place.w, place.h), juces);
        // Its bar on its own as well, where its thumb shows (JUCE's is in the same place).
        if (own.getVerticalScrollBar().isVisible())
        {
            const auto a = window->areaOf (own.getVerticalScrollBar());
            const kf::draw::IntRect r { (int) a.x, (int) a.y, (int) a.w, (int) a.h };
           #if KALIBRE_TESTS_ASK_JUCE
            juces = testing::keptUi::kfPicture (holder.createComponentSnapshot ({ r.x, r.y, r.w, r.h }, true, 1.0f));
           #endif
            off += testing::keptUi::offFromJuce (kf::String (name + "-bar"), all.clipped (r.x, r.y, r.w, r.h), juces);
        }
        return off;
    }
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own list is chosen from by clicks, keys and a screen reader, scrolled and drawn as JUCE's, its model told the same")
{
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    using JL = ListBox;
   #else
    using JL = theme::ListBox;   // not asked: JUCE's side is never run
   #endif
    using L = theme::ListBox;
    using M = kf::ui::Modifiers;
    using K = kf::ui::Key;
    int off = 0, picture = 0;
    auto name = [&] { return "ui/list-" + std::to_string (picture++); };
    {
        ListRig r;
        r.state();
        off += r.drawnOff (name());
        r.both ("select 3", [] (L& l) { l.selectRow (3); }, [] (JL& l) { l.selectRow (3); });
        r.both ("select 15", [] (L& l) { l.selectRow (15); }, [] (JL& l) { l.selectRow (15); });
        r.both ("select 0 unscrolled", [] (L& l) { l.selectRow (0, true); }, [] (JL& l) { l.selectRow (0, true); });
        off += r.drawnOff (name());
        for (auto& k : { K (K::down), K (K::down), K (K::pageDown), K (K::end), K (K::home), K (K::up), K (K::down, M (M::shift)),
                         K (K::enter), K (K::deleteForward), K (K::backspace), K ('A', M (M::command)), K ('X') })
            r.key (k);
        r.both ("several", [] (L& l) { l.setMultipleSelectionEnabled (true); }, [] (JL& l) { l.setMultipleSelectionEnabled (true); });
        for (auto& k : { K (K::down, M (M::shift)), K (K::down, M (M::shift)), K (K::pageDown, M (M::shift)), K (K::up, M (M::shift)),
                         K ('A', M (M::command)), K (K::up), K (K::home, M (M::shift)) })
            r.key (k);
        off += r.drawnOff (name());
        r.both ("top", [] (L& l) { l.selectRow (0); }, [] (JL& l) { l.selectRow (0); });
        const M none, cmd (M::command), shift (M::shift), right (M::rightButton);
        r.click ({ 40, 30 }, none);
        r.click ({ 40, 75 }, cmd);
        r.click ({ 40, 140 }, shift);
        r.click ({ 40, 140 }, right);
        r.click ({ 40, 185 }, right);
        r.click ({ 40, 75 }, none);            // on one chosen among several: chosen alone on letting go
        r.click ({ 40, 52 }, none, {}, true);  // a double-click
        r.click ({ 40, 52 }, none, { 40, 120 });   // dragged: its model asked for words
        r.click ({ 40, 120 }, none, { 40, 160 });  // one not chosen, dragged
        off += r.drawnOff (name());
        for (float dy : { -0.25f, -1.0f, -3.0f, 0.5f, 10.0f })
            r.wheel (dy);
        r.both ("toggling clicks", [] (L& l) { l.setClickingTogglesRowSelection (true); }, [] (JL& l) { l.setClickingTogglesRowSelection (true); });
        r.click ({ 40, 30 }, none);
        r.click ({ 40, 30 }, none);
        r.both ("chosen on letting go", [] (L& l) { l.setClickingTogglesRowSelection (false); l.setRowSelectedOnMouseDown (false); },
                [] (JL& l) { l.setClickingTogglesRowSelection (false); l.setRowSelectedOnMouseDown (false); });
        r.click ({ 40, 52 }, none);
        r.click ({ 40, 96 }, none, { 40, 140 });
        r.both ("several chosen", [] (L& l) { kf::ui::RowSet s; s.addRange (2, 5); s.addRange (30, 33); l.setSelectedRows (s); },
                [] ([[maybe_unused]] JL& l)
                {
                   #if KALIBRE_TESTS_ASK_JUCE
                    SparseSet<int> s; s.addRange ({ 2, 5 }); s.addRange ({ 30, 33 }); l.setSelectedRows (s);
                   #endif
                });
        r.both ("fewer rows", [&] (L& l) { r.ownModel.rows = 4; l.updateContent(); },
                [&] ([[maybe_unused]] JL& l)
                {
                   #if KALIBRE_TESTS_ASK_JUCE
                    r.juceModel.rows = 4; l.updateContent();
                   #endif
                });
        off += r.drawnOff (name());
        r.heard ("with four rows");
        r.both ("many rows, taller, outlined", [&] (L& l) { r.ownModel.rows = 300; l.updateContent(); l.setRowHeight (30); l.setOutlineThickness (2); },
                [&] ([[maybe_unused]] JL& l)
                {
                   #if KALIBRE_TESTS_ASK_JUCE
                    r.juceModel.rows = 300; l.updateContent(); l.setRowHeight (30); l.setOutlineThickness (2);
                   #endif
                });
        off += r.drawnOff (name());
        r.both ("150 in sight", [] (L& l) { l.scrollToEnsureRowIsOnscreen (150); }, [] (JL& l) { l.scrollToEnsureRowIsOnscreen (150); });
        r.both ("half way", [] (L& l) { l.setVerticalPosition (0.5); }, [] (JL& l) { l.setVerticalPosition (0.5); });
        auto where = [] (double position, int row, int insertion, int x, int y, int w, int h)
        {
            char words[64];
            std::snprintf (words, sizeof (words), "%.4f", position);
            return "where " + std::string (words) + " " + std::to_string (row) + " " + std::to_string (insertion) + " " + rectWords (x, y, w, h);
        };
       #if KALIBRE_TESTS_ASK_JUCE
        {
            const auto jp = r.juce.getRowPosition (150, true);
            r.juceSaid.push_back (where (r.juce.getVerticalPosition(), r.juce.getRowContainingPosition (30, 100), r.juce.getInsertionIndexForPosition (30, 100),
                                         jp.getX(), jp.getY(), jp.getWidth(), jp.getHeight()));
        }
       #endif
        const auto rp = r.own.getRowPosition (150, true);
        r.ownSaid.push_back (where (r.own.getVerticalPosition(), r.own.getRowContainingPosition (30, 100), r.own.getInsertionIndexForPosition (30, 100),
                                    (int) rp.x, (int) rp.y, (int) rp.w, (int) rp.h));
        off += r.drawnOff (name());
        r.heard ("half way");
        // A screen reader's actions on a row in sight: focus chooses it, toggle flips it, press is Return.
        enum class Act { focus, toggle, press };
        auto act = [&] (Act a, const std::string& what)
        {
            r.both (what,
                    [&] (L& l)
                    {
                        if (auto* row = l.listRowView (155))
                        {
                            if (a == Act::focus) row->focusAction();
                            else if (a == Act::toggle) row->toggle();
                            else row->activate();
                        }
                    },
                    [&] ([[maybe_unused]] JL& l)
                    {
                       #if KALIBRE_TESTS_ASK_JUCE
                        auto* t = l.getAccessibilityHandler()->getTableInterface();
                        if (auto* h = t->getRowHandler (155))
                            h->getActions().invoke (a == Act::focus ? AccessibilityActionType::focus : a == Act::toggle ? AccessibilityActionType::toggle : AccessibilityActionType::press);
                       #endif
                    });
        };
        act (Act::focus, "heard: focus 155");
        act (Act::toggle, "heard: toggle 155");
        act (Act::toggle, "heard: toggle 155 again");
        act (Act::press, "heard: press 155");
        r.heard ("at the end");
        CHECK_EQ (testing::keptUi::linesApart ("ui/list", r.ownSaid, r.juceSaid), 0);
    }
   #if KALIBRE_TESTS_ASK_JUCE
    LookAndFeel::setDefaultLookAndFeel (nullptr);
   #endif
    CHECK_EQ (off, 0);
}

namespace
{
// Kalibre's own text box in a window of its own and JUCE's TextEditor beside it while
// JUCE is here, given the same keys, clicks and system typing, each writing down what
// it was told.
struct TextBoxRig
{
    OwnGround ownParent;
    theme::TextBox own;
    std::unique_ptr<kf::ui::Window> window;
    std::vector<std::string> juceSaid, ownSaid;
    kf::draw::IntRect place;
   #if KALIBRE_TESTS_ASK_JUCE
    SolidGround holder;
    TextEditor juce;
   #endif

    explicit TextBoxRig (kf::draw::IntRect where) : place (where)
    {
        ownParent.setBounds ({ 0, 0, 600, 200 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (kf::draw::Rect { (float) where.x, (float) where.y, (float) where.w, (float) where.h });
        window = std::make_unique<kf::ui::Window> (ownParent);
        window->setSize (600, 200);
        own.onTextChange = [this] { ownSaid.push_back ("change " + own.getText().toStdString()); };
        own.onReturnKey = [this] { ownSaid.push_back ("return"); };
        own.onEscapeKey = [this] { ownSaid.push_back ("escape"); };
        own.onFocusLost = [this] { ownSaid.push_back ("focus lost"); };
       #if KALIBRE_TESTS_ASK_JUCE
        holder.setBounds (0, 0, 600, 200);
        holder.addToDesktop (0);
        holder.setVisible (true);
        holder.addAndMakeVisible (juce);
        juce.setBounds (where.x, where.y, where.w, where.h);
        juce.onTextChange = [this] { juceSaid.push_back ("change " + juce.getText().toStdString()); };
        juce.onReturnKey = [this] { juceSaid.push_back ("return"); };
        juce.onEscapeKey = [this] { juceSaid.push_back ("escape"); };
        juce.onFocusLost = [this] { juceSaid.push_back ("focus lost"); };
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    ~TextBoxRig() { holder.removeFromDesktop(); }
   #endif
    kf::ui::TextInput& ownInput() { return *kf::ui::heard::textOf (own); }

    // What each holds: its words, caret, what's chosen and where the caret is drawn (in
    // whole pixels, the smallest that hold it, as JUCE's TextInputTarget gives it).
    static std::string state (const std::string& text, int caret, int from, int to, bool withPlace, int x, int y, int w, int h)
    {
        return text + " | caret " + std::to_string (caret) + " | chosen " + std::to_string (from) + "-" + std::to_string (to)
             + (withPlace ? " | at " + rectWords (x, y, w, h) : std::string());
    }
   #if KALIBRE_TESTS_ASK_JUCE
    std::string juceState (bool withPlace)
    {
        const auto r = juce.getHighlightedRegion();
        const auto c = juce.getCaretRectangleForCharIndex (juce.getCaretPosition());
        return state (juce.getText().toStdString(), juce.getCaretPosition(), r.getStart(), r.getEnd(), withPlace, c.getX(), c.getY(), c.getWidth(), c.getHeight());
    }
   #endif
    std::string ownState (bool withPlace)
    {
        auto& t = ownInput();
        const auto r = t.chosenText();
        const auto c = t.caretArea (t.caretIndex());
        const int x = (int) std::floor (c.x), y = (int) std::floor (c.y);
        return state (own.getText().toStdString(), t.caretIndex(), r.start, r.end, withPlace, x, y, (int) std::ceil (c.x + c.w) - x, (int) std::ceil (c.y + c.h) - y);
    }

    void keys (std::initializer_list<kf::ui::Key> ks)
    {
        for (auto& k : ks)
        {
           #if KALIBRE_TESTS_ASK_JUCE
            juce.keyPressed (uikf::toJuce (k));
           #endif
            own.keyPressed (k);
        }
        settle();
    }
    // Typed, as the system gives a character's key: its code that character (a letter's in
    // upper case).
    void typeKeys (const std::string& s)
    {
        for (char c : s)
            keys ({ kf::ui::Key ((c >= 'a' && c <= 'z') ? c - 'a' + 'A' : (int) (unsigned char) c, {}, (char32_t) (unsigned char) c) });
    }
    // The system's typing: what's composed underlined, then put in place of it.
    void system (kf::ui::TextInput::Range replace, const char* utf8, bool composing)
    {
        const auto t = kf::String::fromUTF8 (utf8);
       #if KALIBRE_TESTS_ASK_JUCE
        {
            TextInputTarget& tt = juce;
            tt.setHighlightedRegion ({ replace.start, replace.end });
            tt.insertTextAtCaret (String::fromUTF8 (utf8));
            if (composing) tt.setTemporaryUnderlining ({ juce::Range<int>::withStartAndLength (replace.start, t.length()) });
            else tt.setTemporaryUnderlining ({});
        }
       #endif
        auto& tt = ownInput();
        tt.chooseText (replace);
        tt.type (t);
        if (composing) tt.underline ({ { replace.start, replace.start + t.length() } });
        else tt.underline ({});
        settle();
    }
    enum Step { down, drag, up, dbl, triple };
    struct At { Step step; kf::draw::Point p; int mods; };
    // Straight to each, as JUCE's is told.
    void gesture (std::vector<At> steps)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        {
            Component& comp = juce;
            Point<float> from;
            int n = 0;
            for (auto& [step, p, m] : steps)
            {
                const Point<float> at (p.x, p.y);
                if (step == down) from = at;
                const auto t = Time (1000000 + ++n * 10);
                const int clicks = step == dbl ? 2 : step == triple ? 3 : 1;
                const MouseEvent e (Desktop::getInstance().getMainMouseSource(), at, uikf::toJuce (kf::ui::Modifiers (m)), MouseInputSource::defaultPressure,
                                    0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, t, from, t, clicks, step == drag && at != from);
                if (step == down) comp.mouseDown (e);
                else if (step == drag) comp.mouseDrag (e);
                else if (step == up) comp.mouseUp (e);
                else comp.mouseDoubleClick (e);
            }
        }
       #endif
        kf::draw::Point from;
        int n = 0;
        for (auto& [step, p, m] : steps)
        {
            if (step == down) from = p;
            kf::ui::Mouse e;
            e.position = p;
            e.downPosition = from;
            e.mods = kf::ui::Modifiers (m);
            e.time = e.downTime = 1000.0 + ++n * 0.01;
            e.clicks = step == dbl ? 2 : step == triple ? 3 : 1;
            e.movedSinceDown = step == drag && (p.x != from.x || p.y != from.y);
            if (step == down) own.mouseDown (e);
            else if (step == drag) own.mouseDrag (e);
            else if (step == up) own.mouseUp (e);
            else own.mouseDoubleClick (e);
        }
        settle();
    }
    void settle() { kf::messages::runDispatchLoopUntil (40); }
    // Drawn on a solid ground; 1 if Kalibre's is off from JUCE's.
    int drawnOff (const std::string& name)
    {
        const auto ours = kf::draw::Image::drawn (600, 200, 1.0f, [&] (kf::draw::Canvas& c) { window->paint (c, { 0, 0, 600, 200 }); })
                              .clipped (place.x, place.y, place.w, place.h);
        kf::draw::Image juces;
       #if KALIBRE_TESTS_ASK_JUCE
        juces = testing::keptUi::kfPicture (holder.createComponentSnapshot ({ place.x, place.y, place.w, place.h }, true, 1.0f));
       #endif
        return testing::keptUi::offFromJuce (kf::String (name), ours, juces);
    }
};
}

TEST ("ui (0197, layer 5): Kalibre's own text box is typed into, keyed, clicked, undone and typed into by the system as JUCE's TextEditor, told, heard and drawn the same")
{
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
   #endif
    using M = kf::ui::Modifiers;
    using K = kf::ui::Key;
    const int left = M::leftButton, shiftLeft = M::leftButton | M::shift;
    using R = TextBoxRig;
    struct Kind { const char* name; kf::draw::IntRect where; int just; int limit; const char* allowed; const char* hint; };
    const Kind kinds[] {
        { "a search box", { 20, 20, 220, 24 }, kf::draw::topLeft, 0, "", "Search" },
        { "the delay box", { 20, 20, 70, 24 }, kf::draw::centredRight, 6, "-0123456789.", "" },
        { "a port box, narrow", { 20, 20, 48, 22 }, kf::draw::topLeft, 0, "", "" },
    };
    std::vector<std::string> juceStory, ownStory;
    int off = 0, kindNumber = 0;
    for (auto& k : kinds)
    {
        TextBoxRig rig (k.where);
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce.setJustification (Justification (k.just));
        if (k.limit > 0) rig.juce.setInputRestrictions (k.limit, k.allowed);
        if (*k.hint != 0) rig.juce.setTextToShowWhenEmpty (k.hint, juceColour (theme::textSecondary));
        rig.juce.setTitle ("Search");
        rig.juce.setTooltip ("Type to find.");
       #endif
        rig.own.setJustification (k.just);
        if (k.limit > 0) rig.own.setInputRestrictions (k.limit, k.allowed);
        if (*k.hint != 0) rig.own.setTextToShowWhenEmpty (k.hint, theme::textSecondary);
        rig.own.setTitle ("Search");
        rig.own.setTooltip ("Type to find.");
        auto joined = [] (const std::vector<std::string>& v)
        {
            std::string out;
            for (auto& l : v) out += (out.empty() ? "" : ", ") + l;
            return out;
        };
        auto same = [&] (const char* what, bool withPlace = true)
        {
            const auto head = std::string (k.name) + ", " + what + ": ";
           #if KALIBRE_TESTS_ASK_JUCE
            juceStory.push_back (head + rig.juceState (withPlace) + " [" + joined (rig.juceSaid) + "]");
           #endif
            ownStory.push_back (head + rig.ownState (withPlace) + " [" + joined (rig.ownSaid) + "]");
            rig.juceSaid.clear();
            rig.ownSaid.clear();
        };
        const auto name = "ui/text-box-" + std::to_string (kindNumber++) + "-";
        auto drawn = [&] (const std::string& what) { off += rig.drawnOff (name + what); };
        same ("made");
        drawn ("empty");

        // Typed, letter by letter, with what's not allowed and too many.
        rig.typeKeys ("12.5 beats, -3x and more words to scroll along");
        same ("typed");
        drawn ("typed");
        // Keys: words, ends, choosing with Shift, deleting.
        rig.keys ({ K (K::home) });
        same ("Home");
        rig.keys ({ K (K::right, M (M::alt)), K (K::right, M (M::alt)) });
        same ("a word right twice");
        rig.keys ({ K (K::right, M (M::alt | M::shift)) });
        same ("a word chosen");
        drawn ("a-word-chosen");
        rig.keys ({ K (K::backspace) });
        same ("Backspace");
        rig.keys ({ K (K::end, M (M::shift)), K (K::left, M (M::shift)) });
        same ("chosen to the end, less one");
        rig.typeKeys ("7");
        same ("typed over");
        rig.keys ({ K (K::left), K (K::left), K (K::deleteForward), K (K::backspace, M (M::alt)) });
        same ("deleted, a word back");
        rig.keys ({ K (K::home), K (K::backspace) });
        same ("Backspace at the start");
        rig.keys ({ K (K::end), K (K::deleteForward) });
        same ("Delete at the end");
        // Undo, redo.
        rig.keys ({ K ('Z', M (M::command)) });
        same ("undone");
        rig.keys ({ K ('Z', M (M::command)) });
        same ("undone again");
        rig.keys ({ K ('Z', M (M::command | M::shift)) });
        same ("redone");
        rig.keys ({ K ('A', M (M::command)) });
        same ("Select All");
        drawn ("all-chosen");
        // Return and Escape, told.
        rig.keys ({ K (K::enter), K (K::escape) });
        same ("Return, Escape");
        // The mouse: a click, Shift-click, a drag, a double- and triple-click.
        const auto w = (float) k.where.w, h = (float) k.where.h;
        rig.gesture ({ { R::down, { w * 0.4f, h * 0.5f }, left }, { R::up, { w * 0.4f, h * 0.5f }, left } });
        same ("a click");
        rig.gesture ({ { R::down, { w * 0.8f, h * 0.5f }, shiftLeft }, { R::up, { w * 0.8f, h * 0.5f }, shiftLeft } });
        same ("Shift-click");
        rig.gesture ({ { R::down, { w * 0.2f, h * 0.4f }, left }, { R::drag, { w * 0.5f, h * 0.6f }, left }, { R::drag, { w * 0.7f, h * 0.5f }, left },
                       { R::up, { w * 0.7f, h * 0.5f }, left } });
        same ("a drag");
        rig.gesture ({ { R::down, { w * 0.3f, h * 0.5f }, left }, { R::up, { w * 0.3f, h * 0.5f }, left }, { R::dbl, { w * 0.3f, h * 0.5f }, left } });
        same ("a double-click");
        rig.gesture ({ { R::triple, { w * 0.3f, h * 0.5f }, left } });
        same ("a triple-click");
        rig.gesture ({ { R::down, { w + 40.0f, h * 0.5f }, left }, { R::up, { w + 40.0f, h * 0.5f }, left } });
        same ("a click past the end");
        // The system's typing: an accent held (é in place of e), and words composed, then chosen.
        rig.keys ({ K (K::end) });
        rig.typeKeys ("e");
        const int end = rig.ownInput().characterCount();
        rig.system ({ end - 1, end }, "\xc3\xa9", false);
        same ("an accent held");
        // Letters from another font (Japanese, Chinese) are drawn at their own
        // size, where JUCE's editor squeezed them to its font's old height:
        // the same words, caret and choice, not the same place (0197 layer 5).
        rig.system ({ end, end }, "\xe3\x81\x8b", true);
        same ("composing", false);
        rig.system ({ end, end + 1 }, "\xe5\xae\xb6", false);
        same ("composed", false);
        // Set from outside, told only when asked.
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce.setText ("4", false);
       #endif
        rig.own.setText ("4", false);
        rig.settle();
        same ("set, not told");
        drawn ("set");
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce.setText ("", true);
       #endif
        rig.own.setText ("", true);
        rig.settle();
        same ("emptied, told");

        // Heard as JUCE's: an editable text box, its name and tip, its words.
       #if KALIBRE_TESTS_ASK_JUCE
        rig.juce.setText ("heard words", false);
       #endif
        rig.own.setText ("heard words", false);
        ownStory.push_back (std::string (k.name) + ": heard " + testing::keptUi::heardLine (rig.own));
        {
            auto& t = rig.ownInput();
            const auto before = std::to_string (t.characterCount()) + " \"" + t.textIn ({ 0, 5 }).toStdString() + "\" caret " + std::to_string (t.caretIndex());
            t.chooseText ({ 2, 7 });
            const auto chosen = t.chosenText();
            ownStory.push_back (std::string (k.name) + ": its words heard " + before + ", chosen " + std::to_string (chosen.start) + "-" + std::to_string (chosen.end)
                                + (t.readOnly() ? " read only" : " typed into"));
        }
       #if KALIBRE_TESTS_ASK_JUCE
        juceStory.push_back (std::string (k.name) + ": heard " + testing::keptUi::juceHeardLine (rig.juce));
        if (auto* tj = rig.juce.getAccessibilityHandler()->getTextInterface())
        {
            const auto before = std::to_string (tj->getTotalNumCharacters()) + " \"" + tj->getText ({ 0, 5 }).toStdString() + "\" caret " + std::to_string (tj->getTextInsertionOffset());
            tj->setSelection ({ 2, 7 });
            const auto chosen = tj->getSelection();
            juceStory.push_back (std::string (k.name) + ": its words heard " + before + ", chosen " + std::to_string (chosen.getStart()) + "-" + std::to_string (chosen.getEnd())
                                 + (tj->isReadOnly() ? " read only" : " typed into"));
        }
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    LookAndFeel::setDefaultLookAndFeel (nullptr);
   #endif
    CHECK_EQ (testing::keptUi::linesApart ("ui/text-box", ownStory, juceStory), 0);
    CHECK_EQ (off, 0);
}

// ---- Layer 6: a window of Kalibre's own ----

namespace
{
// The mouse a view is told, written down: what, which, where; for presses the clicks
// counted, whether it moved, and where it went down (whole pixels, JUCE's roundToInt).
std::string mouseWords (const char* what, const std::string& name, float x, float y, bool clicks, int n, bool moved, float dx, float dy)
{
    auto whole = [] (float v) { return std::to_string ((int) std::lrint (v)); };
    std::string s = std::string (what) + " " + name + " " + whole (x) + "," + whole (y);
    if (clicks) s += " x" + std::to_string (n) + (moved ? " moved" : "") + " from " + whole (dx) + "," + whole (dy);
    return s;
}

// A view of Kalibre's own that writes down the mouse it's told.
struct MouseTold : kf::ui::View
{
    MouseTold (std::string n, std::vector<std::string>& l) : name (std::move (n)), log (l) {}
    std::string name;
    std::vector<std::string>& log;
    void say (const char* what, const kf::ui::Mouse& m, bool clicks = false)
    {
        log.push_back (mouseWords (what, name, m.position.x, m.position.y, clicks, m.clicks, m.movedSinceDown, m.downPosition.x, m.downPosition.y));
    }
    void mouseEnter (const kf::ui::Mouse& m) override { say ("enter", m); }
    void mouseExit (const kf::ui::Mouse& m) override { say ("exit", m); }
    void mouseMove (const kf::ui::Mouse& m) override { say ("move", m); }
    void mouseDown (const kf::ui::Mouse& m) override { say ("down", m, true); }
    void mouseDrag (const kf::ui::Mouse& m) override { say ("drag", m, true); }
    void mouseUp (const kf::ui::Mouse& m) override { say ("up", m, true); }
    void mouseDoubleClick (const kf::ui::Mouse& m) override { say ("double", m, true); }
    void mouseWheel (const kf::ui::Mouse& m, const kf::ui::Wheel&) override { say ("wheel", m); passWheelOn(); }
};

#if KALIBRE_TESTS_ASK_JUCE
// JUCE's own component writing down the same: JUCE's answers, with no Kalibre between.
struct JuceMouseTold : Component
{
    JuceMouseTold (std::string n, std::vector<std::string>& l) : name (std::move (n)), log (l) {}
    std::string name;
    std::vector<std::string>& log;
    void say (const char* what, const MouseEvent& e, bool clicks = false)
    {
        log.push_back (mouseWords (what, name, e.position.x, e.position.y, clicks, e.getNumberOfClicks(), e.mouseWasDraggedSinceMouseDown(),
                                   e.mouseDownPosition.x, e.mouseDownPosition.y));
    }
    void mouseEnter (const MouseEvent& e) override { say ("enter", e); }
    void mouseExit (const MouseEvent& e) override { say ("exit", e); }
    void mouseMove (const MouseEvent& e) override { say ("move", e); }
    void mouseDown (const MouseEvent& e) override { say ("down", e, true); }
    void mouseDrag (const MouseEvent& e) override { say ("drag", e, true); }
    void mouseUp (const MouseEvent& e) override { say ("up", e, true); }
    void mouseDoubleClick (const MouseEvent& e) override { say ("double", e, true); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { say ("wheel", e); Component::mouseWheelMove (e, w); }
};

// A stand-in for the system's window under JUCE's carrier: JUCE's own mouse
// rules run (MouseInputSource, through the peer), but no window is shown and
// none takes the keys from the musician's apps.
struct StandInPeer : ComponentPeer
{
    StandInPeer (Component& c) : ComponentPeer (c, 0) {}
    Rectangle<int> area;
    void* getNativeHandle() const override { return nullptr; }
    void setVisible (bool) override {}
    void setTitle (const String&) override {}
    void setBounds (const Rectangle<int>& b, bool) override { area = b; handleMovedOrResized(); }
    Rectangle<int> getBounds() const override { return area; }
    Point<float> localToGlobal (Point<float> p) override { return p + area.getPosition().toFloat(); }
    Point<float> globalToLocal (Point<float> p) override { return p - area.getPosition().toFloat(); }
    using ComponentPeer::localToGlobal;
    using ComponentPeer::globalToLocal;
    void setMinimised (bool) override {}
    bool isMinimised() const override { return false; }
    bool isShowing() const override { return true; }
    void setFullScreen (bool) override {}
    bool isFullScreen() const override { return false; }
    void setIcon (const Image&) override {}
    bool contains (Point<int> p, bool) const override { return area.withZeroOrigin().contains (p); }
    OptionalBorderSize getFrameSizeIfPresent() const override { return {}; }
    BorderSize<int> getFrameSize() const override { return {}; }
    bool setAlwaysOnTop (bool) override { return true; }
    void toFront (bool) override {}
    void toBehind (ComponentPeer*) override {}
    bool isFocused() const override { return true; }
    void grabFocus() override {}
    void textInputRequired (Point<int>, TextInputTarget&) override {}
    void repaint (const Rectangle<int>&) override {}
    void performAnyPendingRepaintsNow() override {}
    void setAlpha (float) override {}
    StringArray getAvailableRenderingEngines() override { return { "Software" }; }
};

struct StandInWindow : Component
{
    ComponentPeer* createNewPeer (const DesktopWindowOptions&) override { return new StandInPeer (*this); }
};

#endif

// The same views: Kalibre's own, or JUCE's own components while JUCE is here.
template <typename Told> struct TreeOf
{
    std::vector<std::string> log;
    Told root { "root", log }, a { "a", log }, a1 { "a1", log }, b { "b", log }, p { "p", log }, p1 { "p1", log };
    TreeOf()
    {
        add (root, a);
        add (a, a1);
        add (root, b);
        add (root, p);
        add (p, p1);
        place (root, 0, 0, 400, 300);
        place (a, 10, 10, 100, 50);
        place (a1, 5, 5, 20, 20);
        place (b, 50, 30, 100, 50);
        place (p, 200, 100, 80, 80);
        place (p1, 10, 10, 20, 20);
        p.setInterceptsMouseClicks (false, true);
    }
    static void add (Told& to, Told& v)
    {
        if constexpr (std::is_base_of_v<kf::ui::View, Told>) to.add (v);
       #if KALIBRE_TESTS_ASK_JUCE
        else to.addAndMakeVisible (v);
       #endif
    }
    static void place (Told& v, int x, int y, int w, int h)
    {
        if constexpr (std::is_base_of_v<kf::ui::View, Told>) v.setBounds (kf::draw::Rect { (float) x, (float) y, (float) w, (float) h });
       #if KALIBRE_TESTS_ASK_JUCE
        else v.setBounds (x, y, w, h);
       #endif
    }
};
} // namespace

TEST ("ui (0197, layer 6): a window of Kalibre's own sends the mouse where JUCE's sends it, event for event: enter, exit, moves, presses kept, drags, clicks counted, let through, the wheel passed on")
{
    TreeOf<MouseTold> ownTree;
    kf::ui::Window own (ownTree.root);
    own.setSize (400, 300);
    std::vector<std::string> juceLog;
   #if KALIBRE_TESTS_ASK_JUCE
    TreeOf<JuceMouseTold> juceTree;
    StandInWindow window;
    window.setBounds (0, 0, 400, 300);
    window.addAndMakeVisible (juceTree.root);
    window.addToDesktop (0);
    window.setVisible (true);
    auto* peer = window.getPeer();
    CHECK (peer != nullptr);
    if (peer == nullptr) return;
    const ModifierKeys none, left (ModifierKeys::leftButtonModifier);
   #endif

    const int64_t t0 = 3000000000;
    enum Step { move, press, drag, letGo, wheel };
    const std::vector<std::tuple<Step, kf::draw::Point, int>> steps {
        { move, { 20, 20 }, 0 }, { move, { 22, 21 }, 10 }, { move, { 70, 40 }, 20 },      // into a1, then b in front of a
        { press, { 70, 40 }, 100 }, { drag, { 72, 41 }, 120 }, { drag, { 5, 5 }, 140 }, { letGo, { 5, 5 }, 160 },
        { move, { 70, 40 }, 300 }, { press, { 70, 40 }, 1000 }, { letGo, { 70, 40 }, 1050 },   // a double-click
        { press, { 72, 41 }, 1200 }, { letGo, { 72, 41 }, 1250 },
        { press, { 72, 41 }, 1400 }, { letGo, { 72, 41 }, 1450 },                         // a third
        { press, { 72, 41 }, 3000 }, { letGo, { 72, 41 }, 3500 },                         // held long
        { move, { 205, 105 }, 4000 }, { move, { 215, 115 }, 4010 }, { move, { 290, 190 }, 4020 },   // let through but for p1
        { wheel, { 20, 20 }, 5000 },
        { press, { 215, 115 }, 6000 }, { drag, { 230, 140 }, 6050 }, { drag, { 20, 20 }, 6100 }, { letGo, { 20, 20 }, 6150 },
    };
    for (auto& [step, p, ms] : steps)
    {
        const auto t = t0 + ms;
        const double s = (double) t / 1000.0;
       #if KALIBRE_TESTS_ASK_JUCE
        const Point<float> at (p.x, p.y);
        switch (step)
        {
            case move: case letGo: peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, at, none, 0, 0, t); break;
            case press: case drag: peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, at, left, 0, 0, t); break;
            case wheel:
            {
                MouseWheelDetails w;
                w.deltaX = 0; w.deltaY = 0.5f; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
                peer->handleMouseWheel (MouseInputSource::InputSourceType::mouse, at, t, w);
                break;
            }
        }
       #endif
        switch (step)
        {
            case move: own.mouseMove (p, {}, s); break;
            case press: own.mouseDown (p, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), s); break;
            case drag: own.mouseDrag (p, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), s); break;
            case letGo: own.mouseUp (p, {}, s); break;
            case wheel: own.wheel (p, kf::ui::Wheel { 0, 0.5f }, {}, s); break;
        }
    }
    kf::messages::runDispatchLoopUntil (50);
   #if KALIBRE_TESTS_ASK_JUCE
    juceLog = juceTree.log;
    window.removeFromDesktop();
   #endif
    CHECK_EQ (testing::keptUi::linesApart ("ui/window-mouse", ownTree.log, juceLog), 0);
}

// A drag within a window, JUCE's DragAndDropContainer's way and Kalibre's own,
// side by side: the same source, targets and steps, the same things told.
TEST ("ui (0197, layer 6): a drag in a window of Kalibre's own is told to the views as JUCE's DragAndDropContainer told them, event for event")
{
    std::vector<std::string> juceLog, ownLog;
   #if KALIBRE_TESTS_ASK_JUCE
    // JUCE's side: its own components.
    struct JuceTarget : Component, DragAndDropTarget
    {
        JuceTarget (std::string n, std::vector<std::string>& l, std::string w) : name (n), log (l), wants (w) {}
        std::string name; std::vector<std::string>& log; std::string wants;
        std::string at (const SourceDetails& d) { return std::to_string (d.localPosition.x) + "," + std::to_string (d.localPosition.y); }
        bool isInterestedInDragSource (const SourceDetails& d) override { return wants.empty() || d.description.toString().toStdString() == wants; }
        void itemDragEnter (const SourceDetails& d) override { log.push_back ("enter " + name + " " + at (d)); }
        void itemDragMove (const SourceDetails& d) override { log.push_back ("over " + name + " " + at (d)); }
        void itemDragExit (const SourceDetails&) override { log.push_back ("left " + name); }
        void itemDropped (const SourceDetails& d) override { log.push_back ("dropped " + d.description.toString().toStdString() + " on " + name + " " + at (d)); }
    };
    struct JuceSource : Component
    {
        JuceSource (std::vector<std::string>& l) : log (l) {}
        std::vector<std::string>& log; String what = "clip";
        std::string at (const MouseEvent& e) { return pointWords (e.getPosition().x, e.getPosition().y); }
        void mouseDown (const MouseEvent& e) override { log.push_back ("down " + at (e)); }
        void mouseDrag (const MouseEvent& e) override
        {
            log.push_back ("drag " + at (e));
            if (auto* c = DragAndDropContainer::findParentDragContainerFor (this))
                if (! c->isDragAndDropActive() && e.getDistanceFromDragStart() > 3)
                {
                    Image chip (Image::ARGB, 40, 20, true);
                    Point<int> offset (-10, -5);
                    c->startDragging (what, this, ScaledImage (chip), false, &offset);
                }
        }
        void mouseUp (const MouseEvent& e) override { log.push_back ("up " + at (e)); }
    };
    struct JuceWindow : StandInWindow, DragAndDropContainer {};
    JuceWindow window;
    JuceSource source (juceLog);
    JuceTarget lane ("lane", juceLog, {}), rack ("rack", juceLog, "plugin"), lanes ("lanes", juceLog, {});
    Component inLane;
    window.setBounds (0, 0, 400, 300);
    window.addAndMakeVisible (source);
    window.addAndMakeVisible (lanes);
    lanes.addAndMakeVisible (lane);
    lane.addAndMakeVisible (inLane);
    window.addAndMakeVisible (rack);
    source.setBounds (0, 0, 100, 100);
    lanes.setBounds (100, 0, 200, 200);
    lane.setBounds (0, 50, 200, 50);
    inLane.setBounds (20, 10, 30, 30);
    rack.setBounds (300, 0, 100, 300);
    window.addToDesktop (0);
    window.setVisible (true);
    auto* peer = window.getPeer();
    CHECK (peer != nullptr);
    if (peer == nullptr) return;
    const ModifierKeys none, left (ModifierKeys::leftButtonModifier);
   #endif

    // Kalibre's side: views.
    struct OwnTarget : kf::ui::View, kf::ui::DropTarget
    {
        OwnTarget (std::string n, std::vector<std::string>& l, std::string w) : name (n), log (l), wants (w) {}
        std::string name; std::vector<std::string>& log; std::string wants;
        std::string at (const kf::ui::DragItem& d) { return std::to_string ((int) std::lrint (d.at.x)) + "," + std::to_string ((int) std::lrint (d.at.y)); }
        bool interestedInDrag (const kf::ui::DragItem& d) override { return wants.empty() || d.description.toStdString() == wants; }
        void dragEnter (const kf::ui::DragItem& d) override { log.push_back ("enter " + name + " " + at (d)); }
        void dragMove (const kf::ui::DragItem& d) override { log.push_back ("over " + name + " " + at (d)); }
        void dragExit (const kf::ui::DragItem&) override { log.push_back ("left " + name); }
        void dropped (const kf::ui::DragItem& d) override { log.push_back ("dropped " + d.description.toStdString() + " on " + name + " " + at (d)); }
    };
    struct OwnSource : kf::ui::View
    {
        OwnSource (std::vector<std::string>& l) : log (l) {}
        std::vector<std::string>& log; kf::ui::Window* window = nullptr; std::string what = "clip";
        std::string at (const kf::ui::Mouse& m) { return pointWords ((int) std::lrint (m.position.x), (int) std::lrint (m.position.y)); }
        void mouseDown (const kf::ui::Mouse& m) override { log.push_back ("down " + at (m)); }
        void mouseDrag (const kf::ui::Mouse& m) override
        {
            log.push_back ("drag " + at (m));
            const float dx = m.position.x - m.downPosition.x, dy = m.position.y - m.downPosition.y;
            if (! window->isDragging() && std::sqrt (dx * dx + dy * dy) > 3)
                window->startDrag (kf::String (what), *this, std::make_shared<kf::draw::List>(), { 0, 0, 40, 20 }, { -10, -5 });
        }
        void mouseUp (const kf::ui::Mouse& m) override { log.push_back ("up " + at (m)); }
    };
    kf::ui::View root, ownInLane;
    OwnSource ownSource (ownLog);
    OwnTarget ownLane ("lane", ownLog, {}), ownRack ("rack", ownLog, "plugin"), ownLanes ("lanes", ownLog, {});
    root.add (ownSource);
    root.add (ownLanes);
    ownLanes.add (ownLane);
    ownLane.add (ownInLane);
    root.add (ownRack);
    ownSource.setBounds ({ 0, 0, 100, 100 });
    ownLanes.setBounds ({ 100, 0, 200, 200 });
    ownLane.setBounds ({ 0, 50, 200, 50 });
    ownInLane.setBounds ({ 20, 10, 30, 30 });
    ownRack.setBounds ({ 300, 0, 100, 300 });
    kf::ui::Window own (root);
    own.setSize (400, 300);
    ownSource.window = &own;

    int64_t t = 4000000000;
    auto run = [&] (const std::vector<std::pair<char, kf::draw::Point>>& steps)
    {
        for (auto& [step, p] : steps)
        {
            t += 40;
            const double s = (double) t / 1000.0;
           #if KALIBRE_TESTS_ASK_JUCE
            peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, Point<float> (p.x, p.y), step == 'u' || step == 'm' ? none : left, 0, 0, t);
           #endif
            switch (step)
            {
                case 'm': own.mouseMove (p, {}, s); break;
                case 'd': own.mouseDown (p, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), s); break;
                case 'g': own.mouseDrag (p, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), s); break;
                default: own.mouseUp (p, {}, s); break;
            }
        }
        kf::messages::runDispatchLoopUntil (300);   // JUCE's drag is gone 200 ms after (its timer)
       #if KALIBRE_TESTS_ASK_JUCE
        // Up to 5 s more for it: on CI's busy Mac (Build 883) its timer came later, and
        // the next drag didn't start in JUCE's window while the last was still there.
        for (int i = 0; i < 250 && window.isDragAndDropActive(); ++i)
            kf::messages::runDispatchLoopUntil (20);
       #endif
    };
    auto drags = [&] (const char* what)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        source.what = what;
       #endif
        ownSource.what = what;
    };
    // A clip: over the lanes, into a lane (and the view in it), over the rack (not for clips), back, dropped in the lane.
    run ({ { 'm', { 20, 20 } }, { 'd', { 20, 20 } }, { 'g', { 22, 20 } }, { 'g', { 30, 22 } }, { 'g', { 150, 20 } },
           { 'g', { 150, 70 } }, { 'g', { 130, 70 } }, { 'g', { 350, 70 } }, { 'g', { 360, 80 } }, { 'g', { 160, 75 } }, { 'u', { 160, 75 } } });
    // A plug-in: dropped on the rack.
    drags ("plugin");
    run ({ { 'm', { 20, 20 } }, { 'd', { 20, 20 } }, { 'g', { 30, 20 } }, { 'g', { 350, 20 } }, { 'g', { 351, 21 } }, { 'u', { 351, 21 } } });
    // Let go over nothing.
    drags ("clip");
    run ({ { 'm', { 20, 20 } }, { 'd', { 20, 20 } }, { 'g', { 30, 20 } }, { 'g', { 150, 70 } }, { 'g', { 50, 250 } }, { 'u', { 50, 250 } } });
    kf::messages::runDispatchLoopUntil (400);
   #if KALIBRE_TESTS_ASK_JUCE
    window.removeFromDesktop();
   #endif
    CHECK_EQ (testing::keptUi::linesApart ("ui/window-drag", ownLog, juceLog), 0);
}

// The UAT of 23 November (0133): Rename the Section opened, "Verse" was typed,
// and its letters went to the window's shortcuts. In Kalibre's own window too,
// the field is ready and its words chosen; typing replaces them.
TEST ("ui (0197, layer 6): a question's window of Kalibre's own has its field ready, its words chosen, so typing replaces them and no key reaches the shortcuts (0133)")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        StandInWindow host;   // no window shown, none takes the keys from the musician's apps
        host.setBounds (0, 0, 1000, 700);
        host.addToDesktop (0);
        host.setVisible (true);
        ui::setHost (&host);
        kf::ui::Question q ("Rename the Section", {});
        q.addText ("name", "Section 1").addButton ("Rename", 1, kf::ui::Question::Key::returnKey).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        int result = -1;
        String typed;
        uikf::ask (q, [&] (int r, const kf::ui::Question& a) { result = r; typed = toJuce (a.text ("name")); });
        kf::messages::runDispatchLoopUntil (50);
        auto* asked = uikf::askedIn (host);
        CHECK (asked != nullptr);
        if (asked != nullptr)
        {
            auto* field = asked->firstTextBox();
            CHECK (field != nullptr && field->hasKeyboardFocus());
            CHECK_EQ (toJuce (field->getHighlightedText()), String ("Section 1"));
            // Typed as the system types: through the window's peer, to what has the keys.
            auto* peer = host.getPeer();
            for (auto ch : String ("Verse"))
                peer->handleKeyPress (KeyPress ((int) ch, {}, ch));
            peer->handleKeyPress (KeyPress (KeyPress::returnKey));
            for (int i = 0; i < 100 && result < 0; ++i) kf::messages::runDispatchLoopUntil (20);
            CHECK_EQ (result, 1);
            CHECK_EQ (typed, String ("Verse"));
        }
        for (int i = 0; i < 100 && uikf::askedIn (host) != nullptr; ++i) kf::messages::runDispatchLoopUntil (20);
        CHECK (uikf::askedIn (host) == nullptr);
        ui::setHost (nullptr);
        host.removeFromDesktop();
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

// A question's window of Kalibre's own beside JUCE's AlertWindow built for the
// same question: the window's size, and every part's place.
TEST ("ui (0197, layer 6): a question's window of Kalibre's own is laid out as JUCE's AlertWindow was, part for part")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        const auto screen = Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        auto panel = std::make_shared<kf::ui::View>();
        panel->setBounds ({ 0, 0, 380, 90 });
        std::vector<kf::ui::Question> questions;
        {
            kf::ui::Question q ("Track Delay", "Milliseconds. Negative plays the track early.");
            q.addText ("ms", "12", "Delay").addChoice ("Scale", { "Major", "Minor", "Dorian" }, "Scale", 1).addTick ("Record the Tail", true, 420)
             .addButton ("OK", 1, kf::ui::Question::Key::returnKey).addButton ("Other", 2).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
            questions.push_back (q);
        }
        {
            kf::ui::Question q ("Save the changes to this project?", {});
            q.addButton ("Save", 1, kf::ui::Question::Key::returnKey).addButton ("Don't Save", 2).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
            questions.push_back (q);
        }
        {
            kf::ui::Question q ("Rename the Section", {});
            q.addText ("name", "Chorus").addButton ("OK", 1, kf::ui::Question::Key::returnKey).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
            questions.push_back (q);
        }
        {
            kf::ui::Question q ("Export the Mix", "Every track as it plays now, mixed into one file, from the start of the song to its end, or to the end of the loop if one is set.");
            q.addView (panel).addWords ("The file is written beside the project, with the song's name, unless another place is chosen; a mix already there is kept, and this one numbered after it.")
             .addLines ({ "One", "Two", "Three", "Four", "Five" }, 3, 360).addTicks ("Tracks", { "Piano", "Strings", "Drums" }, 2, 300)
             .addButton ("Export", 1, kf::ui::Question::Key::returnKey).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
            questions.push_back (q);
        }
        for (auto& q : questions)
        {
            auto theirs = uikf::toJuce (q);
            kf::ui::QuestionView mine (q, (float) screen.getWidth(), (float) screen.getHeight());
            StringArray a, b;
            a.add ("window " + String (theirs->getWidth()) + "x" + String (theirs->getHeight()));
            b.add ("window " + String (mine.getWidth()) + "x" + String (mine.getHeight()));
            for (auto& f : q.fields())
                if (f.kind == kf::ui::Question::Field::Kind::text)
                {
                    a.add ("text " + toJuce (f.name) + " " + theirs->getTextEditor (toJuce (f.name))->getBounds().toString());
                    b.add ("text " + toJuce (f.name) + " " + uikf::toJuce (mine.textBox (f.name)->bounds()).toString());
                }
                else if (f.kind == kf::ui::Question::Field::Kind::choice)
                {
                    a.add ("choice " + toJuce (f.name) + " " + theirs->getComboBoxComponent (toJuce (f.name))->getBounds().toString());
                    b.add ("choice " + toJuce (f.name) + " " + uikf::toJuce (mine.choice (f.name)->bounds()).toString());
                }
            // The rest, in order: JUCE's custom parts and words; Kalibre's the same kinds.
            for (auto* c : theirs->getChildren())
            {
                const bool textBox = dynamic_cast<TextEditor*> (c) != nullptr && theirs->getTextEditor (c->getName()) == c;
                if (! textBox && dynamic_cast<TextButton*> (c) == nullptr && dynamic_cast<ComboBox*> (c) == nullptr && dynamic_cast<Label*> (c) == nullptr)
                    a.add ("part " + c->getBounds().toString());
            }
            for (auto* c : mine.children())
                if (dynamic_cast<kf::ui::TextBox*> (c) == nullptr && dynamic_cast<kf::ui::ComboBox*> (c) == nullptr
                    && (dynamic_cast<kf::ui::Button*> (c) == nullptr || dynamic_cast<kf::ui::TickBox*> (c) != nullptr))
                    b.add ("part " + uikf::toJuce (c->bounds()).toString());
            for (int i = 0; i < theirs->getNumButtons(); ++i) a.add ("button " + theirs->getButton (i)->getButtonText() + " " + theirs->getButton (i)->getBounds().toString());
            for (int i = 0; i < mine.buttonCount(); ++i) b.add ("button " + toJuce (mine.button (i)->getButtonText()) + " " + uikf::toJuce (mine.button (i)->bounds()).toString());
            std::printf ("    %s\n      JUCE's:    %s\n      Kalibre's: %s\n", toJuce (q.title).toRawUTF8(), a.joinIntoString (" | ").toRawUTF8(), b.joinIntoString (" | ").toRawUTF8());
            CHECK_EQ (b.joinIntoString ("\n"), a.joinIntoString ("\n"));
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

// The same question asked both ways, a key pressed in each: the answer each gives.
TEST ("ui (0197, layer 6): a question's window of Kalibre's own answers Return, Escape and its buttons' keys as JUCE's AlertWindow did, and is drawn as it was")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        using Q = kf::ui::Question;
        const auto screen = Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        auto settle = [] { kf::messages::runDispatchLoopUntil (60); };
        struct Case { Q q; KeyPress key; const char* what; };
        std::vector<Case> cases;
        auto okCancel = [] { Q q ("Rename the Section", {}); q.addText ("name", "Chorus").addButton ("OK", 1, Q::Key::returnKey).addButton ("Cancel", 0, Q::Key::escapeKey); return q; };
        auto unkeyed = [] { Q q ("Save the changes to this project?", {}); q.addButton ("Save", 1).addButton ("Don't Save", 2).addButton ("Cancel", 3); return q; };
        auto one = [] { Q q ("The Export Queue Is Done", "Every file is written."); q.addButton ("OK", 1); return q; };
        auto greyed = [] { Q q ("Track Delay", {}); q.addButton ("OK", 1, Q::Key::returnKey).addButton ("Cancel", 0, Q::Key::escapeKey); q.setEnabled (0, false); return q; };
        cases.push_back ({ okCancel(), KeyPress (KeyPress::returnKey), "Return, OK keyed" });
        cases.push_back ({ okCancel(), KeyPress (KeyPress::escapeKey), "Escape, Cancel keyed" });
        cases.push_back ({ okCancel(), KeyPress ('a'), "a letter" });
        cases.push_back ({ okCancel(), KeyPress (KeyPress::returnKey, ModifierKeys::shiftModifier, 0), "Shift-Return" });
        cases.push_back ({ unkeyed(), KeyPress (KeyPress::escapeKey), "Escape, none keyed" });
        cases.push_back ({ unkeyed(), KeyPress (KeyPress::returnKey), "Return, none keyed, three buttons" });
        cases.push_back ({ one(), KeyPress (KeyPress::returnKey), "Return, one button" });
        cases.push_back ({ one(), KeyPress (KeyPress::escapeKey), "Escape, one button" });
        cases.push_back ({ greyed(), KeyPress (KeyPress::returnKey), "Return, its button greyed" });
        for (auto& c : cases)
        {
            Component holder;
            holder.setSize (screen.getWidth(), screen.getHeight());
            auto theirs = uikf::toJuce (c.q);
            holder.addAndMakeVisible (*theirs);
            int juceAnswer = -1, ownAnswer = -1;
            theirs->enterModalState (false, ModalCallbackFunction::create ([&juceAnswer] (int r) { juceAnswer = r; }), false);
            const bool juceTook = static_cast<Component&> (*theirs).keyPressed (c.key);   // AlertWindow hides it; Component shows it
            settle();
            if (theirs->isCurrentlyModal()) theirs->exitModalState (-1);
            settle();

            kf::ui::QuestionView mine (c.q, (float) screen.getWidth(), (float) screen.getHeight());
            mine.onAnswer = [&ownAnswer] (int r) { ownAnswer = r; };
            const bool ownTook = mine.keyPressed (uikf::toKf (c.key));
            settle();
            std::printf ("    %s: JUCE's %s, answered %d; Kalibre's %s, answered %d\n", c.what, juceTook ? "took it" : "passed it on", juceAnswer,
                         ownTook ? "took it" : "passed it on", ownAnswer);
            CHECK_EQ (ownTook, juceTook);
            CHECK_EQ (ownAnswer, juceAnswer);
        }

        // Drawn: each window alone, on the same ground.
        Q plain ("Track Delay", "Milliseconds. Negative plays the track early.");
        plain.addText ("ms", "12", "Delay").addChoice ("Scale", { "Major", "Minor", "Dorian" }, "Scale", 1).addTick ("Record the Tail", true, 420)
             .addButton ("OK", 1, Q::Key::returnKey).addButton ("Other", 2).addButton ("Cancel", 0, Q::Key::escapeKey);
        Q full ("Export the Queue", "Every file in the queue, written one after another.");
        full.addWords ("The files are written beside the project, with the song's name, unless another place is chosen; one already there is kept, and this one numbered after it.")
            .addLines ({ "The Mix", "Every Track", "MIDI", "MusicXML", "A DAWproject" }, 3, 360).addTicks ("Tracks", { "Piano", "Strings", "Drums", "Bass" }, 2, 300)
            .addButton ("Export", 1, Q::Key::returnKey).addButton ("Cancel", 0, Q::Key::escapeKey);
        int n = 0;
        for (auto* q : { &plain, &full })
        {
            auto theirs = uikf::toJuce (*q);
            kf::ui::QuestionView mine (*q, (float) screen.getWidth(), (float) screen.getHeight());
            uikf::JuceView carrier (mine);
            carrier.setBounds (uikf::toJuce (mine.bounds()));
            CHECK_EQ (carrier.getBounds().withZeroOrigin(), theirs->getBounds().withZeroOrigin());
            const auto pj = theirs->createComponentSnapshot (theirs->getLocalBounds(), true, 1.0f);
            const auto po = carrier.createComponentSnapshot (carrier.getLocalBounds(), true, 1.0f);
            int apart = 0, far = 0;
            for (int y = 0; y < pj.getHeight(); ++y)
                for (int x = 0; x < pj.getWidth(); ++x)
                {
                    const auto a = pj.getPixelAt (x, y).getARGB(), b = po.getPixelAt (x, y).getARGB();
                    int most = 0;
                    for (int sh = 0; sh < 32; sh += 8) most = jmax (most, std::abs ((int) ((a >> sh) & 0xff) - (int) ((b >> sh) & 0xff)));
                    if (most > 8) ++apart;
                    if (most > 96) ++far;
                }
            std::printf ("    %s drawn: %d of %d pixels apart (more than 8 of 255), %d far apart (more than 96)\n", toJuce (q->title).toRawUTF8(),
                         apart, pj.getWidth() * pj.getHeight(), far);
            if (const auto* out = std::getenv ("KALIBRE_TEST_PICTURES"))
            {
                PNGImageFormat png;
                for (auto [name, image] : { std::pair { "juce", pj }, std::pair { "own", po } })
                {
                    juce::File f = juce::File (out).getChildFile ("question-" + String (n) + "-" + name + ".png");
                    f.deleteFile();
                    FileOutputStream stream (f);
                    png.writeImageToStream (image, stream);
                }
            }
            ++n;
            CHECK (far < pj.getWidth() * pj.getHeight() / 50);   // the words may sit a pixel apart; nothing else
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

#if KF_MAC
#include "DrawMac.h"
#define KALIBRE_SYSTEM_DRAWING 1
static std::vector<uint32_t> systemPicture (int w, int h, float s, const std::function<void (kf::draw::Canvas&)>& p) { return kf::draw::macPicture (w, h, s, p); }
#elif KF_WINDOWS
#include "DrawWin.h"
#define KALIBRE_SYSTEM_DRAWING 1
static std::vector<uint32_t> systemPicture (int w, int h, float s, const std::function<void (kf::draw::Canvas&)>& p) { return kf::draw::windowsPicture (w, h, s, p); }
#elif KF_HAS_OWN_WINDOW_LINUX
#include "DrawLinux.h"
#define KALIBRE_SYSTEM_DRAWING 1
static std::vector<uint32_t> systemPicture (int w, int h, float s, const std::function<void (kf::draw::Canvas&)>& p) { return kf::draw::linuxPicture (w, h, s, p); }
#endif

#if KALIBRE_SYSTEM_DRAWING
// Kalibre's controls in a window of its own, drawn by the system's own drawing
// (the Mac's Core Graphics, Windows' Direct2D, Linux's Cairo) and by JUCE's,
// side by side.
TEST ("draw (0197, layer 6): the system's own drawing draws Kalibre's controls, in a window of Kalibre's own, as JUCE's drawing did")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        struct Ground : kf::ui::View
        {
            void paint (kf::draw::Canvas& c) override { c.setColour (kf::draw::Colour (theme::ground.getARGB())); c.fillAll(); }
        } root;
        theme::HouseButton play ("Play"), loop ("Loop");
        theme::Slider fader (theme::Slider::LinearVertical, theme::Slider::TextBoxBelow), knob (theme::Slider::RotaryVerticalDrag, theme::Slider::NoTextBox);
        theme::Label name ({}, "Delay (ms):");
        theme::TextBox search;
        theme::ComboBox list;
        loop.setClickingTogglesState (true);
        loop.setToggleState (true, dontSendNotification);
        fader.setRange (-60, 6, 0.1);
        fader.setValue (-12);
        knob.setRange (0, 1, 0);
        knob.setValue (0.3);
        search.setTextToShowWhenEmpty ("Search", ownColour (Colours::grey));
        list.addItem ("Timecode 25", 1);
        list.setSelectedId (1, kf::ui::ComboBox::Notify::none);
        for (kf::ui::View* v : std::initializer_list<kf::ui::View*> { &play, &loop, &fader, &knob, &name, &search, &list })
        {
            v->setVisible (true);
            root.add (*v);
        }
        play.setBounds (kf::draw::Rect { 10, 10, 80, 28 });
        loop.setBounds (kf::draw::Rect { 100, 10, 80, 28 });
        fader.setBounds (kf::draw::Rect { 200, 10, 50, 180 });
        knob.setBounds (kf::draw::Rect { 260, 10, 60, 60 });
        name.setBounds (kf::draw::Rect { 10, 50, 120, 24 });
        search.setBounds (kf::draw::Rect { 10, 90, 170, 24 });
        list.setBounds (kf::draw::Rect { 10, 130, 170, 24 });
        kf::ui::Window window (root);
        window.setSize (340, 200);

        const float scale = 2.0f;
        Image juce (Image::ARGB, 680, 400, true);
        {
            Graphics g (juce);
            g.addTransform (AffineTransform::scale (scale));
            kal::JuceCanvas canvas (g);
            window.paint (canvas, { 0, 0, 340, 200 });
        }
        const auto mac = systemPicture (340, 200, scale, [&] (kf::draw::Canvas& c) { window.paint (c, { 0, 0, 340, 200 }); });
        const Image::BitmapData d (juce, Image::BitmapData::readOnly);
        int apart = 0, far = 0;
        Image diff (Image::ARGB, 680, 400, true);
        for (int y = 0; y < 400; ++y)
            for (int x = 0; x < 680; ++x)
            {
                const auto a = d.getPixelColour (x, y).getPixelARGB().getNativeARGB();
                const auto b = mac[(size_t) y * 680 + (size_t) x];
                int most = 0;
                for (int s = 0; s < 32; s += 8) most = jmax (most, std::abs ((int) ((a >> s) & 0xff) - (int) ((b >> s) & 0xff)));
                if (most > 8) ++apart;
                if (most > 96) { ++far; diff.setPixelAt (x, y, Colours::red); }
            }
        std::printf ("    %d of %d pixels apart (more than 8 of 255), %d far apart (more than 96)\n", apart, 680 * 400, far);
        if (const auto* out = std::getenv ("KALIBRE_TEST_PICTURES"))
        {
            Image macImage (Image::ARGB, 680, 400, true);
            {
                const Image::BitmapData m (macImage, Image::BitmapData::writeOnly);
                for (int y = 0; y < 400; ++y)
                    for (int x = 0; x < 680; ++x)
                    {
                        const auto p = mac[(size_t) y * 680 + (size_t) x];
                        PixelARGB px; px.setARGB ((uint8) (p >> 24), (uint8) (p >> 16), (uint8) (p >> 8), (uint8) p);
                        px.unpremultiply();
                        m.setPixelColour (x, y, Colour (px.getRed(), px.getGreen(), px.getBlue(), px.getAlpha()));
                    }
            }
            for (auto& [n, im] : std::initializer_list<std::pair<const char*, Image*>> { { "juce", &juce }, { "own", &macImage }, { "far", &diff } })
            {
                File f (String (out) + "/controls-" + n + ".png");
                f.deleteFile();
                FileOutputStream s (f);
                PNGImageFormat().writeImageToStream (*im, s);
            }
        }
        // Edges smoothed differently are fine (the musician's word); the shapes, colours and words are where JUCE's were.
        CHECK (far < 680 * 400 / 100);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}
#endif

#include "Heard.h"
#include <juce_gui_basics/native/accessibility/juce_AccessibilityTextHelpers.h>

namespace
{
// Words as JUCE's screen reader side reads a text box's.
struct WordsForJuce : juce::AccessibilityTextInterface
{
    juce::String t;
    bool isDisplayingProtectedText() const override { return false; }
    bool isReadOnly() const override { return true; }
    int getTotalNumCharacters() const override { return t.length(); }
    juce::Range<int> getSelection() const override { return {}; }
    void setSelection (juce::Range<int>) override {}
    int getTextInsertionOffset() const override { return 0; }
    juce::String getText (juce::Range<int> r) const override { return t.substring (r.getStart(), r.getEnd()); }
    void setText (const juce::String&) override {}
    juce::RectangleList<int> getTextBounds (juce::Range<int>) const override { return {}; }
    int getOffsetAtPoint (juce::Point<int>) const override { return 0; }
};
} // namespace

TEST ("ui (0197, layer 6): a screen reader moves through a text box's words as JUCE's did: by letter, word, line and the whole, from every place, each way")
{
    using ATH = juce::AccessibilityTextHelpers;
    namespace h = kf::ui::heard;
    int compared = 0, apart = 0;
    for (const char* words : { "", "Cello", "  two  words ", "a\nb\n\nlast line", "x y\tz\n", "\n\nstart", "\xc3\xa9t\xc3\xa9 \xc3\xbc\nzwei drei" })
    {
        WordsForJuce j;
        j.t = juce::String::fromUTF8 (words);
        const auto own = h::charactersOf (kf::String (words));
        CHECK_EQ ((int) own.size(), j.t.length());
        for (int p = -1; p <= j.t.length() + 1; ++p)
            for (int b = 0; b < 4; ++b)
                for (int forwards = 0; forwards < 2; ++forwards)
                    for (int include = 0; include < 2; ++include)
                        for (int spaces = 0; spaces < 2; ++spaces)
                        {
                            const int juceAt = ATH::findTextBoundary (j, p, (ATH::BoundaryType) b,
                                                                      forwards ? ATH::Direction::forwards : ATH::Direction::backwards,
                                                                      include ? ATH::IncludeThisBoundary::yes : ATH::IncludeThisBoundary::no,
                                                                      spaces ? ATH::IncludeWhitespaceAfterWords::yes : ATH::IncludeWhitespaceAfterWords::no);
                            const int ownAt = h::textBoundary (own, p, (h::Boundary) b, forwards, include, spaces);
                            ++compared;
                            if (juceAt != ownAt)
                            {
                                if (++apart <= 10) std::printf ("    \"%s\" from %d, boundary %d, %s%s%s: JUCE %d, Kalibre %d\n", words, p, b, forwards ? "forwards" : "back",
                                                                include ? ", this one" : "", spaces ? ", spaces after" : "", juceAt, ownAt);
                            }
                        }
    }
    std::printf ("    %d places compared, %d apart\n", compared, apart);
    CHECK_EQ (apart, 0);
}

#include "ArticulationManagerView.h"
#include "PluginManagerView.h"
#include "SettingsWindows.h"
#include "JuceWindows.h"
#include <cstdlib>

namespace
{
// JUCE's DocumentWindow, as KALIBRE_JUCE_WINDOWS=on gave until 0199's layer 7 (Tests/App/JuceWindows.h).
void juceWindowsOn (bool on) { testing::JuceWindows::set (on); }
} // namespace

TEST ("ui (0197, layer 7): the settings windows are Kalibre's own: each drawn as in JUCE's window to the pixel, its title, closed with Command-W or Esc")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    Keys keys;
    keys.add ("play", "Play or Stop", kf::ui::Key (kf::ui::Key::space), [] {});
    keys.add ("undo", "Undo", kf::ui::Key ('z', kf::ui::Modifiers::command), [] {});

    using Make = std::function<std::unique_ptr<SettingsWindow>()>;
    const std::vector<std::pair<String, Make>> windows {
        { "Studio", [&] { return std::make_unique<StudioWindow> (c); } },
        { "Keys", [&] { return std::make_unique<KeysWindow> (keys); } },
        { "Plug-in Manager", [&] { return std::make_unique<PluginManagerWindow> (c); } },
        { "Articulation Manager", [&] { return std::make_unique<ArticulationManagerWindow> (c); } },
    };
    auto picture = [] (SettingsWindow& w)
    {
        // Just past the pointer, so it isn't resting over a box (shaded as hovered), as it
        // was by chance on CI's Windows (both windows draw that alike).
        const auto at = juce::Desktop::getMousePosition() + juce::Point<int> (40, 40);
        w.setTopLeftPosition ({ at.x, at.y });
        w.setVisible (true);
        kf::messages::runDispatchLoopUntil (50);
        // Kalibre's window drawn by JUCE's canvas, to hold it to JUCE's window to the pixel;
        // its own snapshot (the system's canvas, as on screen) is held to this below.
        if (w.ownWindow() == nullptr) return juceImageOf (w.snapshot (1.0f));
        Image image (Image::ARGB, w.content().getWidth(), w.content().getHeight(), true);
        Graphics g (image);
        JuceCanvas canvas (g);
        w.paintTo (canvas);
        return image;
    };
    for (auto& [title, make] : windows)
    {
        std::printf ("    %s\n", title.toRawUTF8());
        juceWindowsOn (false);
        auto own = make();
        CHECK_EQ (own->getName(), title);
       #if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
        CHECK (own->ownWindow() != nullptr);
       #endif
        juceWindowsOn (true);
        auto theirs = make();
        juceWindowsOn (false);
        CHECK (theirs->ownWindow() == nullptr);   // JUCE's
        CHECK_EQ (own->getWidth(), theirs->getWidth());
        CHECK_EQ (own->getHeight(), theirs->getHeight());

        // The same picture: no pixel more than 8 of 255 apart, as the other drawing
        // tests measure. The letters' smoothing may differ by a shade or two (on
        // Linux, up to 7 on CI's first run there): the musician's rule, 13 December,
        // and their OK to measure it so, 14 December.
        const auto a = picture (*own), b = picture (*theirs);
        CHECK_EQ (a.getWidth(), b.getWidth());
        CHECK_EQ (a.getHeight(), b.getHeight());
        int apart = 0, shade = 0;
        for (int y = 0; y < jmin (a.getHeight(), b.getHeight()); ++y)
            for (int x = 0; x < jmin (a.getWidth(), b.getWidth()); ++x)
            {
                const auto p = a.getPixelAt (x, y), q = b.getPixelAt (x, y);
                if (p == q) continue;
                const int d = jmax (std::abs ((int) p.getRed() - (int) q.getRed()), std::abs ((int) p.getGreen() - (int) q.getGreen()),
                                    std::abs ((int) p.getBlue() - (int) q.getBlue()), std::abs ((int) p.getAlpha() - (int) q.getAlpha()));
                if (d > 8) ++apart; else ++shade;
            }
        std::printf ("      %d x %d, %d pixels apart (more than 8 of 255), %d a shade apart\n", a.getWidth(), a.getHeight(), apart, shade);
        // Apart: both kept, to see (KALIBRE_OWN_PICTURES, kept by CI).
        if (apart > 0)
            if (const auto folder = SystemStats::getEnvironmentVariable ("KALIBRE_OWN_PICTURES", {}); folder.isNotEmpty())
                for (auto& [which, image] : { std::pair<String, Image> { "own", a }, { "juce", b } })
                {
                    const auto file = File (folder).getChildFile ("settings-" + title.removeCharacters (" -") + "-" + which + ".png");
                    file.deleteFile();
                    FileOutputStream out (file);
                    PNGImageFormat().writeImageToStream (image, out);
                }
        CHECK_EQ (apart, 0);
        theirs->setVisible (false);

        // Its own snapshot, drawn by the system's canvas as the window on screen is (0199 layer
        // 7, piece 6, step 8): the same picture as JUCE's canvas drew of it but for the
        // letters' edges, which Core Text, DirectWrite and Pango smooth their own ways (the
        // musician's rule: the look needn't match JUCE's there). Studio's, on the Mac: 2.6%.
        {
            const auto mine = own->snapshot (1.0f);
            CHECK_EQ (mine.getWidth(), a.getWidth());
            CHECK_EQ (mine.getHeight(), a.getHeight());
            int letters = 0;
            for (int y = 0; y < jmin (mine.getHeight(), a.getHeight()); ++y)
                for (int x = 0; x < jmin (mine.getWidth(), a.getWidth()); ++x)
                {
                    const auto p = juce::Colour (mine.pixel (x, y)), q = a.getPixelAt (x, y);
                    const int d = jmax (std::abs ((int) p.getRed() - (int) q.getRed()), std::abs ((int) p.getGreen() - (int) q.getGreen()),
                                        std::abs ((int) p.getBlue() - (int) q.getBlue()), std::abs ((int) p.getAlpha() - (int) q.getAlpha()));
                    letters += d > 8 ? 1 : 0;
                }
            const double share = 100.0 * letters / jmax (1, mine.getWidth() * mine.getHeight());
            std::printf ("      its own snapshot: %.1f%% of pixels more than 8 of 255 from JUCE's canvas's (the letters' edges)\n", share);
            CHECK (share < 5.0);
        }

        // Command-W closes it, and Esc, as JUCE's did.
        if (auto* w = own->ownWindow())
        {
            CHECK (own->isVisible());
            CHECK (w->key (kf::ui::Key ('W', kf::ui::Modifiers (kf::ui::Modifiers::command))));
            CHECK (! own->isVisible());
            own->setVisible (true);
            CHECK (own->isVisible());
            CHECK (w->key (kf::ui::Key (kf::ui::Key::escape)));
            CHECK (! own->isVisible());
            // Other keys aren't its.
            own->setVisible (true);
            CHECK (! w->key (kf::ui::Key ('Q')));
            CHECK (own->isVisible());
        }
        // Placed where it's asked, its content that size.
        own->centreWithSize (500, 400);
        CHECK_EQ (own->getScreenBounds().getWidth(), 500);
        CHECK_EQ (own->getScreenBounds().getHeight(), 400);
        own->setVisible (false);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("ui (0197, layer 2): what's dragged in JUCE's window, and files from the system, reach a view of Kalibre's own carried there, where they're let go")
{
    struct Catcher : public kf::ui::View, public kf::ui::DropTarget, public kf::ui::FileDropTarget
    {
        bool interestedInDrag (const kf::ui::DragItem& d) override { return d.description.toStdString().rfind ("clip:", 0) == 0; }
        void dropped (const kf::ui::DragItem& d) override { got = d; ++drops; }
        bool interestedInFiles (const std::vector<kf::String>& f) override { return ! f.empty() && f[0].toStdString().find (".wav") != std::string::npos; }
        void filesDropped (const std::vector<kf::String>& f, kf::draw::Point at) override { files = f; filesAt = at; }
        kf::ui::DragItem got;
        int drops = 0;
        std::vector<kf::String> files;
        kf::draw::Point filesAt;
    };
    struct Plain : public kf::ui::View {};
    uikf::Carried<Catcher> catcher;
    catcher.setSize (300, 200);
    uikf::Carried<Plain> source;
    source.setSize (50, 50);

    // JUCE's container finds what takes a drag among the components under the pointer.
    auto* target = dynamic_cast<DragAndDropTarget*> (static_cast<Component*> (&catcher));
    CHECK (target != nullptr);
    if (target != nullptr)
    {
        const DragAndDropTarget::SourceDetails clip (var ("clip:42"), &source, Point<int> (120, 80));
        CHECK (target->isInterestedInDragSource (clip));
        CHECK (! target->isInterestedInDragSource (DragAndDropTarget::SourceDetails (var ("plugin:3"), &source, Point<int> (1, 1))));
        target->itemDropped (clip);
        CHECK_EQ (catcher->drops, 1);
        CHECK_EQ (catcher->got.description.toStdString(), std::string ("clip:42"));
        CHECK (catcher->got.source == &source.get());
        CHECK_EQ (catcher->got.at.x, 120.0f);
        CHECK_EQ (catcher->got.at.y, 80.0f);
    }
    auto* files = dynamic_cast<FileDragAndDropTarget*> (static_cast<Component*> (&catcher));
    CHECK (files != nullptr);
    if (files != nullptr)
    {
        CHECK (files->isInterestedInFileDrag ({ "/music/kick.wav" }));
        CHECK (! files->isInterestedInFileDrag ({ "/music/notes.txt" }));
        files->filesDropped ({ "/music/kick.wav" }, 30, 40);
        CHECK_EQ (catcher->files.size(), (size_t) 1);
        CHECK_EQ (catcher->filesAt.x, 30.0f);
        CHECK_EQ (catcher->filesAt.y, 40.0f);
    }
    // A view that takes nothing isn't interested, so JUCE looks on to what holds it.
    auto* plain = dynamic_cast<DragAndDropTarget*> (static_cast<Component*> (&source));
    CHECK (plain == nullptr || ! plain->isInterestedInDragSource (DragAndDropTarget::SourceDetails (var ("clip:42"), &catcher, Point<int>())));
}

TEST ("ui (0197, layer 7): JUCE's part in a window of Kalibre's own (a plug-in's window, until stage 6): shown where its view is, following it, hidden with it, gone with it")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        struct Painted : public juce::Component { void paint (Graphics& g) override { g.fillAll (Colours::red); } };
        Painted part;
        struct Box : public kf::ui::View
        {
            explicit Box (juce::Component& c) : held (c) { add (held); }
            ~Box() override { remove (held); }
            void resized() override { held.setBounds (kf::draw::Rect { 10, 20, 100, 50 }); }
            uikf::Foreign held;
        };
        juceWindowsOn (false);
        {
            SettingsWindow w ("Held", std::make_unique<Box> (part), 400, 300);
            auto& box = static_cast<Box&> (w.content());
            if (w.ownWindow() == nullptr) { CHECK (false); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
            w.setVisible (true);
            kf::messages::runDispatchLoopUntil (100);
            CHECK (part.isOnDesktop());
            CHECK (part.isVisible());
            CHECK_EQ (part.getWidth(), 100);
            CHECK_EQ (part.getHeight(), 50);
            const auto origin = uikf::toJuce (w.getScreenBounds()).getPosition();
            auto near = [] (juce::Point<int> a, juce::Point<int> b) { return std::abs (a.x - b.x) <= 1 && std::abs (a.y - b.y) <= 1; };
            CHECK (near (part.getScreenPosition(), origin + juce::Point<int> (10, 20)));
            // Its view moves: it follows.
            box.held.setBounds (kf::draw::Rect { 60, 40, 100, 50 });
            CHECK (near (part.getScreenPosition(), origin + juce::Point<int> (60, 40)));
            // Hidden with its view, or a parent of it; shown again.
            box.held.setVisible (false);
            CHECK (! part.isVisible());
            box.held.setVisible (true);
            CHECK (part.isVisible());
            box.setVisible (false);
            CHECK (! part.isVisible());
            box.setVisible (true);
            CHECK (part.isVisible());
            w.setVisible (false);
        }
        // The window gone: so is the part, from the screen.
        CHECK (! part.isOnDesktop());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

#include "ToolPicker.h"

TEST ("ui (0197, layer 7): in a window of Kalibre's own a view knows its place on the screen (a menu shows beside it there), and a click on it while the toolbox is open closes the toolbox, as on JUCE's")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        struct Box : public kf::ui::View
        {
            Box() { add (button); }
            ~Box() override { remove (button); }
            void resized() override { button.setBounds (kf::draw::Rect { 30, 40, 80, 24 }); }
            kf::ui::View button;
        };
        juceWindowsOn (false);
        SettingsWindow w ("Placed", std::make_unique<Box>(), 400, 300);
        auto& box = static_cast<Box&> (w.content());
        w.setVisible (true);
        kf::messages::runDispatchLoopUntil (100);
        const auto area = uikf::screenArea (box.button);
        CHECK (area.has_value());
        if (area)
        {
            const auto origin = w.getScreenBounds().getPosition();
            CHECK (std::abs (area->getX() - (origin.x + 30)) <= 1);
            CHECK (std::abs (area->getY() - (origin.y + 40)) <= 1);
            CHECK_EQ (area->getWidth(), 80);
            CHECK_EQ (area->getHeight(), 24);
        }
        auto* own = w.ownWindow();
        if (own == nullptr) { CHECK (false); w.setVisible (false); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
        CHECK (kf::ui::Window::holding (box.button) == own);
        // The toolbox open (a pop-up of Kalibre's own since layer 7): a press in Kalibre's own window closes it, and isn't the window's.
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        ToolBox::show (c, tools::Area::Arrange, w.getScreenBounds().getCentre());
        CHECK (ToolBox::open() != nullptr);
        own->mouseDown ({ 50, 50 }, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), 1.0);
        own->mouseUp ({ 50, 50 }, {}, 1.1);
        for (int ms = 0; ToolBox::open() != nullptr && ms < 2000; ms += 10) kf::messages::runDispatchLoopUntil (10);
        CHECK (Component::getCurrentlyModalComponent() == nullptr);
        CHECK (ToolBox::open() == nullptr);
        w.setVisible (false);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

