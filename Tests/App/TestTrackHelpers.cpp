// Random names for new tracks (0222), the taller chosen track (0223) and Predictive MIDI in the
// piano roll (0224): each off until turned on, and kept.
#include "Check.h"
#include "Arrange.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "Held.h"
#include "KeptUi.h"
#include "MainHeld.h"
#include "MainView.h"
#include "Messages.h"
#include "PianoRoll.h"
#include "PluginManager.h"
#include "TheLook.h"

#include <algorithm>
#include <set>

using namespace kal;
using kf::String;

namespace
{
struct App
{
    testing::TheLook look;
    PluginManager plugins;
    Engine engine { plugins };
    Controller c { engine };
    App() { c.project = Project(); c.randomTrackNames = c.tallerChosenTrack = c.predictiveMidi = false; }
};
kf::ui::Menu::Item inMenu (const kf::ui::Menu& m, const char* name)
{
    for (auto& i : m.items()) if (i.text == String (name)) return i;
    return {};
}
int heightOf (Arrange& a, Controller& c, Id t) { return a.laneHeightOf (*c.project.track (t)); }
} // namespace

TEST ("track helpers (0222): with Random Names for New Tracks on, a track added has a name of two words of its own; off, or named, it's as it was")
{
    App a;
    auto& c = a.c;
    c.addTrack (TrackKind::Track);
    CHECK_EQ (c.project.tracks.back().name, std::string ("Track 1"));
    c.randomTrackNames = true;
    std::set<std::string> names;
    for (int i = 0; i < 20; ++i)
    {
        c.addTrack (TrackKind::Track);
        const auto name = c.project.track (c.focusTrack)->name;
        CHECK_EQ (std::count (name.begin(), name.end(), ' '), (std::ptrdiff_t) 1);
        CHECK (! String (name).startsWith ("Track"));
        CHECK (names.insert (name).second);
        if (i < 3) std::printf ("    %s\n", name.c_str());
    }
    c.addTrack (TrackKind::Track, "Bass");
    CHECK_EQ (c.project.track (c.focusTrack)->name, std::string ("Bass"));
    c.addTrack (TrackKind::Folder);
    CHECK_EQ (c.project.track (c.focusTrack)->name, std::string ("Folder"));
}

TEST ("track helpers: the three switches are in the Track and View menus, off until turned on, and kept for next time")
{
    App a;
    a.c.storeEditingChoices();
    {
        Controller fresh (a.engine);
        CHECK (! fresh.randomTrackNames && ! fresh.tallerChosenTrack && ! fresh.predictiveMidi);
    }
    testing::MainHeld w (a.c);
    const auto menu = [&w] (const char* bar)
    {
        // File, Edit, Track, Transport, Automation, View
        return w->menuFor (String (bar) == "Track" ? 2 : 5);
    };
    for (const auto& [bar, name] : std::vector<std::pair<const char*, const char*>> { { "Track", "Random Names for New Tracks" }, { "Track", "Predictive MIDI" }, { "View", "Taller Chosen Track" } })
    {
        const auto item = inMenu (menu (bar), name);
        CHECK (item.action != nullptr);
        CHECK (! item.ticked);
        if (item.action) item.action();
        CHECK (inMenu (menu (bar), name).ticked);
    }
    Controller again (a.engine);
    CHECK (again.randomTrackNames && again.tallerChosenTrack && again.predictiveMidi);
    a.c.randomTrackNames = a.c.tallerChosenTrack = a.c.predictiveMidi = false;
    a.c.storeEditingChoices();
}

TEST ("track helpers (0223): the chosen track is twice the standard height, the one before back to its own, and nothing in the song changes")
{
    App a;
    auto& c = a.c;
    const Id one = edit::addTrack (c.project, TrackKind::Track, "One"), two = edit::addTrack (c.project, TrackKind::Track, "Two"),
             three = edit::addTrack (c.project, TrackKind::Track, "Three"), folder = edit::addTrack (c.project, TrackKind::Folder, "Folder");
    c.project.track (two)->height = 50;
    c.project.track (three)->height = 200;
    c.focusTrack = one;
    Arrange arrange (c);
    arrange.setSize (1200, 600);
    c.viewChanged();
    kf::messages::runDispatchLoopUntil (20);
    const auto song = c.project;
    CHECK_EQ (heightOf (arrange, c, one), theme::px (64));
    c.tallerChosenTrack = true;
    c.viewChanged();
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (heightOf (arrange, c, one), theme::px (128));
    CHECK_EQ (heightOf (arrange, c, two), theme::px (50));
    c.focusOn (two);
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (heightOf (arrange, c, one), theme::px (64));
    CHECK_EQ (heightOf (arrange, c, two), theme::px (128));
    c.focusOn (three);   // taller than that already: as it is
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (heightOf (arrange, c, two), theme::px (50));
    CHECK_EQ (heightOf (arrange, c, three), theme::px (200));
    c.focusOn (folder);
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (heightOf (arrange, c, folder), theme::px (80));
    CHECK (c.project.tracks == song.tracks);
    CHECK (! c.history.canUndo());
    c.tallerChosenTrack = false;
    c.viewChanged();
    kf::messages::runDispatchLoopUntil (20);
    for (auto& t : c.project.tracks) CHECK_EQ (heightOf (arrange, c, t.id), theme::px (t.height));
}

