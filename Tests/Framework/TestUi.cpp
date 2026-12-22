// kf::ui (stage 5b, layer 2, decision 0197): keys, written and read as JUCE's,
// and views, their children and what's told to their carrier. Against JUCE's
// own KeyPress in Tests/App/TestOwnUi.cpp.

#include "Check.h"
#include "Controls.h"
#include "Menu.h"
#include "Question.h"
#include "TextBox.h"
#include "Ui.h"
#include "Motion.h"

#include <chrono>
#include <limits>

using namespace kf;
using namespace kf::ui;

TEST ("ui (0197, layer 2): keys are written as JUCE writes them, and read back the same")
{
   #if defined (__APPLE__)
    CHECK_EQ (Key ('Z', Modifiers (Modifiers::command | Modifiers::shift)).description().toStdString(), std::string ("shift + command + Z"));
    CHECK_EQ (Key ('K', Modifiers (Modifiers::alt)).description().toStdString(), std::string ("option + K"));
   #else
    CHECK_EQ (Key ('Z', Modifiers (Modifiers::command | Modifiers::shift)).description().toStdString(), std::string ("ctrl + shift + Z"));
    CHECK_EQ (Key ('K', Modifiers (Modifiers::alt)).description().toStdString(), std::string ("alt + K"));
   #endif
    CHECK_EQ (Key (Key::space).description().toStdString(), std::string ("spacebar"));
    CHECK_EQ (Key (Key::left).description().toStdString(), std::string ("cursor left"));
    CHECK_EQ (Key (Key::F1 + 4).description().toStdString(), std::string ("F5"));
    CHECK_EQ (Key (Key::numberPad0 + 3).description().toStdString(), std::string ("numpad 3"));
    CHECK_EQ (Key (Key::numberPadSubtract).description().toStdString(), std::string ("numpad -"));
    CHECK_EQ (Key ('r').description().toStdString(), std::string ("R"));
    CHECK_EQ (Key ('/', {}, U'/').description().toStdString(), std::string ("/"));
    CHECK (! Key().isValid());
    CHECK (Key().description().isEmpty());

    // Every key that has a name, and the letters and digits, with every modifier: read back the same.
    std::vector<int> codes { Key::space, Key::escape, Key::enter, Key::tab, Key::backspace, Key::deleteForward, Key::insert,
                             Key::up, Key::down, Key::left, Key::right, Key::pageUp, Key::pageDown, Key::home, Key::end,
                             Key::play, Key::stop, Key::fastForward, Key::rewind,
                             Key::numberPadAdd, Key::numberPadSubtract, Key::numberPadMultiply, Key::numberPadDivide,
                             Key::numberPadSeparator, Key::numberPadDecimalPoint, Key::numberPadEquals, Key::numberPadDelete };
    for (int i = 0; i < 35; ++i) codes.push_back (Key::F1 + i);
    for (int i = 0; i < 10; ++i) codes.push_back (Key::numberPad0 + i);
    for (char c = 'A'; c <= 'Z'; ++c) codes.push_back (c);
    for (char c = '0'; c <= '9'; ++c) codes.push_back (c);
    for (char c : std::string ("[];',.=-`\\")) codes.push_back (c);
    int checked = 0;
    for (int code : codes)
        for (int m : { 0, (int) Modifiers::shift, (int) Modifiers::command, (int) Modifiers::alt,
                       (int) (Modifiers::command | Modifiers::shift), (int) (Modifiers::ctrl | Modifiers::alt | Modifiers::shift) })
        {
            const Key k (code, Modifiers (m));
            const auto back = Key::fromDescription (k.description());
            // As JUCE reads it: "numpad delete" has "delete" in it, which is found first.
            if (code == Key::numberPadDelete) { CHECK (back.code() == Key::deleteForward); continue; }
            if (! (back.code() == code && back.modifiers() == k.modifiers()))
                std::printf ("    %s read back as %d, %d\n", k.description().toRawUTF8(), back.code(), back.modifiers().flags);
            CHECK (back.code() == code && back.modifiers() == k.modifiers());
            ++checked;
        }
    CHECK (checked > 600);
    // JUCE's other names for the modifiers.
    CHECK (Key::fromDescription ("Ctrl+Shift+T") == Key ('T', Modifiers (Modifiers::ctrl | Modifiers::shift)));
    CHECK (Key::fromDescription ("cmd + option + F12") == Key (Key::F1 + 11, Modifiers (Modifiers::command | Modifiers::alt)));
}

TEST ("ui (0197, layer 2): a key matches as JUCE's does: letters whatever their case, a typed character only if both have one")
{
    CHECK (Key ('a') == Key ('A'));
    CHECK (Key ('a', {}, U'a') == Key ('A'));
    CHECK (Key ('a', {}, U'a') != Key ('A', {}, U'A'));
    CHECK (Key ('S', Modifiers (Modifiers::command)) != Key ('S'));
    CHECK (Key (Key::space) == Key::space);
    CHECK (! (Key (Key::space, Modifiers (Modifiers::shift)) == Key::space));
    CHECK (Key (Key::F1) != Key (Key::F1 + 1));
}

namespace
{
struct Told : Peer
{
    std::vector<std::string> log;
    void placed() override { log.push_back ("bounds"); }
    void shown() override { log.push_back ("visible"); }
    void redraw (draw::Rect r) override { log.push_back ("repaint " + std::to_string ((int) r.w) + "x" + std::to_string ((int) r.h)); }
    void childAdded (View& v, int i) override { log.push_back ("add " + v.title().toStdString() + " at " + std::to_string (i)); }
    void childRemoved (View& v) override { log.push_back ("remove " + v.title().toStdString()); }
    void giveKeys() override { log.push_back ("keys"); keys = true; }
    bool holdsKeys() const override { return keys; }
    void described() override { log.push_back ("described"); }
    void framesWanted() override { log.push_back ("frames"); }
    void cursorChanged() override { log.push_back ("cursor"); }
    bool onScreen() const override { return screen; }
    bool keys = false, screen = true;
};

struct Sized : View
{
    int resizes = 0;
    void resized() override { ++resizes; }
};
}

