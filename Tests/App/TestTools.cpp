// The toolbox (decision 0092): Control-right-click opens it over the arrangement
// and the piano roll; each tool, driven with the mouse, is one undo step.
#include "Check.h"
#include "Messages.h"
#include "Theme.h"
#include "Uikf.h"
#include "References.h"   // KALIBRE_TESTS_ASK_JUCE
#if KALIBRE_TESTS_ASK_JUCE
 #include "UiJuce.h"   // the toolbox test's check that it's not JUCE's (until step e)
#endif
#include "Maths.h"
#include "Held.h"
#include "Arrange.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "PianoRoll.h"
#include "PluginManager.h"
#include "ToolPicker.h"
#include "MainWindow.h"
#include "SettingsWindow.h"
#include "Window.h"

using namespace kal;
using tools::Tool;

namespace
{
// The mouse given straight to a view of Kalibre's own, as JUCE's MouseEvents were to its
// carrier (0199 layer 7, piece 8: an API move): its buttons and keys held, kf's.
using Mods = int;
const Mods left = kf::ui::Modifiers::leftButton;

kf::ui::Mouse event (kf::ui::View&, kf::draw::IntPoint p, Mods mods, kf::draw::IntPoint down, bool dragged)
{
    kf::ui::Mouse e;
    e.position = e.screenPosition = { (float) p.x, (float) p.y };
    e.downPosition = { (float) down.x, (float) down.y };
    e.mods = kf::ui::Modifiers (mods);
    e.clicks = 1;
    e.movedSinceDown = dragged;
    e.time = e.downTime = kf::time::msCounterHiRes() / 1000.0;
    return e;
}
kf::ui::View& viewOf (kf::ui::View& v) { return v; }
template <typename T> kf::ui::View& viewOf (testing::Held<T>& h) { return *h; }

template <typename V>
void click (V& on, kf::draw::IntPoint p, Mods mods = left)
{
    auto& comp = viewOf (on);
    comp.mouseDown (event (comp, p, mods, p, false));
    comp.mouseUp (event (comp, p, mods, p, false));
}

// `moves`: how many mouse events the drag is; a quick drag is only one or two.
template <typename V>
void drag (V& on, kf::draw::IntPoint from, kf::draw::IntPoint to, Mods mods = left, int moves = 8)
{
    auto& comp = viewOf (on);
    comp.mouseDown (event (comp, from, mods, from, false));
    for (int i = 1; i <= moves; ++i)
    {
        const auto p = from + (to - from) * i / moves;
        comp.mouseDrag (event (comp, p, mods, from, true));
    }
    comp.mouseUp (event (comp, to, mods, from, true));
}

ToolBox* openToolBox()
{
    return ToolBox::open();   // in Kalibre's own window or JUCE's (0197 layer 7)
}

struct Song
{
    PluginManager plugins;
    Engine engine { plugins };
    Controller c { engine };
    Id one = 0, two = 0;
    Song()
    {
        c.project = Project();
        one = edit::addTrack (c.project, TrackKind::Track, "One");
        two = edit::addTrack (c.project, TrackKind::Track, "Two");
        c.refresh();
    }
};

struct ArrangeView
{
    testing::Held<Arrange> view;   // in a window of Kalibre's own (0199 layer 7, piece 8)
    explicit ArrangeView (Controller& c) : view (c)
    {
        view.setSize (1400, 600);
        view->timeline.startTick = 0;
        view->timeline.pixelsPerTick = 100.0 / PPQ;   // a beat is 100 points
        c.refresh();
        kf::messages::runDispatchLoopUntil (20);
    }
    // The middle of a track's lane (the tracks are 64 points tall, first to last).
    kf::draw::IntPoint at (Tick t, int track) const
    {
        return { view->headerWidth() + kf::roundToInt (view->timeline.x (t)), view->rulerHeight() + track * theme::px (64) + theme::px (32) };
    }
    // A clip's name bar, where dragging moves it (0141); the upper and lower halves of a lane.
    kf::draw::IntPoint bar (Tick t, int track) const { return at (t, track).withY (view->rulerHeight() + track * theme::px (64) + theme::px (9)); }
    kf::draw::IntPoint upper (Tick t, int track) const { return at (t, track).withY (view->rulerHeight() + track * theme::px (64) + theme::px (14)); }
    kf::draw::IntPoint lower (Tick t, int track) const { return at (t, track).withY (view->rulerHeight() + track * theme::px (64) + theme::px (50)); }
};
} // namespace

