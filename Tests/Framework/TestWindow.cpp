// kf::ui::Window (stage 5b, layer 6, decision 0197): a window of Kalibre's own
// carrying its views with no screen, held to JUCE's rules (MouseInputSource,
// Component, FocusHelpers, ComponentPeer::handleKeyPress). Against JUCE's own
// carrier, side by side, in Tests/App/TestOwnUi.cpp.

#include "Check.h"
#include "Controls.h"
#include "GpuView.h"
#include "Messages.h"
#include "TextBox.h"
#include "Window.h"

#include <algorithm>
#include <functional>
#include <string>

using namespace kf;
using namespace kf::ui;

namespace
{
std::string num (float f) { return std::to_string ((int) std::lround (f)); }

// A view that writes down what it's told.
struct Told : View
{
    Told (std::string n, std::vector<std::string>& l) : name (std::move (n)), log (l) {}
    std::string name;
    std::vector<std::string>& log;
    bool usesKeys = false;
    void say (const char* what, const Mouse& m, bool withClicks = false)
    {
        auto s = std::string (what) + " " + name + " " + num (m.position.x) + "," + num (m.position.y);
        if (withClicks) s += " x" + std::to_string (m.clicks) + (m.movedSinceDown ? " moved" : "");
        log.push_back (s);
    }
    void mouseEnter (const Mouse& m) override { say ("enter", m); }
    void mouseExit (const Mouse& m) override { say ("exit", m); }
    void mouseMove (const Mouse& m) override { say ("move", m); }
    void mouseDown (const Mouse& m) override { say ("down", m, true); }
    void mouseDrag (const Mouse& m) override { say ("drag", m, true); }
    void mouseUp (const Mouse& m) override { say ("up", m, true); }
    void mouseDoubleClick (const Mouse& m) override { say ("double", m, true); }
    void mouseWheel (const Mouse&, const Wheel&) override { log.push_back ("wheel " + name); passWheelOn(); }
    bool keyPressed (const Key& k) override
    {
        log.push_back ("key " + name + " " + k.description().toStdString());
        return usesKeys;
    }
    void focusGained() override { log.push_back ("gained " + name); }
    void focusLost() override { log.push_back ("lost " + name); }
    void paint (draw::Canvas& c) override { c.fillRect (localBounds()); }
};

struct Screen : WindowSystem
{
    std::vector<draw::Rect> redrawn;
    Cursor cursor;
    float scale = 1.0f;
    float pixelScale() const override { return scale; }
    int typingChanges = 0;
    void redraw (draw::Rect r) override { redrawn.push_back (r); }
    void cursorChanged (const Cursor& c) override { cursor = c; }
    void typingChanged() override { ++typingChanges; }
};

const Modifiers left (Modifiers::leftButton);
} // namespace

TEST ("window (0197, layer 6): the mouse goes where JUCE sends it: the front-most view under it, a press kept by its view, enter and exit, clicks let through")
{
    std::vector<std::string> log;
    Told root ("root", log), a ("a", log), a1 ("a1", log), b ("b", log), p ("p", log), p1 ("p1", log);
    root.add (a);
    a.add (a1);
    root.add (b);   // in front of a
    root.add (p);
    p.add (p1);
    a.setBounds (10, 10, 100, 50);
    a1.setBounds (5, 5, 20, 20);
    b.setBounds (50, 30, 100, 50);
    p.setBounds (200, 100, 80, 80);
    p1.setBounds (10, 10, 20, 20);
    p.setInterceptsMouseClicks (false, true);   // lets clicks through but for its child
    Window w (root);
    Screen screen;
    w.setSystem (&screen);
    w.setSize (300, 200);

    w.mouseMove ({ 20, 20 }, {}, 1.0);
    CHECK_EQ (log.size(), (size_t) 2);
    if (log.size() == 2) { CHECK_EQ (log[0], std::string ("enter a1 5,5")); CHECK_EQ (log[1], std::string ("move a1 5,5")); }
    log.clear();
    w.mouseMove ({ 70, 40 }, {}, 1.1);   // b is in front of a
    CHECK_EQ (log.size(), (size_t) 3);
    if (log.size() == 3)
    {
        CHECK_EQ (log[0], std::string ("exit a1 55,25"));
        CHECK_EQ (log[1], std::string ("enter b 20,10"));
        CHECK_EQ (log[2], std::string ("move b 20,10"));
    }

    // Pressed on b, dragged off it: b keeps it, no exit until let go.
    log.clear();
    w.mouseDown ({ 70, 40 }, left, 2.0);
    w.mouseDrag ({ 72, 41 }, left, 2.05);   // a click's few pixels: not moved
    w.mouseDrag ({ 5, 5 }, left, 2.1);
    w.mouseUp ({ 5, 5 }, {}, 2.15);
    CHECK_EQ (log.size(), (size_t) 6);
    if (log.size() == 6)
    {
        CHECK_EQ (log[0], std::string ("down b 20,10 x1"));
        CHECK_EQ (log[1], std::string ("drag b 22,11 x1"));
        CHECK_EQ (log[2], std::string ("drag b -45,-25 x1 moved"));
        CHECK_EQ (log[3], std::string ("up b -45,-25 x1 moved"));
        CHECK_EQ (log[4], std::string ("exit b -45,-25"));
        CHECK_EQ (log[5], std::string ("enter root 5,5"));
    }

    // A double-click: the second press counts 2, told after it's let go. A press
    // somewhere new is a move there first, as JUCE's.
    log.clear();
    w.mouseDown ({ 70, 40 }, left, 3.0);
    w.mouseUp ({ 70, 40 }, {}, 3.05);
    w.mouseDown ({ 72, 41 }, left, 3.2);
    w.mouseUp ({ 72, 41 }, {}, 3.25);
    std::vector<std::string> want { "exit root 70,40", "enter b 20,10", "move b 20,10", "down b 20,10 x1", "up b 20,10 x1",
                                    "move b 22,11", "down b 22,11 x2", "up b 22,11 x2", "double b 22,11 x2" };
    CHECK_EQ (log.size(), want.size());
    for (size_t i = 0; i < std::min (log.size(), want.size()); ++i) CHECK_EQ (log[i], want[i]);
    // Too slow (past 400 ms), or held long (past 300 ms): one click, and held long is "moved".
    log.clear();
    w.mouseDown ({ 70, 40 }, left, 4.0);
    w.mouseUp ({ 70, 40 }, {}, 4.5);
    CHECK_EQ (log.size(), (size_t) 3);
    if (log.size() == 3) CHECK_EQ (log[2], std::string ("up b 20,10 x1 moved"));

    // A view that lets clicks through: what's behind takes them, but for its child.
    log.clear();
    CHECK (w.viewAt ({ 205, 105 }) == &root);
    CHECK (w.viewAt ({ 215, 115 }) == &p1);
    CHECK (w.viewAt ({ 290, 190 }) == &root);
    b.setVisible (false);
    CHECK (w.viewAt ({ 70, 40 }) == &a);   // hidden: what's behind
    b.setVisible (true);

    // The pointer leaves the window: the view under it is told.
    log.clear();
    w.mouseMove ({ 215, 115 }, {}, 5.0);
    w.mouseLeft (5.1);
    CHECK (w.underMouse() == nullptr);
    CHECK (! log.empty() && log.back() == "exit p1 5,5");

    // A wheel a view doesn't use goes on to its parent (the pointer moved there first).
    log.clear();
    w.wheel ({ 20, 20 }, Wheel { 0, 1 }, {}, 6.0);
    CHECK_EQ (log.size(), (size_t) 5);
    if (log.size() == 5) { CHECK_EQ (log[2], std::string ("wheel a1")); CHECK_EQ (log[4], std::string ("wheel root")); }
    // A moment later, the view under it is told again (JUCE's fake move).
    log.clear();
    messages::runDispatchLoopUntil (20);
    CHECK_EQ (log.size(), (size_t) 1);
    if (log.size() == 1) CHECK_EQ (log[0], std::string ("move a1 5,5"));

    // The pointer's shape is the view's under it.
    b.setMouseCursor (Cursor::Kind::pointingHand);
    w.mouseMove ({ 70, 40 }, {}, 7.0);
    CHECK (screen.cursor == Cursor (Cursor::Kind::pointingHand));
    w.mouseMove ({ 20, 20 }, {}, 7.1);
    CHECK (screen.cursor == Cursor());
}