TEST ("ui (0197, layer 2): a view tells its carrier what changed, and keeps its children in order")
{
    Told told;
    Sized root;
    root.setPeer (&told);
    root.setBounds (0, 0, 200, 100);
    root.setBounds (10, 0, 200, 100);   // moved, not resized
    CHECK_EQ (root.resizes, 1);
    View a, b, c;
    a.describe (Role::button, "A");
    b.describe (Role::button, "B");
    c.describe (Role::slider, "C");
    root.add (a);
    root.add (b);
    root.add (c, 0);
    CHECK (root.children().size() == 3 && root.children()[0] == &c && root.children()[2] == &b);
    CHECK (a.parent() == &root);
    root.repaint();
    root.grabKeyboardFocus();
    CHECK (root.hasKeyboardFocus());
    root.remove (a);
    CHECK (a.parent() == nullptr && root.children().size() == 2);
    root.describe (Role::group, "Root");
    root.describe (Role::group, "Root");   // the same: nothing told
    root.setVisible (false);
    const std::vector<std::string> expected { "bounds", "bounds", "add A at 0", "add B at 1", "add C at 0",
                                              "repaint 200x100", "keys", "remove A", "described", "visible" };
    CHECK (told.log == expected);
    {
        View d;
        root.add (d);
    }   // gone: taken out of its parent
    CHECK (root.children().size() == 2);
}

TEST ("ui (0197, layer 2): a right-click opens a menu, and on the Mac a Ctrl-click too")
{
    CHECK (Modifiers (Modifiers::rightButton).isPopupMenu());
    CHECK (! Modifiers (Modifiers::leftButton).isPopupMenu());
   #if defined (__APPLE__)
    CHECK (Modifiers (Modifiers::leftButton | Modifiers::ctrl).isPopupMenu());
   #else
    CHECK (! Modifiers (Modifiers::leftButton | Modifiers::ctrl).isPopupMenu());
   #endif
}

TEST ("ui (0197, layer 2): a view's pointer, its help, its frames and its italic words reach its carrier and the drawing kept")
{
    View v;
    Told t;
    v.setPeer (&t);
    t.log.clear();
    // The pointer: told once for each change, not for the same again.
    v.setMouseCursor (Cursor::Kind::crosshair);
    v.setMouseCursor (Cursor::Kind::crosshair);
    auto pic = std::make_shared<Cursor::Picture>();
    pic->width = pic->height = 2;
    pic->argb.assign (4, 0xff000000u);
    pic->hotX = 1;
    v.setMouseCursor (Cursor (pic));
    CHECK (v.getMouseCursor().kind == Cursor::Kind::picture && v.getMouseCursor().picture == pic);
    CHECK (Cursor (pic) == Cursor (pic));
    CHECK (! (Cursor (pic) == Cursor (std::make_shared<Cursor::Picture> (*pic))));   // another picture is another cursor
    // A screen reader's description and help, apart (JUCE's description and help text).
    v.describe (Role::slider, "Volume", "The track's level");
    v.setHelp ("Drag up or down");
    CHECK (v.description() == String ("The track's level") && v.help() == String ("Drag up or down"));
    // Each frame: wanted, then not.
    int frames = 0;
    v.onEachFrame ([&] { ++frames; });
    v.eachFrame()();
    v.onEachFrame (nullptr);
    CHECK (frames == 1 && ! v.eachFrame());
    CHECK (t.log == std::vector<std::string> ({ "cursor", "cursor", "described", "described", "frames", "frames" }));
    CHECK (! v.isMouseButtonDown());   // no carrier holding a button down
    v.setPeer (nullptr);

    // Italic words kept and drawn again as they were.
    draw::List kept, again;
    kept.setFont ({ 13.0f, true, true });
    kept.setFont ({ 11.0f, false, true });
    kept.setFont ({ 12.0f, true, false });
    kept.playTo (again);
    CHECK (again.calls.size() == 3);
    CHECK (again.calls[0].a == 3 && again.calls[1].a == 2 && again.calls[2].a == 1);
}

TEST ("ui (0197, layer 2): a view is showing when it and its parents are visible and what carries them is on screen")
{
    Told told;
    Sized root, child;
    CHECK (! root.isShowing());   // carried by nothing
    root.setPeer (&told);
    root.add (child);
    CHECK (root.isShowing());
    CHECK (child.isShowing());    // by its parent's carrier
    root.setVisible (false);
    CHECK (! child.isShowing());
    root.setVisible (true);
    child.setVisible (false);
    CHECK (! child.isShowing());
    child.setVisible (true);
    told.screen = false;          // its window hidden
    CHECK (! root.isShowing());
    CHECK (! child.isShowing());
}

TEST ("motion (0207): a number goes to where it's told over its time, frame by frame, and asks for frames only while it does")
{
    double clock = 1000;
    setMotionClock ([&] { return clock; });
    Told told;
    Sized v;
    v.setPeer (&told);
    {
        Motion m (v);
        const bool reduced = systemReducesMotion();   // this computer's own setting: then it's there at once
        m.to (1.0f, { 100, Timing::Curve::even });
        CHECK (m.isMoving() == ! reduced && v.wantsFrames() == ! reduced);
        if (! reduced)
        {
            CHECK (m.now() == 0.0f);
            clock += 500;                 // a slow start: its time begins with its first frame
            v.frameNow();
            CHECK (m.now() == 0.0f);
            clock += 25;
            v.frameNow();
            CHECK (std::abs (m.now() - 0.25f) < 1.0e-5f);
            m.to (1.0f, { 100, Timing::Curve::even });   // told the same: on as it was
            clock += 25;
            v.frameNow();
            CHECK (std::abs (m.now() - 0.5f) < 1.0e-5f);
            m.to (0.0f, { 100, Timing::Curve::even });   // turned back: from where it is, no jump
            v.frameNow();
            CHECK (std::abs (m.now() - 0.5f) < 1.0e-5f);
            clock += 100;
            v.frameNow();
            CHECK (m.now() == 0.0f && ! m.isMoving() && ! v.wantsFrames());   // exactly there, and no more frames
            const auto before = told.log.size();
            v.frameNow();
            CHECK (told.log.size() == before);   // nothing drawn when nothing moves
        }
    }
    CHECK (! v.wantsFrames());
    v.setPeer (nullptr);
    setMotionClock ({});
}

