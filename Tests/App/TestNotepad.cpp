// The Notepad (decision 0216) and the page of lines it's typed into (kf::ui::TextBox, setMultiLine).
#include "AgentTools.h"
#include "BuiltinInstruments.h"
#include "Check.h"
#include "Clock.h"
#include "Controller.h"
#include "DeviceInstance.h"
#include "DeviceRack.h"
#include "Edit.h"
#include "Engine.h"
#include "Files.h"
#include "Held.h"
#include "Image.h"
#include "KeptUi.h"
#include "MadeDevice.h"
#include "MainHeld.h"
#include "Messages.h"
#include "Notepad.h"
#include "PluginManager.h"
#include "PluginMenu.h"
#include "TheLook.h"
#include "Theme.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <string>
#include <vector>

using namespace kal;
using kf::String;
using K = kf::ui::Key;
using M = kf::ui::Modifiers;

namespace
{
void settle (int ms = 30) { kf::messages::runDispatchLoopUntil (ms); }

void picture (const kf::draw::Image& im, const String& name)
{
    testing::keptUi::show (name, im);
}

K letter (char c) { return K ((c >= 'a' && c <= 'z') ? c - 'a' + 'A' : (int) (unsigned char) c, {}, (char32_t) (unsigned char) c); }

struct Rig
{
    Rig() : engine (plugins), c (engine) { c.project = Project(); }
    PluginManager plugins;
    Engine engine;
    Controller c;
    Id track = 0, device = 0;
    void add()
    {
        track = edit::addTrack (c.project, TrackKind::Track, "Lead");
        device = edit::addDevice (c.project, track, notepadRef(), DeviceRole::AudioFx);
        c.focusTrack = track;
        c.refresh();
        c.dirty = false;
    }
    NotepadDevice* notes (Id d = 0) { auto* i = engine.deviceInstance (d != 0 ? d : device); return i != nullptr ? kfOf<NotepadDevice> (i) : nullptr; }
};

const char* const verse = "Verse: softer strings.\nBridge \xe2\x80\x94 try \"half time\" \\ {brass}\n\n\xf0\x9f\x8e\xb9 caf\xc3\xa9, \xe6\x97\xa5\xe6\x9c\xac\n\tend ";
}

TEST ("notepad (0216): a page of lines wraps to its width by words, Return starts a line, every place in it is clicked where it's drawn, and up and down keep their column")
{
    testing::TheLook look;
    testing::Held<theme::TextBox> held;
    auto& box = *held;
    held.setSize (260, 140);
    box.setMultiLine (true);
    box.setText ("The quick brown fox jumps over the lazy dog and then keeps running for a good while longer.\n\nshort\nAnotherwordthatismuchtoolongtofitononerowofthispageandhastobebrokenacrossmorethanone end");
    CHECK (box.rowCount() > 6);
    const auto words = box.getText();
    // Every row inside the width, each broken after a space where it can be.
    const auto areas = box.textAreas ({ 0, box.getTotalNumChars() });
    CHECK (areas.size() >= 6);
    for (size_t i = 0; i < areas.size(); ++i)
    {
        CHECK (areas[i].right() <= 260.0f + 8.0f);   // a space may hang past it
        if (i > 0) CHECK (areas[i].y > areas[i - 1].y);
    }
    // Clicked just right of where each caret is drawn: that place.
    int wrong = 0;
    box.setScrollPosition (0);
    for (int i = 0; i < box.getTotalNumChars(); ++i)
    {
        const auto at = box.getCaretRectangleForCharIndex (i);
        const auto next = box.getCaretRectangleForCharIndex (i + 1);
        if (next.y != at.y || next.x - at.x < 3) continue;   // a row's end, or a letter too thin to click its left half
        const int got = box.getTextIndexAt ({ at.x + 1.0f, at.y + at.h * 0.5f });
        if (got != i) { if (++wrong < 4) std::printf ("    place %d clicked: %d\n", i, got); }
    }
    CHECK_EQ (wrong, 0);
    CHECK_EQ (box.getTextIndexAt ({ 5, 5000 }), box.getTotalNumChars());

    // Up and down: the column kept across a shorter line.
    box.setText ("abcdefgh\nab\nabcdefgh");
    box.setCaretPosition (6);
    box.keyPressed (K (K::down));
    CHECK_EQ (box.getCaretPosition(), 11);   // the end of "ab"
    box.keyPressed (K (K::down));
    CHECK (std::abs (box.getCaretPosition() - 18) <= 1);
    box.keyPressed (K (K::up));
    box.keyPressed (K (K::up));
    CHECK (std::abs (box.getCaretPosition() - 6) <= 1);
    box.keyPressed (K (K::up));
    CHECK_EQ (box.getCaretPosition(), 0);
    // Home and End, the row's.
    box.setCaretPosition (10);
    box.keyPressed (K (K::end));
    CHECK_EQ (box.getCaretPosition(), 11);
    box.keyPressed (K (K::home));
    CHECK_EQ (box.getCaretPosition(), 9);

    // Return, typing, choosing over lines, undo.
    int returns = 0;
    box.onReturnKey = [&] { ++returns; };
    box.setText ({});
    for (char ch : std::string ("one")) box.keyPressed (letter (ch));
    CHECK (box.keyPressed (K (K::enter)));
    for (char ch : std::string ("two")) box.keyPressed (letter (ch));
    settle();
    CHECK_EQ (box.getText(), String ("one\ntwo"));
    CHECK_EQ (returns, 0);
    box.keyPressed (K (K::left));
    for (int i = 0; i < 5; ++i) box.keyPressed (K (K::left, M::shift));
    CHECK_EQ (box.getHighlightedText(), String ("ne\ntw"));
    CHECK_EQ (box.textAreas ({ 1, 6 }).size(), (size_t) 2);
    box.keyPressed (K (K::backspace));
    CHECK_EQ (box.getText(), String ("oo"));
    box.keyPressed (K ('Z', M::command));
    CHECK_EQ (box.getText(), String ("one\ntwo"));
    // What's pasted from any system keeps its lines.
    box.selectAll();
    box.insertTextAtCaret ("a\r\nb\rc\nd");
    CHECK_EQ (box.getText(), String ("a\nb\nc\nd"));
    CHECK_EQ (box.rowCount(), 4);

    // One line is as it was: breaks are spaces, Return's told.
    testing::Held<theme::TextBox> line;
    line.setSize (200, 24);
    line->onReturnKey = [&] { ++returns; };
    line->insertTextAtCaret ("a\r\nb");
    CHECK_EQ (line->getText(), String ("a  b"));
    line->keyPressed (K (K::enter));
    settle();
    CHECK_EQ (returns, 1);
    CHECK (words.isNotEmpty());
}