TEST ("window (0197, layer 6): the keys go where JUCE sends them: taken on a click, to the parents if unused, Tab in order of place, away from what's greyed or gone")
{
    std::vector<std::string> log;
    Told root ("root", log), form ("form", log), one ("one", log), two ("two", log), three ("three", log), label ("label", log);
    root.add (form);
    form.add (two);
    form.add (one);
    form.add (three);
    form.add (label);
    form.setBounds (0, 0, 300, 200);
    one.setBounds (10, 10, 50, 20);     // top left: first by place, though added second
    two.setBounds (100, 10, 50, 20);
    three.setBounds (10, 50, 50, 20);
    label.setBounds (100, 50, 50, 20);
    for (auto* v : { &one, &two, &three }) v->setWantsKeyboardFocus (true);
    form.setWantsKeyboardFocus (true);
    Window w (root);
    Screen screen;
    w.setSystem (&screen);
    w.setSize (300, 200);
    std::vector<std::string> left_;
    w.keysLeft = [&] (const Key& k) { left_.push_back (k.description().toStdString()); return true; };

    w.mouseDown ({ 20, 20 }, left, 1.0);
    w.mouseUp ({ 20, 20 }, {}, 1.05);
    CHECK (w.focused() == &one);
    CHECK (one.hasKeyboardFocus());
    CHECK (one.focusCause() == View::Focus::mouse);
    // A click on what doesn't want the keys: its parent takes them, as JUCE's.
    w.mouseDown ({ 110, 60 }, left, 2.0);
    w.mouseUp ({ 110, 60 }, {}, 2.05);
    CHECK (w.focused() == &form);

    // A key unused goes to the parents, then the app's.
    one.grabKeyboardFocus();
    log.clear();
    CHECK (w.key (Key ('A', {}, 'a')));
    CHECK_EQ (log.size(), (size_t) 3);
    if (log.size() == 3) { CHECK_EQ (log[0], std::string ("key one A")); CHECK_EQ (log[2], std::string ("key root A")); }
    CHECK_EQ (left_.size(), (size_t) 1);
    one.usesKeys = true;
    left_.clear();
    w.key (Key ('B', {}, 'b'));
    CHECK (left_.empty());
    one.usesKeys = false;

    // Tab: by place (top, then left), round to the start; Shift-Tab back.
    w.key (Key (Key::tab));
    CHECK (w.focused() == &two);
    CHECK (two.focusCause() == View::Focus::tab);
    w.key (Key (Key::tab));
    CHECK (w.focused() == &three);
    w.key (Key (Key::tab));
    CHECK (w.focused() == &form);   // round to the start: form wants them too, and is first
    w.key (Key (Key::tab));
    CHECK (w.focused() == &one);
    w.key (Key (Key::tab, Modifiers (Modifiers::shift)));
    CHECK (w.focused() == &form);
    w.key (Key (Key::tab, Modifiers (Modifiers::shift)));
    CHECK (w.focused() == &three);   // back past the start: the last

    // Greyed or hidden while holding the keys: they go to the parent.
    log.clear();
    three.setEnabled (false);
    CHECK (w.focused() == &form);
    CHECK (! log.empty() && log.front() == "lost three");
    three.setEnabled (true);
    two.grabKeyboardFocus();
    two.setVisible (false);
    CHECK (w.focused() == &form);
    two.setVisible (true);

    // Taken out while holding them: told it lost them, and none holds them.
    one.grabKeyboardFocus();
    log.clear();
    form.remove (one);
    CHECK (w.focused() == nullptr);
    CHECK (! log.empty() && log.back() == "lost one");
    CHECK (one.peer() == nullptr);
    CHECK (screen.typingChanges > 0);
}

TEST ("window (0197, layer 6): drawn as JUCE draws a component's tree: each in its place, clipped to it, the hidden not, and only what's asked drawn again")
{
    std::vector<std::string> log;
    Told root ("root", log), a ("a", log), a1 ("a1", log), b ("b", log);
    root.add (a);
    a.add (a1);
    root.add (b);
    a.setBounds (10, 10, 100, 50);
    a1.setBounds (5, 5, 20, 20);
    b.setBounds (200, 100, 50, 50);
    Window w (root);
    Screen screen;
    w.setSystem (&screen);
    w.setSize (300, 200);

    draw::List list;
    w.paint (list, { 0, 0, 300, 200 });
    std::vector<draw::Rect> filled, clips;
    for (auto& c : list.calls)
    {
        if (c.op == draw::List::Op::FillRect) filled.push_back ({ c.f[0], c.f[1], c.f[2], c.f[3] });
        if (c.op == draw::List::Op::Clip) clips.push_back ({ c.f[0], c.f[1], c.f[2], c.f[3] });
    }
    CHECK_EQ (filled.size(), (size_t) 4);
    if (filled.size() == 4)
    {
        CHECK (filled[0] == (draw::Rect { 0, 0, 300, 200 }));
        CHECK (filled[1] == (draw::Rect { 10, 10, 100, 50 }));
        CHECK (filled[2] == (draw::Rect { 15, 15, 20, 20 }));   // in the window's places
        CHECK (filled[3] == (draw::Rect { 200, 100, 50, 50 }));
    }
    // Only what's asked: b's part alone leaves a and a1 out.
    list.clear();
    w.paint (list, { 210, 110, 10, 10 });
    int fills = 0;
    for (auto& c : list.calls) if (c.op == draw::List::Op::FillRect) ++fills;
    CHECK_EQ (fills, 2);
    // Hidden: not drawn.
    b.setVisible (false);
    list.clear();
    w.paint (list, { 0, 0, 300, 200 });
    fills = 0;
    for (auto& c : list.calls) if (c.op == draw::List::Op::FillRect) ++fills;
    CHECK_EQ (fills, 3);

    // Drawn again: a view's part in the window's places, clipped by what holds it.
    screen.redrawn.clear();
    a1.repaint (10, 10, 100, 100);
    CHECK_EQ (screen.redrawn.size(), (size_t) 1);
    if (screen.redrawn.size() == 1) CHECK (screen.redrawn[0] == (draw::Rect { 25, 25, 10, 10 }));
    screen.redrawn.clear();
    b.repaint();   // hidden: nothing
    CHECK (screen.redrawn.empty());
    // Moved: where it was and where it is.
    a1.setBounds (40, 5, 20, 20);
    CHECK_EQ (screen.redrawn.size(), (size_t) 2);
    if (screen.redrawn.size() == 2)
    {
        CHECK (screen.redrawn[0] == (draw::Rect { 15, 15, 20, 20 }));
        CHECK (screen.redrawn[1] == (draw::Rect { 50, 15, 20, 20 }));
    }
}