TEST ("motion (0207): there at once where nobody would see it move, or it's turned off; one taken away while it moves leaves nothing behind")
{
    Told told;
    Sized v;
    Motion hidden (v);
    hidden.to (1.0f);              // carried by nothing
    CHECK (hidden.now() == 1.0f && ! hidden.isMoving());
    v.setPeer (&told);
    told.screen = false;           // its window hidden
    hidden.to (0.0f);
    CHECK (hidden.now() == 0.0f && ! hidden.isMoving());
    told.screen = true;
    setMotionOn (false);
    hidden.to (1.0f);
    CHECK (hidden.now() == 1.0f && ! v.wantsFrames());
    setMotionOn (true);
    {
        Motion short1 (v), other (v);
        other.to (1.0f);
        short1.to (1.0f);
    }
    CHECK (! v.wantsFrames());
    // One that takes another away as it steps.
    auto second = std::make_unique<Motion> (v);
    Motion first (v, 0.0f, [&] { second.reset(); });
    first.to (1.0f);
    if (second != nullptr) second->to (1.0f);   // gone already where the system has movement turned off
    if (first.isMoving()) { v.frameNow(); CHECK (second == nullptr); }
    first.jump (0.0f);
    CHECK (! v.wantsFrames());
    v.setPeer (nullptr);
    // How each curve goes: from 0 to 1, never back.
    for (auto c : { Timing::Curve::settle, Timing::Curve::both, Timing::Curve::even })
    {
        CHECK (eased (c, 0) == 0.0f && eased (c, 1) == 1.0f && eased (c, 2) == 1.0f && eased (c, -1) == 0.0f);
        float last = 0;
        for (int i = 1; i <= 50; ++i) { const float now = eased (c, i / 50.0); CHECK (now >= last); last = now; }
    }
}

TEST ("motion (0207): a list's rows, known by their keys, slide to their new places and a new one fades in; told the ordinary way they're there at once")
{
    struct Names : ListBoxModel
    {
        std::vector<int> all { 1, 2, 3, 4 };
        int getNumRows() override { return (int) all.size(); }
        void paintListBoxItem (int, draw::Canvas&, int, int, bool) override {}
        std::uint64_t rowKey (int row) override { return (std::uint64_t) all[(size_t) row]; }
    } names;
    double clock = 1000;
    setMotionClock ([&] { return clock; });
    Told told;
    View root;
    root.setPeer (&told);
    root.setLively (true);
    ListBox list ({}, &names);
    list.setRowHeight (20);
    root.add (list);
    list.setVisible (true);
    root.setBounds (0, 0, 100, 200);
    list.setBounds (0, 0, 100, 200);
    list.updateContent();
    const auto y = [&] (int row) { return (int) list.listRowView (row)->bounds().y; };
    const auto frame = [&] { root.frameNow(); list.frameNow(); };
    names.all = { 9, 1, 2, 3, 4 };
    list.rowsChanged();
    if (! systemReducesMotion())
    {
        frame();
        CHECK (y (0) == 0 && y (1) == 0 && y (4) == 60);   // the new one in its place; the rest where they were
        clock += 90;
        frame();
        CHECK (y (1) > 0 && y (1) < 20 && y (4) > 60 && y (4) < 80);
        clock += 500;
        frame();
    }
    CHECK (y (1) == 20 && y (4) == 80);
    CHECK (! list.wantsFrames());
    // One taken away: those after it close up.
    names.all = { 9, 1, 3, 4 };
    list.rowsChanged();
    if (! systemReducesMotion()) { frame(); CHECK (y (1) == 20 && y (2) == 60); clock += 500; frame(); }
    CHECK (y (2) == 40 && ! list.wantsFrames());
    // The same again, and another list altogether.
    list.rowsChanged();
    CHECK (! list.wantsFrames());
    names.all = { 4, 3, 9 };
    list.updateContent();
    CHECK (! list.wantsFrames() && y (0) == 0 && y (2) == 40);
    // With movement turned off, there at once.
    setMotionOn (false);
    names.all = { 7, 4, 3, 9 };
    list.rowsChanged();
    CHECK (! list.wantsFrames() && y (0) == 0 && y (3) == 60);
    setMotionOn (true);
    list.setModel (nullptr);
    root.setPeer (nullptr);
    setMotionClock ({});
}

TEST ("ui (0197, layer 3): a menu keeps JUCE's rules: no separator first or twice running, an empty submenu greyed, separators not counted")
{
    Menu m;
    m.addSeparator();                       // first: left out
    CHECK (m.isEmpty());
    int done = 0;
    m.addItem ("Cut", [&] { ++done; });
    m.addSeparator();
    m.addSeparator();                       // twice running: once
    m.addItem (7, "Paste", false, true);
    m.addSectionHeader ("Colours");
    Menu empty;
    m.addSubMenu ("Nothing", empty);        // nothing in it: greyed
    Menu some;
    some.addItem (9, "Red");
    m.addSubMenu ("Some", some);
    m.addSubMenu ("Off", some, false);
    CHECK_EQ (m.items().size(), (size_t) 7);
    CHECK_EQ (m.getNumItems(), 6);
    CHECK (! m.items()[4].enabled);
    CHECK (m.items()[5].enabled);
    CHECK (! m.items()[6].enabled);
    CHECK (m.find (9) != nullptr && m.find (9)->text == "Red");
    CHECK (m.find (7) != nullptr && ! m.find (7)->enabled && m.find (7)->ticked);
    CHECK (m.find (0) == nullptr);
    CHECK (m.find (8) == nullptr);
    m.items()[0].action();
    CHECK_EQ (done, 1);
    const auto said = m.describe();
    CHECK_EQ (said.size(), (size_t) 9);
    CHECK_EQ (said[1], String ("-"));
    CHECK_EQ (said[2], String ("Paste [ticked] [greyed] =7"));
    CHECK_EQ (said[3], String ("# Colours"));
    CHECK_EQ (said[6], String ("Some > Red =9"));
    m.clear();
    CHECK (m.isEmpty());
}