TEST ("track helpers (0223): in a long song the track chosen stays under the pointer as it grows, and is seen whole")
{
    App a;
    auto& c = a.c;
    std::vector<Id> ids;
    for (int i = 0; i < 40; ++i) ids.push_back (edit::addTrack (c.project, TrackKind::Track, "T" + std::to_string (i)));
    c.tallerChosenTrack = true;
    c.focusTrack = ids[10];
    Arrange arrange (c);
    arrange.setSize (1200, 600);
    c.viewChanged();
    kf::messages::runDispatchLoopUntil (20);
    const int row = theme::px (64);
    arrange.scrollDownTo (row * 10);
    // 10 is at the top, tall; 13 is a little below it.
    const int before = row * 13 + theme::px (64) - arrange.scrolledDown();
    c.focusOn (ids[13]);
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (row * 13 - arrange.scrolledDown(), before);
    // One at the very foot of the view: up as far as it needs.
    c.focusOn (ids[15]);
    kf::messages::runDispatchLoopUntil (20);
    const int top = row * 15 - arrange.scrolledDown();
    CHECK (top >= 0);
    CHECK (top + theme::px (128) <= 600 - arrange.rulerHeight());
}

namespace
{
struct Rolled : App
{
    Id track = 0, clip = 0;
    Rolled()
    {
        track = edit::addTrack (c.project, TrackKind::Track, "Keys");
        clip = edit::addMidiClip (c.project, track, 0, PPQ * 16);
        c.project.clip (clip)->length = PPQ * 16;
        c.focusTrack = track;
        c.selectedClip = clip;
        c.refresh();
        kf::messages::runDispatchLoopUntil (20);
    }
    void put (int pitch, Tick start, Tick length)
    {
        Note n;
        n.pitch = pitch; n.start = start; n.length = length;
        c.apply ("Add Note", [&] (Project& p) { edit::addNote (p, clip, n); });
        kf::messages::runDispatchLoopUntil (20);
    }
    size_t notes() { return c.project.clip (clip)->midi.notes.size(); }
};
const kf::ui::Key tab { kf::ui::Key::tab }, optionTab { kf::ui::Key::tab, kf::ui::Modifiers (kf::ui::Modifiers::alt), 0 },
                  shiftTab { kf::ui::Key::tab, kf::ui::Modifiers (kf::ui::Modifiers::shift), 0 }, escape { kf::ui::Key::escape };
} // namespace

TEST ("track helpers (0224): Predictive MIDI shows how the notes might go on; Tab keeps it in one undo step, Option-Tab has another, Escape lets it go; off, Tab's as it was")
{
    Rolled a;
    auto& c = a.c;
    PianoRoll roll (c);
    roll.setSize (1200, 500);
    a.put (60, 0, PPQ / 2);
    CHECK (roll.suggested().empty());        // off
    CHECK (! roll.keyPressed (tab));
    c.setPredictiveMidi (true);
    a.put (64, PPQ / 2, PPQ / 2);
    a.put (67, PPQ, PPQ / 2);
    CHECK (! roll.suggested().empty());
    CHECK_EQ (a.notes(), (size_t) 3);        // not in the song
    for (auto& n : roll.suggested()) CHECK (n.start >= PPQ * 3 / 2 && n.end() <= PPQ * 16);
    // What's drawn: a shape for each, darker.
    testing::keptUi::show ("predictive-midi", [&] { return kf::draw::Image::drawn (1200, 500, 2.0f, [&] (kf::draw::Canvas& g) { roll.paint (g); }); }());
    const auto first = roll.suggested();
    CHECK (roll.keyPressed (optionTab));
    const auto second = roll.suggested();
    CHECK (! (second == first));
    CHECK (roll.keyPressed (shiftTab));
    CHECK (! (roll.suggested() == second));
    CHECK_EQ (a.notes(), (size_t) 3);
    const auto kept = roll.suggested();
    const auto steps = c.history.size();
    CHECK (roll.keyPressed (tab));
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (a.notes(), 3 + kept.size());
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK_EQ (c.selectedNotes.size(), kept.size());
    CHECK (roll.suggested().empty());        // the clip's full
    CHECK (! roll.keyPressed (tab));
    c.undo();
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (a.notes(), (size_t) 3);
    CHECK (roll.suggested() == kept);        // shown again
    CHECK (roll.keyPressed (escape));
    CHECK (roll.suggested().empty());
    a.put (65, PPQ * 3 / 2, PPQ / 2);
    CHECK (! roll.suggested().empty());      // until the next note
    c.setPredictiveMidi (false);
    kf::messages::runDispatchLoopUntil (20);
    CHECK (roll.suggested().empty());
}