TEST ("window (0197, layer 6): a label typed into shows its box over it, as JUCE's Label's editor: Return keeps the words, Escape doesn't, a click elsewhere keeps them")
{
    std::vector<std::string> log;
    Told root ("root", log);
    Label name ("Bass");
    name.setEditable (false, true);
    root.add (name);
    name.setBounds (20, 20, 120, 24);
    Window w (root);
    Screen screen;
    w.setSystem (&screen);
    w.setSize (300, 200);
    int changes = 0;
    name.onTextChange = [&] { ++changes; };

    // Double-clicked: the box over it, its words all chosen, holding the keys.
    w.mouseDown ({ 30, 30 }, left, 1.0);
    w.mouseUp ({ 30, 30 }, {}, 1.02);
    w.mouseDown ({ 30, 30 }, left, 1.1);
    w.mouseUp ({ 30, 30 }, {}, 1.12);
    CHECK (name.isBeingEdited());
    auto* box = w.typingBox();
    CHECK (box != nullptr);
    if (box == nullptr) return;
    CHECK (box->bounds() == (draw::Rect { 20, 20, 120, 24 }));
    CHECK (w.focused() == box);
    CHECK (box->getHighlightedRegion() == (TextInput::Range { 0, 4 }));
    CHECK (w.typingTarget() == box);
    CHECK (w.viewAt ({ 30, 30 }) == box);
    // Typed over, Return (told a moment later, as JUCE's): the label's words, told once.
    for (auto ch : std::string ("Cello")) w.key (Key (ch >= 'a' ? ch - 32 : ch, {}, (char32_t) ch));
    w.key (Key (Key::enter));
    messages::runDispatchLoopUntil (20);
    CHECK (! name.isBeingEdited());
    CHECK_EQ (name.getText(), String ("Cello"));
    CHECK_EQ (changes, 1);
    messages::runDispatchLoopUntil (20);
    CHECK (w.typingBox() == nullptr);

    // Escape: nothing kept, nothing told.
    name.showEditor();
    for (auto ch : std::string ("Viola")) w.key (Key (ch >= 'a' ? ch - 32 : ch, {}, (char32_t) ch));
    w.key (Key (Key::escape));
    messages::runDispatchLoopUntil (20);
    CHECK (! name.isBeingEdited());
    CHECK_EQ (name.getText(), String ("Cello"));
    CHECK_EQ (changes, 1);
    messages::runDispatchLoopUntil (20);

    // A click elsewhere: kept, then the click goes where it was.
    name.showEditor();
    for (auto ch : std::string ("Harp")) w.key (Key (ch >= 'a' ? ch - 32 : ch, {}, (char32_t) ch));
    log.clear();
    w.mouseDown ({ 250, 150 }, left, 5.0);
    CHECK_EQ (name.getText(), String ("Harp"));
    CHECK_EQ (changes, 2);
    CHECK (! log.empty() && log.back().rfind ("down root", 0) == 0);
    w.mouseUp ({ 250, 150 }, {}, 5.05);
    messages::runDispatchLoopUntil (20);
    // Unchanged words aren't told.
    name.showEditor();
    w.key (Key (Key::enter));
    CHECK_EQ (changes, 2);
    messages::runDispatchLoopUntil (20);
}

TEST ("window (0197, layer 6): the tip shows as JUCE's TooltipWindow showed it: after the pointer rests 600 ms, not where it was pressed, gone on a press, the next at once while one shows")
{
    struct Tips : Screen
    {
        std::vector<std::string> said;
        void showTip (const String& t, draw::Point p) override { said.push_back ("show " + t.toStdString() + " " + num (p.x) + "," + num (p.y)); }
        void hideTip() override { said.push_back ("hide"); }
    } screen;
    std::vector<std::string> log;
    Told root ("root", log), a ("a", log), b ("b", log), plain ("plain", log);
    root.add (a);
    root.add (b);
    root.add (plain);
    a.setBounds ({ 0, 0, 50, 50 });
    b.setBounds ({ 50, 0, 50, 50 });
    plain.setBounds ({ 100, 0, 50, 50 });
    a.setTooltip ("Play");
    b.setTooltip ("Loop");
    Window window (root);
    window.setSize (200, 100);
    window.setSystem (&screen);   // its timer never runs here (no messages): the test's own clock

    uint32_t t = 10000;
    auto tick = [&] (int ms) { for (int i = 0; i < ms; i += 123) window.tipCheck (t += 123); };
    window.mouseMove ({ 10, 10 }, {}, 1.0);
    window.tipCheck (t);
    tick (400);
    CHECK (screen.said.empty());   // not yet: 600 ms
    tick (246);
    CHECK_EQ (screen.said.size(), (size_t) 1);
    if (! screen.said.empty()) CHECK_EQ (screen.said[0], std::string ("show Play 10,10"));
    CHECK_EQ (window.tipShowing(), String ("Play"));

    // Onto the next: shown at once while one shows.
    window.mouseMove ({ 60, 10 }, {}, 2.0);
    tick (123);
    CHECK_EQ (screen.said.back(), std::string ("show Loop 60,10"));
    // Onto a view with none: hidden; and back within half a second, at once again.
    window.mouseMove ({ 110, 10 }, {}, 3.0);
    tick (123);
    CHECK_EQ (screen.said.back(), std::string ("hide"));
    window.mouseMove ({ 20, 10 }, {}, 3.1);
    tick (123);
    CHECK_EQ (screen.said.back(), std::string ("show Play 20,10"));

    // A press hides it, and it doesn't come back where the pointer was pressed.
    window.mouseDown ({ 20, 10 }, left, 4.0);
    window.mouseUp ({ 20, 10 }, {}, 4.1);
    tick (123);
    CHECK_EQ (screen.said.back(), std::string ("hide"));
    const auto before = screen.said.size();
    tick (2000);
    CHECK_EQ (screen.said.size(), before);
    // Moved a little (not quickly) off that place, long after: at once (JUCE's: its rest began at the press).
    window.mouseMove ({ 22, 10 }, {}, 6.0);
    tick (123);
    CHECK_EQ (screen.said.back(), std::string ("show Play 22,10"));
    // The wheel hides it too, and leaving the window.
    window.wheel ({ 22, 10 }, Wheel {}, {}, 7.0);
    tick (123);
    CHECK_EQ (screen.said.back(), std::string ("hide"));
    tick (1000);
    CHECK_EQ (screen.said.back(), std::string ("show Play 22,10"));
    window.mouseLeft (8.0);
    tick (123);
    CHECK_EQ (screen.said.back(), std::string ("hide"));
    // None while a button's held.
    window.mouseMove ({ 70, 10 }, {}, 9.0);
    window.mouseDown ({ 70, 12 }, left, 9.1);
    const auto held = screen.said.size();
    tick (2000);
    CHECK_EQ (screen.said.size(), held);
    window.mouseUp ({ 70, 12 }, {}, 11.0);
}