TEST ("ui (0197, layer 3): a question holds its fields and buttons, gives back what was typed, chosen and ticked, and closes only once asked")
{
    using kf::ui::Question;
    Question q ("Track Delay", "Milliseconds.");
    q.addText ("ms", "12", "Delay")
     .addChoice ("Scale", { "Major", "Minor" }, "Scale", 1)
     .addTick ("Record the Tail", true)
     .addButton ("OK", 1, Question::Key::returnKey)
     .addButton ("Cancel", 0, Question::Key::escapeKey);
    q.setEnabled (1, false);
    const std::vector<kf::String> wanted { "Track Delay: Milliseconds.", "text ms = 12 (Delay)", "choice Scale: Major|Minor = 1 (Scale)",
                                           "tick Record the Tail [on]", "button OK =1 (return) [greyed]", "button Cancel =0 (escape)" };
    CHECK (q.describe() == wanted);
    CHECK_EQ (q.text ("ms"), kf::String ("12"));
    CHECK_EQ (q.chosen ("Scale"), 1);
    CHECK (q.ticked ("Record the Tail"));
    q.setText ("ms", "-5");
    q.choose ("Scale", 0);
    q.tick ("Record the Tail", false);
    CHECK_EQ (q.text ("ms"), kf::String ("-5"));
    CHECK_EQ (q.chosen ("Scale"), 0);
    CHECK (! q.ticked ("Record the Tail"));
    CHECK_EQ (q.text ("none"), kf::String());
    CHECK_EQ (q.chosen ("none"), -1);
    CHECK (! q.ticked ("Scale"));   // a field of another kind isn't found

    int closedWith = -1;
    const auto close = q.closer();
    close (3);
    CHECK_EQ (closedWith, -1);   // not asked yet: nothing
    q.setCloser ([&] (int r) { closedWith = r; });
    close (3);
    CHECK_EQ (closedWith, 3);
    const Question copy = q;     // a copy closes the same question
    copy.closer() (4);
    CHECK_EQ (closedWith, 4);
}

TEST ("ui (0197, layer 4): a button clicks as JUCE's: down and up on it, not when let go off it, greyed never; a toggle and a radio group as JUCE's")
{
    View parent;
    parent.setBounds (0, 0, 300, 40);
    Button a ("A"), b ("B"), c ("C");
    std::vector<std::string> said;
    for (auto* x : { &a, &b, &c })
    {
        x->setBounds (0, 0, 80, 28);
        parent.add (*x);
        x->onClick = [&said, x] { said.push_back ("click " + x->getButtonText().toStdString() + (x->getToggleState() ? " on" : " off")); };
    }
    auto at = [] (float x, float y) { Mouse m; m.position = { x, y }; m.mods = Modifiers (Modifiers::leftButton); return m; };
    auto clickAt = [&] (Button& x, float upX)
    {
        x.mouseEnter (at (10, 10));
        x.mouseDown (at (10, 10));
        x.mouseDrag (at (upX, 10));
        x.mouseUp (at (upX, 10));
        x.mouseExit (at (upX, 10));
    };
    clickAt (a, 20);
    CHECK_EQ (said.size(), (size_t) 1);
    clickAt (a, 200);   // let go off it
    CHECK_EQ (said.size(), (size_t) 1);
    a.setEnabled (false);
    clickAt (a, 20);
    CHECK_EQ (said.size(), (size_t) 1);
    parent.setEnabled (false);   // a parent greyed greys its children
    a.setEnabled (true);
    CHECK (! a.isEnabled());
    parent.setEnabled (true);
    CHECK (a.isEnabled());

    // A toggle: on, off; set by the code, as clicked only when asked.
    said.clear();
    a.setClickingTogglesState (true);
    CHECK_EQ (a.tickState(), 0);
    clickAt (a, 20);
    clickAt (a, 20);
    CHECK_EQ (said.size(), (size_t) 2);
    if (said.size() == 2) { CHECK_EQ (said[0], std::string ("click A on")); CHECK_EQ (said[1], std::string ("click A off")); }
    a.setToggleState (true, false);
    CHECK_EQ (said.size(), (size_t) 2);
    a.setToggleState (false, true);
    CHECK_EQ (said.size(), (size_t) 3);
    CHECK (a.role() == Role::button);   // JUCE's: a button that toggles is a button with a tick

    // A radio group: one on; the one turned off told first, then the one clicked.
    said.clear();
    for (auto* x : { &a, &b, &c }) { x->setClickingTogglesState (true); x->setRadioGroupId (5); }   // JUCE's: a click turns one on only if it toggles
    CHECK (a.role() == Role::radio);
    clickAt (a, 20);
    clickAt (c, 20);
    CHECK (! a.getToggleState() && ! b.getToggleState() && c.getToggleState());
    CHECK_EQ (said.size(), (size_t) 3);
    if (said.size() == 3)
    {
        CHECK_EQ (said[0], std::string ("click A on"));
        CHECK_EQ (said[1], std::string ("click A off"));
        CHECK_EQ (said[2], std::string ("click C on"));
    }
    clickAt (c, 20);   // already on: still a click, as JUCE's
    CHECK_EQ (said.size(), (size_t) 4);

    // What's tied to it hears first; a screen reader's toggle sets it as a click.
    std::vector<std::string> order;
    Button t ("T");
    t.setClickingTogglesState (true);
    t.clickHeard = [&] { order.push_back ("heard"); };
    t.onClick = [&] { order.push_back ("click"); };
    CHECK (t.toggle());
    CHECK (t.getToggleState());
    CHECK_EQ (order.size(), (size_t) 2);
    if (order.size() == 2) { CHECK_EQ (order[0], std::string ("heard")); CHECK_EQ (order[1], std::string ("click")); }
    // A button's title is its words unless it's given one.
    CHECK_EQ (t.title().toStdString(), std::string ("T"));
    t.setTitle ("Toggle");
    t.setButtonText ("U");
    CHECK_EQ (t.title().toStdString(), std::string ("Toggle"));
}

TEST ("ui (0197, layer 4): a tick box ticks and unticks when clicked, and a screen reader hears a toggle, as JUCE's ToggleButton")
{
    TickBox t ("Send Clock");
    t.setBounds (0, 0, 200, 24);
    CHECK (t.role() == Role::toggle);
    CHECK_EQ (t.tickState(), 0);
    int heard = 0;
    t.onClick = [&] { ++heard; };
    Mouse m;
    m.position = { 8, 12 };
    m.mods = Modifiers (Modifiers::leftButton);
    t.mouseDown (m);
    t.mouseUp (m);
    CHECK (t.getToggleState());
    CHECK_EQ (t.tickState(), 1);
    t.mouseDown (m);
    t.mouseUp (m);
    CHECK (! t.getToggleState());
    CHECK_EQ (heard, 2);
}

