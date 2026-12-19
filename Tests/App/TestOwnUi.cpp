// Stage 5b (decision 0197): the window's own views, menus, controls, text and
// windows, held to JUCE's. Layer 1: what a screen reader finds, counted.

#include "Check.h"
#include "OwnTypesJuce.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Demo.h"
#include "MainComponent.h"
#include "Theme.h"
#include "JuceLook.h"
#include "Window.h"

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
        if (std::getenv ("KALIBRE_UI_LIST") != nullptr)
            std::printf ("      %s \"%s\" in %s\n", role.toRawUTF8(), h.getTitle().toRawUTF8(),
                         typeid (*h.getComponent().getParentComponent()).name());
        if (h.getTitle().trim().isNotEmpty()) ++v.named;
        else
        {
            ++v.unnamedByRole[role];
            auto& parent = *h.getComponent().getParentComponent();
            v.unnamed.add (role + " in " + parent.getComponentID() + " " + String (typeid (parent).name()));
        }
    }
    if (depth < 40)
        for (auto* child : h.getChildren())
            if (child != nullptr) walk (*child, v, depth + 1);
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
        MainComponent w (c);
        w.setSize (1600, 1000);
        // The same window every time, whatever an earlier test left in the settings:
        // the browser on its Plug-ins tab, the lower zone on Devices.
        w->showBrowser (Browser::Tab::Plugins);
        c.zoneTab = ZoneTab::Devices;
        c.hiddenInTopBar.clear();   // everything on the top bar
        w->resized();
        c.viewChanged();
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
        // JUCE's, counted on 13 December (layer 1), the demo song: 100 elements, 74
        // controls (52 buttons, 11 radio buttons, 8 text boxes, a list, 2 scroll
        // bars), 72 named: only the arrangement's two scroll bars weren't. Kalibre's
        // own is held to as many controls and no more unnamed.
        CHECK (v.controls >= 74);
        CHECK (v.controls - v.named <= 2);
        w.removeFromDesktop();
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
            MessageManager::getInstance()->runDispatchLoopUntil (25);
        CHECK (uikf::menuOpen());
        uikf::dismissMenus();
        for (int i = 0; i < 40 && answered < 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (25);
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
        for (int i = 0; i < 80 && ! answered; ++i) MessageManager::getInstance()->runDispatchLoopUntil (25);
        MessageManager::getInstance()->runDispatchLoopUntil (50);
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
        MainComponent w (c);
        w.setSize (1440, 900);
        kf::ui::Question q ("Track Delay", {});
        q.addText ("ms", "12").addChoice ("Scale", { "Major", "Minor" }).addTick ("Tail", false)
         .addButton ("OK", 1, kf::ui::Question::Key::returnKey).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        int result = -1;
        kf::ui::Question answered;
        uikf::ask (q, [&] (int r, const kf::ui::Question& a) { result = r; answered = a; });
        auto* asked = uikf::askedIn (w);
        CHECK (asked != nullptr);
        if (asked != nullptr)
        {
            asked->textBox ("ms")->setText ("-40");
            asked->choice ("Scale")->setSelectedItemIndex (1);
            asked->tick ("Tail")->setToggleState (true, false);
            asked->answer (1);
        }
        for (int i = 0; i < 100 && result < 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
        CHECK_EQ (result, 1);
        CHECK_EQ (String (answered.text ("ms")), String ("-40"));
        CHECK_EQ (answered.chosen ("Scale"), 1);
        CHECK (answered.ticked ("Tail"));

        // A panel's own button closes it (the closer), and the question asked first is untouched.
        result = -1;
        uikf::ask (q, [&] (int r, const kf::ui::Question&) { result = r; });
        q.closer() (7);
        for (int i = 0; i < 100 && result < 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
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
    for (int i = 0; i < 20 && (opened == 0 || ! looping); ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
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

// Three of JUCE's and three of Kalibre's own, side by side on the desktop, each
// writing down what it was told, so the same hands give the same story.
struct ButtonRig
{
    Component holder;
    OwnedArray<JuceHouseButton> juce;
    std::vector<std::unique_ptr<theme::HouseButton>> own;
    StringArray juceSaid, ownSaid;

    ButtonRig (bool toggles, int group = 0)
    {
        holder.setBounds (0, 0, 400, 120);
        holder.addToDesktop (0);
        holder.setVisible (true);
        for (int i = 0; i < 3; ++i)
        {
            const String name = "B" + String (i);
            auto* j = juce.add (new JuceHouseButton (name, "Button " + name + ". Does a thing.", toggles));
            j->onClick = [this, j, name] { juceSaid.add ("click " + name + (j->getToggleState() ? " on" : " off")); };
            j->onRightClick = [this, name] { juceSaid.add ("right " + name); };
            if (group != 0) j->setRadioGroupId (group);
            holder.addAndMakeVisible (j);
            j->setBounds (10 + i * 120, 10, 100, 28);

            own.push_back (std::make_unique<theme::HouseButton> (name, "Button " + name + ". Does a thing.", toggles));
            auto* o = own.back().get();
            o->onClick = [this, o, name] { ownSaid.add ("click " + name + (o->getToggleState() ? " on" : " off")); };
            o->onRightClick = [this, name] { ownSaid.add ("right " + name); };
            if (group != 0) o->setRadioGroupId (group);
            o->setBounds (10 + i * 120, 60, 100, 28);
        }
        // Kalibre's own radio group is among its siblings: one view holds the three.
        ownParent.setBounds (0, 0, 400, 120);
        for (auto& o : own) { o->setVisible (true); ownParent.add (*o); }
        holder.addAndMakeVisible (ownCarrier);
    }
    ~ButtonRig() { holder.removeFromDesktop(); }

    kf::ui::View ownParent;
    uikf::JuceView ownCarrier { ownParent };

    // By touch: JUCE asks where a mouse's pointer really is on the screen, not where the event says.
    // A gesture, sent to each button as its window sends it: down, drags, up, at
    // points from its top left. JUCE's own asks whether the screen's real pointer
    // is over it when it's dragged, so only gestures that stay on it are sent to
    // JUCE's (juceToo); Kalibre's is held to JUCE's rule as its code writes it.
    enum Step { down, drag, up };
    void gesture (int i, std::vector<std::tuple<Step, Point<int>, ModifierKeys>> steps, bool juceToo = true)
    {
        auto send = [&] (Component& comp)
        {
            Point<int> from;
            for (auto& [step, p, m] : steps)
            {
                if (step == down) from = p;
                const MouseEvent e (Desktop::getInstance().getMainMouseSource(), p.toFloat(), m, MouseInputSource::defaultPressure,
                                    0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time::getCurrentTime(), from.toFloat(), Time::getCurrentTime(), 1,
                                    step == drag);
                if (step == down) { comp.mouseEnter (e); comp.mouseDown (e); }
                else if (step == drag) comp.mouseDrag (e);
                else comp.mouseUp (e);
            }
            settle();
        };
        if (juceToo) send (*juce[i]);
        send (*uikf::componentOf (*own[(size_t) i]));
    }
    void settle() { MessageManager::getInstance()->runDispatchLoopUntil (150); }
    String compare() { return juceSaid.joinIntoString (", ") + " | " + ownSaid.joinIntoString (", "); }
    void forget() { juceSaid.clear(); ownSaid.clear(); }
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own button takes clicks, drags off, keys, toggles and radio groups as JUCE's did")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    const ModifierKeys left (ModifierKeys::leftButtonModifier), none;
    const ModifierKeys right (ModifierKeys::rightButtonModifier | ModifierKeys::popupMenuClickModifier);
    {
        ButtonRig rig (false);
        auto same = [&] (const char* what)
        {
            rig.settle();
            CHECK_EQ (rig.ownSaid.joinIntoString (", "), rig.juceSaid.joinIntoString (", "));
            if (rig.ownSaid != rig.juceSaid) std::printf ("    %s: %s\n", what, rig.compare().toRawUTF8());
            rig.forget();
        };
        // A click: down and up inside.
        using R = ButtonRig;
        rig.gesture (0, { { R::down, { 50, 14 }, left }, { R::up, { 50, 14 }, left } });
        CHECK_EQ (rig.juceSaid.joinIntoString (", "), String ("click B0 off"));
        same ("click");
        // Dragged off and let go outside: nothing (JUCE's rule: a click only if
        // it went down on the button and comes up over it).
        rig.gesture (0, { { R::down, { 50, 14 }, left }, { R::drag, { 150, 60 }, left }, { R::up, { 150, 60 }, left } }, false);
        rig.settle();
        CHECK (rig.ownSaid.isEmpty());
        rig.forget();
        // Dragged off and back: a click.
        rig.gesture (1, { { R::down, { 50, 14 }, left }, { R::drag, { 150, 14 }, left }, { R::drag, { 60, 10 }, left }, { R::up, { 60, 10 }, left } }, false);
        rig.settle();
        CHECK_EQ (rig.ownSaid.joinIntoString (", "), String ("click B1 off"));
        rig.forget();
        // A right-click with onRightClick: that, not a click.
        rig.gesture (2, { { R::down, { 50, 14 }, right }, { R::up, { 50, 14 }, right } });
        CHECK_EQ (rig.juceSaid.joinIntoString (", "), String ("right B2"));
        same ("right-click");
        // Greyed: nothing.
        rig.juce[0]->setEnabled (false);
        rig.own[0]->setEnabled (false);
        rig.gesture (0, { { R::down, { 50, 14 }, left }, { R::up, { 50, 14 }, left } });
        rig.juce[0]->triggerClick();
        rig.own[0]->triggerClick();
        CHECK (rig.juceSaid.isEmpty());
        same ("greyed");
        rig.juce[0]->setEnabled (true);
        rig.own[0]->setEnabled (true);
        // triggerClick: after, not now.
        rig.juce[1]->triggerClick();
        rig.own[1]->triggerClick();
        CHECK (rig.juceSaid.isEmpty() && rig.ownSaid.isEmpty());
        same ("triggerClick");
        // Keys: Space and Return are the window's unless Tab brought the focus.
        auto keys = [&] (int i, bool byTab, KeyPress k)
        {
            auto& j = *rig.juce[i];
            auto& carrier = *uikf::componentOf (*rig.own[i]);
            for (Component* c : { (Component*) &j, &carrier })
            {
                c->grabKeyboardFocus();
                if (byTab) c->focusGained (Component::focusChangedByTabKey);
                rig.holder.getPeer()->handleKeyPress (k);
                rig.settle();
            }
        };
        keys (1, false, KeyPress (KeyPress::spaceKey));
        keys (1, false, KeyPress (KeyPress::returnKey));
        CHECK (rig.juceSaid.isEmpty());
        same ("keys, clicked into");
        keys (1, true, KeyPress (KeyPress::spaceKey));
        keys (1, true, KeyPress (KeyPress::returnKey));
        CHECK_EQ (rig.juceSaid.size(), 2);
        same ("keys, by Tab");
        keys (1, true, KeyPress (KeyPress::returnKey, ModifierKeys::shiftModifier, 0));
        same ("Shift-Return, by Tab");
        // Escape lets the keys go.
        keys (2, true, KeyPress (KeyPress::escapeKey));
        CHECK_EQ (rig.juce[2]->hasKeyboardFocus (false), rig.own[2]->hasKeyboardFocus());
        // Set by the code: as though clicked only when asked.
        rig.juce[0]->setToggleState (true, dontSendNotification);
        rig.own[0]->setToggleState (true, dontSendNotification);
        rig.juce[0]->setToggleState (false, sendNotification);
        rig.own[0]->setToggleState (false, sendNotification);
        same ("set by the code");
    }
    {
        ButtonRig rig (true);
        auto same = [&] (const char* what)
        {
            rig.settle();
            CHECK_EQ (rig.ownSaid.joinIntoString (", "), rig.juceSaid.joinIntoString (", "));
            if (rig.ownSaid != rig.juceSaid) std::printf ("    %s: %s\n", what, rig.compare().toRawUTF8());
            rig.forget();
        };
        for (int k = 0; k < 2; ++k)
            rig.gesture (0, { { ButtonRig::down, { 50, 14 }, left }, { ButtonRig::up, { 50, 14 }, left } });
        CHECK_EQ (rig.juceSaid.joinIntoString (", "), String ("click B0 on, click B0 off"));
        same ("toggles");
    }
    {
        ButtonRig rig (true, 7);
        auto same = [&] (const char* what)
        {
            rig.settle();
            CHECK_EQ (rig.ownSaid.joinIntoString (", "), rig.juceSaid.joinIntoString (", "));
            if (rig.ownSaid != rig.juceSaid) std::printf ("    %s: %s\n", what, rig.compare().toRawUTF8());
            rig.forget();
        };
        for (int i : { 0, 2, 2, 1 })
            rig.gesture (i, { { ButtonRig::down, { 50, 14 }, left }, { ButtonRig::up, { 50, 14 }, left } });
        same ("a radio group");
        rig.juce[0]->setToggleState (true, dontSendNotification);
        rig.own[0]->setToggleState (true, dontSendNotification);
        for (int i = 0; i < 3; ++i) CHECK_EQ (rig.own[(size_t) i]->getToggleState(), rig.juce[i]->getToggleState());
        same ("a radio group, set by the code");
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("ui (0197, layer 4): a screen reader hears Kalibre's own button as JUCE's, and it's drawn as JUCE's was")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    for (bool toggles : { false, true })
    {
        ButtonRig rig (toggles);
        for (int i = 0; i < 3; ++i)
        {
            auto& j = *rig.juce[i];
            auto& o = *rig.own[(size_t) i];
            if (i == 1) { j.setToggleState (true, dontSendNotification); o.setToggleState (true, dontSendNotification); }
            if (i == 2) { j.setEnabled (false); o.setEnabled (false); }
            auto* hj = j.getAccessibilityHandler();
            auto* ho = uikf::componentOf (o)->getAccessibilityHandler();
            CHECK (hj != nullptr && ho != nullptr);
            if (hj == nullptr || ho == nullptr) continue;
            CHECK (hj->getRole() == ho->getRole());
            CHECK_EQ (ho->getValueInterface() != nullptr, hj->getValueInterface() != nullptr);
            if (ho->getValueInterface() && hj->getValueInterface())
                CHECK_EQ (ho->getValueInterface()->getCurrentValueAsString(), hj->getValueInterface()->getCurrentValueAsString());
            CHECK_EQ (ho->getTitle(), hj->getTitle());
            CHECK_EQ (ho->getDescription(), hj->getDescription());
            CHECK_EQ (ho->getHelp(), hj->getHelp());
            const auto sj = hj->getCurrentState(), so = ho->getCurrentState();
            CHECK_EQ (so.isCheckable(), sj.isCheckable());
            CHECK_EQ (so.isChecked(), sj.isChecked());
            CHECK_EQ (so.isFocusable(), sj.isFocusable());
            CHECK_EQ (ho->getActions().contains (AccessibilityActionType::press), hj->getActions().contains (AccessibilityActionType::press));
            CHECK_EQ (ho->getActions().contains (AccessibilityActionType::toggle), hj->getActions().contains (AccessibilityActionType::toggle));
            // Drawn: the same pixels (off, on, greyed).
            const auto pj = j.createComponentSnapshot (j.getLocalBounds(), true, 1.0f);
            const auto po = uikf::componentOf (o)->createComponentSnapshot ({ 0, 0, 100, 28 }, true, 1.0f);
            int differ = 0;
            for (int y = 0; y < pj.getHeight(); ++y)
                for (int x = 0; x < pj.getWidth(); ++x)
                    if (pj.getPixelAt (x, y) != po.getPixelAt (x, y)) ++differ;
            CHECK_EQ (differ, 0);
        }
        // Armed for audio and MIDI: its own colours, left and right.
        rig.own[0]->setOnColour (theme::armAudio, theme::armMidi);
        rig.own[0]->setToggleState (true, dontSendNotification);
        rig.juce[0]->getProperties().set ("onColour", (int64) theme::armAudio.getARGB());
        rig.juce[0]->getProperties().set ("onColour2", (int64) theme::armMidi.getARGB());
        rig.juce[0]->setToggleState (true, dontSendNotification);
        const auto pj = rig.juce[0]->createComponentSnapshot ({ 0, 0, 100, 28 }, true, 1.0f);
        const auto po = uikf::componentOf (*rig.own[0])->createComponentSnapshot ({ 0, 0, 100, 28 }, true, 1.0f);
        int differ = 0;
        for (int y = 0; y < 28; ++y)
            for (int x = 0; x < 100; ++x)
                if (pj.getPixelAt (x, y) != po.getPixelAt (x, y)) ++differ;
        CHECK_EQ (differ, 0);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("ui (0197, layer 4): Kalibre's own tick box clicks, takes Return, is heard by a screen reader and is drawn as JUCE's ToggleButton was")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        Component holder;
        holder.setBounds (0, 0, 300, 100);
        holder.addToDesktop (0);
        holder.setVisible (true);
        ToggleButton juce ("Send Clock");
        juce.setTooltip ("Send clock to the ports ticked.");
        holder.addAndMakeVisible (juce);
        juce.setBounds (10, 10, 200, 24);
        theme::TickBox own ("Send Clock");
        own.setTooltip ("Send clock to the ports ticked.");
        kf::ui::View ownParent;
        ownParent.setBounds (0, 0, 300, 100);
        own.setBounds (10, 50, 200, 24);
        own.setVisible (true);
        ownParent.add (own);
        uikf::JuceView carrier (ownParent);
        holder.addAndMakeVisible (carrier);
        StringArray juceSaid, ownSaid;
        juce.onClick = [&] { juceSaid.add (juce.getToggleState() ? "on" : "off"); };
        own.onClick = [&] { ownSaid.add (own.getToggleState() ? "on" : "off"); };
        auto& ownComp = *uikf::componentOf (own);
        auto click = [] (Component& comp, Point<int> at)
        {
            const ModifierKeys left (ModifierKeys::leftButtonModifier);
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), at.toFloat(), left, MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time::getCurrentTime(), at.toFloat(), Time::getCurrentTime(), 1, false);
            comp.mouseEnter (e);
            comp.mouseDown (e);
            comp.mouseUp (e);
            comp.mouseExit (e);
        };
        auto settle = [] { MessageManager::getInstance()->runDispatchLoopUntil (150); };
        // Clicked twice: on, then off; Return: on; greyed, nothing.
        for (auto* comp : { (Component*) &juce, &ownComp }) { click (*comp, { 8, 12 }); click (*comp, { 100, 12 }); }
        static_cast<Component&> (juce).keyPressed (KeyPress (KeyPress::returnKey));
        ownComp.keyPressed (KeyPress (KeyPress::returnKey));
        settle();
        juce.setEnabled (false);
        own.setEnabled (false);
        for (auto* comp : { (Component*) &juce, &ownComp }) click (*comp, { 8, 12 });
        settle();
        CHECK_EQ (juceSaid.joinIntoString (", "), String ("on, off, on"));
        CHECK_EQ (ownSaid.joinIntoString (", "), juceSaid.joinIntoString (", "));
        // Set by the code: told only when asked.
        juce.setEnabled (true);
        own.setEnabled (true);
        juce.setToggleState (false, dontSendNotification);
        own.setToggleState (false, dontSendNotification);
        juce.setToggleState (true, sendNotificationSync);
        own.setToggleState (true, sendNotificationSync);
        CHECK_EQ (ownSaid.joinIntoString (", "), juceSaid.joinIntoString (", "));

        // A screen reader: the same role, name, help, tick, actions.
        for (bool on : { false, true })
        {
            juce.setToggleState (on, dontSendNotification);
            own.setToggleState (on, dontSendNotification);
            auto* hj = juce.getAccessibilityHandler();
            auto* ho = ownComp.getAccessibilityHandler();
            CHECK (hj != nullptr && ho != nullptr);
            if (hj == nullptr || ho == nullptr) break;
            CHECK (hj->getRole() == ho->getRole());
            CHECK_EQ (ho->getTitle(), hj->getTitle());
            CHECK_EQ (ho->getHelp(), hj->getHelp());
            CHECK_EQ (ho->getCurrentState().isCheckable(), hj->getCurrentState().isCheckable());
            CHECK_EQ (ho->getCurrentState().isChecked(), hj->getCurrentState().isChecked());
            CHECK_EQ (ho->getActions().contains (AccessibilityActionType::toggle), hj->getActions().contains (AccessibilityActionType::toggle));
            CHECK_EQ (ho->getActions().contains (AccessibilityActionType::press), hj->getActions().contains (AccessibilityActionType::press));
        }

        // Drawn: the same pixels, off, on, greyed.
        for (int k = 0; k < 4; ++k)
        {
            const bool on = k == 1 || k == 3, greyed = k >= 2;
            juce.setToggleState (on, dontSendNotification);
            own.setToggleState (on, dontSendNotification);
            juce.setEnabled (! greyed);
            own.setEnabled (! greyed);
            const auto pj = juce.createComponentSnapshot (juce.getLocalBounds(), true, 1.0f);
            const auto po = ownComp.createComponentSnapshot ({ 0, 0, 200, 24 }, true, 1.0f);
            int differ = 0;
            for (int y = 0; y < pj.getHeight(); ++y)
                for (int x = 0; x < pj.getWidth(); ++x)
                    if (pj.getPixelAt (x, y) != po.getPixelAt (x, y)) ++differ;
            CHECK_EQ (differ, 0);
        }
        holder.removeFromDesktop();
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("ui (0197, layer 4): a wheel over a view that doesn't use it scrolls what holds it, as over a JUCE Component")
{
    Viewport port;
    port.setBounds (0, 0, 200, 100);
    Component juceInside;
    juceInside.setBounds (0, 0, 200, 1000);
    kf::ui::View ownInside;
    ownInside.setBounds ({ 0, 0, 200, 1000 });
    uikf::JuceView ownCarrier (ownInside);
    MouseWheelDetails wheel;
    wheel.deltaX = 0.0f;
    wheel.deltaY = -0.5f;
    wheel.isReversed = false;
    wheel.isSmooth = false;
    wheel.isInertial = false;
    int moved[2] {};
    for (int k = 0; k < 2; ++k)
    {
        Component& inside = k == 0 ? juceInside : (Component&) ownCarrier;
        port.setViewedComponent (&inside, false);
        port.setViewPosition (0, 0);
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 50.0f, 50.0f }, ModifierKeys(), MouseInputSource::defaultPressure,
                            0.0f, 0.0f, 0.0f, 0.0f, &inside, &inside, Time::getCurrentTime(), { 50.0f, 50.0f }, Time::getCurrentTime(), 0, false);
        inside.mouseWheelMove (e, wheel);
        moved[k] = port.getViewPositionY();
        port.setViewedComponent (nullptr, false);
    }
    CHECK (moved[0] > 0);
    CHECK_EQ (moved[1], moved[0]);
}

namespace
{
// A JUCE Slider and Kalibre's own, set up alike, side by side, each writing down what it was told.
// A solid ground for comparing pictures: what isn't painted shows it.
struct SolidGround : Component
{
    SolidGround() { setOpaque (true); }
    void paint (Graphics& g) override { g.fillAll (juceColour (theme::ground)); }
};

struct SliderRig
{
    SolidGround holder;   // painted solid (below), so every pixel counts
    Slider juce;
    kf::ui::View ownParent;
    theme::Slider own;
    std::unique_ptr<uikf::JuceView> ownCarrier;
    StringArray juceSaid, ownSaid;
    Rectangle<int> place;

    SliderRig (Slider::SliderStyle js, Slider::TextEntryBoxPosition jb, theme::Slider::Style os, theme::Slider::Box ob, Rectangle<int> where)
        : juce (js, jb), own (os, ob), place (where)
    {
        holder.setBounds (0, 0, 600, 400);
        holder.addToDesktop (0);
        holder.setVisible (true);
        holder.addAndMakeVisible (juce);
        juce.setBounds (where);
        ownParent.setBounds ({ 0, 0, 600, 400 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (uikf::toKfInt (where));
        ownCarrier = std::make_unique<uikf::JuceView> (ownParent);
        holder.addAndMakeVisible (*ownCarrier);
        ownCarrier->toBack();
        juce.onValueChange = [this] { juceSaid.add ("value " + juce.getTextFromValue (juce.getValue())); };
        juce.onDragStart = [this] { juceSaid.add ("start"); };
        juce.onDragEnd = [this] { juceSaid.add ("end " + juce.getTextFromValue (juce.getValue())); };
        own.onValueChange = [this] { ownSaid.add ("value " + String::fromUTF8 (own.getTextFromValue (own.getValue()).toRawUTF8())); };
        own.onDragStart = [this] { ownSaid.add ("start"); };
        own.onDragEnd = [this] { ownSaid.add ("end " + String::fromUTF8 (own.getTextFromValue (own.getValue()).toRawUTF8())); };
    }
    ~SliderRig() { holder.removeFromDesktop(); }
    Component& ownComp() { return *uikf::componentOf (own); }

    void both (std::function<void (Slider&)> j, std::function<void (theme::Slider&)> o) { j (juce); o (own); }
    enum Step { down, drag, up, dbl };
    void gesture (std::vector<std::tuple<Step, Point<float>, ModifierKeys>> steps)
    {
        for (int k = 0; k < 2; ++k)
        {
            Component& comp = k == 0 ? (Component&) juce : ownComp();
            Point<float> from;
            int n = 0;
            for (auto& [step, p, m] : steps)
            {
                if (step == down) from = p;
                const auto t = Time (1000000 + ++n * 10);
                const MouseEvent e (Desktop::getInstance().getMainMouseSource(), p, m, MouseInputSource::defaultPressure,
                                    0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, t, from, t, step == dbl ? 2 : 1, step == drag && p != from);
                if (step == down) { comp.mouseEnter (e); comp.mouseDown (e); }
                else if (step == drag) comp.mouseDrag (e);
                else if (step == up) { comp.mouseUp (e); comp.mouseExit (e); }
                else comp.mouseDoubleClick (e);
            }
        }
        settle();
    }
    void wheel (float dy, int when)
    {
        MouseWheelDetails w;
        w.deltaX = 0.0f; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
        for (int k = 0; k < 2; ++k)
        {
            Component& comp = k == 0 ? (Component&) juce : ownComp();
            const auto t = Time (5000000 + when * 1000);
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 10.0f }, ModifierKeys(), MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, t, { 10.0f, 10.0f }, t, 0, false);
            comp.mouseWheelMove (e, w);
        }
        settle();
    }
    static TextEditor* editorIn (Component& c)
    {
        if (auto* e = dynamic_cast<TextEditor*> (&c)) return e;
        for (auto* ch : c.getChildren()) if (auto* e = editorIn (*ch)) return e;
        return nullptr;
    }
    // The box typed into over Kalibre's own slider: a text box of its own (0197 layer 5).
    static kf::ui::TextBox* ownBoxIn (Component& c)
    {
        if (auto* v = dynamic_cast<uikf::JuceView*> (&c))
            if (auto* b = dynamic_cast<kf::ui::TextBox*> (&v->view)) return b;
        for (auto* ch : c.getChildren()) if (auto* b = ownBoxIn (*ch)) return b;
        return nullptr;
    }
    void type (const String& words, bool escape)
    {
        juce.showTextBox();
        own.showTextBox();
        const auto key = KeyPress (escape ? KeyPress::escapeKey : KeyPress::returnKey);
        if (auto* ed = editorIn (juce))
        {
            ed->setText (words, false);
            ed->keyPressed (key);
        }
        if (auto* box = ownBoxIn (ownComp()))
        {
            box->setText (kal::own (words), false);
            uikf::componentOf (*box)->keyPressed (key);
        }
        settle();
    }
    void settle() { MessageManager::getInstance()->runDispatchLoopUntil (60); }
    int pixelsApart()
    {
        // Each alone on a solid ground: what one doesn't paint shows the ground, not the other.
        ownCarrier->setVisible (false);
        const auto pj = holder.createComponentSnapshot (place, true, 1.0f);
        ownCarrier->setVisible (true);
        juce.setVisible (false);
        const auto po = holder.createComponentSnapshot (place, true, 1.0f);
        juce.setVisible (true);
        int differ = 0;
        for (int y = 0; y < pj.getHeight(); ++y)
            for (int x = 0; x < pj.getWidth(); ++x)
                if (pj.getPixelAt (x, y) != po.getPixelAt (x, y)) ++differ;
        return differ;
    }
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own slider is dragged, wheeled, typed into, reset and keyed as JUCE's, heard and drawn the same")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    const ModifierKeys left (ModifierKeys::leftButtonModifier), none;
    const ModifierKeys altLeft (ModifierKeys::leftButtonModifier | ModifierKeys::altModifier);
    using R = SliderRig;
    struct Kind
    {
        const char* name;
        Slider::SliderStyle js; Slider::TextEntryBoxPosition jb; theme::Slider::Style os; theme::Slider::Box ob;
        Rectangle<int> where; int boxW, boxH;
        double lo, hi, step, skewMid, dflt; const char* suffix;
    };
    const Kind kinds[] {
        { "the mixer's fader", Slider::LinearVertical, Slider::TextBoxBelow, theme::Slider::LinearVertical, theme::Slider::TextBoxBelow,
          { 20, 20, 60, 220 }, 60, 16, -60.0, 6.0, 0.1, -12.0, 0.0, " dB" },
        { "a pan knob", Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox, theme::Slider::RotaryHorizontalVerticalDrag, theme::Slider::NoTextBox,
          { 20, 20, 40, 40 }, 0, 0, -1.0, 1.0, 0.01, 0.0, 0.0, "" },
        { "a step's swing", Slider::LinearHorizontal, Slider::NoTextBox, theme::Slider::LinearHorizontal, theme::Slider::NoTextBox,
          { 20, 20, 150, 24 }, 0, 0, 0.0, 100.0, 1.0, 0.0, 50.0, "" },
        { "a modulator's knob", Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow, theme::Slider::RotaryHorizontalVerticalDrag, theme::Slider::TextBoxBelow,
          { 20, 20, 56, 64 }, 48, 14, 0.0, 1.0, 0.001, 0.0, 0.5, "" },
        { "a JSFX slider", Slider::LinearHorizontal, Slider::TextBoxRight, theme::Slider::LinearHorizontal, theme::Slider::TextBoxRight,
          { 20, 20, 300, 24 }, 64, 20, 0.0, 20000.0, 0.0, 1000.0, 440.0, " Hz" },
    };
    for (auto& k : kinds)
    {
        SliderRig rig (k.js, k.jb, k.os, k.ob, k.where);
        rig.juce.setTextBoxStyle (k.jb, false, k.boxW, k.boxH);
        rig.own.setTextBoxStyle (k.ob, false, k.boxW, k.boxH);
        rig.juce.setRange (k.lo, k.hi, k.step);
        rig.own.setRange (k.lo, k.hi, k.step);
        if (k.skewMid != 0.0) { rig.juce.setSkewFactorFromMidPoint (k.skewMid); rig.own.setSkewFactorFromMidPoint (k.skewMid); }
        rig.juce.setDoubleClickReturnValue (true, k.dflt);
        rig.own.setDoubleClickReturnValue (true, k.dflt);
        rig.juce.setTextValueSuffix (k.suffix);
        rig.own.setTextValueSuffix (k.suffix);
        rig.juce.setTitle ("Level");
        rig.own.setTitle ("Level");
        rig.juce.setTooltip ("The level.");
        rig.own.setTooltip ("The level.");
        rig.juce.setValue (k.dflt, dontSendNotification);
        rig.own.setValue (k.dflt, kf::ui::Slider::Notify::none);
        auto same = [&] (const char* what)
        {
            const auto sj = rig.juceSaid.joinIntoString (", "), so = rig.ownSaid.joinIntoString (", ");
            CHECK_EQ (so, sj);
            CHECK_EQ (rig.own.getValue(), rig.juce.getValue());
            if (so != sj || rig.own.getValue() != rig.juce.getValue())
                std::printf ("    %s, %s: JUCE's %s (%g) | own %s (%g)\n", k.name, what, sj.toRawUTF8(), rig.juce.getValue(), so.toRawUTF8(), rig.own.getValue());
            rig.juceSaid.clear();
            rig.ownSaid.clear();
        };
        same ("set up");
        CHECK_EQ (String::fromUTF8 (rig.own.boxText().toRawUTF8()), rig.juce.getTextFromValue (rig.juce.getValue()));

        const auto w = (float) k.where.getWidth(), h = (float) k.where.getHeight();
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
        rig.both ([] (Slider& s) { s.setValue (s.getMaximum(), dontSendNotification); }, [] (theme::Slider& s) { s.setValue (s.getMaximum(), kf::ui::Slider::Notify::none); });
        rig.gesture ({ { R::dbl, { w * 0.5f, h * 0.5f }, left } });
        same ("a double-click");
        // The wheel, up and down, and the same moment twice (once).
        rig.wheel (0.5f, 1);
        rig.wheel (-0.25f, 2);
        rig.wheel (-0.25f, 2);
        same ("the wheel");
        // The arrow keys.
        for (auto key : { KeyPress::upKey, KeyPress::upKey, KeyPress::leftKey })
        {
            static_cast<Component&> (rig.juce).keyPressed (KeyPress (key));
            rig.ownComp().keyPressed (KeyPress (key));
        }
        rig.settle();
        same ("arrow keys");
        // Set by the code: told when asked, at once or a moment later.
        rig.both ([] (Slider& s) { s.setValue (s.getMinimum(), sendNotificationSync); }, [] (theme::Slider& s) { s.setValue (s.getMinimum(), kf::ui::Slider::Notify::sync); });
        rig.both ([] (Slider& s) { s.setValue (s.getMaximum()); }, [] (theme::Slider& s) { s.setValue (s.getMaximum()); });
        rig.settle();
        same ("set by the code");
        // Typed into its box: Return keeps it, Escape doesn't.
        if (k.ob != theme::Slider::NoTextBox)
        {
            rig.type (String (k.lo + (k.hi - k.lo) * 0.25) + k.suffix, false);
            same ("typed");
            rig.type ("1", true);
            same ("typed, Escape");
            CHECK (rig.own.getValue() != 1.0 || k.lo + (k.hi - k.lo) * 0.25 == 1.0);
        }
        // A screen reader.
        auto* hj = rig.juce.getAccessibilityHandler();
        auto* ho = rig.ownComp().getAccessibilityHandler();
        CHECK (hj != nullptr && ho != nullptr);
        if (hj != nullptr && ho != nullptr)
        {
            CHECK (ho->getRole() == hj->getRole());
            CHECK_EQ (ho->getTitle(), hj->getTitle());
            CHECK_EQ (ho->getHelp(), hj->getHelp());
            auto* vj = hj->getValueInterface();
            auto* vo = ho->getValueInterface();
            CHECK (vj != nullptr && vo != nullptr);
            if (vj && vo)
            {
                CHECK_EQ (vo->getCurrentValue(), vj->getCurrentValue());
                CHECK_EQ (vo->getCurrentValueAsString(), vj->getCurrentValueAsString());
                CHECK_EQ (vo->getRange().getMinimumValue(), vj->getRange().getMinimumValue());
                CHECK_EQ (vo->getRange().getMaximumValue(), vj->getRange().getMaximumValue());
                CHECK_EQ (vo->getRange().getInterval(), vj->getRange().getInterval());
                vj->setValue (k.dflt);
                vo->setValue (k.dflt);
                rig.settle();
                same ("a screen reader set it");
            }
        }
        // Drawn: the same solid pixels at a few values, and greyed.
        for (double p : { 0.0, 0.37, 0.5, 1.0 })
        {
            const auto v = rig.juce.proportionOfLengthToValue (p);
            rig.juce.setValue (v, dontSendNotification);
            rig.own.setValue (v, kf::ui::Slider::Notify::none);
            const auto differ = rig.pixelsApart();
            CHECK_EQ (differ, 0);
            if (differ != 0) std::printf ("    %s at %g: %d pixels differ\n", k.name, p, differ);
        }
        rig.juce.setEnabled (false);
        rig.own.setEnabled (false);
        CHECK_EQ (rig.pixelsApart(), 0);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

namespace
{
// A combo box of JUCE's and one of Kalibre's own, side by side, each told the
// same and asked what it said.
struct WheelCatcher : SolidGround
{
    int wheels = 0;
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override { ++wheels; }
};

struct ComboRig
{
    WheelCatcher holder;   // painted solid (below), so every pixel counts
    ComboBox juce;
    kf::ui::View ownParent;
    theme::ComboBox own;
    std::unique_ptr<uikf::JuceView> ownCarrier;
    StringArray juceSaid, ownSaid;
    Rectangle<int> place;

    explicit ComboRig (Rectangle<int> where) : place (where)
    {
        holder.setBounds (0, 0, 600, 300);
        holder.addToDesktop (0);
        holder.setVisible (true);
        holder.addAndMakeVisible (juce);
        juce.setBounds (where);
        ownParent.setBounds ({ 0, 0, 600, 300 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (uikf::toKfInt (where));
        ownCarrier = std::make_unique<uikf::JuceView> (ownParent);
        holder.addAndMakeVisible (*ownCarrier);
        ownCarrier->toBack();
        juce.onChange = [this] { juceSaid.add ("change " + juce.getText() + " " + String (juce.getSelectedId()) + " " + String (juce.getSelectedItemIndex())); };
        own.onChange = [this] { ownSaid.add (toJuce ("change " + own.getText() + " " + String (own.getSelectedId()) + " " + String (own.getSelectedItemIndex()))); };
    }
    ~ComboRig() { PopupMenu::dismissAllActiveMenus(); settle(); holder.removeFromDesktop(); }
    Component& ownComp() { return *uikf::componentOf (own); }
    void settle() { MessageManager::getInstance()->runDispatchLoopUntil (60); }
    void said (const String& what) { juceSaid.add (what); ownSaid.add (what); }

    void key (KeyPress k)
    {
        const bool j = static_cast<Component&> (juce).keyPressed (k);
        const bool o = ownComp().keyPressed (k);
        juceSaid.add (k.getTextDescription() + (j ? " used" : " not used"));
        ownSaid.add (k.getTextDescription() + (o ? " used" : " not used"));
        settle();
    }
    void click (ModifierKeys m)
    {
        for (int k = 0; k < 2; ++k)
        {
            Component& comp = k == 0 ? (Component&) juce : ownComp();
            const auto t = Time (1000000);
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 8.0f }, m, MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, t, { 10.0f, 8.0f }, t, 1, false);
            comp.mouseEnter (e);
            comp.mouseDown (e);
            comp.mouseUp (e.withNewPosition (Point<float> (10.0f, 8.0f)));
            comp.mouseExit (e);
        }
        settle();
    }
    void wheel (float dy)
    {
        MouseWheelDetails w;
        w.deltaX = 0.0f; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
        for (int k = 0; k < 2; ++k)
        {
            Component& comp = k == 0 ? (Component&) juce : ownComp();
            const auto before = holder.wheels;
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 8.0f }, ModifierKeys(), MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time (2000000), { 10.0f, 8.0f }, Time (2000000), 0, false);
            comp.mouseWheelMove (e, w);
            (k == 0 ? juceSaid : ownSaid).add (holder.wheels > before ? "wheel passed on" : "wheel kept");
        }
        settle();
    }
    // The menu showing (modal while it shows), waited for; chosen by the keys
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
        const auto until = Time::getMillisecondCounter() + 3000;
        while ((menuWindow() != nullptr) != shown && Time::getMillisecondCounter() < until)
            MessageManager::getInstance()->runDispatchLoopUntil (2);
        if (! shown) settle();
    }
    // Kalibre's list as the Mac's own pop-up button's (0199 layer 5): answered as the
    // keys would (Down from the chosen item, past what can't be chosen, round at the
    // end; Return or Escape), its width and place read while it's open.
    void chooseFromMacList (StringArray& log, int downs, bool escape)
    {
       #if KF_MAC
        auto& comp = ownComp();
        std::vector<int> ids;
        std::function<void (const kf::ui::Menu&)> walk = [&] (const kf::ui::Menu& menu)
        {
            for (auto& item : menu.items())
                if (! item.isSeparator() && ! item.isHeader() && item.enabled && item.sub == nullptr) ids.push_back (item.id);
        };
        walk (own.popupMenu());
        bool opened = false, wide = false;
        auto box = comp.getScreenBounds();
        kf::draw::Rect frame;
        uikf::answerMacMenuWhenOpen ([&]
        {
            opened = true;
            frame = uikf::openMacMenuFrame();
            wide = frame.w >= (float) comp.getWidth();
            // Written while it's open, before it's answered, as JUCE's side writes it.
            log.add ("a menu " + String (wide ? "as wide" : "narrower"));
            if (escape || ids.empty()) return 0;
            const auto at = std::find (ids.begin(), ids.end(), own.getSelectedId());
            const int from = at == ids.end() ? -1 : (int) (at - ids.begin());
            if (downs == 0) return at == ids.end() ? 0 : *at;
            return ids[(size_t) ((from + downs) % (int) ids.size())];
        });
        // Put on the screen for this click (the test program holds Kalibre's menus
        // otherwise, TestAppMain.cpp): answered above as soon as it's open.
        uikf::holdMenusForTests (false);
        const auto m = ModifierKeys (ModifierKeys::leftButtonModifier);
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 8.0f }, m, MouseInputSource::defaultPressure,
                            0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time (3000000), { 10.0f, 8.0f }, Time (3000000), 1, false);
        comp.mouseDown (e);
        comp.mouseUp (e);
        const auto until = Time::getMillisecondCounter() + 3000;
        while (comp.isEnabled() && ! opened && Time::getMillisecondCounter() < until)
            MessageManager::getInstance()->runDispatchLoopUntil (2);
        if (! opened) uikf::dismissMacMenus();
        uikf::holdMenusForTests (true);
        if (! opened) { log.add ("no menu"); return; }
        // NSPopUpButton's place: the list over the box (its chosen item there, or with
        // nothing chosen its first), moved down where it can't fit above.
        macListPlaces.push_back (frame.y <= (float) box.getY() + 1.0f && frame.y + frame.h >= (float) box.getY());
        settle();
        log.add ("menu gone");
        log.add (comp.hasKeyboardFocus (true) ? "has the keys" : "hasn't the keys");
       #else
        (void) log; (void) downs; (void) escape;
       #endif
    }
    std::vector<bool> macListPlaces;
    // Kalibre's own drawn list (0199 layer 5; Windows and Linux, and the Mac with
    // KALIBRE_DRAWN_MENUS=on): opened by the click, chosen in by the keys as JUCE's is.
    void chooseFromDrawnList (StringArray& log, int downs, bool escape)
    {
        using kf::ui::DrawnMenu;
        auto& comp = ownComp();
        // Put on the screen for this click (the test program holds Kalibre's menus
        // otherwise, TestAppMain.cpp), and held again once it's open.
        uikf::holdMenusForTests (false);
        const auto m = ModifierKeys (ModifierKeys::leftButtonModifier);
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 8.0f }, m, MouseInputSource::defaultPressure,
                            0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time (3000000), { 10.0f, 8.0f }, Time (3000000), 1, false);
        comp.mouseDown (e);
        comp.mouseUp (e);
        // Looked for every few milliseconds and used at once, as JUCE's is (waitForMenu):
        // with the tests' app not in front it shuts itself on its first look round.
        const auto until = Time::getMillisecondCounter() + 3000;
        while (comp.isEnabled() && DrawnMenu::levels() == 0 && Time::getMillisecondCounter() < until)
            MessageManager::getInstance()->runDispatchLoopUntil (2);
        uikf::holdMenusForTests (true);
        const bool shown = DrawnMenu::levels() > 0;
        log.add (shown ? "a menu " + String (DrawnMenu::frameOf (0).w >= (float) comp.getWidth() ? "as wide" : "narrower") : "no menu");
        if (! shown) return;
        auto press = [] (int code)
        {
            if (auto* w = DrawnMenu::levels() > 0 ? DrawnMenu::windowOf (DrawnMenu::levels() - 1) : nullptr)
                w->key (kf::ui::Key (code, {}, 0));
        };
        for (int i = 0; i < downs; ++i) press (kf::ui::Key::down);
        press (escape ? kf::ui::Key::escape : kf::ui::Key::enter);
        // Gone, then answered (the answer comes once its windows are).
        const auto gone = Time::getMillisecondCounter() + 3000;
        while (DrawnMenu::isOpen() && Time::getMillisecondCounter() < gone)
            MessageManager::getInstance()->runDispatchLoopUntil (2);
        settle();
        log.add (DrawnMenu::levels() == 0 ? "menu gone" : "menu still there");
        log.add (comp.hasKeyboardFocus (true) ? "has the keys" : "hasn't the keys");
    }
    void chooseFromMenu (Component& comp, StringArray& log, int downs, bool escape)
    {
        if (&comp == &ownComp() && uikf::drawnMenus()) { chooseFromDrawnList (log, downs, escape); return; }
       #if KF_MAC
        if (&comp == &ownComp() && uikf::macMenusOn()) { chooseFromMacList (log, downs, escape); return; }
       #endif
        const auto m = ModifierKeys (ModifierKeys::leftButtonModifier);
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 8.0f }, m, MouseInputSource::defaultPressure,
                            0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time (3000000), { 10.0f, 8.0f }, Time (3000000), 1, false);
        comp.mouseDown (e);
        comp.mouseUp (e);
        waitForMenu (comp.isEnabled());
        auto* w = menuWindow();
        log.add (w != nullptr ? "a menu " + String (w->getWidth() >= comp.getWidth() ? "as wide" : "narrower") : "no menu");
        if (w == nullptr) return;
        for (int i = 0; i < downs; ++i) w->keyPressed (KeyPress (KeyPress::downKey));
        w->keyPressed (KeyPress (escape ? KeyPress::escapeKey : KeyPress::returnKey));
        waitForMenu (false);
        log.add (menuWindow() == nullptr ? "menu gone" : "menu still there");
        log.add (comp.hasKeyboardFocus (true) ? "has the keys" : "hasn't the keys");
    }
    void choose (int downs, bool escape)
    {
        chooseFromMenu (juce, juceSaid, downs, escape);
        chooseFromMenu (ownComp(), ownSaid, downs, escape);
        juceSaid.add (juce.isPopupActive() ? "open" : "shut");
        ownSaid.add (own.isPopupActive() ? "open" : "shut");
    }
    void state()
    {
        juceSaid.add ("now " + juce.getText() + " " + String (juce.getSelectedId()) + " " + String (juce.getSelectedItemIndex()) + " of " + String (juce.getNumItems()));
        ownSaid.add (toJuce ("now " + own.getText() + " " + String (own.getSelectedId()) + " " + String (own.getSelectedItemIndex()) + " of " + String (own.getNumItems())));
    }
    static String heard (Component& c)
    {
        auto* h = c.getAccessibilityHandler();
        if (h == nullptr) return "nothing";
        const auto s = h->getCurrentState();
        String out = String ((int) h->getRole()) + " " + h->getTitle() + " / " + h->getHelp();
        if (auto* v = h->getValueInterface()) out << " = " << v->getCurrentValueAsString() << (v->isReadOnly() ? " (read only)" : "");
        out << (s.isExpandable() ? " expandable" : "") << (s.isExpanded() ? " open" : "") << (s.isCollapsed() ? " shut" : "") << (s.isFocusable() ? " focusable" : "");
        const auto& a = h->getActions();
        out << (a.contains (AccessibilityActionType::press) ? " press" : "") << (a.contains (AccessibilityActionType::showMenu) ? " showMenu" : "")
            << (a.contains (AccessibilityActionType::toggle) ? " toggle" : "");
        return out;
    }
    int pixelsApart (bool focused = false)
    {
        Component::unfocusAllComponents();
        if (focused) juce.grabKeyboardFocus();
        // Each alone on a solid ground: what one doesn't paint shows the ground, not the other.
        ownCarrier->setVisible (false);
        const auto pj = holder.createComponentSnapshot (place, true, 1.0f);
        ownCarrier->setVisible (true);
        juce.setVisible (false);
        if (focused) ownComp().grabKeyboardFocus();
        const auto po = holder.createComponentSnapshot (place, true, 1.0f);
        juce.setVisible (true);
        Component::unfocusAllComponents();
        int differ = 0;
        for (int y = 0; y < pj.getHeight(); ++y)
            for (int x = 0; x < pj.getWidth(); ++x)
                if (pj.getPixelAt (x, y) != po.getPixelAt (x, y)) ++differ;
        return differ;
    }
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own combo box is clicked, chosen from, keyed, wheeled and set as JUCE's, heard and drawn the same")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    struct Kind { const char* name; Rectangle<int> where; std::function<void (ComboRig&)> fill; };
    const Kind kinds[] {
        { "the Studio's timecode", { 20, 20, 140, 22 }, [] (ComboRig& r)
          {
              r.juce.addItemList ({ "24 fps", "25 fps", "29.97 fps drop", "30 fps" }, 1);
              r.own.addItemList ({ "24 fps", "25 fps", "29.97 fps drop", "30 fps" }, 1);
          } },
        { "a MIDI port", { 20, 20, 220, 26 }, [] (ComboRig& r)
          {
              r.juce.addItem ("None", 1);
              r.own.addItem ("None", 1);
              r.juce.addSeparator(); r.own.addSeparator();
              r.juce.addSectionHeading ("Ports"); r.own.addSectionHeading ("Ports");
              int id = 2;
              for (auto* n : { "IAC Bus 1", "Network Session", "Launchpad", "Keystep" }) { r.juce.addItem (n, id); r.own.addItem (n, id); ++id; }
              r.juce.setItemEnabled (3, false);
              r.own.setItemEnabled (3, false);
          } },
        { "a JSFX list", { 20, 20, 220, 22 }, [] (ComboRig& r)
          {
              for (auto* n : { "Sine", "Triangle", "Saw", "Square", "Noise" }) { r.juce.addItem (n, r.juce.getNumItems() + 1); r.own.addItem (n, r.own.getNumItems() + 1); }
          } },
    };
    for (auto& k : kinds)
    {
        std::printf ("  %s\n", k.name);
        ComboRig r (k.where);
        k.fill (r);
        r.juce.setTitle ("Timecode"); r.own.setTitle ("Timecode");
        r.juce.setTooltip ("Frames a second"); r.own.setTooltip ("Frames a second");
        r.state();
        // Set from code: at once, a moment later (once however many), or not told.
        r.juce.setSelectedId (2, sendNotificationSync); r.own.setSelectedId (2, kf::ui::ComboBox::Notify::sync);
        r.said ("set sync");
        r.juce.setSelectedId (1, sendNotificationAsync); r.own.setSelectedId (1, kf::ui::ComboBox::Notify::async);
        r.juce.setSelectedItemIndex (2); r.own.setSelectedItemIndex (2);
        r.said ("set async twice");
        r.settle();
        r.juce.setSelectedId (4, dontSendNotification); r.own.setSelectedId (4, kf::ui::ComboBox::Notify::none);
        r.juce.setSelectedId (4); r.own.setSelectedId (4);
        r.settle();
        r.state();
        // Words that are an item's choose it; others leave nothing chosen.
        r.juce.setText ("25 fps"); r.own.kf::ui::ComboBox::setText ("25 fps");
        r.juce.setText ("Free words"); r.own.kf::ui::ComboBox::setText ("Free words");
        r.settle();
        r.state();
        // The keys: the next item that can be chosen, a modifier held not this box's.
        r.juce.setSelectedItemIndex (0, dontSendNotification); r.own.setSelectedItemIndex (0, kf::ui::ComboBox::Notify::none);
        for (auto kp : { KeyPress (KeyPress::downKey), KeyPress (KeyPress::downKey), KeyPress (KeyPress::rightKey), KeyPress (KeyPress::upKey),
                         KeyPress (KeyPress::leftKey), KeyPress (KeyPress::downKey, ModifierKeys::shiftModifier, 0), KeyPress (KeyPress::spaceKey) })
            r.key (kp);
        for (int i = 0; i < 6; ++i) r.key (KeyPress (KeyPress::downKey));   // stops at the end
        r.state();
        // The wheel: passed on unless asked for; then a fifth of a notch an item.
        r.wheel (1.0f);
        r.juce.setScrollWheelEnabled (true); r.own.setScrollWheelEnabled (true);
        for (auto d : { 0.1f, 0.15f, 0.5f, -0.3f, -1.0f }) { r.wheel (d); r.state(); }
        // A click: its menu, as wide as it, the chosen one under the keys; Down, Return chooses the next.
        r.choose (1, false);
        r.state();
        r.choose (0, true);   // Escape: nothing changes
        r.state();
        r.juce.juce::Component::setEnabled (false); r.own.setEnabled (false);
        r.choose (1, false);   // greyed: no menu
        r.juce.juce::Component::setEnabled (true); r.own.setEnabled (true);
        // Return shows the menu too. Read once JUCE's is on the screen, before its first look
        // round (50 ms on) shuts it because the tests' app isn't in front (waitForMenu): in the
        // app, in front, it stays open, as Kalibre's does (changed with the musician's OK,
        // 15 December, when lists became the Mac's own).
        {
            const KeyPress ret (KeyPress::returnKey);
            const bool j = static_cast<Component&> (r.juce).keyPressed (ret);
            const bool o = r.ownComp().keyPressed (ret);
            r.juceSaid.add (ret.getTextDescription() + (j ? " used" : " not used"));
            r.ownSaid.add (ret.getTextDescription() + (o ? " used" : " not used"));
            r.waitForMenu (true);
        }
        r.juceSaid.add (r.juce.isPopupActive() ? "open" : "shut");
        r.ownSaid.add (r.own.isPopupActive() ? "open" : "shut");
        r.juce.hidePopup(); r.own.hidePopup();
        r.settle();
        // Cleared: nothing chosen; the menu says so.
        r.juce.clear (dontSendNotification); r.own.clear (kf::ui::ComboBox::Notify::none);
        r.state();
        r.choose (0, true);
        CHECK_EQ (r.ownSaid.joinIntoString (" | "), r.juceSaid.joinIntoString (" | "));
        // The Mac's own list, where it's shown: over the box, as a pop-up button's (0199 layer 5).
        for (bool overTheBox : r.macListPlaces) CHECK (overTheBox);
        if (r.ownSaid != r.juceSaid)
            for (int i = 0; i < jmax (r.ownSaid.size(), r.juceSaid.size()); ++i)
                if (r.ownSaid[i] != r.juceSaid[i])
                {
                    for (int j = jmax (0, i - 4); j < jmin (i + 6, jmax (r.ownSaid.size(), r.juceSaid.size())); ++j)
                        std::printf ("    %d: JUCE's %s, Kalibre's %s\n", j, r.juceSaid[j].toRawUTF8(), r.ownSaid[j].toRawUTF8());
                    break;
                }

        // Heard by a screen reader the same.
        k.fill (r);
        r.juce.setSelectedId (2, dontSendNotification); r.own.setSelectedId (2, kf::ui::ComboBox::Notify::none);
        CHECK_EQ (ComboRig::heard (r.ownComp()), ComboRig::heard (r.juce));

        // Drawn: chosen, words not an item's, nothing chosen with words for that, greyed, the pointer over it.
        CHECK_EQ (r.pixelsApart(), 0);
        r.juce.setText ("Free words"); r.own.kf::ui::ComboBox::setText ("Free words");
        CHECK_EQ (r.pixelsApart(), 0);
        r.juce.setSelectedId (0, dontSendNotification); r.own.setSelectedId (0, kf::ui::ComboBox::Notify::none);
        r.juce.setTextWhenNothingSelected ("Choose..."); r.own.setTextWhenNothingSelected ("Choose...");
        CHECK_EQ (r.pixelsApart(), 0);
        r.juce.setSelectedId (3, dontSendNotification); r.own.setSelectedId (3, kf::ui::ComboBox::Notify::none);
        CHECK_EQ (r.pixelsApart (true), 0);   // holding the keys
        r.juce.juce::Component::setEnabled (false); r.own.setEnabled (false);
        CHECK_EQ (r.pixelsApart(), 0);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("ui (0197, layer 4): Kalibre's own label draws its words as JUCE's did, squeezed, wrapped, greyed, and is heard the same")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    struct Kind { const char* name; Rectangle<int> where; const char* words; std::function<void (Label&, theme::Label&)> set; };
    const Kind kinds[] {
        { "the articulations' delay", { 10, 10, 90, 22 }, "Delay (ms):", [] (Label& j, theme::Label& o)
          {
              for (auto* f : { &j }) { f->setFont (kal::JuceCanvas::fontFor (theme::font (theme::smallPoints))); f->setJustificationType (Justification::centredRight); }
              o.setFont (theme::font (theme::smallPoints)); o.setJustificationType (Justification::centredRight);
          } },
        { "an instrument knob's name", { 10, 10, 64, 14 }, "Filter Envelope Amount", [] (Label& j, theme::Label& o)
          {
              j.setJustificationType (Justification::centred); j.setFont (kal::JuceCanvas::fontFor (theme::font (theme::smallPoints))); j.setColour (Label::textColourId, juceColour (theme::textSecondary));
              o.setJustificationType (Justification::centred); o.setFont (theme::font (theme::smallPoints)); o.setTextColour (theme::textSecondary);
          } },
        { "a JSFX setting's name", { 10, 10, 140, 22 }, "Transition time (ms)", [] (Label& j, theme::Label& o)
          {
              j.setColour (Label::textColourId, juceColour (theme::textSecondary)); j.setFont (kal::JuceCanvas::fontFor (theme::font (theme::smallPoints)));
              o.setTextColour (theme::textSecondary); o.setFont (theme::font (theme::smallPoints));
          } },
        { "a JSFX's load error", { 10, 10, 360, 160 }, "This JSFX couldn't be loaded: line 12: unknown function 'gfx_blurt' in @gfx, and its "
                                                         "@init section refers to a file that isn't in its folder (Effects/Data/missing.wav).",
          [] (Label& j, theme::Label& o)
          {
              j.setJustificationType (Justification::centred); j.setColour (Label::textColourId, juceColour (theme::text));
              o.setJustificationType (Justification::centred); o.setTextColour (theme::text);
          } },
    };
    for (auto& k : kinds)
    {
        std::printf ("  %s\n", k.name);
        // A solid ground, so every pixel counts (a label is see-through).
        struct Ground : Component { void paint (Graphics& g) override { g.fillAll (juceColour (theme::ground)); } } holder;
        holder.setOpaque (true);
        holder.setBounds (0, 0, 600, 300);
        holder.addToDesktop (0);
        holder.setVisible (true);
        Label juce ({}, k.words);
        kf::ui::View ownParent;
        theme::Label own ({}, k.words);
        holder.addAndMakeVisible (juce);
        juce.setBounds (k.where);
        ownParent.setBounds ({ 0, 0, 600, 300 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (uikf::toKfInt (k.where));
        uikf::JuceView ownCarrier (ownParent);
        holder.addAndMakeVisible (ownCarrier);
        ownCarrier.toBack();
        k.set (juce, own);
        auto apart = [&]
        {
            // Each alone on the ground: a label is see-through.
            own.setVisible (false);
            const auto pj = holder.createComponentSnapshot (k.where, true, 1.0f);
            own.setVisible (true);
            juce.setVisible (false);
            const auto po = holder.createComponentSnapshot (k.where, true, 1.0f);
            juce.setVisible (true);
            int differ = 0;
            for (int y = 0; y < pj.getHeight(); ++y)
                for (int x = 0; x < pj.getWidth(); ++x)
                    if (pj.getPixelAt (x, y) != po.getPixelAt (x, y)) ++differ;
            return differ;
        };
        CHECK_EQ (apart(), 0);
        own.setText ("Something else");
        CHECK (apart() > 20);   // the comparison sees the words
        own.setText (k.words);
        juce.setEnabled (false); own.setEnabled (false);
        CHECK_EQ (apart(), 0);
        juce.setEnabled (true); own.setEnabled (true);
        juce.setText ("Changed", dontSendNotification); own.setText ("Changed");
        CHECK_EQ (apart(), 0);
        juce.setTooltip ("A tip"); own.setTooltip ("A tip");
        CHECK_EQ (ComboRig::heard (*uikf::componentOf (own)), ComboRig::heard (juce));
        holder.removeFromDesktop();
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

namespace
{
// Stripes, so where it's scrolled to shows.
struct JuceStripes : Component
{
    void paint (Graphics& g) override
    {
        for (int y = 0; y < getHeight(); y += 20)
            for (int x = 0; x < getWidth(); x += 30)
            {
                g.setColour (((x / 30 + y / 20) % 2) != 0 ? Colour (0xff5a6a7au) : Colour (0xffc0a060u).withRotatedHue ((float) y / 4000.0f));
                g.fillRect (x, y, 30, 20);
            }
    }
};

struct OwnStripes : kf::ui::View
{
    void paint (kf::draw::Canvas& c) override
    {
        for (int y = 0; y < getHeight(); y += 20)
            for (int x = 0; x < getWidth(); x += 30)
            {
                c.setColour (kf::draw::Colour ((((x / 30 + y / 20) % 2) != 0 ? Colour (0xff5a6a7au) : Colour (0xffc0a060u).withRotatedHue ((float) y / 4000.0f)).getARGB()));
                c.fillRect ({ (float) x, (float) y, 30.0f, 20.0f });
            }
    }
};

struct ViewportRig
{
    struct Port : Viewport
    {
        StringArray* log = nullptr;
        void visibleAreaChanged (const Rectangle<int>& r) override { if (log) log->add ("seen " + r.toString()); }
    };
    SolidGround holder;
    Port juce;
    JuceStripes juceContent;
    kf::ui::View ownParent;
    theme::Viewport own;
    OwnStripes ownContent;
    std::unique_ptr<uikf::JuceView> ownCarrier;
    StringArray juceSaid, ownSaid;
    Rectangle<int> place;

    ViewportRig (Rectangle<int> where, int w, int h, bool vertical, bool horizontal) : place (where)
    {
        holder.setBounds (0, 0, 700, 500);
        holder.addToDesktop (0);
        holder.setVisible (true);
        holder.addAndMakeVisible (juce);
        juce.log = &juceSaid;
        juce.setBounds (where);
        juceContent.setSize (w, h);
        juce.setViewedComponent (&juceContent, false);
        juce.setScrollBarsShown (vertical, horizontal);
        ownParent.setBounds ({ 0, 0, 700, 500 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (uikf::toKfInt (where));
        own.onVisibleAreaChanged = [this] (kf::draw::Rect r) { ownSaid.add ("seen " + Rectangle<int> ((int) r.x, (int) r.y, (int) r.w, (int) r.h).toString()); };
        ownContent.setSize (w, h);
        own.setViewedComponent (&ownContent);
        own.setScrollBarsShown (vertical, horizontal);
        ownCarrier = std::make_unique<uikf::JuceView> (ownParent);
        holder.addAndMakeVisible (*ownCarrier);
        ownCarrier->toBack();
        juceSaid.clear(); ownSaid.clear();
    }
    ~ViewportRig() { holder.removeFromDesktop(); }
    void settle (int ms = 60) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
    void state (const String& after)
    {
        auto say = [&] (StringArray& log, Point<int> pos, bool vb, bool hb, int vs, int vl, int hs, int hl, Rectangle<int> area)
        {
            log.add (after + ": at " + pos.toString() + (vb ? " | bar " + String (vs) + "+" + String (vl) : "") + (hb ? " _ bar " + String (hs) + "+" + String (hl) : "")
                     + " seeing " + area.toString());
        };
        auto& jv = juce.getVerticalScrollBar(); auto& jh = juce.getHorizontalScrollBar();
        auto& ov = own.getVerticalScrollBar(); auto& oh = own.getHorizontalScrollBar();
        // JUCE's thumb, through its accessibility: where it starts and how long, from the bar's own sums.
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
        say (juceSaid, juce.getViewPosition(), jv.isVisible(), jh.isVisible(), jvs, jvl, jhs, jhl, juce.getViewArea());
        say (ownSaid, uikf::toJuce (own.getViewPosition()), ov.isVisible(), oh.isVisible(), ov.thumbStartPosition(), ov.thumbLength(), oh.thumbStartPosition(), oh.thumbLength(), uikf::toJuce (own.getViewArea()));
    }
    void wheel (float dx, float dy, ModifierKeys m)
    {
        MouseWheelDetails w;
        w.deltaX = dx; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
        for (int k = 0; k < 2; ++k)
        {
            Component& comp = k == 0 ? (Component&) juceContent : *uikf::componentOf (ownContent);
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 10.0f, 10.0f }, m, MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, Time (2000000), { 10.0f, 10.0f }, Time (2000000), 0, false);
            comp.mouseWheelMove (e, w);
        }
        settle();
    }
    void key (KeyPress k)
    {
        juceSaid.add (k.getTextDescription() + (juce.keyPressed (k) ? " used" : " not used"));
        ownSaid.add (k.getTextDescription() + (uikf::componentOf (own)->keyPressed (k) ? " used" : " not used"));
        settle();
    }
    // On a scroll bar: down at a point along it, dragged to another, held, let go.
    void onBar (bool vertical, int at, int to, int holdMs)
    {
        Component& jb = vertical ? (Component&) juce.getVerticalScrollBar() : (Component&) juce.getHorizontalScrollBar();
        Component& ob = *uikf::componentOf (vertical ? (kf::ui::View&) own.getVerticalScrollBar() : (kf::ui::View&) own.getHorizontalScrollBar());
        auto ev = [&] (Component& c, int p, bool down)
        {
            const Point<float> pt = vertical ? Point<float> (4.0f, (float) p) : Point<float> ((float) p, 4.0f);
            const Point<float> from = vertical ? Point<float> (4.0f, (float) at) : Point<float> ((float) at, 4.0f);
            return MouseEvent (Desktop::getInstance().getMainMouseSource(), pt, down ? ModifierKeys (ModifierKeys::leftButtonModifier) : ModifierKeys(),
                               MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time (3000000), from, Time (3000000), 1, p != at);
        };
        jb.mouseDown (ev (jb, at, true));
        ob.mouseDown (ev (ob, at, true));
        if (to != at) { jb.mouseDrag (ev (jb, to, true)); ob.mouseDrag (ev (ob, to, true)); }
        settle (holdMs);
        jb.mouseUp (ev (jb, to, false));
        ob.mouseUp (ev (ob, to, false));
        settle();
    }
    int pixelsApart()
    {
        ownCarrier->setVisible (false);
        const auto pj = holder.createComponentSnapshot (place, true, 1.0f);
        ownCarrier->setVisible (true);
        juce.setVisible (false);
        const auto po = holder.createComponentSnapshot (place, true, 1.0f);
        juce.setVisible (true);
        int differ = 0;
        for (int y = 0; y < pj.getHeight(); ++y)
            for (int x = 0; x < pj.getWidth(); ++x)
                if (pj.getPixelAt (x, y) != po.getPixelAt (x, y)) ++differ;
        return differ;
    }
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own scroll view and scroll bars scroll by the wheel, the keys, dragging and clicking as JUCE's, told, heard and drawn the same")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    struct Kind { const char* name; Rectangle<int> where; int w, h; bool vertical, horizontal; };
    const Kind kinds[] {
        { "a tall editor (the Studio, the drum grid)", { 10, 10, 220, 160 }, 210, 900, true, false },
        { "a wide strip (the mixer, the rack)", { 10, 10, 400, 150 }, 1500, 140, false, true },
        { "both ways", { 10, 10, 300, 200 }, 900, 700, true, true },
    };
    const ModifierKeys none, shift (ModifierKeys::shiftModifier), alt (ModifierKeys::altModifier), cmd (ModifierKeys::commandModifier);
    for (auto& k : kinds)
    {
        std::printf ("  %s\n", k.name);
        ViewportRig r (k.where, k.w, k.h, k.vertical, k.horizontal);
        r.settle();
        r.state ("start");
        CHECK_EQ (r.pixelsApart(), 0);
        for (auto [x, y] : { std::pair (0, 130), std::pair (5000, 5000), std::pair (-40, -40), std::pair (77, 401) })
        {
            r.juce.setViewPosition (x, y); r.own.setViewPosition (x, y);
            r.settle();
            r.state ("set " + String (x) + "," + String (y));
        }
        CHECK_EQ (r.pixelsApart(), 0);
        for (auto [dx, dy, m] : { std::tuple (0.0f, -0.25f, none), std::tuple (0.0f, 0.001f, none), std::tuple (-0.3f, 0.0f, none), std::tuple (0.0f, -0.5f, shift),
                                  std::tuple (0.2f, -0.2f, none), std::tuple (0.0f, -1.0f, alt), std::tuple (0.0f, 1.0f, cmd), std::tuple (0.0f, 3.0f, none) })
        {
            r.wheel (dx, dy, m);
            r.state ("wheel " + String (dx) + "," + String (dy) + " " + String (m.getRawFlags()));
        }
        for (auto kp : { KeyPress (KeyPress::downKey), KeyPress (KeyPress::pageDownKey), KeyPress (KeyPress::endKey), KeyPress (KeyPress::rightKey),
                         KeyPress (KeyPress::upKey, ModifierKeys::shiftModifier, 0), KeyPress (KeyPress::homeKey), KeyPress (KeyPress::leftKey), KeyPress ('a') })
        {
            r.key (kp);
            r.state ("key");
        }
        CHECK_EQ (r.pixelsApart(), 0);
        // The bars: the thumb dragged, the track clicked (a page), held (page after page).
        for (bool vertical : { true, false })
        {
            if (! (vertical ? k.vertical : k.horizontal)) continue;
            r.onBar (vertical, 6, 46, 60);
            r.state ("thumb dragged");
            r.onBar (vertical, vertical ? k.where.getHeight() - 20 : k.where.getWidth() - 20, vertical ? k.where.getHeight() - 20 : k.where.getWidth() - 20, 60);
            r.state ("track clicked");
            r.juce.setViewPosition (0, 0); r.own.setViewPosition (0, 0);
            r.onBar (vertical, vertical ? k.where.getHeight() - 20 : k.where.getWidth() - 20, vertical ? k.where.getHeight() - 20 : k.where.getWidth() - 20, 1500);
            r.state ("track held");
            CHECK_EQ (r.pixelsApart(), 0);
        }
        // A screen reader: its bars.
        CHECK_EQ (ComboRig::heard (*uikf::componentOf (k.vertical ? (kf::ui::View&) r.own.getVerticalScrollBar() : (kf::ui::View&) r.own.getHorizontalScrollBar())),
                  ComboRig::heard (k.vertical ? (Component&) r.juce.getVerticalScrollBar() : (Component&) r.juce.getHorizontalScrollBar()));
        // The content resized, then the view: the bars come and go, the place kept in range.
        r.juceContent.setSize (k.w / 2, k.h / 2); r.ownContent.setSize (k.w / 2, k.h / 2);
        r.settle();
        r.state ("content halved");
        r.juceContent.setSize (100, 100); r.ownContent.setSize (100, 100);
        r.settle();
        r.state ("content small");
        r.juceContent.setSize (k.w, k.h); r.ownContent.setSize (k.w, k.h);
        r.juce.setViewPosition (k.w, k.h); r.own.setViewPosition (k.w, k.h);
        r.juce.setSize (k.where.getWidth() + 60, k.where.getHeight() + 40); r.own.setSize (k.where.getWidth() + 60, k.where.getHeight() + 40);
        r.settle();
        r.state ("view grown at the end");
        r.juce.setSingleStepSizes (5, 7); r.own.setSingleStepSizes (5, 7);
        r.wheel (0.1f, 0.1f, none);
        r.state ("small steps");
        r.juce.setScrollBarThickness (14); r.own.setScrollBarThickness (14);
        r.settle();
        r.state ("thicker bars");
        CHECK_EQ (r.pixelsApart(), 0);
        CHECK_EQ (r.ownSaid.joinIntoString (" | "), r.juceSaid.joinIntoString (" | "));
        if (r.ownSaid != r.juceSaid)
            for (int i = 0; i < jmax (r.ownSaid.size(), r.juceSaid.size()); ++i)
                if (r.ownSaid[i] != r.juceSaid[i])
                {
                    for (int j = jmax (0, i - 3); j < jmin (i + 5, jmax (r.ownSaid.size(), r.juceSaid.size())); ++j)
                        std::printf ("    %d: JUCE's %s\n       Kalibre's %s\n", j, r.juceSaid[j].toRawUTF8(), r.ownSaid[j].toRawUTF8());
                    break;
                }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

namespace
{
// What both lists show: rows of words, drawn the same through JUCE's Graphics and Kalibre's Pen.
struct ListData
{
    int rows = 40;
    StringArray* log = nullptr;
    template <typename G> static void paintRow (G& g, int row, int w, int h, bool selected)
    {
        const auto ground = selected ? theme::accent : ((row % 2) != 0 ? theme::raised : theme::sunken), ink = selected ? theme::ground : theme::text;
        if constexpr (std::is_same_v<G, Pen>)
        {
            g.fillAll (ground);
            g.setColour (ink);
            g.setFont (kf::draw::ofHeight (14.0f));
        }
        else
        {
            g.fillAll (juceColour (ground));
            g.setColour (juceColour (ink));
            g.setFont (Font (FontOptions (14.0f)));
        }
        g.drawText ("Row number " + String (row), 6, 0, w - 12, h, Justification::centredLeft, true);
    }
    static String rowsOf (const SparseSet<int>& s)
    {
        String out;
        for (int i = 0; i < s.getNumRanges(); ++i) out << s.getRange (i).getStart() << "-" << s.getRange (i).getEnd() << " ";
        return out.trim();
    }
    static String rowsOf (const kf::ui::RowSet& s)
    {
        String out;
        for (auto& r : s.ranges()) out << r.first << "-" << r.second << " ";
        return out.trim();
    }
};

struct JuceListModel : ListBoxModel, ListData
{
    int getNumRows() override { return rows; }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool s) override { paintRow (g, row, w, h, s); }
    void listBoxItemClicked (int row, const MouseEvent& e) override { log->add ("clicked " + String (row) + " at " + e.getPosition().toString()); }
    void listBoxItemDoubleClicked (int row, const MouseEvent&) override { log->add ("double-clicked " + String (row)); }
    void selectedRowsChanged (int last) override { log->add ("chosen, last " + String (last)); }
    void deleteKeyPressed (int row) override { log->add ("delete " + String (row)); }
    void returnKeyPressed (int row) override { log->add ("return " + String (row)); }
    void listWasScrolled() override { log->add ("scrolled"); }
    var getDragSourceDescription (const SparseSet<int>& r) override { log->add ("drag? " + rowsOf (r)); return {}; }
    String getTooltipForRow (int row) override { return row == 2 ? "The second's tip" : String(); }
    String getNameForRow (int row) override { return row == 1 ? String ("Called one") : ListBoxModel::getNameForRow (row); }
};

struct OwnListModel : theme::ListBoxModel, ListData
{
    int getNumRows() override { return rows; }
    void paintListBoxItem (int row, Pen& g, int w, int h, bool s) override { paintRow (g, row, w, h, s); }
    void listBoxItemClicked (int row, const uikf::Event& e) override { log->add ("clicked " + String (row) + " at " + uikf::toJuce (e.getPosition()).toString()); }
    void listBoxItemDoubleClicked (int row, const uikf::Event&) override { log->add ("double-clicked " + String (row)); }
    void selectedRowsChanged (int last) override { log->add ("chosen, last " + String (last)); }
    void deleteKeyPressed (int row) override { log->add ("delete " + String (row)); }
    void returnKeyPressed (int row) override { log->add ("return " + String (row)); }
    void listWasScrolled() override { log->add ("scrolled"); }
    kf::String getDragSourceDescription (const kf::ui::RowSet& r) override { log->add ("drag? " + rowsOf (r)); return {}; }
    kf::String getTooltipForRow (int row) override { return row == 2 ? kf::String ("The second's tip") : kf::String(); }
    kf::String getNameForRow (int row) override { return row == 1 ? kf::String ("Called one") : kf::ui::ListBoxModel::getNameForRow (row); }
};

struct ListRig
{
    SolidGround holder;
    ListBox juce { "Sounds" };
    JuceListModel juceModel;
    kf::ui::View ownParent;
    theme::ListBox own { "Sounds" };
    OwnListModel ownModel;
    std::unique_ptr<uikf::JuceView> ownCarrier;
    StringArray juceSaid, ownSaid;
    Rectangle<int> place { 10, 10, 220, 200 };

    ListRig()
    {
        holder.setBounds (0, 0, 500, 400);
        holder.addToDesktop (0);
        holder.setVisible (true);
        juceModel.log = &juceSaid;
        ownModel.log = &ownSaid;
        juce.setModel (&juceModel);
        own.setModel (&ownModel);
        holder.addAndMakeVisible (juce);
        juce.setBounds (place);
        ownParent.setBounds ({ 0, 0, 500, 400 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (uikf::toKfInt (place));
        ownCarrier = std::make_unique<uikf::JuceView> (ownParent);
        holder.addAndMakeVisible (*ownCarrier);
        ownCarrier->toBack();
        settle();
        juceSaid.clear(); ownSaid.clear();
    }
    ~ListRig() { juce.setModel (nullptr); own.setModel (nullptr); holder.removeFromDesktop(); }
    void settle (int ms = 80) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
    Component& ownComp() { return *uikf::componentOf (own); }
    void both (const String& what, std::function<void (ListBox&)> j, std::function<void (theme::ListBox&)> o)
    {
        juceSaid.add (what); ownSaid.add (what);
        j (juce); o (own);
        settle();
        state();
    }
    void state()
    {
        juceSaid.add ("  " + ListData::rowsOf (juce.getSelectedRows()) + " last " + String (juce.getLastRowSelected()) + " row0 " + String (juce.getSelectedRow())
                      + " at " + String (juce.getViewport()->getViewPositionY()) + (juce.getVerticalScrollBar().isVisible() ? " bar" : "")
                      + " width " + String (juce.getVisibleRowWidth()) + " on screen " + String (juce.getNumRowsOnScreen()));
        ownSaid.add ("  " + ListData::rowsOf (own.getSelectedRows()) + " last " + String (own.getLastRowSelected()) + " row0 " + String (own.getSelectedRow())
                     + " at " + String (own.getViewport().getViewPositionY()) + (own.getVerticalScrollBar().isVisible() ? " bar" : "")
                     + " width " + String (own.getVisibleRowWidth()) + " on screen " + String (own.getNumRowsOnScreen()));
    }
    void key (KeyPress k)
    {
        both ("key " + k.getTextDescription(), [&] (ListBox& l) { juceSaid.add (l.keyPressed (k) ? "  used" : "  not used"); },
              [&] (theme::ListBox& l) { ownSaid.add (l.keyPressed (uikf::toKf (k)) ? "  used" : "  not used"); });
    }
    // Pressed on a row at a point in the list, let go there (or dragged to another, or a double-click).
    void click (Point<int> at, ModifierKeys mods, Point<int> dragTo = {}, bool twice = false)
    {
        auto send = [&] (Component& list)
        {
            auto* hit = list.getComponentAt (at);
            if (hit == nullptr) return;
            const auto local = hit->getLocalPoint (&list, at).toFloat();
            const auto to = dragTo.isOrigin() ? local : hit->getLocalPoint (&list, dragTo).toFloat();
            auto ev = [&] (Point<float> p, ModifierKeys m, bool moved, int clicks)
            {
                return MouseEvent (Desktop::getInstance().getMainMouseSource(), p, m, MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                   hit, hit, Time (4000000), local, Time (4000000), clicks, moved);
            };
            const auto down = mods.withFlags (mods.isPopupMenu() ? 0 : ModifierKeys::leftButtonModifier);
            hit->mouseDown (ev (local, down, false, 1));
            if (! dragTo.isOrigin()) hit->mouseDrag (ev (to, down, true, 1));
            hit->mouseUp (ev (to, mods.withoutMouseButtons(), ! dragTo.isOrigin(), 1));
            if (twice)
            {
                hit->mouseDown (ev (local, down, false, 2));
                hit->mouseUp (ev (local, mods.withoutMouseButtons(), false, 2));
                hit->mouseDoubleClick (ev (local, mods.withoutMouseButtons(), false, 2));
            }
        };
        both ("click " + at.toString() + " mods " + String (mods.getRawFlags()) + (dragTo.isOrigin() ? "" : " to " + dragTo.toString()) + (twice ? " twice" : ""),
              [&] (ListBox&) { send (juce); }, [&] (theme::ListBox&) { send (ownComp()); });
    }
    void wheel (float dy)
    {
        MouseWheelDetails w;
        w.deltaX = 0.0f; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
        auto send = [&] (Component& list)
        {
            auto* hit = list.getComponentAt (Point<int> (40, 40));
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 40.0f, 40.0f }, ModifierKeys(), MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, hit, hit, Time (5000000), { 40.0f, 40.0f }, Time (5000000), 0, false);
            hit->mouseWheelMove (e, w);
        };
        both ("wheel " + String (dy), [&] (ListBox&) { send (juce); }, [&] (theme::ListBox&) { send (ownComp()); });
    }
    static String heard (Component& list)
    {
        auto* h = list.getAccessibilityHandler();
        if (h == nullptr) return "nothing";
        String out = String ((int) h->getRole()) + " " + h->getTitle();
        if (auto* t = h->getTableInterface())
        {
            out << " rows " << t->getNumRows() << " columns " << t->getNumColumns();
            for (int r = 0; r < t->getNumRows(); ++r)
                if (auto* rh = t->getRowHandler (r))
                {
                    const auto s = rh->getCurrentState();
                    const auto& a = rh->getActions();
                    const auto span = t->getRowSpan (*rh);
                    auto* cell = rh->getCellInterface();
                    out << " | " << r << ": " << (int) rh->getRole() << " " << rh->getTitle() << " / " << rh->getHelp()
                        << (s.isIgnored() ? " ignored" : "") << (s.isSelectable() ? " selectable" : "") << (s.isMultiSelectable() ? " several" : "")
                        << (s.isSelected() ? " selected" : "") << (s.isAccessibleOffscreen() ? " offscreen" : "")
                        << (a.contains (AccessibilityActionType::focus) ? " focus" : "") << (a.contains (AccessibilityActionType::press) ? " press" : "")
                        << (a.contains (AccessibilityActionType::toggle) ? " toggle" : "")
                        << " span " << (span.hasValue() ? String (span->begin) + "+" + String (span->num) : String ("none"))
                        << (cell != nullptr && cell->getTableHandler() == h ? " in it" : " not in it");
                }
        }
        return out;
    }
    int pixelsApart()
    {
        Component::unfocusAllComponents();
        ownCarrier->setVisible (false);
        const auto pj = holder.createComponentSnapshot (place, true, 1.0f);
        ownCarrier->setVisible (true);
        juce.setVisible (false);
        const auto po = holder.createComponentSnapshot (place, true, 1.0f);
        juce.setVisible (true);
        int differ = 0;
        for (int y = 0; y < pj.getHeight(); ++y)
            for (int x = 0; x < pj.getWidth(); ++x)
                if (pj.getPixelAt (x, y) != po.getPixelAt (x, y)) ++differ;
        return differ;
    }
};
} // namespace

TEST ("ui (0197, layer 4): Kalibre's own list is chosen from by clicks, keys and a screen reader, scrolled and drawn as JUCE's, its model told the same")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        ListRig r;
        r.state();
        CHECK_EQ (r.pixelsApart(), 0);
        r.both ("select 3", [] (ListBox& l) { l.selectRow (3); }, [] (theme::ListBox& l) { l.selectRow (3); });
        r.both ("select 15", [] (ListBox& l) { l.selectRow (15); }, [] (theme::ListBox& l) { l.selectRow (15); });
        r.both ("select 0 unscrolled", [] (ListBox& l) { l.selectRow (0, true); }, [] (theme::ListBox& l) { l.selectRow (0, true); });
        CHECK_EQ (r.pixelsApart(), 0);
        for (auto k : { KeyPress (KeyPress::downKey), KeyPress (KeyPress::downKey), KeyPress (KeyPress::pageDownKey), KeyPress (KeyPress::endKey),
                        KeyPress (KeyPress::homeKey), KeyPress (KeyPress::upKey), KeyPress (KeyPress::downKey, ModifierKeys::shiftModifier, 0),
                        KeyPress (KeyPress::returnKey), KeyPress (KeyPress::deleteKey), KeyPress (KeyPress::backspaceKey),
                        KeyPress ('a', ModifierKeys::commandModifier, 0), KeyPress ('x') })
            r.key (k);
        r.both ("several", [] (ListBox& l) { l.setMultipleSelectionEnabled (true); }, [] (theme::ListBox& l) { l.setMultipleSelectionEnabled (true); });
        for (auto k : { KeyPress (KeyPress::downKey, ModifierKeys::shiftModifier, 0), KeyPress (KeyPress::downKey, ModifierKeys::shiftModifier, 0),
                        KeyPress (KeyPress::pageDownKey, ModifierKeys::shiftModifier, 0), KeyPress (KeyPress::upKey, ModifierKeys::shiftModifier, 0),
                        KeyPress ('a', ModifierKeys::commandModifier, 0), KeyPress (KeyPress::upKey), KeyPress (KeyPress::homeKey, ModifierKeys::shiftModifier, 0) })
            r.key (k);
        CHECK_EQ (r.pixelsApart(), 0);
        r.both ("top", [] (ListBox& l) { l.selectRow (0); }, [] (theme::ListBox& l) { l.selectRow (0); });
        const ModifierKeys none, cmd (ModifierKeys::commandModifier), shift (ModifierKeys::shiftModifier), right (ModifierKeys::rightButtonModifier);
        r.click ({ 40, 30 }, none);
        r.click ({ 40, 75 }, cmd);
        r.click ({ 40, 140 }, shift);
        r.click ({ 40, 140 }, right);
        r.click ({ 40, 185 }, right);
        r.click ({ 40, 75 }, none);            // on one chosen among several: chosen alone on letting go
        r.click ({ 40, 52 }, none, {}, true);  // a double-click
        r.click ({ 40, 52 }, none, { 40, 120 });   // dragged: its model asked for words
        r.click ({ 40, 120 }, none, { 40, 160 });  // one not chosen, dragged
        CHECK_EQ (r.pixelsApart(), 0);
        for (float dy : { -0.25f, -1.0f, -3.0f, 0.5f, 10.0f })
            r.wheel (dy);
        r.both ("toggling clicks", [] (ListBox& l) { l.setClickingTogglesRowSelection (true); }, [] (theme::ListBox& l) { l.setClickingTogglesRowSelection (true); });
        r.click ({ 40, 30 }, none);
        r.click ({ 40, 30 }, none);
        r.both ("chosen on letting go", [] (ListBox& l) { l.setClickingTogglesRowSelection (false); l.setRowSelectedOnMouseDown (false); },
                [] (theme::ListBox& l) { l.setClickingTogglesRowSelection (false); l.setRowSelectedOnMouseDown (false); });
        r.click ({ 40, 52 }, none);
        r.click ({ 40, 96 }, none, { 40, 140 });
        r.both ("several chosen", [] (ListBox& l) { SparseSet<int> s; s.addRange ({ 2, 5 }); s.addRange ({ 30, 33 }); l.setSelectedRows (s); },
                [] (theme::ListBox& l) { kf::ui::RowSet s; s.addRange (2, 5); s.addRange (30, 33); l.setSelectedRows (s); });
        r.both ("fewer rows", [&] (ListBox& l) { r.juceModel.rows = 4; l.updateContent(); }, [&] (theme::ListBox& l) { r.ownModel.rows = 4; l.updateContent(); });
        CHECK_EQ (r.pixelsApart(), 0);
        CHECK_EQ (ListRig::heard (r.ownComp()), ListRig::heard (r.juce));
        r.both ("many rows, taller, outlined", [&] (ListBox& l) { r.juceModel.rows = 300; l.updateContent(); l.setRowHeight (30); l.setOutlineThickness (2); },
                [&] (theme::ListBox& l) { r.ownModel.rows = 300; l.updateContent(); l.setRowHeight (30); l.setOutlineThickness (2); });
        CHECK_EQ (r.pixelsApart(), 0);
        r.both ("150 in sight", [] (ListBox& l) { l.scrollToEnsureRowIsOnscreen (150); }, [] (theme::ListBox& l) { l.scrollToEnsureRowIsOnscreen (150); });
        r.both ("half way", [] (ListBox& l) { l.setVerticalPosition (0.5); }, [] (theme::ListBox& l) { l.setVerticalPosition (0.5); });
        r.juceSaid.add ("where " + String (r.juce.getVerticalPosition(), 4) + " " + String (r.juce.getRowContainingPosition (30, 100)) + " "
                        + String (r.juce.getInsertionIndexForPosition (30, 100)) + " " + r.juce.getRowPosition (150, true).toString());
        const auto rp = r.own.getRowPosition (150, true);
        r.ownSaid.add ("where " + String (r.own.getVerticalPosition(), 4) + " " + String (r.own.getRowContainingPosition (30, 100)) + " "
                       + String (r.own.getInsertionIndexForPosition (30, 100)) + " " + Rectangle<int> ((int) rp.x, (int) rp.y, (int) rp.w, (int) rp.h).toString());
        CHECK_EQ (r.pixelsApart(), 0);
        CHECK_EQ (ListRig::heard (r.ownComp()), ListRig::heard (r.juce));
        // A screen reader's actions on a row in sight: focus chooses it, toggle flips it, press is Return.
        auto act = [&] (AccessibilityActionType a, const String& what)
        {
            r.both (what, [&] (ListBox& l)
                    {
                        auto* t = l.getAccessibilityHandler()->getTableInterface();
                        if (auto* h = t->getRowHandler (155)) h->getActions().invoke (a);
                    },
                    [&] (theme::ListBox&)
                    {
                        auto* t = r.ownComp().getAccessibilityHandler()->getTableInterface();
                        if (auto* h = t->getRowHandler (155)) h->getActions().invoke (a);
                    });
        };
        act (AccessibilityActionType::focus, "heard: focus 155");
        act (AccessibilityActionType::toggle, "heard: toggle 155");
        act (AccessibilityActionType::toggle, "heard: toggle 155 again");
        act (AccessibilityActionType::press, "heard: press 155");
        CHECK_EQ (ListRig::heard (r.ownComp()), ListRig::heard (r.juce));
        CHECK_EQ (r.ownSaid.joinIntoString (" | "), r.juceSaid.joinIntoString (" | "));
        if (r.ownSaid != r.juceSaid)
            for (int i = 0; i < jmax (r.ownSaid.size(), r.juceSaid.size()); ++i)
                if (r.ownSaid[i] != r.juceSaid[i])
                {
                    for (int j = jmax (0, i - 3); j < jmin (i + 5, jmax (r.ownSaid.size(), r.juceSaid.size())); ++j)
                        std::printf ("    %d: JUCE's %s\n       Kalibre's %s\n", j, r.juceSaid[j].toRawUTF8(), r.ownSaid[j].toRawUTF8());
                    break;
                }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

namespace
{
// JUCE's TextEditor and Kalibre's own text box side by side, given the same
// keys, clicks and system typing, each writing down what it was told.
struct TextBoxRig
{
    SolidGround holder;
    TextEditor juce;
    kf::ui::View ownParent;
    theme::TextBox own;
    std::unique_ptr<uikf::JuceView> ownCarrier;
    StringArray juceSaid, ownSaid;
    Rectangle<int> place;

    explicit TextBoxRig (Rectangle<int> where) : place (where)
    {
        holder.setBounds (0, 0, 600, 200);
        holder.addToDesktop (0);
        holder.setVisible (true);
        holder.addAndMakeVisible (juce);
        juce.setBounds (where);
        ownParent.setBounds ({ 0, 0, 600, 200 });
        own.setVisible (true);
        ownParent.add (own);
        own.setBounds (uikf::toKfInt (where));
        ownCarrier = std::make_unique<uikf::JuceView> (ownParent);
        holder.addAndMakeVisible (*ownCarrier);
        ownCarrier->toBack();
        juce.onTextChange = [this] { juceSaid.add ("change " + juce.getText()); };
        juce.onReturnKey = [this] { juceSaid.add ("return"); };
        juce.onEscapeKey = [this] { juceSaid.add ("escape"); };
        juce.onFocusLost = [this] { juceSaid.add ("focus lost"); };
        own.onTextChange = [this] { ownSaid.add (toJuce ("change " + own.getText())); };
        own.onReturnKey = [this] { ownSaid.add ("return"); };
        own.onEscapeKey = [this] { ownSaid.add ("escape"); };
        own.onFocusLost = [this] { ownSaid.add ("focus lost"); };
    }
    ~TextBoxRig() { holder.removeFromDesktop(); }
    Component& ownComp() { return *uikf::componentOf (own); }
    TextInputTarget& ownInput() { return *dynamic_cast<TextInputTarget*> (&ownComp()); }

    // What each holds: its words, caret, what's chosen and where the caret is drawn.
    static String state (TextInputTarget& t, const String& text, bool place)
    {
        const auto r = t.getHighlightedRegion();
        return text + " | caret " + String (t.getCaretPosition()) + " | chosen " + String (r.getStart()) + "-" + String (r.getEnd())
               + (place ? " | at " + t.getCaretRectangleForCharIndex (t.getCaretPosition()).toString() : String());
    }
    String juceState (bool place = true) { return state (juce, juce.getText(), place); }
    String ownState (bool place = true) { return state (ownInput(), toJuce (own.getText()), place); }

    void keys (std::initializer_list<KeyPress> ks)
    {
        for (auto& k : ks) { juce.keyPressed (k); ownComp().keyPressed (k); }
        settle();
    }
    void typeKeys (const String& s)
    {
        for (auto c : s) keys ({ KeyPress ((int) c, 0, c) });
    }
    // The system's typing: what's composed underlined, then put in place of it.
    void system (juce::Range<int> replace, const String& t, bool composing)
    {
        for (TextInputTarget* tt : { (TextInputTarget*) &juce, &ownInput() })
        {
            tt->setHighlightedRegion (replace);
            tt->insertTextAtCaret (t);
            if (composing) tt->setTemporaryUnderlining ({ juce::Range<int>::withStartAndLength (replace.getStart(), t.length()) });
            else tt->setTemporaryUnderlining ({});
        }
        settle();
    }
    enum Step { down, drag, up, dbl, triple };
    void gesture (std::vector<std::tuple<Step, Point<float>, ModifierKeys>> steps)
    {
        for (int k = 0; k < 2; ++k)
        {
            Component& comp = k == 0 ? (Component&) juce : ownComp();
            Point<float> from;
            int n = 0;
            for (auto& [step, p, m] : steps)
            {
                if (step == down) from = p;
                const auto t = Time (1000000 + ++n * 10);
                const int clicks = step == dbl ? 2 : step == triple ? 3 : 1;
                const MouseEvent e (Desktop::getInstance().getMainMouseSource(), p, m, MouseInputSource::defaultPressure,
                                    0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, t, from, t, clicks, step == drag && p != from);
                if (step == down) comp.mouseDown (e);
                else if (step == drag) comp.mouseDrag (e);
                else if (step == up) comp.mouseUp (e);
                else comp.mouseDoubleClick (e);
            }
        }
        settle();
    }
    void settle() { MessageManager::getInstance()->runDispatchLoopUntil (40); }
    int pixelsApart()
    {
        ownCarrier->setVisible (false);
        const auto pj = holder.createComponentSnapshot (place, true, 1.0f);
        ownCarrier->setVisible (true);
        juce.setVisible (false);
        const auto po = holder.createComponentSnapshot (place, true, 1.0f);
        juce.setVisible (true);
        int differ = 0;
        for (int y = 0; y < pj.getHeight(); ++y)
            for (int x = 0; x < pj.getWidth(); ++x)
                if (pj.getPixelAt (x, y) != po.getPixelAt (x, y)) ++differ;
        return differ;
    }
};
}

TEST ("ui (0197, layer 5): Kalibre's own text box is typed into, keyed, clicked, undone and typed into by the system as JUCE's TextEditor, told, heard and drawn the same")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    const ModifierKeys left (ModifierKeys::leftButtonModifier), shiftLeft (ModifierKeys::leftButtonModifier | ModifierKeys::shiftModifier);
    using R = TextBoxRig;
    struct Kind { const char* name; Rectangle<int> where; Justification just; int limit; const char* allowed; const char* hint; };
    const Kind kinds[] {
        { "a search box", { 20, 20, 220, 24 }, Justification::topLeft, 0, "", "Search" },
        { "the delay box", { 20, 20, 70, 24 }, Justification::centredRight, 6, "-0123456789.", "" },
        { "a port box, narrow", { 20, 20, 48, 22 }, Justification::topLeft, 0, "", "" },
    };
    for (auto& k : kinds)
    {
        TextBoxRig rig (k.where);
        rig.juce.setJustification (k.just);
        rig.own.setJustification (k.just.getFlags());
        if (k.limit > 0) { rig.juce.setInputRestrictions (k.limit, k.allowed); rig.own.setInputRestrictions (k.limit, k.allowed); }
        if (String (k.hint).isNotEmpty())
        {
            rig.juce.setTextToShowWhenEmpty (k.hint, juceColour (theme::textSecondary));
            rig.own.setTextToShowWhenEmpty (k.hint, theme::textSecondary);
        }
        rig.juce.setTitle ("Search");
        rig.own.setTitle ("Search");
        rig.juce.setTooltip ("Type to find.");
        rig.own.setTooltip ("Type to find.");
        auto same = [&] (const char* what, bool place = true)
        {
            const auto sj = rig.juceSaid.joinIntoString (", "), so = rig.ownSaid.joinIntoString (", ");
            const auto stj = rig.juceState (place), sto = rig.ownState (place);
            CHECK_EQ (so, sj);
            CHECK_EQ (sto, stj);
            if (so != sj || sto != stj)
                std::printf ("    %s, %s:\n      JUCE's %s [%s]\n      own    %s [%s]\n", k.name, what, stj.toRawUTF8(), sj.toRawUTF8(), sto.toRawUTF8(), so.toRawUTF8());
            rig.juceSaid.clear();
            rig.ownSaid.clear();
        };
        auto drawnSame = [&] (const char* what)
        {
            const auto apart = rig.pixelsApart();
            CHECK_EQ (apart, 0);
            if (apart != 0) std::printf ("    %s, %s: %d pixels differ\n", k.name, what, apart);
        };
        same ("made");
        drawnSame ("empty");

        // Typed, letter by letter, with what's not allowed and too many.
        rig.typeKeys ("12.5 beats, -3x and more words to scroll along");
        same ("typed");
        drawnSame ("typed");
        // Keys: words, ends, choosing with Shift, deleting.
        rig.keys ({ KeyPress (KeyPress::homeKey) });
        same ("Home");
        rig.keys ({ KeyPress (KeyPress::rightKey, ModifierKeys::altModifier, 0), KeyPress (KeyPress::rightKey, ModifierKeys::altModifier, 0) });
        same ("a word right twice");
        rig.keys ({ KeyPress (KeyPress::rightKey, ModifierKeys::altModifier | ModifierKeys::shiftModifier, 0) });
        same ("a word chosen");
        drawnSame ("a word chosen");
        rig.keys ({ KeyPress (KeyPress::backspaceKey) });
        same ("Backspace");
        rig.keys ({ KeyPress (KeyPress::endKey, ModifierKeys::shiftModifier, 0), KeyPress (KeyPress::leftKey, ModifierKeys::shiftModifier, 0) });
        same ("chosen to the end, less one");
        rig.typeKeys ("7");
        same ("typed over");
        rig.keys ({ KeyPress (KeyPress::leftKey), KeyPress (KeyPress::leftKey), KeyPress (KeyPress::deleteKey), KeyPress (KeyPress::backspaceKey, ModifierKeys::altModifier, 0) });
        same ("deleted, a word back");
        rig.keys ({ KeyPress (KeyPress::homeKey), KeyPress (KeyPress::backspaceKey) });
        same ("Backspace at the start");
        rig.keys ({ KeyPress (KeyPress::endKey), KeyPress (KeyPress::deleteKey) });
        same ("Delete at the end");
        // Undo, redo.
        rig.keys ({ KeyPress ('z', ModifierKeys::commandModifier, 0) });
        same ("undone");
        rig.keys ({ KeyPress ('z', ModifierKeys::commandModifier, 0) });
        same ("undone again");
        rig.keys ({ KeyPress ('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0) });
        same ("redone");
        rig.keys ({ KeyPress ('a', ModifierKeys::commandModifier, 0) });
        same ("Select All");
        drawnSame ("all chosen");
        // Return and Escape, told.
        rig.keys ({ KeyPress (KeyPress::returnKey), KeyPress (KeyPress::escapeKey) });
        same ("Return, Escape");
        // The mouse: a click, Shift-click, a drag, a double- and triple-click.
        const auto w = (float) k.where.getWidth(), h = (float) k.where.getHeight();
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
        rig.keys ({ KeyPress (KeyPress::endKey) });
        rig.typeKeys ("e");
        const int end = rig.juce.getTotalNumChars();
        rig.system ({ end - 1, end }, String::fromUTF8 ("\xc3\xa9"), false);
        same ("an accent held");
        // Letters from another font (Japanese, Chinese) are drawn at their own
        // size, where JUCE's editor squeezed them to its font's old height:
        // the same words, caret and choice, not the same place (0197 layer 5).
        rig.system ({ end, end }, String::fromUTF8 ("\xe3\x81\x8b"), true);
        same ("composing", false);
        rig.system ({ end, end + 1 }, String::fromUTF8 ("\xe5\xae\xb6"), false);
        same ("composed", false);
        // Set from outside, told only when asked.
        rig.juce.setText ("4", false);
        rig.own.setText ("4", false);
        rig.settle();
        same ("set, not told");
        drawnSame ("set");
        rig.juce.setText ("", true);
        rig.own.setText ("", true);
        rig.settle();
        same ("emptied, told");

        // Heard as JUCE's: an editable text box, its name and tip, its words.
        auto* hj = rig.juce.getAccessibilityHandler();
        auto* ho = rig.ownComp().getAccessibilityHandler();
        CHECK (hj != nullptr && ho != nullptr);
        if (hj != nullptr && ho != nullptr)
        {
            CHECK (ho->getRole() == hj->getRole());
            CHECK_EQ (ho->getTitle(), hj->getTitle());
            CHECK_EQ (ho->getHelp(), hj->getHelp());
            CHECK ((ho->getTextInterface() != nullptr) == (hj->getTextInterface() != nullptr));
            rig.juce.setText ("heard words", false);
            rig.own.setText ("heard words", false);
            if (auto* tj = hj->getTextInterface())
                if (auto* to = ho->getTextInterface())
                {
                    CHECK_EQ (to->getTotalNumCharacters(), tj->getTotalNumCharacters());
                    CHECK_EQ (to->getText ({ 0, 5 }), tj->getText ({ 0, 5 }));
                    CHECK_EQ (to->getTextInsertionOffset(), tj->getTextInsertionOffset());
                    to->setSelection ({ 2, 7 });
                    tj->setSelection ({ 2, 7 });
                    CHECK (to->getSelection() == tj->getSelection());
                    CHECK (to->isReadOnly() == tj->isReadOnly());
                }
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

// ---- Layer 6: a window of Kalibre's own ----

namespace
{
// A view that writes down the mouse it's told, the same in either carrier.
struct MouseTold : kf::ui::View
{
    MouseTold (std::string n, StringArray& l) : name (std::move (n)), log (l) {}
    std::string name;
    StringArray& log;
    void say (const char* what, const kf::ui::Mouse& m, bool clicks = false)
    {
        String s = String (what) + " " + String (name) + " " + String (roundToInt (m.position.x)) + "," + String (roundToInt (m.position.y));
        if (clicks) s << " x" << m.clicks << (m.movedSinceDown ? " moved" : "") << " from " << roundToInt (m.downPosition.x) << "," << roundToInt (m.downPosition.y);
        log.add (s);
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

// The same views twice: one tree carried by JUCE (a window on the desktop, off
// the screen, told of the mouse through its peer, as the system tells it), one
// by a kf::ui::Window.
struct TreeOf
{
    StringArray log;
    MouseTold root { "root", log }, a { "a", log }, a1 { "a1", log }, b { "b", log }, p { "p", log }, p1 { "p1", log };
    TreeOf()
    {
        root.add (a);
        a.add (a1);
        root.add (b);
        root.add (p);
        p.add (p1);
        root.setBounds ({ 0, 0, 400, 300 });
        a.setBounds ({ 10, 10, 100, 50 });
        a1.setBounds ({ 5, 5, 20, 20 });
        b.setBounds ({ 50, 30, 100, 50 });
        p.setBounds ({ 200, 100, 80, 80 });
        p1.setBounds ({ 10, 10, 20, 20 });
        p.setInterceptsMouseClicks (false, true);
    }
};
} // namespace

TEST ("ui (0197, layer 6): a window of Kalibre's own sends the mouse where JUCE's sends it, event for event: enter, exit, moves, presses kept, drags, clicks counted, let through, the wheel passed on")
{
    TreeOf juceTree, ownTree;
    StandInWindow window;
    window.setBounds (0, 0, 400, 300);
    uikf::JuceView carrier (juceTree.root);
    window.addAndMakeVisible (carrier);
    carrier.setBounds (0, 0, 400, 300);
    window.addToDesktop (0);
    window.setVisible (true);
    kf::ui::Window own (ownTree.root);
    own.setSize (400, 300);
    auto* peer = window.getPeer();
    CHECK (peer != nullptr);
    if (peer == nullptr) return;

    const ModifierKeys none, left (ModifierKeys::leftButtonModifier);
    const int64 t0 = 3000000000;
    enum Step { move, press, drag, letGo, wheel };
    const std::vector<std::tuple<Step, Point<float>, int>> steps {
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
    for (auto& [step, at, ms] : steps)
    {
        const auto t = t0 + ms;
        const double s = (double) t / 1000.0;
        const kf::draw::Point p { at.x, at.y };
        switch (step)
        {
            case move: peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, at, none, 0, 0, t); own.mouseMove (p, {}, s); break;
            case press: peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, at, left, 0, 0, t); own.mouseDown (p, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), s); break;
            case drag: peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, at, left, 0, 0, t); own.mouseDrag (p, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), s); break;
            case letGo: peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, at, none, 0, 0, t); own.mouseUp (p, {}, s); break;
            case wheel:
            {
                MouseWheelDetails w;
                w.deltaX = 0; w.deltaY = 0.5f; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
                peer->handleMouseWheel (MouseInputSource::InputSourceType::mouse, at, t, w);
                own.wheel (p, kf::ui::Wheel { 0, 0.5f }, {}, s);
                break;
            }
        }
    }
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    std::printf ("    JUCE's: %s\n    Kalibre's: %s\n", juceTree.log.joinIntoString (" | ").toRawUTF8(), ownTree.log.joinIntoString (" | ").toRawUTF8());
    CHECK_EQ (ownTree.log.size(), juceTree.log.size());
    for (int i = 0; i < jmin (ownTree.log.size(), juceTree.log.size()); ++i)
        if (ownTree.log[i] != juceTree.log[i])
        {
            std::printf ("    first apart at %d: JUCE's \"%s\", Kalibre's \"%s\"\n", i, juceTree.log[i].toRawUTF8(), ownTree.log[i].toRawUTF8());
            CHECK (false);
            break;
        }
    window.removeFromDesktop();
}

// A drag within a window, JUCE's DragAndDropContainer's way and Kalibre's own,
// side by side: the same source, targets and steps, the same things told.
TEST ("ui (0197, layer 6): a drag in a window of Kalibre's own is told to the views as JUCE's DragAndDropContainer told them, event for event")
{
    StringArray juceLog, ownLog;
    // JUCE's side: components.
    struct JuceTarget : Component, DragAndDropTarget
    {
        JuceTarget (String n, StringArray& l, String w) : name (n), log (l), wants (w) {}
        String name; StringArray& log; String wants;
        String at (const SourceDetails& d) { return String (d.localPosition.x) + "," + String (d.localPosition.y); }
        bool isInterestedInDragSource (const SourceDetails& d) override { return wants.isEmpty() || d.description.toString() == wants; }
        void itemDragEnter (const SourceDetails& d) override { log.add ("enter " + name + " " + at (d)); }
        void itemDragMove (const SourceDetails& d) override { log.add ("over " + name + " " + at (d)); }
        void itemDragExit (const SourceDetails&) override { log.add ("left " + name); }
        void itemDropped (const SourceDetails& d) override { log.add ("dropped " + d.description.toString() + " on " + name + " " + at (d)); }
    };
    struct JuceSource : Component
    {
        JuceSource (StringArray& l) : log (l) {}
        StringArray& log; String what = "clip";
        void mouseDown (const MouseEvent& e) override { log.add ("down " + e.getPosition().toString()); }
        void mouseDrag (const MouseEvent& e) override
        {
            log.add ("drag " + e.getPosition().toString());
            if (auto* c = DragAndDropContainer::findParentDragContainerFor (this))
                if (! c->isDragAndDropActive() && e.getDistanceFromDragStart() > 3)
                {
                    Image chip (Image::ARGB, 40, 20, true);
                    Point<int> offset (-10, -5);
                    c->startDragging (what, this, ScaledImage (chip), false, &offset);
                }
        }
        void mouseUp (const MouseEvent& e) override { log.add ("up " + e.getPosition().toString()); }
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

    // Kalibre's side: views.
    struct OwnTarget : kf::ui::View, kf::ui::DropTarget
    {
        OwnTarget (String n, StringArray& l, String w) : name (n), log (l), wants (w) {}
        String name; StringArray& log; String wants;
        String at (const kf::ui::DragItem& d) { return String (roundToInt (d.at.x)) + "," + String (roundToInt (d.at.y)); }
        bool interestedInDrag (const kf::ui::DragItem& d) override { return wants.isEmpty() || toJuce (d.description) == wants; }
        void dragEnter (const kf::ui::DragItem& d) override { log.add ("enter " + name + " " + at (d)); }
        void dragMove (const kf::ui::DragItem& d) override { log.add ("over " + name + " " + at (d)); }
        void dragExit (const kf::ui::DragItem&) override { log.add ("left " + name); }
        void dropped (const kf::ui::DragItem& d) override { log.add ("dropped " + toJuce (d.description) + " on " + name + " " + at (d)); }
    };
    struct OwnSource : kf::ui::View
    {
        OwnSource (StringArray& l) : log (l) {}
        StringArray& log; kf::ui::Window* window = nullptr; String what = "clip";
        String at (const kf::ui::Mouse& m) { return String (roundToInt (m.position.x)) + ", " + String (roundToInt (m.position.y)); }
        void mouseDown (const kf::ui::Mouse& m) override { log.add ("down " + at (m)); }
        void mouseDrag (const kf::ui::Mouse& m) override
        {
            log.add ("drag " + at (m));
            const float dx = m.position.x - m.downPosition.x, dy = m.position.y - m.downPosition.y;
            if (! window->isDragging() && std::sqrt (dx * dx + dy * dy) > 3)
                window->startDrag (kal::own (what), *this, std::make_shared<kf::draw::List>(), { 0, 0, 40, 20 }, { -10, -5 });
        }
        void mouseUp (const kf::ui::Mouse& m) override { log.add ("up " + at (m)); }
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

    auto* peer = window.getPeer();
    CHECK (peer != nullptr);
    if (peer == nullptr) return;
    const ModifierKeys none, left (ModifierKeys::leftButtonModifier);
    int64 t = 4000000000;
    auto run = [&] (const std::vector<std::pair<char, Point<float>>>& steps)
    {
        for (auto& [step, at] : steps)
        {
            t += 40;
            const double s = (double) t / 1000.0;
            const kf::draw::Point p { at.x, at.y };
            const auto mods = step == 'u' || step == 'm' ? none : left;
            peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, at, mods, 0, 0, t);
            switch (step)
            {
                case 'm': own.mouseMove (p, {}, s); break;
                case 'd': own.mouseDown (p, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), s); break;
                case 'g': own.mouseDrag (p, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), s); break;
                default: own.mouseUp (p, {}, s); break;
            }
        }
        MessageManager::getInstance()->runDispatchLoopUntil (300);   // JUCE's drag is gone 200 ms after (its timer)
        // Up to 5 s more for it: on CI's busy Mac (Build 883) its timer came later, and
        // the next drag didn't start in JUCE's window while the last was still there.
        for (int i = 0; i < 250 && window.isDragAndDropActive(); ++i)
            MessageManager::getInstance()->runDispatchLoopUntil (20);
    };
    // A clip: over the lanes, into a lane (and the view in it), over the rack (not for clips), back, dropped in the lane.
    run ({ { 'm', { 20, 20 } }, { 'd', { 20, 20 } }, { 'g', { 22, 20 } }, { 'g', { 30, 22 } }, { 'g', { 150, 20 } },
           { 'g', { 150, 70 } }, { 'g', { 130, 70 } }, { 'g', { 350, 70 } }, { 'g', { 360, 80 } }, { 'g', { 160, 75 } }, { 'u', { 160, 75 } } });
    // A plug-in: dropped on the rack.
    source.what = "plugin"; ownSource.what = "plugin";
    run ({ { 'm', { 20, 20 } }, { 'd', { 20, 20 } }, { 'g', { 30, 20 } }, { 'g', { 350, 20 } }, { 'g', { 351, 21 } }, { 'u', { 351, 21 } } });
    // Let go over nothing.
    source.what = "clip"; ownSource.what = "clip";
    run ({ { 'm', { 20, 20 } }, { 'd', { 20, 20 } }, { 'g', { 30, 20 } }, { 'g', { 150, 70 } }, { 'g', { 50, 250 } }, { 'u', { 50, 250 } } });
    MessageManager::getInstance()->runDispatchLoopUntil (400);
    std::printf ("    JUCE's: %s\n    Kalibre's: %s\n", juceLog.joinIntoString (" | ").toRawUTF8(), ownLog.joinIntoString (" | ").toRawUTF8());
    CHECK_EQ (ownLog.size(), juceLog.size());
    for (int i = 0; i < jmin (ownLog.size(), juceLog.size()); ++i)
        if (ownLog[i] != juceLog[i])
        {
            std::printf ("    first apart at %d: JUCE's \"%s\", Kalibre's \"%s\"\n", i, juceLog[i].toRawUTF8(), ownLog[i].toRawUTF8());
            CHECK (false);
            break;
        }
    window.removeFromDesktop();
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
        MessageManager::getInstance()->runDispatchLoopUntil (50);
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
            for (int i = 0; i < 100 && result < 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
            CHECK_EQ (result, 1);
            CHECK_EQ (typed, String ("Verse"));
        }
        for (int i = 0; i < 100 && uikf::askedIn (host) != nullptr; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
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
        auto settle = [] { MessageManager::getInstance()->runDispatchLoopUntil (60); };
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
        MessageManager::getInstance()->runDispatchLoopUntil (50);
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
            MessageManager::getInstance()->runDispatchLoopUntil (100);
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
        MessageManager::getInstance()->runDispatchLoopUntil (100);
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
        for (int ms = 0; ToolBox::open() != nullptr && ms < 2000; ms += 10) MessageManager::getInstance()->runDispatchLoopUntil (10);
        CHECK (Component::getCurrentlyModalComponent() == nullptr);
        CHECK (ToolBox::open() == nullptr);
        w.setVisible (false);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