TEST ("window (UAT 16 December): a tip goes once the pointer is over another window (a Save panel, another app) or a view the system draws, though the window wasn't told it left, as JUCE's asked where the pointer is (the musician's report: tips left on screen)")
{
    struct Tips : Screen
    {
        std::vector<std::string> said;
        bool here = true;
        void showTip (const String& t, draw::Point) override { said.push_back ("show " + t.toStdString()); }
        void hideTip() override { said.push_back ("hide"); }
        bool pointerHere() const override { return here; }
    } screen;
    std::vector<std::string> log;
    Told root ("root", log), a ("a", log);
    root.add (a);
    a.setBounds ({ 0, 0, 50, 50 });
    a.setTooltip ("The audio interface, sample rate and buffer size.");
    Window window (root);
    window.setSize (200, 100);
    window.setSystem (&screen);
    uint32_t t = 10000;
    auto tick = [&] (int ms) { for (int i = 0; i < ms; i += 123) window.tipCheck (t += 123); };
    window.mouseMove ({ 10, 10 }, {}, 1.0);
    tick (800);
    CHECK_EQ (window.tipShowing(), String ("The audio interface, sample rate and buffer size."));
    // The Save panel comes up over it: the pointer's over that, the window told nothing.
    screen.here = false;
    tick (123);
    CHECK (window.tipShowing().isEmpty());
    if (! screen.said.empty()) CHECK_EQ (screen.said.back(), std::string ("hide"));
    tick (2000);
    CHECK_EQ (screen.said.back(), std::string ("hide"));   // nor shown again while it's there
    // Back over the window: as before.
    screen.here = true;
    window.mouseMove ({ 12, 10 }, {}, 5.0);
    tick (800);
    CHECK_EQ (screen.said.back(), std::string ("show The audio interface, sample rate and buffer size."));
}

TEST ("window (0197, layer 6): a drag within the window goes where JUCE's DragAndDropContainer takes it: entered, moved, left, dropped on the first interested view up from the pointer; Escape ends it")
{
    std::vector<std::string> log;
    struct Bin : Told, DropTarget
    {
        Bin (std::string n, std::vector<std::string>& l, bool p) : Told (std::move (n), l), picky (p) {}
        bool picky;
        std::string at (const DragItem& d) { return num (d.at.x) + "," + num (d.at.y); }
        bool interestedInDrag (const DragItem& d) override { return ! picky || d.description == String ("clip"); }
        void dragEnter (const DragItem& d) override { log.push_back ("enter " + name + " " + at (d)); }
        void dragMove (const DragItem& d) override { log.push_back ("over " + name + " " + at (d)); }
        void dragExit (const DragItem&) override { log.push_back ("left " + name); }
        void dropped (const DragItem& d) override { log.push_back ("dropped " + d.description.toStdString() + " on " + name + " " + at (d)); }
    };
    struct Source : Told
    {
        using Told::Told;
        std::function<void()> begin;
        void mouseDrag (const Mouse& m) override { Told::mouseDrag (m); if (begin) { auto b = std::move (begin); b(); } }
    };
    Told root ("root", log);
    Source source ("source", log);
    Bin any ("any", log, false), clipsOnly ("clips", log, true);
    Told inside ("inside", log);   // a child of `any`, no target itself: the drop goes up to `any`
    root.add (source);
    root.add (any);
    root.add (clipsOnly);
    any.add (inside);
    source.setBounds ({ 0, 0, 50, 50 });
    any.setBounds ({ 100, 0, 50, 50 });
    inside.setBounds ({ 10, 10, 20, 20 });
    clipsOnly.setBounds ({ 200, 0, 50, 50 });
    Window window (root);
    window.setSize (300, 100);
    Screen screen;
    window.setSystem (&screen);
    auto picture = std::make_shared<draw::List>();
    picture->fillRect ({ 0, 0, 50, 50 });
    source.begin = [&] { window.startDrag ("file", source, picture, { 0, 0, 50, 50 }, { -10, -10 }); };

    window.mouseDown ({ 10, 10 }, left, 1.0);
    window.mouseDrag ({ 20, 10 }, left, 1.1);
    CHECK (window.isDragging());
    window.mouseDrag ({ 115, 15 }, left, 1.2);     // into `inside`: `any` is the target
    window.mouseDrag ({ 116, 15 }, left, 1.3);
    window.mouseDrag ({ 215, 15 }, left, 1.4);     // `clips` isn't interested in "file"
    window.mouseDrag ({ 120, 20 }, left, 1.5);
    log.erase (std::remove_if (log.begin(), log.end(), [] (auto& l) { return l.rfind ("drag ", 0) == 0 || l.rfind ("move ", 0) == 0
                                                                          || l.rfind ("enter source", 0) == 0 || l.rfind ("enter root", 0) == 0
                                                                          || l.rfind ("down ", 0) == 0 || l.rfind ("gained", 0) == 0; }), log.end());
    const std::vector<std::string> want { "enter any 15,15", "over any 15,15", "over any 16,15", "left any", "enter any 20,20", "over any 20,20" };
    CHECK_EQ (log.size(), want.size());
    for (size_t i = 0; i < std::min (log.size(), want.size()); ++i) CHECK_EQ (log[i], want[i]);
    // The picture follows the pointer, held where it was grabbed (10 points in).
    log.clear();
    window.mouseUp ({ 120, 20 }, {}, 1.6);
    CHECK (! window.isDragging());
    CHECK (std::find (log.begin(), log.end(), "dropped file on any 20,20") != log.end());
    CHECK (std::find (log.begin(), log.end(), "left any") == log.end());   // not after a drop
    const auto upAt = std::find (log.begin(), log.end(), "up source 120,20 x1 moved");
    CHECK (upAt != log.end() && upAt < std::find (log.begin(), log.end(), "dropped file on any 20,20"));   // the source first

    // Escape ends one: the one it's over is told it left, nothing's dropped.
    log.clear();
    source.begin = [&] { window.startDrag ("clip", source, picture, { 0, 0, 50, 50 }, { -10, -10 }); };
    window.mouseDown ({ 10, 10 }, left, 3.0);
    window.mouseDrag ({ 215, 15 }, left, 3.1);
    CHECK (window.dragTarget() == &clipsOnly);
    CHECK (window.key (Key (Key::escape)));
    CHECK (! window.isDragging());
    window.mouseUp ({ 215, 15 }, {}, 3.2);
    CHECK (std::find (log.begin(), log.end(), "left clips") != log.end());
    CHECK (std::none_of (log.begin(), log.end(), [] (auto& l) { return l.rfind ("dropped", 0) == 0; }));
}