TEST ("ui (0197, layer 4): a slider maps, snaps, drags, resets, wheels and keys by JUCE's Slider's rules")
{
    // The range: an interval to snap to, a skew from a middle value (the mixer's fader), as JUCE's NormalisableRange.
    ValueRange r;
    r.start = -60;
    r.end = 6;
    r.interval = 0.1;
    r.setSkewForCentre (-12.0);
    CHECK (std::abs (r.convertFrom0to1 (0.5) - -12.0) < 1e-9);
    CHECK (std::abs (r.convertTo0to1 (-12.0) - 0.5) < 1e-9);
    CHECK (std::abs (r.snapToLegalValue (-3.04) - -3.0) < 1e-9);
    CHECK_EQ (r.snapToLegalValue (100.0), 6.0);

    Slider s (Slider::Style::linearHorizontal, Slider::TextBox::none);
    s.setBounds (0, 0, 120, 20);
    s.setRange (0, 100, 1);
    std::vector<std::string> said;
    s.onValueChange = [&] { said.push_back ("value " + s.getTextFromValue (s.getValue()).toStdString()); };
    s.onDragStart = [&] { said.push_back ("start"); };
    s.onDragEnd = [&] { said.push_back ("end"); };
    // Its track stops short of its ends by the thumb's radius (no Look: JUCE's LookAndFeel_V2's, 9 here).
    CHECK_EQ (s.sliderArea().x, 9.0f);
    CHECK_EQ (s.sliderArea().w, 102.0f);
    Mouse m;
    m.mods = Modifiers (Modifiers::leftButton);
    auto at = [&] (float x) { m.position = { x, 10 }; return m; };
    s.mouseDown (at (60));      // a linear slider jumps to the pointer
    s.mouseDrag (at (500));     // and stops at its end
    s.mouseUp (at (500));
    CHECK_EQ (s.getValue(), 100.0);
    CHECK_EQ (said.size(), (size_t) 4);
    if (said.size() == 4)
    {
        CHECK_EQ (said[0], std::string ("start"));
        CHECK_EQ (said[1], std::string ("value 50"));
        CHECK_EQ (said[2], std::string ("value 100"));
        CHECK_EQ (said[3], std::string ("end"));
    }
    // Double-click, or Option-click: back to its default, a gesture of its own.
    said.clear();
    s.setDoubleClickReturnValue (true, 25.0);
    s.mouseDoubleClick (at (10));
    CHECK_EQ (s.getValue(), 25.0);
    s.setValue (80, Slider::Notify::none);
    Mouse alt = at (10);
    alt.mods = Modifiers (Modifiers::leftButton | Modifiers::alt);
    s.mouseDown (alt);
    s.mouseUp (alt);
    CHECK_EQ (s.getValue(), 25.0);
    // The wheel: a notch moves 15% of the way, at least a step; the same moment twice, once.
    s.setValue (50, Slider::Notify::none);
    Wheel w;
    w.deltaY = 1.0f;
    m.time = 1.0;
    m.mods = {};   // JUCE's: not while a button's held
    s.mouseWheel (m, w);
    s.mouseWheel (m, w);
    CHECK_EQ (s.getValue(), 65.0);
    // The arrow keys: a step each, none with a modifier held.
    CHECK (s.keyPressed (Key (Key::up)));
    CHECK (! s.keyPressed (Key (Key::up, Modifiers (Modifiers::shift))));
    CHECK_EQ (s.getValue(), 66.0);
    // A knob: up and to the right, 250 points for the whole range.
    Slider k (Slider::Style::rotaryHorizontalVerticalDrag, Slider::TextBox::none);
    k.setBounds (0, 0, 40, 40);
    k.setRange (0, 1, 0);
    m.position = { 20, 20 };
    k.mouseDown (m);
    m.position = { 45, -5 };   // 25 right and 25 up: 50 of 250
    k.mouseDrag (m);
    k.mouseUp (m);
    CHECK (std::abs (k.getValue() - 0.2) < 1e-9);
    // Its words: a suffix, decimals from the interval; read back as JUCE's.
    Slider f (Slider::Style::linearVertical, Slider::TextBox::below);
    f.setRange (-60, 6, 0.1);
    f.setTextValueSuffix (" dB");
    f.setValue (-3.26, Slider::Notify::none);
    CHECK_EQ (f.boxText().toStdString(), std::string ("-3.3 dB"));
    CHECK_EQ (f.getValueFromText ("+4.5 dB"), 4.5);
    CHECK (f.role() == Role::slider);
    CHECK (f.number().has_value() && f.number()->step == 0.1);
}

TEST ("ui (0197, layer 4): a scroll bar held beside its thumb goes a page at once, then again after 400 ms and every 40 ms, until let go, as JUCE's")
{
    ScrollBar bar (true);
    bar.setVisible (true);
    bar.setBounds (0, 0, 10, 200);
    bar.setRangeLimits (0, 10000, ScrollBar::Notify::none);
    bar.setCurrentRange (0, 100, ScrollBar::Notify::none);
    CHECK (bar.isVisible());
    int told = 0;
    struct Counter : ScrollBar::Listener { int* n; void scrollBarMoved (ScrollBar*, double) override { ++*n; } } counter;
    counter.n = &told;
    bar.addListener (&counter);
    Mouse m;
    m.mods = Modifiers (Modifiers::leftButton);
    m.position = { 5, 190 };   // below the thumb
    const auto downAt = std::chrono::steady_clock::now();
    bar.mouseDown (m);
    CHECK_EQ (bar.getCurrentRangeStart(), 100.0);   // a page at once
    messages::runDispatchLoopUntil (300);
    // Not yet again: checked only if the 300 ms wait really ended before JUCE's 400
    // (CI's busy Mac ran it past, and the page came, rightly: Build of 20d27c2).
    if (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - downAt).count() < 390.0)
        CHECK_EQ (bar.getCurrentRangeStart(), 100.0);
    // Then after 400 ms, and every 40: three more pages by about 480 ms. Waited
    // for, not counted at a set time: CI's busy Mac fires timers late.
    for (int i = 0; i < 150 && bar.getCurrentRangeStart() < 400.0; ++i) messages::runDispatchLoopUntil (20);
    const auto took = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - downAt).count();
    const double after = bar.getCurrentRangeStart();
    CHECK (after >= 400.0);
    CHECK (took >= 400.0);   // never before JUCE's 400 ms
    bar.mouseUp (m);
    messages::runDispatchLoopUntil (200);
    CHECK_EQ (bar.getCurrentRangeStart(), after);   // let go: no more
    CHECK (told >= 3);   // each move told, a moment later
    // The thumb dragged: the range moves by the pixels' share of what's left.
    bar.setCurrentRange (0, 100, ScrollBar::Notify::none);
    m.position = { 5, 1 };
    bar.mouseDown (m);
    m.position = { 5, 51 };
    bar.mouseDrag (m);
    bar.mouseUp (m);
    CHECK (std::abs (bar.getCurrentRangeStart() - 50.0 * 9900.0 / (200.0 - bar.thumbLength())) < 1e-6);
    // All of it seen: hidden (it auto-hides), unless asked not to.
    bar.setCurrentRange (0, 10000, ScrollBar::Notify::none);
    CHECK (! bar.isVisible());
    bar.setAutoHide (false);
    CHECK (bar.isVisible());
}