TEST ("tools: Control-right-click opens the toolbox over the arrangement; a click in it picks the tool")
{
    Song s;
    ArrangeView a (s.c);
    // Control-click alone is still the Mac's right-click: no toolbox.
    CHECK (openToolBox() == nullptr);
    a.view->mouseDown (event (*a.view, a.at (PPQ * 20, 1), (kf::ui::Modifiers::ctrl | kf::ui::Modifiers::rightButton), a.at (PPQ * 20, 1), false));
    auto* box = openToolBox();
    CHECK (box != nullptr);
    if (! box) return;
    // The arrangement's tools: no Drumstick; Time Warp there.
    CHECK_EQ (box->shown.size(), size_t (12));
    CHECK (std::find (box->shown.begin(), box->shown.end(), Tool::Drumstick) == box->shown.end());
    // Clicking Split picks it, and the toolbox goes.
    const int split = (int) (std::find (box->shown.begin(), box->shown.end(), Tool::Split) - box->shown.begin());
    const auto p = box->cellBounds (split).getCentre();
    kf::ui::Mouse click;
    click.position = click.downPosition = { (float) p.x, (float) p.y };
    click.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton);
    box->mouseUp (click);
    kf::messages::runDispatchLoopUntil (50);
    CHECK (s.c.arrangeTool.tool == Tool::Split);
    // JUCE lets a modal window go a moment after it's dismissed: waited for (the toolbox flake, 13 December).
    for (int ms = 0; openToolBox() != nullptr && ms < 2000; ms += 10) kf::messages::runDispatchLoopUntil (10);
    CHECK (openToolBox() == nullptr);
    CHECK (s.c.message.contains ("Split"));
    // The piano roll keeps its own tool.
    CHECK (s.c.rollTool.tool == Tool::Select);
}

TEST ("tools (0197, layer 2): the toolbox is Kalibre's own view: the piano roll's tools, the one under the pointer lit, Esc closes it")
{
    Song s;
    ToolBox::show (s.c, tools::Area::Roll, { 300, 300 });
    auto* box = openToolBox();
    CHECK (box != nullptr);
    if (! box) return;
    CHECK_EQ (box->title(), kf::String ("Tools"));
    CHECK (std::find (box->shown.begin(), box->shown.end(), Tool::Drumstick) != box->shown.end());   // the roll's
    // The pointer over the second tool lights it.
    kf::ui::Mouse over;
    const auto p = box->cellBounds (1).getCentre();
    over.position = { (float) p.x, (float) p.y };
    box->mouseMove (over);
    CHECK_EQ (box->hovered, 1);
    box->mouseExit (over);
    CHECK_EQ (box->hovered, -1);
    // Esc: gone, the tool unchanged.
    CHECK (box->keyPressed (kf::ui::Key (kf::ui::Key::escape)));
    for (int ms = 0; openToolBox() != nullptr && ms < 2000; ms += 10) kf::messages::runDispatchLoopUntil (10);
    CHECK (openToolBox() == nullptr);
    CHECK (s.c.rollTool.tool == Tool::Select);
}

TEST ("fx tracks: added from the menu, a clip by double-clicking its lane, its fades dragged at its top corners; nothing records into it")
{
    Song s;
    auto& c = s.c;
    c.focusOn (s.two);
    const Id fx = c.addTrack (TrackKind::Fx);
    CHECK (c.project.track (fx) && c.project.track (fx)->isFx());
    CHECK_EQ (c.project.indexOf (fx), 2);
    CHECK (c.zoneTab == ZoneTab::Devices);   // its effects, to add to
    c.arm (fx, ArmFor::Audio);
    CHECK (! c.project.track (fx)->armed);
    ArrangeView a (c);
    // Double-click its lane: a clip a bar long, chosen, its track's effects shown.
    c.zoneTab = ZoneTab::Editor;
    const auto p = a.at (PPQ * 4 + PPQ / 2, 2);
    a.view->mouseDoubleClick (event (*a.view, p, left, p, false));
    const auto& clips = c.project.track (fx)->clips();
    CHECK_EQ (clips.size(), size_t (1));
    if (clips.empty()) return;
    CHECK_EQ (clips.front().start, PPQ * 4);
    CHECK (c.zoneTab == ZoneTab::Devices);
    // Its fade in dragged from its top left corner, a beat (half a second) in, one undo step.
    const auto steps = c.history.size();
    const int top = a.view->rulerHeight() + 2 * theme::px (64) + 2 + 16 + 4;
    drag (a.view, { a.at (PPQ * 4, 2).x, top }, { a.at (PPQ * 5, 2).x, top });
    CHECK (std::abs (c.project.track (fx)->clips().front().audio.fadeIn - 0.5) < 0.02);
    CHECK_EQ (c.history.size(), steps + 1);
    // And its fade out from its top right corner.
    const Tick end = c.project.track (fx)->clips().front().end();
    drag (a.view, { a.at (end, 2).x - 1, top }, { a.at (end - PPQ, 2).x, top });
    CHECK (std::abs (c.project.track (fx)->clips().front().audio.fadeOut - 0.5) < 0.02);
}