TEST ("track helpers (0224): a clip opened to look at suggests nothing until a note's put in it, and another clip's idea isn't carried over")
{
    Rolled a;
    auto& c = a.c;
    c.predictiveMidi = true;
    Note n;
    n.length = PPQ;
    edit::addNote (c.project, a.clip, n);
    PianoRoll roll (c);
    roll.setSize (1200, 500);
    c.refresh();
    kf::messages::runDispatchLoopUntil (20);
    CHECK (roll.suggested().empty());
    a.put (62, PPQ, PPQ);
    CHECK (! roll.suggested().empty());
    const Id other = edit::addMidiClip (c.project, a.track, PPQ * 32, PPQ * 16);
    c.selectClip (other, false);
    kf::messages::runDispatchLoopUntil (20);
    CHECK (roll.suggested().empty());
}

TEST ("track headers (0236): dragged by their right edge they're wider or narrower, the name with them, the music beside them; kept for next time; double-clicked, as they come")
{
    App a;
    auto& c = a.c;
    c.trackHeaderWidth = 0;
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Nucleus - 02 16Vlns + 10Vls 8va - Spiccato");
    testing::Held<Arrange> view (c);
    view.setSize (1400, 600);
    c.refresh();
    kf::messages::runDispatchLoopUntil (20);
    auto& edge = view->headerEdge;
    const int first = view->headerWidth();
    CHECK_EQ (first, theme::px (220));
    // Over the headers' right edge, all the way down, none of it on the lanes' first clip.
    CHECK (edge.isVisible());
    CHECK (edge.bounds().right() <= (float) first + 1.0f && edge.bounds().right() >= (float) first - 1.0f);
    CHECK (edge.bounds().h >= (float) (600 - view->rulerHeight() - 1));
    const auto at = [] (float x) { kf::ui::Mouse m; m.position = { 2.0f, 50.0f }; m.screenPosition = { x, 50.0f }; m.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton); return m; };
    const auto drag = [&] (float by) { edge.mouseDown (at (500)); edge.mouseDrag (at (500 + by / 2)); edge.mouseDrag (at (500 + by)); edge.mouseUp (at (500 + by)); };
    const float bar1 = view->xOfTick (0);
    drag (180);
    CHECK_EQ (view->headerWidth(), first + 180);
    CHECK (std::abs (view->xOfTick (0) - bar1 - 180) < 0.5f);
    CHECK (std::abs (edge.bounds().right() - (float) (first + 180)) <= 1.0f);
    CHECK_EQ (c.history.size(), size_t (0));   // the window's, not the song's
    CHECK (c.project.track (t) != nullptr);
    {
        Controller fresh (a.engine);
        CHECK_EQ (fresh.trackHeaderWidth, c.trackHeaderWidth);
        CHECK (fresh.trackHeaderWidth > 0);
    }
    drag (-2000);
    CHECK_EQ (view->headerWidth(), 150);
    drag (5000);
    CHECK (view->headerWidth() <= 1400 * 2 / 3);
    CHECK (view->headerWidth() > first + 180);
    // A narrower window keeps the music in sight.
    view.setSize (700, 600);
    CHECK (view->headerWidth() <= 700 * 2 / 3);
    view.setSize (1400, 600);
    edge.mouseDoubleClick (at (500));
    CHECK_EQ (view->headerWidth(), first);
    CHECK_EQ (Controller (a.engine).trackHeaderWidth, 0);
}