TEST ("window (0197, layer 6): files dragged in from the system go where JUCE's ComponentPeer sends them: the first interested view up from the pointer, the drop a moment later")
{
    std::vector<std::string> log;
    struct Files : Told, FileDropTarget
    {
        Files (std::string n, std::vector<std::string>& l, std::string w) : Told (std::move (n), l), wants (std::move (w)) {}
        std::string wants;
        bool interestedInFiles (const std::vector<String>& f) override { return ! f.empty() && f[0].endsWithIgnoreCase (String (wants)); }
        void fileDragEnter (const std::vector<String>&, draw::Point p) override { log.push_back ("enter " + name + " " + num (p.x) + "," + num (p.y)); }
        void fileDragMove (const std::vector<String>&, draw::Point p) override { log.push_back ("over " + name + " " + num (p.x) + "," + num (p.y)); }
        void fileDragExit (const std::vector<String>&) override { log.push_back ("left " + name); }
        void filesDropped (const std::vector<String>& f, draw::Point p) override { log.push_back ("dropped " + f[0].toStdString() + " on " + name + " " + num (p.x) + "," + num (p.y)); }
    };
    Told root ("root", log), lane ("lane", log);
    Files arrange ("arrange", log, ".wav"), rack ("rack", log, ".vst3");
    root.add (arrange);
    root.add (rack);
    arrange.add (lane);
    arrange.setBounds ({ 0, 0, 100, 100 });
    lane.setBounds ({ 0, 50, 100, 20 });
    rack.setBounds ({ 100, 0, 100, 100 });
    Window window (root);
    window.setSize (200, 100);
    const std::vector<String> wav { "/Music/kick.wav" };
    CHECK (window.filesDragMove (wav, { 10, 60 }));   // over the lane: the arrangement takes it
    CHECK (window.filesDragMove (wav, { 11, 60 }));
    CHECK (! window.filesDragMove (wav, { 150, 60 }));   // the rack doesn't want a .wav
    CHECK (window.filesDragMove (wav, { 20, 20 }));
    CHECK (window.filesDropped (wav, { 30, 20 }));
    CHECK (std::find (log.begin(), log.end(), "dropped /Music/kick.wav on arrange 30,20") == log.end());   // not yet
    kf::messages::runDispatchLoopUntil (20);
    const std::vector<std::string> want { "enter arrange 10,60", "over arrange 10,60", "over arrange 11,60", "left arrange",
                                          "enter arrange 20,20", "over arrange 20,20", "over arrange 30,20", "dropped /Music/kick.wav on arrange 30,20" };
    CHECK_EQ (log.size(), want.size());
    for (size_t i = 0; i < std::min (log.size(), want.size()); ++i) CHECK_EQ (log[i], want[i]);
    // Out of the window again: told it left.
    log.clear();
    window.filesDragMove (wav, { 20, 20 });
    CHECK (window.filesDragExit (wav) == false);
    CHECK_EQ (log.back(), std::string ("left arrange"));
}

TEST ("window (0197, layer 6): the keys and buttons held now are what the window was last told, as JUCE's ModifierKeys::currentModifiers")
{
    setModifiersSource ({});   // no app here: Kalibre's own
    View root;
    root.setBounds ({ 0, 0, 100, 100 });
    Window w (root);
    w.setSize (100, 100);
    w.mouseDown ({ 10, 10 }, Modifiers (Modifiers::shift | Modifiers::leftButton), 1.0);
    CHECK (modifiersNow().isShiftDown());
    CHECK (modifiersNow().isLeftButtonDown());
    CHECK (! modifiersNow().isPopupMenu());
    w.mouseUp ({ 10, 10 }, Modifiers (Modifiers::shift | Modifiers::leftButton), 1.1);
    CHECK (modifiersNow().isShiftDown());
    CHECK (! modifiersNow().isAnyButtonDown());   // let go
    w.mouseDown ({ 10, 10 }, Modifiers (Modifiers::rightButton), 1.2);
    CHECK (modifiersNow().isPopupMenu());
    w.mouseUp ({ 10, 10 }, Modifiers (Modifiers::rightButton), 1.3);
    w.key (Key ('A', Modifiers (Modifiers::alt), 'a'));
    CHECK (modifiersNow().isAltDown());
    CHECK (! modifiersNow().isShiftDown());
    // The app's source, when set, is asked instead while a view JUCE carries was told last.
    setModifiersSource ([] { return Modifiers (Modifiers::ctrl); });
    modifiersToldBy (true);
    CHECK (modifiersNow().isCtrlDown());
    setModifiersSource ({});
    noteModifiers ({});
}

TEST ("window (0197, layer 2): a view knows the screen's pixels a point where it's shown, as JUCE's peer's scale: 1 where it isn't")
{
    struct Sharp : Screen { float pixelScale() const override { return 2.0f; } };
    Sharp screen;
    View root, child, apart;
    root.add (child);
    child.setBounds (10, 10, 50, 50);
    CHECK_EQ (child.pixelScale(), 1.0f);   // in no window yet
    Window w (root);
    w.setSize (200, 100);
    CHECK_EQ (child.pixelScale(), 1.0f);   // a window with no system: as a picture drawn at 1
    w.setSystem (&screen);
    CHECK_EQ (root.pixelScale(), 2.0f);
    CHECK_EQ (child.pixelScale(), 2.0f);
    CHECK_EQ (apart.pixelScale(), 1.0f);
    w.setSystem (nullptr);
}

TEST ("window (0197, layer 7): a view the system draws (a plug-in's, JUCE's part) is told its native parent and its place in the window, as it moves, hides and goes")
{
    struct Told : Hosted
    {
        void* parent = nullptr;
        draw::Rect at;
        bool showing = false;
        int times = 0;
        void hostIn (void* p, draw::Rect r, bool s) override { parent = p; at = r; showing = s; ++times; }
    };
    struct Native : Screen { int handle = 0; void* nativeParent() const override { return (void*) &handle; } };
    Native screen;
    View root, box;
    Told h;
    root.add (box);
    box.setBounds (10, 20, 100, 100);
    box.add (h);
    h.setBounds (5, 6, 30, 40);
    Window w (root);
    w.setSize (300, 200);
    CHECK (h.parent == nullptr);   // no system: nowhere to be
    w.setSystem (&screen);
    CHECK (h.parent == (void*) &screen.handle);
    CHECK ((h.at == draw::Rect { 15, 26, 30, 40 }));
    CHECK (h.showing);
    // Its parent moves: it follows.
    box.setBounds (50, 20, 100, 100);
    CHECK ((h.at == draw::Rect { 55, 26, 30, 40 }));
    // It moves within it.
    h.setBounds (0, 0, 10, 10);
    CHECK ((h.at == draw::Rect { 50, 20, 10, 10 }));
    // Hidden, or its parent hidden: not showing; shown again.
    box.setVisible (false);
    CHECK (! h.showing);
    box.setVisible (true);
    CHECK (h.showing);
    h.setVisible (false);
    CHECK (! h.showing);
    h.setVisible (true);
    CHECK (h.showing);
    // Unchanged, it isn't told again.
    const int before = h.times;
    root.repaint();
    box.setBounds (50, 20, 100, 100);
    CHECK_EQ (h.times, before);
    // Taken out of the window: nowhere.
    box.remove (h);
    CHECK (h.parent == nullptr);
    CHECK (! h.showing);
    // Put back: in it again.
    box.add (h);
    CHECK (h.parent == (void*) &screen.handle);
    w.setSystem (nullptr);
    CHECK (h.parent == nullptr);
}