TEST ("tools: Split, Glue, Mute and Erase in the arrangement, each one undo step")
{
    Song s;
    auto& c = s.c;
    const Id clip = edit::addMidiClip (c.project, s.one, 0, PPQ * 8);
    edit::addMidiClip (c.project, s.one, PPQ * 12, PPQ * 4);
    c.arrangeGrid = PPQ;
    c.refresh();
    ArrangeView a (c);

    // Split: a click cuts the clip at the grid line nearest it.
    c.chooseTool (tools::Area::Arrange, Tool::Split);
    auto steps = c.history.size();
    click (a.view, a.at (PPQ * 3 + 20, 0));
    CHECK_EQ (c.project.track (s.one)->clips().size(), size_t (3));
    CHECK_EQ (c.project.clip (clip)->length, PPQ * 3);
    CHECK_EQ (c.history.size(), steps + 1);

    // Glue: the first piece clicked joins the next.
    c.chooseTool (tools::Area::Arrange, Tool::Glue);
    steps = c.history.size();
    click (a.view, a.at (PPQ, 0));
    CHECK_EQ (c.project.track (s.one)->clips().size(), size_t (2));
    CHECK_EQ (c.history.size(), steps + 1);

    // Mute: a click mutes it; again unmutes.
    c.chooseTool (tools::Area::Arrange, Tool::Mute);
    steps = c.history.size();
    click (a.view, a.at (PPQ, 0));
    const auto& clips = c.project.track (s.one)->clips();
    CHECK (clips.front().muted);
    CHECK_EQ (c.history.size(), steps + 1);
    click (a.view, a.at (PPQ, 0));
    CHECK (! c.project.track (s.one)->clips().front().muted);

    // Erase: one drag over both clips takes both, one undo step.
    c.chooseTool (tools::Area::Arrange, Tool::Erase);
    steps = c.history.size();
    drag (a.view, a.at (PPQ, 0), a.at (PPQ * 14, 0), left, 1);   // quick: one move, both still erased
    CHECK (c.project.track (s.one)->clips().empty());
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK (c.undo());
    CHECK_EQ (c.project.track (s.one)->clips().size(), size_t (2));
}

TEST ("tools: Draw makes a clip as long as the drag; Range clears a stretch on the tracks dragged over")
{
    Song s;
    auto& c = s.c;
    c.arrangeGrid = PPQ;
    edit::addMidiClip (c.project, s.one, 0, PPQ * 8);
    edit::addMidiClip (c.project, s.two, 0, PPQ * 8);
    c.refresh();
    ArrangeView a (c);

    c.chooseTool (tools::Area::Arrange, Tool::Draw);
    drag (a.view, a.at (PPQ * 10, 1), a.at (PPQ * 13, 1));
    const auto& two = c.project.track (s.two)->clips();
    CHECK_EQ (two.size(), size_t (2));
    CHECK_EQ (two.back().start, PPQ * 10);
    CHECK_EQ (two.back().length, PPQ * 3);

    c.chooseTool (tools::Area::Arrange, Tool::Range);
    drag (a.view, a.at (PPQ * 2, 0), a.at (PPQ * 4, 1));
    CHECK_EQ (c.range.tracks.size(), size_t (2));
    CHECK_EQ (c.range.from, PPQ * 2);
    CHECK_EQ (c.range.to, PPQ * 4);
    const auto steps = c.history.size();
    c.deleteSelection();
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK (c.range.empty());
    for (auto t : { s.one, s.two })
    {
        const auto& cl = c.project.track (t)->clips();
        CHECK (cl.size() >= 2);
        CHECK_EQ (cl[0].end(), PPQ * 2);
        CHECK_EQ (cl[1].start, PPQ * 4);
    }
}

TEST ("tools: Time Warp moves a beat to where it's let go; Zoom and Hand only change the view")
{
    Song s;
    auto& c = s.c;
    c.arrangeGrid = PPQ;
    ArrangeView a (c);
    c.chooseTool (tools::Area::Arrange, Tool::TimeWarp);
    const auto steps = c.history.size();
    // Bar 3 dragged half a beat later: the two bars before it slow down.
    drag (a.view, a.at (PPQ * 8, 0), a.at (PPQ * 8 + PPQ / 2, 0));
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK (std::abs (c.project.tempo.secondsAt (PPQ * 8) - 4.25) < 0.01);
    CHECK (std::abs (c.project.tempo.bpmAt (PPQ * 8) - 120.0) < 1e-6);

    c.chooseTool (tools::Area::Arrange, Tool::Zoom);
    const double before = a.view->timeline.pixelsPerTick;
    click (a.view, a.at (PPQ * 4, 0));
    CHECK (std::abs (a.view->timeline.pixelsPerTick - before * 2) < 1e-9);
    click (a.view, a.at (PPQ * 4, 0), (kf::ui::Modifiers::leftButton | kf::ui::Modifiers::alt));
    CHECK (std::abs (a.view->timeline.pixelsPerTick - before) < 1e-9);

    c.chooseTool (tools::Area::Arrange, Tool::Hand);
    a.view->timeline.startTick = PPQ * 8;
    drag (a.view, a.at (PPQ * 10, 0), a.at (PPQ * 10, 0) + kf::draw::IntPoint (100, 0));
    CHECK (std::abs (a.view->timeline.startTick - PPQ * 7) < 2);
    CHECK_EQ (c.history.size(), steps + 1);
}