TEST ("ui (0197, layer 4): a list's chosen rows are kept as runs, added, taken out and counted as JUCE's SparseSet")
{
    RowSet s;
    CHECK (s.isEmpty());
    s.addRange (2, 5);
    s.addRange (8, 10);
    s.addRange (5, 6);   // touching: one run
    CHECK_EQ ((int) s.ranges().size(), 2);
    CHECK_EQ (s.size(), 6);
    CHECK_EQ (s[0], 2);
    CHECK_EQ (s[3], 5);
    CHECK_EQ (s[4], 8);
    CHECK_EQ (s[6], 0);   // past the end
    CHECK (s.contains (5) && ! s.contains (6) && s.contains (9) && ! s.contains (10));
    s.removeRange (3, 9);
    CHECK_EQ (s.size(), 2);
    CHECK (s.contains (2) && s.contains (9) && ! s.contains (3) && ! s.contains (8));
    s.addRange (0, 100);
    CHECK_EQ ((int) s.ranges().size(), 1);
    s.removeRange (50, std::numeric_limits<int>::max());
    CHECK_EQ (s.size(), 50);
    CHECK_EQ (s.last(), 49);
}

namespace
{
struct TypedInto : Told
{
    std::vector<std::string> said;
    std::vector<std::string> menu;
    std::function<void (int)> answer;
    void textSaid() override { said.push_back ("text"); }
    void showMenu (const Menu& m, const MenuShape&, std::function<void (int)> a) override
    {
        menu.clear();
        for (auto& i : m.items()) menu.push_back (i.isSeparator() ? "-" : i.text.toStdString() + (i.enabled ? "" : " (greyed)"));
        answer = std::move (a);
    }
};

Key typed (char32_t c) { return Key ((int) c, {}, c); }
}

TEST ("ui (0197, layer 5): a text box types, moves its caret, chooses, deletes and undoes by JUCE's TextEditor's keys")
{
    TextBox box;
    TypedInto peer;
    box.setPeer (&peer);
    box.setBounds (0, 0, 300, 24);
    box.grabKeyboardFocus();
    std::vector<std::string> told;
    box.onTextChange = [&] { told.push_back ("change " + box.getText().toStdString()); };
    box.onReturnKey = [&] { told.push_back ("return"); };
    box.onEscapeKey = [&] { told.push_back ("escape"); };
    for (char32_t c : std::u32string (U"hello world")) CHECK (box.keyPressed (typed (c)));
    CHECK_EQ (box.getText().toStdString(), std::string ("hello world"));
    CHECK_EQ (box.getCaretPosition(), 11);
    messages::runDispatchLoopUntil (20);
    CHECK_EQ ((int) told.size(), 11);   // told after each, a moment later
    CHECK_EQ (told.back(), std::string ("change hello world"));
    told.clear();

    // Alt (Ctrl on Windows and Linux) moves by words; Shift chooses.
    CHECK (box.keyPressed (Key (Key::left, Modifiers::alt)));
    CHECK_EQ (box.getCaretPosition(), 6);
    CHECK (box.keyPressed (Key (Key::left, Modifiers::alt | Modifiers::shift)));
    CHECK_EQ (box.getHighlightedRegion().start, 0);
    CHECK_EQ (box.getHighlightedRegion().end, 6);
    CHECK_EQ (box.getHighlightedText().toStdString(), std::string ("hello "));
    // Typing replaces what's chosen.
    CHECK (box.keyPressed (typed (U'J')));
    CHECK_EQ (box.getText().toStdString(), std::string ("Jworld"));
    CHECK_EQ (box.getCaretPosition(), 1);
    // Backspace, Delete; Home and End.
    CHECK (box.keyPressed (Key (Key::backspace)));
    CHECK_EQ (box.getText().toStdString(), std::string ("world"));
    CHECK (box.keyPressed (Key (Key::deleteForward)));
    CHECK_EQ (box.getText().toStdString(), std::string ("orld"));
    CHECK (box.keyPressed (Key (Key::end)));
    CHECK_EQ (box.getCaretPosition(), 4);
    CHECK (box.keyPressed (Key (Key::home, Modifiers::shift)));
    CHECK_EQ (box.getHighlightedRegion().length(), 4);

    // Undo goes back a step at a time: a key moving the caret begins a new
    // one; typing and deleting without a pause are one (as JUCE's).
    CHECK (box.keyPressed (Key ('Z', Modifiers::command)));
    CHECK_EQ (box.getText().toStdString(), std::string ("hello world"));
    CHECK (box.keyPressed (Key ('Z', Modifiers::command)));
    CHECK_EQ (box.getText().toStdString(), std::string (""));
    CHECK (! box.undo());   // nothing left
    CHECK (box.keyPressed (Key ('Z', Modifiers::command | Modifiers::shift)));
    CHECK_EQ (box.getText().toStdString(), std::string ("hello world"));
    // A pause of a fifth of a second begins a new step.
    box.selectAll();
    for (char32_t c : std::u32string (U"ab")) box.keyPressed (typed (c));
    messages::runDispatchLoopUntil (1500);   // the 350 ms check finds the pause (room for slow CI's Mac, which missed it at 400)
    box.keyPressed (typed (U'c'));
    CHECK (box.keyPressed (Key ('Y', Modifiers::command)) && box.getText() == "abc");   // nothing to redo
    CHECK (box.undo());
    CHECK_EQ (box.getText().toStdString(), std::string ("ab"));
    CHECK (box.undo());
    CHECK_EQ (box.getText().toStdString(), std::string ("hello world"));
    box.setText ("world", false);

    // Copy and paste through the clipboard.
    box.selectAll();
    CHECK (box.keyPressed (Key ('C', Modifiers::command)));
    CHECK_EQ (clipboard().text().toStdString(), std::string ("world"));
    CHECK (box.keyPressed (Key (Key::end)));
    CHECK (box.keyPressed (Key ('V', Modifiers::command)));
    CHECK_EQ (box.getText().toStdString(), std::string ("worldworld"));

    // Return and Escape are told, and taken.
    messages::runDispatchLoopUntil (20);
    told.clear();
    CHECK (box.keyPressed (Key (Key::enter)));
    CHECK (box.keyPressed (Key (Key::escape)));
    messages::runDispatchLoopUntil (20);
    CHECK (told == std::vector<std::string> ({ "return", "escape" }));
    // A key it has no use for goes on.
    CHECK (! box.keyPressed (Key (Key::F1)));
    box.setPeer (nullptr);
}