TEST ("window (UAT 16 December): a view the system draws whose place changes while it's being put in its native parent (a plug-in's panel laid out again as its JUCE part arrives) ends where it is now, not where it was first told (every plug-in blank in the rack)")
{
    // As uikf::Foreign: JUCE's addToDesktop first (its hierarchy changed: what
    // holds it lays it out, placing it again), then the place it was told.
    struct Arriving : Hosted
    {
        void* parent = nullptr;
        draw::Rect at;
        bool showing = false;
        std::function<void()> onArrive;
        void hostIn (void* p, draw::Rect r, bool s) override
        {
            const bool arriving = p != nullptr && parent == nullptr;
            parent = p;
            if (arriving && onArrive) onArrive();
            at = r;
            showing = s;
        }
    };
    struct Native : Screen { int handle = 0; void* nativeParent() const override { return (void*) &handle; } };
    Native screen;
    View root, box;
    Arriving h;
    root.add (box);
    box.setBounds (0, 0, 300, 200);
    box.add (h);
    h.setVisible (false);   // not laid out yet
    h.onArrive = [&] { h.setBounds (2, 32, 90, 23); h.setVisible (true); };
    Window w (root);
    w.setSize (300, 200);
    w.setSystem (&screen);
    CHECK (h.parent == (void*) &screen.handle);
    CHECK (h.showing);
    CHECK ((h.at == draw::Rect { 2, 32, 90, 23 }));
    // One taken out of the window while another is being told: the rest still told, none touched after it's gone.
    Arriving gone, after;
    box.add (gone);
    box.add (after);
    gone.setBounds (0, 0, 10, 10);
    after.setBounds (20, 0, 10, 10);
    w.setSystem (nullptr);
    gone.onArrive = [&] { box.remove (gone); };
    w.setSystem (&screen);
    CHECK (gone.parent == nullptr);
    CHECK (after.parent == (void*) &screen.handle);
    CHECK ((after.at == draw::Rect { 20, 0, 10, 10 }));
    w.setSystem (nullptr);
}

TEST ("window (0197, layer 5): an editable label tells a screen reader it's a text box, its words its name, and pressing it opens its box, as JUCE's Label")
{
    std::vector<std::string> log;
    Told root ("root", log);
    Label name ("Bass");
    root.add (name);
    name.setBounds (20, 20, 120, 24);
    Window w (root);
    Screen screen;
    w.setSystem (&screen);
    w.setSize (300, 200);
    // Not editable: words (JUCE's AccessibilityRole::label), nothing to press.
    CHECK (name.role() == Role::label);
    CHECK (! name.activate());
    // Editable, on a click or a double-click: a text box (JUCE's editableText), named by its words.
    name.setEditable (false, true);
    CHECK (name.role() == Role::textBox);
    CHECK_EQ (name.title(), String ("Bass"));
    name.setText ("Cello");
    CHECK (name.role() == Role::textBox);
    CHECK_EQ (name.title(), String ("Cello"));
    // Pressed (JUCE's press action): its box opens.
    CHECK (name.activate());
    CHECK (name.isBeingEdited());
    name.hideEditor (true);
    name.setEditable (false, false);
    CHECK (name.role() == Role::label);
}

TEST ("window (0197, layer 7): a view knows the window of Kalibre's own it's in, and its place on the screen there; one JUCE carries, or none, isn't in one")
{
    std::vector<std::string> log;
    struct Placed : Screen { draw::Point screenOrigin() const override { return { 300, 200 }; } };
    Told root ("root", log), panel ("panel", log), button ("button", log), loose ("loose", log), looseChild ("looseChild", log);
    root.add (panel);
    panel.add (button);
    panel.setBounds ({ 10, 20, 200, 100 });
    button.setBounds ({ 5, 6, 40, 20 });
    loose.add (looseChild);
    CHECK (Window::holding (button) == nullptr);   // not shown yet
    {
        Window window (root);
        window.setSize (400, 300);
        Placed screen;
        window.setSystem (&screen);
        CHECK (Window::holding (button) == &window);
        CHECK (Window::holding (root) == &window);
        CHECK (Window::holding (looseChild) == nullptr);
        const auto r = window.screenAreaOf (button);
        CHECK_EQ (r.x, 315.0f);
        CHECK_EQ (r.y, 226.0f);
        CHECK_EQ (r.w, 40.0f);
        CHECK_EQ (r.h, 20.0f);
        panel.remove (button);
        CHECK (Window::holding (button) == nullptr);   // taken out
        panel.add (button);
    }
    CHECK (Window::holding (button) == nullptr);   // the window's gone
}

TEST ("window (0197, layer 7): while the app has something modal open, a press, the wheel and the keys go to it, not to the views, as JUCE's; every move is watched")
{
    std::vector<std::string> log;
    Told root ("root", log), a ("a", log);
    root.add (a);
    a.setBounds ({ 0, 0, 100, 100 });
    a.usesKeys = true;
    Window window (root);
    window.setSize (200, 200);
    Screen screen;
    window.setSystem (&screen);
    bool modal = false;
    int attempts = 0, watchedInput = 0;
    std::vector<std::string> keysToModal;
    Window::setGate ({ [&] { return modal; }, [&] { ++attempts; },
                       [&] (const Key& k) { keysToModal.push_back (k.description().toStdString()); return true; } });
    Window::setInputWatch ([&] { ++watchedInput; });

    window.mouseDown ({ 10, 10 }, left, 1.0);
    window.mouseUp ({ 10, 10 }, {}, 1.1);
    CHECK (std::find (log.begin(), log.end(), "down a 10,10 x1") != log.end());
    log.clear();

    modal = true;
    window.mouseMove ({ 20, 20 }, {}, 2.0);
    window.mouseDown ({ 20, 20 }, left, 2.1);
    window.mouseDrag ({ 30, 30 }, left, 2.2);
    window.mouseUp ({ 30, 30 }, {}, 2.3);
    window.wheel ({ 30, 30 }, Wheel {}, {}, 2.4);
    CHECK (window.key (Key ('X')));
    CHECK_EQ (attempts, 2);   // the press and the wheel
    CHECK_EQ (keysToModal.size(), (size_t) 1);
    CHECK (log.empty());      // nothing reached the views: no move, press, drag, wheel or key
    CHECK (watchedInput >= 4);

    modal = false;
    window.mouseDown ({ 40, 40 }, left, 3.0);
    window.mouseUp ({ 40, 40 }, {}, 3.1);
    CHECK (std::find (log.begin(), log.end(), "down a 40,40 x1") != log.end());
    Window::setGate ({});
    Window::setInputWatch ({});
}