TEST ("tools: in the piano roll, Draw, Erase, Mute, Split, Drumstick and Line; Select keeps decision 0009")
{
    Song s;
    auto& c = s.c;
    const Id clip = edit::addMidiClip (c.project, s.one, 0, PPQ * 8);
    const Id held = edit::addNote (c.project, clip, { 0, 0, PPQ * 2, 60 });
    c.grid = PPQ / 2;
    c.refresh();
    c.selectClip (clip);
    testing::Held<PianoRoll> roll (c);
    roll.setSize (1200, 700);
    roll->timeline.startTick = 0;
    roll->timeline.pixelsPerTick = 100.0 / PPQ;
    roll->rowHeight = 12;
    roll->scrollPitch = 72;
    auto at = [&] (Tick t, int pitch)
    {
        return kf::draw::IntPoint (theme::px (56) + kf::roundToInt (roll->timeline.x (t)), theme::px (20) + kf::roundToInt ((72.0f - (float) pitch) * 12.0f) + 6);
    };
    auto notes = [&] { return c.project.clip (clip)->midi.notes; };

    // Select (the rules, 0009): a click on a note doesn't add one.
    click (roll, at (PPQ / 2, 60));
    CHECK_EQ (notes().size(), size_t (1));

    // Draw: a note even over the one there.
    c.chooseTool (tools::Area::Roll, Tool::Draw);
    click (roll, at (PPQ / 2 + 10, 60));
    CHECK_EQ (notes().size(), size_t (2));

    // Mute: the held note is kept but muted (where the drawn one, as long as the last clicked, doesn't cover it).
    c.chooseTool (tools::Area::Roll, Tool::Mute);
    click (roll, at (10, 60));
    bool muted = false;
    for (auto& n : notes()) if (n.id == held) muted = n.muted;
    CHECK (muted);

    // Split: the held note cut at the grid line.
    c.chooseTool (tools::Area::Roll, Tool::Split);
    click (roll, at (PPQ / 4 + 10, 60));
    CHECK_EQ (notes().size(), size_t (3));

    // Erase: a drag along the row takes all of them, one undo step.
    c.chooseTool (tools::Area::Roll, Tool::Erase);
    auto steps = c.history.size();
    drag (roll, at (10, 60), at (PPQ * 2 - 10, 60));
    CHECK (notes().empty());
    CHECK_EQ (c.history.size(), steps + 1);

    // Drumstick: a hit every grid step dragged over, one undo step; a click on one takes it away.
    c.chooseTool (tools::Area::Roll, Tool::Drumstick);
    steps = c.history.size();
    drag (roll, at (10, 36), at (PPQ * 2 - 10, 36), left, 1);   // quick: one move, every step still hit
    CHECK_EQ (notes().size(), size_t (4));
    CHECK_EQ (c.history.size(), steps + 1);
    for (auto& n : notes()) { CHECK_EQ (n.pitch, 36); CHECK_EQ (n.length, PPQ / 2); }
    click (roll, at (10, 36));
    CHECK_EQ (notes().size(), size_t (3));

    // Line: a run of notes climbing from one end to the other.
    c.chooseTool (tools::Area::Roll, Tool::Line);
    drag (roll, at (PPQ * 4 + 10, 60), at (PPQ * 6 + 10, 64));
    int run = 0;
    for (auto& n : notes()) if (n.start >= PPQ * 4) ++run;
    CHECK_EQ (run, 5);
}