TEST ("ui (0197, layer 5): a text box keeps to its restrictions, its words are found by the mouse, and its menu is JUCE's")
{
    TextBox box;
    TypedInto peer;
    box.setPeer (&peer);
    box.setBounds (0, 0, 200, 24);
    box.grabKeyboardFocus();
    box.setInputRestrictions (5, "0123456789");
    box.insertTextAtCaret ("12a34567");
    CHECK_EQ (box.getText().toStdString(), std::string ("12345"));
    box.keyPressed (typed (U'9'));
    CHECK_EQ (box.getText().toStdString(), std::string ("12345"));   // full

    // The plain measure: each character 0.6 of the font's height, after the border (1) and indent (4).
    box.setInputRestrictions (0);
    box.setText ("one two", false);
    const float w = box.getFont().height * 0.6f;
    Mouse m;
    m.mods = Modifiers (Modifiers::leftButton);
    m.position = { 5.0f + w * 2.2f, 10.0f };
    box.mouseDown (m);
    box.mouseUp (m);
    CHECK_EQ (box.getCaretPosition(), 2);
    m.clicks = 2;
    box.mouseDoubleClick (m);
    CHECK_EQ (box.getHighlightedText().toStdString(), std::string ("one"));
    // Past the end, the end.
    m.clicks = 1;
    m.position = { 190.0f, 10.0f };
    box.mouseDown (m);
    CHECK_EQ (box.getCaretPosition(), 7);

    // A right-click: JUCE's menu, Undo greyed until there's something to undo.
    m.mods = Modifiers (Modifiers::rightButton);
    box.mouseDown (m);
    CHECK (peer.menu == std::vector<std::string> ({ "Cut", "Copy (greyed)", "Paste", "Delete", "-", "Select All", "-", "Undo (greyed)", "Redo (greyed)" }));
    peer.answer (0x1006);   // Select All
    CHECK_EQ (box.getHighlightedRegion().length(), 7);
    // Read only: nothing typed, only copied and chosen.
    box.setReadOnly (true);
    CHECK (! box.keyPressed (typed (U'x')));
    CHECK (box.keyPressed (Key ('A', Modifiers::command)));
    CHECK_EQ (box.getText().toStdString(), std::string ("one two"));
    CHECK (! box.takesTyping());
    box.setPeer (nullptr);
}

#include "QuestionView.h"

TEST ("ui (0197, layer 6): a question's window of Kalibre's own answers once, with what was typed, chosen and ticked, by its buttons, its keys or the question's closer")
{
    using kf::ui::Question;
    Question q ("Give To", "The tracks to give the notes to.");
    q.addText ("name", "Strings").addChoice ("Scale", { "Major", "Minor" }, "Scale", 0).addTick ("Keep", false)
     .addTicks ("Tracks", { "Violins", "Violas", "Cellos" }, 3, 300)
     .addButton ("Give", 1, Question::Key::returnKey).addButton ("Cancel", 0, Question::Key::escapeKey);
    kf::ui::QuestionView w (q, 1440, 900);
    CHECK_EQ (w.buttonCount(), 2);
    CHECK (w.firstTextBox() == w.textBox ("name"));
    CHECK (w.textBox ("none") == nullptr);
    std::vector<int> answers;
    w.onAnswer = [&] (int r) { answers.push_back (r); };
    w.textBox ("name")->setText ("Low Strings", false);
    w.choice ("Scale")->setSelectedItemIndex (1, kf::ui::ComboBox::Notify::none);
    w.tick ("Keep")->setToggleState (true, false);
    const auto a = w.answered();
    CHECK_EQ (a.text ("name"), kf::String ("Low Strings"));
    CHECK_EQ (a.chosen ("Scale"), 1);
    CHECK (a.ticked ("Keep"));
    CHECK_EQ (q.text ("name"), kf::String ("Strings"));   // the question asked is untouched

    // Escape: its button's key, answered once however often it's told.
    CHECK (w.keyPressed (kf::ui::Key (kf::ui::Key::escape)));
    kf::messages::runDispatchLoopUntil (50);   // a button clicked by its key is clicked a moment later, as JUCE's
    w.answer (5);
    w.question().closer() (6);
    CHECK (answers == std::vector<int> { 0 });
    CHECK (w.isAnswered());

    // A panel's own button closes it, through the question's closer.
    kf::ui::QuestionView v (q, 1440, 900);
    int got = -1;
    v.onAnswer = [&] (int r) { got = r; };
    q.closer() (7);
    CHECK_EQ (got, 7);
}

// Found in the UAT of 21 December: a question's narrowest letter was sought a byte at a
// time, so "Licences\xe2\x80\xa6" in About Kalibre asked for the width of a third of a letter,
// which Core Text has none of, and Kalibre crashed. Every letter is measured whole.
TEST ("ui (UAT 21 December): a question whose words have letters of more than a byte (an ellipsis, an accent, an emoji) is measured in whole letters")
{
    struct Spy : kf::draw::Measurer
    {
        kf::draw::Measurer& plain;
        std::vector<std::string> broken;
        int asked = 0;
        Spy (kf::draw::Measurer& m) : plain (m) {}
        static bool whole (const std::string& t)
        {
            for (size_t i = 0; i < t.size();)
            {
                const auto c = (unsigned char) t[i];
                const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
                if (n == 0 || i + n > t.size()) return false;
                for (size_t k = 1; k < n; ++k) if (((unsigned char) t[i + k] >> 6) != 2) return false;
                i += n;
            }
            return true;
        }
        kf::draw::LineLayout layOut (const kf::String& t, kf::draw::Font f) override
        {
            ++asked;
            if (! whole (t.toStdString())) broken.push_back (t.toStdString());
            return plain.layOut (t, f);
        }
    };
    Spy spy (kf::draw::measurer());
    kf::draw::setMeasurer (&spy);
    kf::ui::Question q ("Caf\xc3\xa9", "Its own licence: Licences\xe2\x80\xa6 shows them all, \xf0\x9f\x8e\xb9 included, whatever the song\xe2\x80\x99s name is.");
    q.addText ("name", "Cor anglais \xe2\x80\x93 t\xc3\xaante", "Nom\xc2\xa0:").addButton ("Licences\xe2\x80\xa6", 2).addButton ("OK", 1, kf::ui::Question::Key::returnKey);
    { kf::ui::QuestionView w (q, 1440, 900); CHECK_EQ (w.buttonCount(), 2); }
    kf::draw::setMeasurer (nullptr);
    CHECK (spy.asked > 0);
    CHECK_EQ ((int) spy.broken.size(), 0);
}