TEST ("window (0197, layer 7): a pop-up window (the toolbox) takes all the input while it's open: a press or the wheel in another window closes it and does nothing there, a key there is the pop-up's, and it closes when it gives up the keys")
{
    std::vector<std::string> log;
    Told root ("root", log), a ("a", log), boxRoot ("box", log), b ("b", log);
    root.add (a);
    a.setBounds ({ 0, 0, 100, 100 });
    a.usesKeys = true;
    boxRoot.add (b);
    b.setBounds ({ 0, 0, 50, 50 });
    b.usesKeys = true;
    Window main (root), box (boxRoot);
    main.setSize (200, 200);
    box.setSize (50, 50);
    Screen s1, s2;
    main.setSystem (&s1);
    box.setSystem (&s2);
    int closed = 0;
    Window::setPopup (&box, [&] { ++closed; Window::setPopup (nullptr, {}); });
    CHECK (Window::popup() == &box);

    // In the pop-up itself: as ever.
    box.mouseDown ({ 10, 10 }, left, 1.0);
    box.mouseUp ({ 10, 10 }, {}, 1.1);
    CHECK (std::find (log.begin(), log.end(), "down b 10,10 x1") != log.end());
    b.setWantsKeyboardFocus (true);
    b.grabKeyboardFocus();
    CHECK (box.focused() == &b);
    log.clear();
    // A key in the other window: the pop-up's.
    CHECK (main.key (Key ('X')));
    CHECK (std::find (log.begin(), log.end(), "key b X") != log.end());
    CHECK (std::find (log.begin(), log.end(), "key a X") == log.end());
    log.clear();
    // A move there isn't told; the wheel closes it.
    main.mouseMove ({ 20, 20 }, {}, 2.0);
    main.wheel ({ 20, 20 }, Wheel {}, {}, 2.1);
    CHECK (log.empty());
    CHECK_EQ (closed, 1);
    // Open again: a press there closes it, and goes no further.
    Window::setPopup (&box, [&] { ++closed; Window::setPopup (nullptr, {}); });
    main.mouseDown ({ 20, 20 }, left, 3.0);
    main.mouseUp ({ 20, 20 }, {}, 3.1);
    CHECK_EQ (closed, 2);
    CHECK (std::find (log.begin(), log.end(), "down a 20,20 x1") == log.end());
    CHECK (Window::popup() == nullptr);
    // Closed: the other window as ever.
    main.mouseDown ({ 30, 30 }, left, 4.0);
    main.mouseUp ({ 30, 30 }, {}, 4.1);
    CHECK (std::find (log.begin(), log.end(), "down a 30,30 x1") != log.end());

    // Open again: giving up the keys (a click in another app) closes it, a moment later.
    Window::setPopup (&box, [&] { ++closed; Window::setPopup (nullptr, {}); });
    box.activeChanged (true);
    box.activeChanged (false);
    CHECK_EQ (closed, 2);
    messages::runDispatchLoopUntil (50);
    CHECK_EQ (closed, 3);
    CHECK (Window::popup() == nullptr);
}

TEST ("window (0199, layer 5): a window that waits for an answer (a question) takes all the input while it's open: a press elsewhere brings it to the front and does nothing there, a key elsewhere is its, it stays when it gives up the keys; one asked over it takes the input until it's answered")
{
    std::vector<std::string> log;
    Told root ("root", log), a ("a", log), qRoot ("q", log), b ("b", log), q2Root ("q2", log), c ("c", log);
    root.add (a);
    a.setBounds ({ 0, 0, 100, 100 });
    a.usesKeys = true;
    qRoot.add (b);
    b.setBounds ({ 0, 0, 50, 50 });
    b.usesKeys = true;
    b.setWantsKeyboardFocus (true);
    q2Root.add (c);
    c.setBounds ({ 0, 0, 50, 50 });
    c.usesKeys = true;
    c.setWantsKeyboardFocus (true);
    Window main (root), question (qRoot), over (q2Root);
    main.setSize (200, 200);
    question.setSize (50, 50);
    over.setSize (50, 50);
    Screen s1, s2, s3;
    main.setSystem (&s1);
    question.setSystem (&s2);
    over.setSystem (&s3);
    int fronted = 0;
    Window::addModal (question, { [&] { ++fronted; }, false });
    CHECK (Window::modal() == &question);
    b.grabKeyboardFocus();
    log.clear();
    // A press in the main window: the question to the front, nothing done there.
    main.mouseDown ({ 20, 20 }, left, 1.0);
    main.mouseUp ({ 20, 20 }, {}, 1.1);
    CHECK_EQ (fronted, 1);
    CHECK (std::find (log.begin(), log.end(), "down a 20,20 x1") == log.end());
    // A key there: the question's.
    CHECK (main.key (Key ('X')));
    CHECK (std::find (log.begin(), log.end(), "key b X") != log.end());
    // Giving up the keys: it stays.
    question.activeChanged (true);
    question.activeChanged (false);
    messages::runDispatchLoopUntil (50);
    CHECK (Window::modal() == &question);
    // One asked over it: it takes the input, the first waits too.
    int frontedOver = 0;
    Window::addModal (over, { [&] { ++frontedOver; }, false });
    CHECK (Window::modal() == &over);
    question.mouseDown ({ 10, 10 }, left, 2.0);
    question.mouseUp ({ 10, 10 }, {}, 2.1);
    CHECK_EQ (frontedOver, 1);
    CHECK (std::find (log.begin(), log.end(), "down b 10,10 x1") == log.end());
    // Answered: the first again.
    Window::removeModal (over);
    CHECK (Window::modal() == &question);
    question.mouseDown ({ 10, 10 }, left, 3.0);
    question.mouseUp ({ 10, 10 }, {}, 3.1);
    CHECK (std::find (log.begin(), log.end(), "down b 10,10 x1") != log.end());
    Window::removeModal (question);
    CHECK (Window::modal() == nullptr);
    main.mouseDown ({ 30, 30 }, left, 4.0);
    main.mouseUp ({ 30, 30 }, {}, 4.1);
    CHECK (std::find (log.begin(), log.end(), "down a 30,30 x1") != log.end());
}

TEST ("window (0197, layer 7): a drag can carry a picture drawn for it (a clip's chip), held where it's asked, and drop as any other")
{
    std::vector<std::string> log;
    struct Bin : Told, DropTarget
    {
        using Told::Told;
        bool interestedInDrag (const DragItem&) override { return true; }
        void dropped (const DragItem& d) override { log.push_back ("dropped " + d.description.toStdString() + " on " + name); }
    };
    struct Source : Told
    {
        using Told::Told;
        bool begun = false;
        void mouseDrag (const Mouse& m) override
        {
            Told::mouseDrag (m);
            if (begun) return;
            begun = true;
            auto chip = std::make_shared<draw::List>();
            chip->fillRoundedRect ({ 1, 1, 158, 22 }, 4);
            peer()->startDragOf ("clip:7", chip, { 160, 24 }, { -80, -12 });
        }
    };
    Told root ("root", log);
    Source source ("source", log);
    Bin bin ("bin", log);
    root.add (source);
    root.add (bin);
    source.setBounds ({ 0, 0, 50, 50 });
    bin.setBounds ({ 100, 0, 200, 100 });
    Window window (root);
    window.setSize (400, 200);
    Screen screen;
    window.setSystem (&screen);
    window.mouseDown ({ 10, 10 }, left, 1.0);
    window.mouseDrag ({ 20, 10 }, left, 1.1);
    CHECK (window.isDragging());
    window.mouseDrag ({ 150, 50 }, left, 1.2);
    CHECK (window.dragTarget() == &bin);
    window.mouseUp ({ 150, 50 }, {}, 1.3);
    CHECK (std::find (log.begin(), log.end(), "dropped clip:7 on bin") != log.end());
}

namespace
{
// Writes down each key state it's told, and what it finds held then.
struct Holder : View
{
    Holder (std::string n, std::vector<std::string>& l) : name (std::move (n)), log (l) {}
    std::string name;
    std::vector<std::string>& log;
    bool uses = false;
    bool keyStateChanged (bool down) override
    {
        log.push_back (name + (down ? " down" : " up") + (isHeldNow (Key ('A')) ? " A held" : "")
                       + (isHeldNow (Key ('A', Modifiers (Modifiers::shift))) ? " shift-A held" : ""));
        return uses;
    }
};
} // namespace