TEST ("tools: the Run tool draws a run along the scale; its ends and its line drag; a click opens it")
{
    Song s;
    auto& c = s.c;
    const Id clip = edit::addMidiClip (c.project, s.one, 0, PPQ * 16);
    c.grid = PPQ / 4;
    c.project.scale = {};   // C major
    c.refresh();
    c.selectClip (clip);
    testing::Held<PianoRoll> roll (c);
    roll.setSize (1400, 700);
    // Questions asked over it, as over the main window (JUCE's carrier was their window before, 0199 layer 7, piece 8).
    ui::setHostView (&roll.view, nullptr);
    struct Unhost { ~Unhost() { ui::setHostView (nullptr, nullptr); } } unhost;
    roll->timeline.startTick = 0;
    roll->timeline.pixelsPerTick = 100.0 / PPQ;
    roll->rowHeight = 12;
    roll->scrollPitch = 84;
    auto at = [&] (Tick t, int pitch)
    {
        return kf::draw::IntPoint (theme::px (56) + kf::roundToInt (roll->timeline.x (t)), theme::px (20) + kf::roundToInt ((84.0f - (float) pitch) * 12.0f) + 6);
    };
    auto runs = [&] () -> const std::vector<Run>& { return c.project.clip (clip)->midi.runs; };
    auto notes = [&] () -> const std::vector<Note>& { return c.project.clip (clip)->midi.notes; };
    c.chooseTool (tools::Area::Roll, Tool::Run);
    CHECK (c.rollTool.mode() == 0);   // through the song's scale

    // Drawn: from C3 at beat 4 up to C4 a beat later, one undo step, every note in C major.
    auto steps = c.history.size();
    drag (roll, at (PPQ * 4, 60), at (PPQ * 5, 72));
    CHECK_EQ (runs().size(), size_t (1));
    if (runs().empty()) return;
    CHECK_EQ (runs()[0].start, PPQ * 4);
    CHECK_EQ (runs()[0].length, PPQ);
    CHECK_EQ (runs()[0].from, 60);
    CHECK_EQ (runs()[0].to, 72);
    CHECK_EQ (runs()[0].scale, RunScale::Song);
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK_EQ (notes().size(), size_t (8));
    for (auto& n : notes()) CHECK ((std::set<int> { 0, 2, 4, 5, 7, 9, 11 }.count (n.pitch % 12) == 1));

    // Its end dragged later and lower: longer, ending on G3; the start stays.
    drag (roll, at (PPQ * 5, 72), at (PPQ * 6, 67));
    CHECK_EQ (runs()[0].start, PPQ * 4);
    CHECK_EQ (runs()[0].length, PPQ * 2);
    CHECK_EQ (runs()[0].to, 67);
    // Its start dragged earlier and higher: the end stays where it was.
    drag (roll, at (PPQ * 4, 60), at (PPQ * 3, 62));
    CHECK_EQ (runs()[0].start, PPQ * 3);
    CHECK_EQ (runs()[0].length, PPQ * 3);
    CHECK_EQ (runs()[0].from, 62);
    CHECK_EQ (runs()[0].to, 67);
    // Its line dragged: the whole run moves a beat later and two notes up.
    const auto middle = (at (PPQ * 3, 62) + at (PPQ * 6, 67)) / 2;
    drag (roll, middle, middle + kf::draw::IntPoint (100, -24));
    CHECK_EQ (runs()[0].start, PPQ * 4);
    CHECK_EQ (runs()[0].length, PPQ * 3);
    CHECK_EQ (runs()[0].from, 64);
    CHECK_EQ (runs()[0].to, 69);
    CHECK_EQ (runs().size(), size_t (1));
    CHECK_EQ (c.history.size(), steps + 4);
    // Each was one undo step: undone, the end is back where it was dragged first.
    c.undo();
    CHECK_EQ (runs()[0].start, PPQ * 3);

    // With Select, a chosen run's ends drag too (the musician's answer); a click on one only keeps it chosen.
    c.chooseTool (tools::Area::Roll, Tool::Select);
    c.selectedNotes.clear();
    for (auto& n : notes()) if (n.run == runs()[0].id) c.selectedNotes.insert (n.id);
    CHECK (c.chosenRun() != nullptr);
    const Tick runEnd = runs()[0].start + runs()[0].length;
    drag (roll, at (runEnd, runs()[0].to), at (runEnd + PPQ, 71));
    CHECK_EQ (runs()[0].length, PPQ * 4);
    CHECK_EQ (runs()[0].to, 71);
    CHECK_EQ (runs()[0].start, PPQ * 3);
    click (roll, at (runs()[0].start, runs()[0].from));
    CHECK (uikf::askedOnScreen() == nullptr);
    CHECK (c.chosenRun() != nullptr);
    c.undo();

    // A glissando in the tool's other mode: every key.
    c.chooseTool (tools::Area::Roll, Tool::Run, 6);
    drag (roll, at (PPQ * 10, 48), at (PPQ * 11, 60));
    CHECK_EQ (runs().size(), size_t (2));
    if (runs().size() < 2) return;
    CHECK_EQ (runs()[1].scale, RunScale::Glissando);
    int gliss = 0;
    for (auto& n : notes()) if (n.run == runs()[1].id) ++gliss;
    CHECK_EQ (gliss, 13);

    // A click on a run's line chooses its notes and asks about it (its scale, how loud, Make Ordinary Notes).
    click (roll, at (PPQ * 10 + PPQ / 2, 54));
    CHECK (c.chosenRun() != nullptr && c.chosenRun()->id == runs()[1].id);
    auto* asked = uikf::askedOnScreen();   // a question of Kalibre's own (0199 layer 7, piece 8)
    CHECK (asked != nullptr);
    if (asked) asked->answer (0);
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (runs().size(), size_t (2));
}

#include "MainHeld.h"   // the main view in a window of Kalibre's own (0199 layer 7, piece 8, step c)