// A knob's angles as JUCE's Slider has them (pi * 1.2f in floats): worked out in
// doubles they differed in the last bit, and on Windows and Linux a pan knob at
// its centre drew no dot where JUCE's drew one (CI, 13 December).
TEST ("ui (0197, layer 4): a knob turns through JUCE's angles, to the bit")
{
    using namespace kf::ui;
    struct Angles : Look
    {
        float start = 0, end = 0;
        void drawButton (kf::draw::Canvas&, const Button&, bool, bool) override {}
        float buttonWidth (const Button&, float h) override { return h; }
        void drawTickBox (kf::draw::Canvas&, const TickBox&, bool, bool) override {}
        void drawLinearSlider (kf::draw::Canvas&, const Slider&, kf::draw::Rect, float) override {}
        void drawRotarySlider (kf::draw::Canvas&, const Slider&, kf::draw::Rect, float, float s, float e) override { start = s; end = e; }
        void drawSliderValue (kf::draw::Canvas&, const Slider&, kf::draw::Rect, const kf::String&) override {}
        TextEditStyle sliderTyping (const Slider&) override { return {}; }
        void drawComboBox (kf::draw::Canvas&, const ComboBox&, bool) override {}
        void drawComboBoxText (kf::draw::Canvas&, const ComboBox&, kf::draw::Rect, const kf::String&, bool) override {}
        void drawLabel (kf::draw::Canvas&, const Label&) override {}
        void drawScrollbar (kf::draw::Canvas&, const ScrollBar&, kf::draw::Rect, bool, int, int, bool, bool) override {}
    } angles;
    auto* before = look();
    setLook (&angles);
    Slider knob (Slider::Style::rotaryHorizontalVerticalDrag, Slider::TextBox::none);
    knob.setBounds ({ 0, 0, 40, 40 });
    kf::draw::List drawn;
    knob.paint (drawn);
    setLook (before);
    const float pi = 3.14159265358979323846f;   // JUCE's MathConstants<float>::pi
    CHECK (angles.start == pi * 1.2f);
    CHECK (angles.end == pi * 2.8f);
}

// A view's own look, for it and what it holds (JUCE's Component::setLookAndFeel),
// so a window can keep its own colours inside Kalibre's (Instant Virtual
// Instrument's, stage 6, 0199 layer 4).
TEST ("ui (0199, layer 4): a view's own look draws it and what it holds, the nearest one up, else the app's")
{
    using namespace kf::ui;
    struct Counting : Look
    {
        int buttons = 0, values = 0, themes = 0;
        void drawButton (kf::draw::Canvas&, const Button&, bool, bool) override { ++buttons; }
        float buttonWidth (const Button&, float) override { return 77.0f; }
        void drawTickBox (kf::draw::Canvas&, const TickBox&, bool, bool) override {}
        void drawLinearSlider (kf::draw::Canvas&, const Slider&, kf::draw::Rect, float) override {}
        void drawRotarySlider (kf::draw::Canvas&, const Slider&, kf::draw::Rect, float, float, float) override {}
        void drawSliderValue (kf::draw::Canvas&, const Slider&, kf::draw::Rect, const kf::String&) override { ++values; }
        TextEditStyle sliderTyping (const Slider&) override { return {}; }
        void drawComboBox (kf::draw::Canvas&, const ComboBox&, bool) override {}
        void drawComboBoxText (kf::draw::Canvas&, const ComboBox&, kf::draw::Rect, const kf::String&, bool) override {}
        void drawLabel (kf::draw::Canvas&, const Label&) override {}
        void drawScrollbar (kf::draw::Canvas&, const ScrollBar&, kf::draw::Rect, bool, int, int, bool, bool) override {}
    } app, window, inner;
    struct Told : View
    {
        int told = 0;
        void themeChanged() override { ++told; }
    };

    auto* before = look();
    setLook (&app);
    Told outer, middle;
    Button button ("Load");
    Slider knob (Slider::Style::rotaryHorizontalVerticalDrag, Slider::TextBox::below);
    outer.add (middle);
    middle.add (button);
    middle.add (knob);
    button.setBounds ({ 0, 0, 60, 24 });
    knob.setBounds ({ 0, 30, 60, 80 });
    kf::draw::List drawn;

    CHECK (lookFor (button) == &app);
    button.paint (drawn);
    CHECK_EQ (app.buttons, 1);

    outer.setLook (&window);
    CHECK_EQ (outer.told, 1);
    CHECK_EQ (middle.told, 1);   // what it holds is told
    CHECK (outer.getLook() == &window);
    CHECK (middle.getLook() == nullptr);
    CHECK (lookFor (button) == &window);
    CHECK (lookFor (knob) == &window);
    button.paint (drawn);
    CHECK_EQ (window.buttons, 1);
    CHECK_EQ (app.buttons, 1);
    CHECK_EQ (button.idealWidth (24.0f), 77.0f);
    for (auto* child : knob.children())   // the knob's value box, a view the knob holds
        child->paint (drawn);
    CHECK_EQ (window.values, 1);

    // The nearest one up wins.
    middle.setLook (&inner);
    CHECK (lookFor (button) == &inner);
    CHECK (lookFor (outer) == &window);
    middle.setLook (nullptr);
    CHECK (lookFor (button) == &window);

    // Taken away: the app's again; the same one set twice tells nobody.
    outer.setLook (nullptr);
    CHECK (lookFor (button) == &app);
    const int toldBefore = outer.told;
    outer.setLook (nullptr);
    CHECK_EQ (outer.told, toldBefore);
    setLook (before);
}