TEST ("notepad (0216): a page scrolls to keep the caret in sight, by the wheel and by its bar, and laying out a long one again as it's typed into is quick")
{
    testing::TheLook look;
    testing::Held<theme::TextBox> held;
    auto& box = *held;
    held.setSize (320, 120);
    box.setMultiLine (true);
    int told = 0;
    box.onScroll = [&] { ++told; };
    std::string many;
    for (int i = 0; i < 2000; ++i) many += "Line " + std::to_string (i) + ": the strings come in here, quieter than last time, then the horns.\n";
    box.setText (many);
    CHECK (box.contentHeight() > 2000 * 10);
    const auto seen = [&] { const auto c = box.getCaretRectangle(); return c.y >= 0 && c.bottom() <= 120.0f; };
    box.setCaretPosition (box.getTotalNumChars());
    CHECK (seen());
    CHECK (box.scrollPosition() > 1000);
    CHECK (told > 0);
    box.moveCaretToTop (false);
    CHECK (seen());
    CHECK_EQ (box.scrollPosition(), 0);
    kf::ui::Mouse m;
    kf::ui::Wheel w;
    w.deltaY = -1.0f;
    box.mouseWheel (m, w);
    CHECK (box.scrollPosition() > 20);
    w.deltaY = 100.0f;
    box.mouseWheel (m, w);
    CHECK_EQ (box.scrollPosition(), 0);
    // A letter typed in the middle: the best of a few, so a busy machine doesn't fail it.
    box.setCaretPosition (box.getTotalNumChars() / 2);
    double best = 1000;
    for (int i = 0; i < 12; ++i)
    {
        const auto from = kf::time::msCounterHiRes();
        box.keyPressed (letter ('a'));
        best = std::min (best, kf::time::msCounterHiRes() - from);
    }
    std::printf ("    a letter typed into 2,000 lines: %.2f ms\n", best);
    CHECK (best < 100.0);   // an unoptimised build's
    CHECK (seen());
}

TEST ("notepad (0216): what's typed is saved with the song and there again when it's opened, every character of it; typing makes the song Edited, opening it doesn't")
{
    testing::TheLook look;
    Rig r;
    r.add();
    CHECK (r.notes() != nullptr);
    if (r.notes() == nullptr) return;
    {
        auto panel = testing::openedWindow (*r.engine.deviceInstance (r.device));
        auto* page = testing::findIn<theme::TextBox> (**panel);
        CHECK (page != nullptr);
        if (page == nullptr) return;
        CHECK (! r.c.dirty);
        page->insertTextAtCaret (String::fromUTF8 (verse));
        settle();
        CHECK (r.c.dirty);
        CHECK_EQ (r.notes()->words(), String::fromUTF8 (verse));
    }
    const auto saved = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreNotepad").getChildFile ("Notes.kalibre");
    saved.getParentDirectory().createDirectory();
    CHECK (r.c.saveAs (saved));
    r.c.newProject();
    settle();
    CHECK (r.c.open (saved));
    settle (100);
    const auto* d = r.c.project.device (r.device);
    CHECK (d != nullptr && d->plugin.name == "Notepad");
    CHECK (r.notes() != nullptr);
    if (r.notes() == nullptr) return;
    CHECK_EQ (r.notes()->words(), String::fromUTF8 (verse));
    auto panel = testing::openedWindow (*r.engine.deviceInstance (r.device));
    auto* page = testing::findIn<theme::TextBox> (**panel);
    CHECK (page != nullptr && page->getText() == String::fromUTF8 (verse));
    settle (100);
    CHECK (! r.c.dirty);
    saved.deleteFile();
}