TEST ("tools: the number keys choose tools in Cubase's order, in each area that has the tool")
{
    kal::theme::LookAndFeel look;
    {
        Song s;
        testing::MainHeld w (s.c);
        s.c.keys.file = kf::File();   // not kept
        s.c.keys.resetAll();
        CHECK (s.c.keys.handle (kf::ui::Key ('3')));
        CHECK (s.c.arrangeTool.tool == Tool::Split);
        CHECK (s.c.rollTool.tool == Tool::Split);
        CHECK (s.c.keys.handle (kf::ui::Key ('8')));
        CHECK (s.c.arrangeTool.tool == Tool::Draw);
        CHECK (s.c.keys.handle (kf::ui::Key ('1')));
        CHECK (s.c.arrangeTool.tool == Tool::Select && s.c.rollTool.tool == Tool::Select);
        // Every tool is in the Keys tab; the Drumstick, given a key, is the piano roll's alone.
        int listed = 0;
        for (auto& k : s.c.keys.all()) listed += k.name.startsWith ("Tool: ") ? 1 : 0;
        CHECK_EQ (listed, tools::toolCount);
        s.c.keys.set ("toolDrumstick", kf::ui::Key ('k'));
        CHECK (s.c.keys.handle (kf::ui::Key ('k')));
        CHECK (s.c.rollTool.tool == Tool::Drumstick);
        CHECK (s.c.arrangeTool.tool == Tool::Select);
        s.c.keys.resetAll();
    }
}

TEST ("arrange: Shift-drag anywhere on a clip resizes it from its nearer edge, one undo step; a Shift-click only chooses (0095)")
{
    Song s;
    ArrangeView a (s.c);
    s.c.apply ("Clip", [&] (Project& p) { edit::addMidiClip (p, s.one, PPQ * 4, PPQ * 8); });   // beats 4 to 12
    const Id id = s.c.project.track (s.one)->clips().front().id;
    const Mods shift = kf::ui::Modifiers::leftButton | kf::ui::Modifiers::shift;
    const auto before = s.c.history.size();
    // From three quarters along, two beats right: the end follows, by two beats.
    drag (a.view, a.at (PPQ * 10, 0), a.at (PPQ * 12, 0), shift);
    CHECK_EQ (s.c.project.clip (id)->start, PPQ * 4);
    CHECK_EQ (s.c.project.clip (id)->end(), PPQ * 14);
    CHECK_EQ (s.c.history.size(), before + 1);
    // From near its start, a beat right: the start follows.
    drag (a.view, a.at (PPQ * 5, 0), a.at (PPQ * 6, 0), shift);
    CHECK_EQ (s.c.project.clip (id)->start, PPQ * 5);
    CHECK_EQ (s.c.project.clip (id)->end(), PPQ * 14);
    // A Shift-click changes nothing.
    const auto now = s.c.history.size();
    click (a.view, a.at (PPQ * 8, 0), shift);
    CHECK_EQ (s.c.history.size(), now);
    CHECK_EQ (s.c.project.clip (id)->length, PPQ * 9);
    // Without Shift, dragged by its name bar, it moves (0141).
    drag (a.view, a.bar (PPQ * 8, 0), a.bar (PPQ * 9, 0));
    CHECK_EQ (s.c.project.clip (id)->start, PPQ * 6);
    CHECK_EQ (s.c.project.clip (id)->length, PPQ * 9);
}

TEST ("arrange: dragging one of several chosen clips moves them all as far, one undo step; Option copies them all (found in the UAT)")
{
    Song s;
    ArrangeView a (s.c);
    s.c.apply ("Clips", [&] (Project& p)
    {
        edit::addMidiClip (p, s.one, 0, PPQ * 4);
        edit::addMidiClip (p, s.one, PPQ * 8, PPQ * 4);
        edit::addMidiClip (p, s.two, PPQ * 4, PPQ * 4);
    });
    const auto& ones = s.c.project.track (s.one)->clips();
    const Id first = ones[0].id, second = ones[1].id, third = s.c.project.track (s.two)->clips().front().id;
    const Mods command = kf::ui::Modifiers::leftButton | kf::ui::Modifiers::command;
    click (a.view, a.at (PPQ * 2, 0));
    click (a.view, a.at (PPQ * 10, 0), command);
    click (a.view, a.at (PPQ * 6, 1), command);
    CHECK_EQ (s.c.selectedClips.size(), (size_t) 3);
    const auto before = s.c.history.size();
    drag (a.view, a.bar (PPQ * 2, 0), a.bar (PPQ * 4, 0));   // two beats later, by its name bar (0141)
    CHECK_EQ (s.c.project.clip (first)->start, PPQ * 2);
    CHECK_EQ (s.c.project.clip (second)->start, PPQ * 10);
    CHECK_EQ (s.c.project.clip (third)->start, PPQ * 6);
    CHECK_EQ (s.c.history.size(), before + 1);
    s.c.undo();
    CHECK_EQ (s.c.project.clip (first)->start, (Tick) 0);
    CHECK_EQ (s.c.project.clip (third)->start, PPQ * 4);
}