TEST ("window (0199, layer 4): a key held and let go is told to the view with the keys, then its parents, as JUCE's keyStateChanged; what's held is a letter whatever its case, with just its modifiers, forgotten when the window gives up the keys")
{
    std::vector<std::string> log;
    Holder root ("root", log), child ("child", log);
    root.add (child);
    root.setBounds (0, 0, 200, 100);
    child.setBounds (10, 10, 50, 20);
    child.setWantsKeyboardFocus (true);
    Window w (root);
    Screen screen;
    w.setSystem (&screen);
    w.setSize (200, 100);
    w.activeChanged (true);
    child.grabKeyboardFocus();

    // As a system's window tells it: noted held, then told.
    noteKeyHeld ('a', true, {});
    CHECK (! w.keyState (true));
    CHECK_EQ (log.size(), (size_t) 2);   // unused: on to the parent
    if (log.size() == 2) { CHECK_EQ (log[0], std::string ("child down A held")); CHECK_EQ (log[1], std::string ("root down A held")); }
    CHECK (isHeldNow (Key ('a')));       // a letter whatever its case, as JUCE's

    // Used by the view with the keys: not passed on.
    log.clear();
    child.uses = true;
    noteKeyHeld (0, true, Modifiers (Modifiers::shift));   // Shift pressed too
    CHECK (w.keyState (true));
    CHECK_EQ (log.size(), (size_t) 1);
    if (! log.empty()) CHECK_EQ (log[0], std::string ("child down shift-A held"));   // with Shift, not plain

    noteKeyHeld ('A', false, Modifiers (Modifiers::shift));
    log.clear();
    w.keyState (false);
    if (! log.empty()) CHECK_EQ (log[0], std::string ("child up"));
    CHECK (! isHeldNow (Key ('A', Modifiers (Modifiers::shift))));

    // Held when the window gives up the keys: forgotten, and told.
    noteKeyHeld ('A', true, {});
    log.clear();
    w.activeChanged (false);
    CHECK (! isHeldNow (Key ('A')));
    CHECK_EQ (log.size(), (size_t) 1);
    if (! log.empty()) CHECK_EQ (log[0], std::string ("child up"));
}

TEST ("window (0199, layer 7, piece 6, step 11): one of Kalibre's windows at a time has the keys, as the system gives them to one: another taking them is told it lost them; one never told it has them, or hidden, is never the window in front")
{
    // Found by Build 907 on Linux (no window manager, the keys following the pointer):
    // an older window still said it had the keys, and the X/Y Morph's corner opened
    // beside it, not beside Kalibre's window in front.
    struct Shown : Screen
    {
        bool shown = true;
        bool onScreen() const override { return shown; }
    };
    // A window starts able to take keys, but isn't in front until its system says so:
    // b, made first, never told (no window manager, the pointer never over it).
    View ra, rb;
    Window b (rb), a (ra);
    Shown sa, sb;
    a.setSystem (&sa);
    b.setSystem (&sb);
    CHECK (Window::activeWindow() == nullptr);
    a.activeChanged (true);
    CHECK (Window::activeWindow() == &a);
    b.activeChanged (true);   // b's told first, a's told it lost them a moment later
    CHECK (! a.isActive());
    CHECK (b.isActive());
    CHECK (Window::activeWindow() == &b);
    a.activeChanged (false);   // a's own word, late: b keeps them
    CHECK (b.isActive());
    sb.shown = false;          // b hidden, its word that it lost the keys not come
    CHECK (Window::activeWindow() == nullptr);
    a.setSystem (nullptr);
    b.setSystem (nullptr);
}

TEST ("window (0196 layer 6, 0199 layer 7 piece 8): a view marked heavy is drawn on the graphics card in Kalibre's own window, as JUCE's carrier drew it, in its place at the screen's scale")
{
    if (! gpu::cardDrawing() || gpu::ViewDrawing::renderer() == nullptr || ! gpu::ViewDrawing::renderer()->onCard())
    {
        std::printf ("    the card doesn't draw here (switched off, or software only)\n");
        return;
    }
    // Whole-pixel squares in a pattern: so many calls a frame.
    struct Pattern : View
    {
        int painted = 0;
        void paint (draw::Canvas& g) override
        {
            ++painted;
            g.setColour (draw::Colour (0xff181818));
            g.fillAll();
            for (int y = 0; y < 26; ++y)
                for (int x = 0; x < 38; ++x)
                {
                    g.setColour (draw::Colour (0xff000000u | (uint32_t) (x * 6) << 16 | (uint32_t) (y * 8) << 8 | 0x40u));
                    g.fillRect ({ (float) x * 10, (float) y * 10, 7, 7 });
                }
        }
    };
    View root;
    Pattern heavy, light;
    root.add (heavy);
    root.add (light);
    heavy.setBounds (10, 20, 380, 260);
    light.setBounds (400, 20, 100, 100);
    heavy.setDrawnOnCard (true);
    heavy.cardDrawing().from = 0;   // every frame on the card after the first (by calls, not this machine's speed)
    Window w (root);
    Screen screen;
    screen.scale = 2.0f;
    w.setSystem (&screen);
    w.setSize (520, 300);
    auto frame = [&] (draw::List& list)
    {
        list.clear();
        w.paint (list, { 0, 0, 520, 300 });
        int pictures = 0, squares = 0;
        draw::Rect at;
        for (auto& c : list.calls)
        {
            if (c.op == draw::List::Op::Picture) { ++pictures; at = { c.f[0], c.f[1], c.f[2], c.f[3] }; }
            if (c.op == draw::List::Op::FillRect && c.f[0] >= 10 && c.f[0] < 390) ++squares;
        }
        return std::make_tuple (pictures, squares, at);
    };
    draw::List list;
    // The first frame is the software's all through, as JUCE's carrier's was.
    auto [p1, s1, at1] = frame (list);
    CHECK_EQ (p1, 0);
    CHECK_EQ (s1, 26 * 38);
    CHECK (! heavy.cardDrawing().lastOnCard);
    // The next, the card's: one picture where the view is, its pixels the screen's.
    auto [p2, s2, at2] = frame (list);
    CHECK (heavy.cardDrawing().lastOnCard);
    CHECK_EQ (p2, 1);
    CHECK_EQ (s2, 0);
    CHECK (at2 == (draw::Rect { 10, 20, 380, 260 }));
    if (p2 == 1)
        for (auto& c : list.calls)
            if (c.op == draw::List::Op::Picture)
            {
                const auto& pic = *list.pictures[(size_t) c.a];
                CHECK_EQ (pic.width, 760);
                CHECK_EQ (pic.height, 520);
                // A square's middle and the ground between, to the value.
                CHECK_EQ (pic.pixels[(size_t) (2 * 3) * 760 + 2 * 3], (uint32_t) 0xff000040);
                CHECK_EQ (pic.pixels[(size_t) (2 * 8) * 760 + 2 * 8], (uint32_t) 0xff181818);
                CHECK_EQ (pic.pixels[(size_t) (2 * 103) * 760 + 2 * 53], (uint32_t) (0xff000040u | (5u * 6) << 16 | (10u * 8) << 8));
            }
    CHECK_EQ (heavy.painted, 2);
    CHECK (! light.cardDrawing().lastOnCard);   // not marked: the software's
}