TEST ("notepad (0216): its words go with a copy of its track, are back when it's deleted and that's undone, and an undo of something else leaves them")
{
    Rig r;
    r.add();
    CHECK (r.notes() != nullptr);
    if (r.notes() == nullptr) return;
    r.notes()->write ("Double the melody here");
    r.c.apply ("Volume", [&] (Project& p) { p.track (r.track)->name = "Louder"; });
    r.notes()->write ("Double the melody here, an octave up");
    r.c.undo();
    settle();
    CHECK_EQ (r.notes()->words(), String ("Double the melody here, an octave up"));
    r.c.apply ("Remove Device", [&] (Project& p) { edit::removeDevice (p, r.device); });
    settle();
    CHECK (r.engine.deviceInstance (r.device) == nullptr);
    r.c.undo();
    settle();
    CHECK (r.notes() != nullptr);
    if (r.notes() != nullptr) CHECK_EQ (r.notes()->words(), String ("Double the melody here, an octave up"));
    r.c.duplicateTracks ({ r.track }, 1);
    settle();
    int copies = 0;
    for (auto& t : r.c.project.tracks)
        for (auto& d : t.devices)
            if (d.plugin.identifier == "notepad" && d.id != r.device)
            {
                ++copies;
                CHECK (r.notes (d.id) != nullptr && r.notes (d.id)->words() == String ("Double the melody here, an octave up"));
            }
    CHECK_EQ (copies, 1);
    const auto state = r.notes()->getState();
    NotepadDevice other;
    other.setState (state.data(), state.size());
    CHECK_EQ (other.words(), String ("Double the melody here, an octave up"));
    // Anything else handed to it is left alone.
    const std::string junk = "not notes";
    other.setState (reinterpret_cast<const std::uint8_t*> (junk.data()), junk.size());
    CHECK_EQ (other.words(), String ("Double the melody here, an octave up"));
}

TEST ("notepad (0216): the sound comes out exactly as it went in, with no delay, and it rests")
{
    testing::Made made = makeNotepad();
    made->prepareToPlay (48000, 512);
    kf::audio::Buffer<float> b (2, 512);
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) b.setSample (ch, i, std::sin ((float) (i * (ch + 3)) * 0.017f) * 0.9f);
    const auto was = b;
    kf::midi::Buffer m;
    m.addEvent (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100), 3);
    made->processBlock (b, m);
    int changed = 0;
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) changed += b.getSample (ch, i) != was.getSample (ch, i);
    CHECK_EQ (changed, 0);
    CHECK_EQ (made->getLatencySamples(), 0);
    CHECK (kfOf<NotepadDevice> (made.get())->mayRest());
}

TEST ("notepad (0216): typed into in the device rack, Space is a space and doesn't play; Escape gives the keys back; it's in the plug-in menu and an agent's list")
{
    testing::TheLook look;
    Rig r;
    testing::MainHeld w (r.c);
    w.window.keysLeft = [&w] (const K& k) { return w.window.focused() == nullptr && w->keyPressed (k); };   // as the app's MainWindow
    r.add();
    r.c.zoneTab = ZoneTab::Devices;
    r.c.sendChangeMessage();
    settle (150);
    theme::TextBox* page = nullptr;
    if (auto* rack = testing::findIn<DeviceRack> (*w))
        page = testing::findIn<theme::TextBox> (*rack, [] (theme::TextBox& b) { return b.isMultiLine(); });
    CHECK (page != nullptr);
    if (page != nullptr)
    {
        page->grabKeyboardFocus();
        for (char ch : std::string ("half time ")) w.window.key (letter (ch));
        w.window.key (K (K::enter));
        for (char ch : std::string ("then stop")) w.window.key (letter (ch));
        settle();
        CHECK (! r.engine.isPlaying());
        CHECK_EQ (r.notes()->words(), String ("half time \nthen stop"));
        page->insertTextAtCaret ("\n\nVerse 2: strings an octave up, quieter than the first time, then leave a bar empty before the horns come in.");
        settle();
        for (int i : { 0, 4 })
        {
            theme::usePalette (i);
            settle (60);
            picture (w.snapshot (1.0f), "notepad-window-" + String (i));
        }
        theme::usePalette (0);
        settle (60);
        w.window.key (K (K::escape));
        settle();
        CHECK (! page->hasKeyboardFocus (true));
        w.window.key (K (K::space, {}, ' '));
        CHECK (r.engine.isPlaying());
        r.c.stop();
        CHECK (r.notes()->words().endsWith ("the horns come in."));
    }
    const auto& own = pluginmenu::ownDevices();
    CHECK (std::any_of (own.begin(), own.end(), [] (const auto& d) { return d.shortName == "Notepad" && d.role == DeviceRole::AudioFx; }));
}