TEST ("arrange: a clip moves by its name bar; dragging lower in it, or in a lane's lower half, marks a time range; a click still chooses it (0141)")
{
    Song s;
    ArrangeView a (s.c);
    s.c.apply ("Clips", [&] (Project& p)
    {
        edit::addMidiClip (p, s.one, PPQ * 4, PPQ * 4);
        edit::addMidiClip (p, s.two, PPQ * 4, PPQ * 4);
    });
    const Id clip = s.c.project.track (s.one)->clips().front().id;
    const auto before = s.c.history.size();
    // A click lower in the clip chooses it, as before.
    click (a.view, a.lower (PPQ * 5, 0));
    CHECK (s.c.selectedClips.count (clip));
    // Dragged lower in it, across both tracks: a range from beat 5 to 7 on both, nothing moved.
    drag (a.view, a.lower (PPQ * 5, 0), a.lower (PPQ * 7, 1));
    CHECK_EQ (s.c.project.clip (clip)->start, PPQ * 4);
    CHECK_EQ (s.c.history.size(), before);
    CHECK_EQ (s.c.range.from, PPQ * 5);
    CHECK_EQ (s.c.range.to, PPQ * 7);
    CHECK_EQ (s.c.range.tracks.size(), (size_t) 2);
    // In the lower half of empty space, the same (and backwards).
    drag (a.view, a.lower (PPQ * 11, 1), a.lower (PPQ * 9, 0));
    CHECK_EQ (s.c.range.from, PPQ * 9);
    CHECK_EQ (s.c.range.to, PPQ * 11);
    CHECK_EQ (s.c.range.tracks.size(), (size_t) 2);
    // By its name bar, it moves: one undo step.
    drag (a.view, a.bar (PPQ * 5, 0), a.bar (PPQ * 6, 0));
    CHECK_EQ (s.c.project.clip (clip)->start, PPQ * 5);
    CHECK_EQ (s.c.history.size(), before + 1);
    CHECK (s.c.range.empty());
    // A click in empty space still puts the cursor there.
    click (a.view, a.lower (PPQ * 10, 1));
    CHECK_EQ (s.c.cursor, PPQ * 10);
}

TEST ("arrange: dragging in a lane's upper half draws a box that chooses every clip it touches; Shift adds to what was chosen (0141)")
{
    Song s;
    ArrangeView a (s.c);
    s.c.apply ("Clips", [&] (Project& p)
    {
        edit::addMidiClip (p, s.one, PPQ * 2, PPQ * 2);
        edit::addMidiClip (p, s.one, PPQ * 6, PPQ * 2);
        edit::addMidiClip (p, s.two, PPQ * 4, PPQ * 2);
        edit::addMidiClip (p, s.two, PPQ * 9, PPQ * 2);
    });
    const auto& ones = s.c.project.track (s.one)->clips();
    const auto& twos = s.c.project.track (s.two)->clips();
    const Id a1 = ones[0].id, a2 = ones[1].id, b1 = twos[0].id, b2 = twos[1].id;
    const auto before = s.c.history.size();
    // From the empty start of track one, down and along to beat 7 on track two.
    drag (a.view, a.upper (PPQ / 2, 0), a.lower (PPQ * 7, 1));
    CHECK_EQ (s.c.selectedClips, (std::set<Id> { a1, a2, b1 }));
    CHECK_EQ (s.c.history.size(), before);           // choosing isn't an edit
    CHECK (s.c.range.empty());
    // Shift and another box: the last clip too, the others kept.
    const Mods shift = kf::ui::Modifiers::leftButton | kf::ui::Modifiers::shift;
    drag (a.view, a.upper (PPQ * 8, 1), a.upper (PPQ * 11, 1), shift);
    CHECK_EQ (s.c.selectedClips, (std::set<Id> { a1, a2, b1, b2 }));
    // A plain box elsewhere starts again.
    drag (a.view, a.upper (PPQ * 8, 1), a.upper (PPQ * 11, 1));
    CHECK_EQ (s.c.selectedClips, (std::set<Id> { b2 }));
}

TEST ("join: the chosen clips on each track become one clip there, notes where they played, one undo step (0141)")
{
    Song s;
    s.c.apply ("Clips", [&] (Project& p)
    {
        const Id x = edit::addMidiClip (p, s.one, 0, PPQ * 4);
        const Id y = edit::addMidiClip (p, s.one, PPQ * 8, PPQ * 4);
        const Id z = edit::addMidiClip (p, s.two, PPQ * 4, PPQ * 4);
        const Id w = edit::addMidiClip (p, s.two, PPQ * 12, PPQ * 4);
        for (auto id : { x, y, z, w }) edit::addNote (p, id, { 0, 0, PPQ, 60 });
    });
    std::set<Id> all;
    for (auto t : { s.one, s.two }) for (auto& cl : s.c.project.track (t)->clips()) all.insert (cl.id);
    const auto before = s.c.history.size();
    s.c.join (all);
    CHECK_EQ (s.c.history.size(), before + 1);
    CHECK_EQ (s.c.history.undoLabel(), kf::String ("Join"));
    const auto& ones = s.c.project.track (s.one)->clips();
    const auto& twos = s.c.project.track (s.two)->clips();
    CHECK_EQ (ones.size(), (size_t) 1);
    CHECK_EQ (twos.size(), (size_t) 1);
    if (ones.size() == 1 && twos.size() == 1)
    {
        CHECK_EQ (ones[0].start, (Tick) 0);
        CHECK_EQ (ones[0].end(), PPQ * 12);
        CHECK_EQ (ones[0].midi.notes.size(), (size_t) 2);
        CHECK_EQ (twos[0].start, PPQ * 4);
        CHECK_EQ (twos[0].end(), PPQ * 16);
        CHECK_EQ (s.c.selectedClips, (std::set<Id> { ones[0].id, twos[0].id }));
    }
    s.c.undo();
    CHECK_EQ (s.c.project.track (s.one)->clips().size(), (size_t) 2);
    CHECK_EQ (s.c.project.track (s.two)->clips().size(), (size_t) 2);
    // One clip alone on its track isn't joined; with nothing else to join, nothing changes.
    const auto now = s.c.history.size();
    s.c.join ({ s.c.project.track (s.one)->clips().front().id, s.c.project.track (s.two)->clips().front().id });
    CHECK_EQ (s.c.history.size(), now);
}

TEST ("tools (0197, layer 7): the toolbox opens in a pop-up window of Kalibre's own, not JUCE's: over the main window, taking its keys (Esc closes it), a click on the main window closes it and does nothing there")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        edit::addTrack (c.project, TrackKind::Track, "Track 1");
        c.refresh();
        MainWindow window (c, false);
        auto* main = window.ownWindow();
        if (main == nullptr) { CHECK (false); window.setVisible (false); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
        kf::messages::runDispatchLoopUntil (100);
        const auto area = uikf::screenArea (window.view());
        CHECK (area.has_value());
        if (! area) { window.setVisible (false); return; }
        ToolBox::show (c, tools::Area::Arrange, area->getCentre());
        auto* box = ToolBox::open();
        CHECK (box != nullptr);
        if (box == nullptr) { window.setVisible (false); return; }
        auto* boxWindow = kf::ui::Window::holding (*box);
        CHECK (boxWindow != nullptr);              // Kalibre's own,
        CHECK (boxWindow != main);
        CHECK (kf::ui::Window::popup() == boxWindow);   // taking all the input,
       #if KALIBRE_TESTS_ASK_JUCE
        CHECK (juce::Component::getCurrentlyModalComponent() == nullptr);   // not JUCE's modal window
        CHECK (uikf::componentOf (*box) == nullptr);
       #endif
        if (boxWindow != nullptr)
        {
            const auto b = boxWindow->screenAreaOf (*box);
            CHECK (std::abs (b.x - (float) (area->getCentreX() - theme::px (24))) <= 1);
        }
        // A key in the main window is the box's: Esc closes it, the tool unchanged.
        const auto tool = c.arrangeTool.tool;
        CHECK (main->key (kf::ui::Key (kf::ui::Key::escape)));
        for (int ms = 0; ToolBox::open() != nullptr && ms < 2000; ms += 10) kf::messages::runDispatchLoopUntil (10);
        CHECK (ToolBox::open() == nullptr);
        CHECK (kf::ui::Window::popup() == nullptr);
        CHECK (c.arrangeTool.tool == tool);
        // Open again: a click on the shut browser's bar closes it, and isn't the window's (the browser stays shut).
        auto& view = window.view();
        view.hideBrowser();
        kf::messages::runDispatchLoopUntil (50);
        CHECK (! view.browserShown);
        const auto bar = view.browserHandle().getCentre();
        const kf::draw::Point at { (float) bar.x, (float) bar.y };
        ToolBox::show (c, tools::Area::Arrange, area->getCentre());
        CHECK (ToolBox::open() != nullptr);
        main->mouseDown (at, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), 1.0);
        main->mouseUp (at, {}, 1.1);
        for (int ms = 0; ToolBox::open() != nullptr && ms < 2000; ms += 10) kf::messages::runDispatchLoopUntil (10);
        CHECK (ToolBox::open() == nullptr);
        CHECK (! view.browserShown);
        // Closed: the same click opens the browser, as ever.
        main->mouseDown (at, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), 2.0);
        main->mouseUp (at, {}, 2.1);
        CHECK (view.browserShown);
        window.setVisible (false);
    }
}
