// Stage 6, JUCE gone (decision 0199): Kalibre's own parts by default, JUCE's
// way behind a switch until each is deleted.
#include "Check.h"
#include "OwnAudioDevice.h"
#include "OwnMidi.h"

#include <cstdlib>
#include <string>

namespace
{
// Sets a switch for the test, and puts back what was there.
struct Switch
{
    Switch (const char* n, const char* value) : name (n)
    {
        if (const char* v = std::getenv (name)) { had = true; was = v; }
        set (value);
    }
    ~Switch() { set (had ? was.c_str() : nullptr); }
    void set (const char* value)
    {
       #if JUCE_WINDOWS
        _putenv_s (name, value != nullptr ? value : "");
       #else
        if (value != nullptr) ::setenv (name, value, 1);
        else ::unsetenv (name);
       #endif
    }
    const char* name;
    bool had = false;
    std::string was;
};
} // namespace

TEST ("stage 6 (0199, layer 2): on the Mac Kalibre's own sound and MIDI ports are used by default; KALIBRE_JUCE_DEVICES=on, or KALIBRE_OWN_DEVICES=off, brings JUCE's back")
{
    Switch own ("KALIBRE_OWN_DEVICES", nullptr), juce ("KALIBRE_JUCE_DEVICES", nullptr);
   #if JUCE_MAC
    CHECK (kal::owndevices::wanted());
    CHECK (kal::ownmidi::wanted());
    juce.set ("on");
    CHECK (! kal::owndevices::wanted());
    CHECK (! kal::ownmidi::wanted());
    juce.set (nullptr);
    own.set ("off");
    CHECK (! kal::owndevices::wanted());
    own.set ("on");
    CHECK (kal::owndevices::wanted());
   #else
    // Windows' and Linux's wait for their rows by hand (a real card, a device unplugged): asked for.
    CHECK (! kal::owndevices::wanted());
    own.set ("on");
    CHECK (kal::owndevices::wanted());
   #endif
}

#include "UiJuce.h"
#include "Theme.h"

TEST ("stage 6 (0199, layer 2): on the Mac a menu Kalibre opens is the Mac's own by default (in the tests held open, not put on the screen, as JUCE's waits); KALIBRE_JUCE_MENUS=on brings JUCE's back")
{
    using namespace juce;
    Switch own ("KALIBRE_OWN_MENUS", nullptr), theirs ("KALIBRE_JUCE_MENUS", nullptr);
    kal::theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        kf::ui::Menu m;
        m.addItem (3, "Three");
        m.addItem (4, "Four");
        auto open = [&] (int& answered)
        {
            answered = -1;
            kal::uikf::show (m, [&answered] (int r) { answered = r; });
            for (int i = 0; i < 40 && ! kal::uikf::menuOpen(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (25);
        };
        int answered = -1;
       #if JUCE_MAC
        CHECK (kal::uikf::ownMenus());
        open (answered);
        CHECK (kal::uikf::menuOpen());
        CHECK (Component::getCurrentlyModalComponent() == nullptr);   // not JUCE's
        CHECK (kal::uikf::heldMenu() != nullptr);
        if (auto* held = kal::uikf::heldMenu()) CHECK_EQ (held->describe().size(), m.describe().size());
        // Another opens: the first is let go of, answering 0, as JUCE's.
        int second = -1;
        kal::uikf::show (m, [&second] (int r) { second = r; });
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK_EQ (answered, 0);
        CHECK (kal::uikf::menuOpen());
        // Chosen in.
        kal::uikf::chooseInHeldMenu (4);
        for (int i = 0; i < 40 && second < 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (25);
        CHECK_EQ (second, 4);
        CHECK (! kal::uikf::menuOpen());
        theirs.set ("on");
       #endif
        // JUCE's: its PopupMenu, on top.
        CHECK (! kal::uikf::ownMenus());
        open (answered);
        CHECK (kal::uikf::menuOpen());
        CHECK (Component::getCurrentlyModalComponent() != nullptr);
        kal::uikf::dismissMenus();
        for (int i = 0; i < 40 && answered < 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (25);
        CHECK_EQ (answered, 0);
        CHECK (! kal::uikf::menuOpen());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

#include "MainWindow.h"
#include "SettingsWindow.h"
#include "Window.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "PluginManager.h"

TEST ("stage 6 (0199, layer 5): a question over Kalibre's own main window is asked in a window of Kalibre's own, not JUCE's: the main window's keys go to it, Return answers it with what was typed")
{
    using namespace juce;
    using namespace kal;
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Track 1");
        c.refresh();
        c.selectedTracks = { t };
        MainWindow window (c, false);
        auto* main = window.ownWindow();
        if (main == nullptr) { CHECK (SettingsWindow::juceWindows()); window.setVisible (false); LookAndFeel::setDefaultLookAndFeel (nullptr); return; }
        MessageManager::getInstance()->runDispatchLoopUntil (100);
        kf::ui::Question q ("Rename the Track", {});
        q.addText ("name", "Track 1").addButton ("OK", 1, kf::ui::Question::Key::returnKey).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        int result = -1;
        kf::String typed;
        uikf::ask (q, [&] (int r, const kf::ui::Question& a) { result = r; typed = a.text ("name"); });
        auto* asked = uikf::askedOnScreen();
        CHECK (asked != nullptr);
        CHECK (Component::getCurrentlyModalComponent() == nullptr);   // not JUCE's
        auto* own = kf::ui::Window::modal();
        CHECK (own != nullptr && own != main);
        if (asked != nullptr && own != nullptr)
        {
            CHECK (kf::ui::Window::holding (*asked) == own);
            CHECK (uikf::componentOf (*asked) == nullptr);
            // M in the main window: the question's (typed in its box), not Kalibre's (mute).
            const bool muted = c.project.track (t)->mute;
            CHECK (window.keyPressed (uikf::toKf (KeyPress ('m', ModifierKeys(), 'm'))));
            CHECK_EQ (c.project.track (t)->mute, muted);
            CHECK (result < 0);
            // Return answers it, with what was typed.
            CHECK (own->key (uikf::toKf (KeyPress (KeyPress::returnKey))));
            for (int i = 0; i < 100 && result < 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
            CHECK_EQ (result, 1);
            CHECK_EQ (String (typed), String ("m"));
            CHECK (kf::ui::Window::modal() == nullptr);
            CHECK (uikf::askedOnScreen() == nullptr);
            // The main window's keys are its own again.
            CHECK (window.keyPressed (uikf::toKf (KeyPress ('m'))));
            CHECK (c.project.track (t)->mute != muted);
        }
        window.setVisible (false);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

#if JUCE_MAC
#include "Controls.h"

TEST ("stage 6 (0199, layer 5): on the Mac an Open or Save panel is the Mac's own, set as JUCE's set it, with no JUCE; Kalibre's windows wait while it's open; held open in the tests and answered with what was chosen; KALIBRE_JUCE_FILE_PANELS=on brings JUCE's back")
{
    using namespace juce;
    using namespace kal;
    using P = kf::ui::FilePanel;
    Switch theirs ("KALIBRE_JUCE_FILE_PANELS", nullptr);
    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-panels-" + String (Time::currentTimeMillis()));
    dir.createDirectory();
    const auto path = dir.getFullPathName();
    auto said = [] (const P& p)
    {
        StringArray lines;
        for (auto& line : uikf::describeMacPanel (p)) lines.add (kal::toJuce (line));
        return lines.joinIntoString (" | ");
    };
    // As JUCE's FileChooser sets its NSOpenPanel and NSSavePanel (juce_FileChooser_mac.mm).
    CHECK_EQ (said ({ P::Kind::open, "Import Audio", kal::own (dir), "*.wav;*.aif", true }),
              "open | title: Import Audio | message: Import Audio | types: wav aif | files | several | resolves aliases | in: " + path + " | level: modal panel");
    CHECK_EQ (said ({ P::Kind::folder, "Library Folder", kal::own (dir) }),
              "open | title: Library Folder | message: Library Folder | types: any | folders | new folders | resolves aliases | in: " + path + " | level: modal panel");
    CHECK_EQ (said ({ P::Kind::save, "Export", kal::own (dir.getChildFile ("song.wav")), "*.wav" }),
              "save | title: Export | types: wav | new folders | in: " + path + " | name: song.wav | level: modal panel");
    // What it lets be chosen: the kinds of file asked for, and folders (not packages) to go into.
    const P audio { P::Kind::open, "Import", kal::own (dir), "*.wav;*.aif" };
    CHECK (uikf::macPanelEnables (audio, kal::own (dir.getChildFile ("a.wav"))));
    CHECK (uikf::macPanelEnables (audio, kal::own (dir.getChildFile ("B.WAV"))));
    CHECK (! uikf::macPanelEnables (audio, kal::own (dir.getChildFile ("a.txt"))));
    CHECK (uikf::macPanelEnables (audio, kal::own (dir)));

    // Opened: held in the tests; Kalibre's own windows wait meanwhile; answered with what was chosen.
    CHECK (uikf::ownFilePanels());
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        kf::ui::View root;
        kf::ui::Button go ("Go");
        int clicked = 0;
        go.onClick = [&] { ++clicked; };
        root.add (go);
        go.setBounds (0, 0, 60, 24);
        kf::ui::Window window (root);
        window.setSize (100, 100);
        auto click = [&] (double at)
        {
            window.mouseDown ({ 10, 10 }, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), at);
            window.mouseUp ({ 10, 10 }, {}, at + 0.05);
        };
        uikf::FilePanels panels;
        bool answered = false;
        P::Chosen got;
        const auto song = kal::own (dir.getChildFile ("song.wav"));
        panels.open ({ P::Kind::save, "Export", song, "*.wav" }, [&] (const P::Chosen& c) { got = c; answered = true; });
        for (int i = 0; i < 20 && ! uikf::filePanelOpen(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
        CHECK (uikf::filePanelOpen());
        CHECK (uikf::heldFilePanel() != nullptr);
        if (auto* held = uikf::heldFilePanel()) CHECK_EQ (String (held->title), String ("Export"));
        click (1.0);
        CHECK_EQ (clicked, 0);
        uikf::answerHeldFilePanel ({ { song } });
        for (int i = 0; i < 40 && ! answered; ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
        CHECK (answered);
        CHECK_EQ (got.files.size(), size_t (1));
        CHECK (got.getResult() == song);
        CHECK (! uikf::filePanelOpen());
        click (2.0);
        CHECK_EQ (clicked, 1);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
    theirs.set ("on");
    CHECK (! uikf::ownFilePanels());
    dir.deleteRecursively();
}
#endif

#if JUCE_MAC
#include "Controls.h"
#include "WindowMac.h"

TEST ("stage 6 (0199, layer 2): a combo box's list in a window of Kalibre's own is JUCE's list, as wide as the box (the Mac's own menus don't yet match a list: the chosen one under the pointer, the keys)")
{
    using namespace juce;
    using namespace kal;
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        kf::ui::View root;
        kf::ui::ComboBox box;
        for (auto* n : { "24 fps", "25 fps", "30 fps" }) box.addItem (n, box.getNumItems() + 1);
        box.setSelectedId (2, kf::ui::ComboBox::Notify::none);
        root.add (box);
        box.setBounds (10, 10, 220, 22);
        kf::ui::MacWindow::Options o;
        o.frame = { 200.0f, 200.0f, 300.0f, 120.0f };
        kf::ui::MacWindow screen (root, o);
        screen.show (false);
        {
            MessageManager::getInstance()->runDispatchLoopUntil (50);
            box.showPopup();
            for (int i = 0; i < 100 && ! uikf::menuOpen(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
            CHECK (uikf::menuOpen());
            CHECK (uikf::heldMenu() == nullptr);   // not the Mac's own
            auto* mm = ModalComponentManager::getInstance();
            auto* list = mm->getNumModalComponents() > 0 ? mm->getModalComponent (0) : nullptr;
            CHECK (list != nullptr);
            if (list != nullptr) CHECK (list->getWidth() >= 220);
            uikf::dismissMenus();
            for (int i = 0; i < 100 && uikf::menuOpen(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
            CHECK (! uikf::menuOpen());
            screen.hide();
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}
#endif

#include "MidiBuffer.h"
#include <random>

TEST ("stage 6 (0199, layer 3): Kalibre's own MIDI buffer keeps the same bytes as JUCE's MidiBuffer, and reads back the same messages, after the same random adds, clears and copies")
{
    using namespace juce;
    std::mt19937 rng (199);
    auto randomMessage = [&] (std::vector<std::uint8_t>& m)
    {
        m.clear();
        switch (rng() % 8)
        {
            case 0: m = { (std::uint8_t) (0x90 | rng() % 16), (std::uint8_t) (rng() % 128), (std::uint8_t) (rng() % 128) }; break;
            case 1: m = { (std::uint8_t) (0xc0 | rng() % 16), (std::uint8_t) (rng() % 128), 0x55 }; break;           // more than it takes
            case 2: m = { 0xf0 }; for (int i = (int) (rng() % 20); i > 0; --i) m.push_back ((std::uint8_t) (rng() % 128)); if (rng() % 2) m.push_back (0xf7); break;
            case 3: m = { 0xff, (std::uint8_t) (rng() % 6), 1, 2, 3, 4, 5, 6, 7 }; break;
            case 4: m = { (std::uint8_t) (0xf1 + rng() % 15) , 1, 2, 3 }; if (m[0] == 0xf7) m[0] = 0xf8; break;
            case 5: m = { (std::uint8_t) (rng() % 128), 1 }; break;                                                     // running status: none
            case 6: m = { (std::uint8_t) (0xb0 | rng() % 16), (std::uint8_t) (rng() % 128) }; break;                    // cut short
            default: m = { (std::uint8_t) (0xe0 | rng() % 16), (std::uint8_t) (rng() % 128), (std::uint8_t) (rng() % 128) }; break;
        }
    };
    int differ = 0;
    for (int round = 0; round < 200; ++round)
    {
        MidiBuffer theirs, theirsOther;
        kf::midi::Buffer mine, mineOther;
        std::vector<std::uint8_t> m;
        for (int step = 0; step < 60; ++step)
        {
            const int what = (int) (rng() % 10);
            if (what < 6)
            {
                randomMessage (m);
                const int at = (int) (rng() % 64) - 4;
                const int max = (int) (rng() % 4 == 0 ? 1 + rng() % m.size() : m.size());
                CHECK_EQ (mine.addEvent (m.data(), max, at), theirs.addEvent (m.data(), max, at));
                randomMessage (m);
                const int at2 = (int) (rng() % 64);
                mineOther.addEvent (m.data(), (int) m.size(), at2);
                theirsOther.addEvent (m.data(), (int) m.size(), at2);
            }
            else if (what == 6)
            {
                const int start = (int) (rng() % 64) - 4, n = (int) (rng() % 30);
                mine.clear (start, n);
                theirs.clear (start, n);
            }
            else if (what == 7)
            {
                const int start = (int) (rng() % 64), n = (int) (rng() % 40) - 5, delta = (int) (rng() % 20) - 10;
                mine.addEvents (mineOther, start, n, delta);
                theirs.addEvents (theirsOther, start, n, delta);
            }
            else if (what == 8 && rng() % 10 == 0)
            {
                mine.clear();
                theirs.clear();
            }
        }
        const std::vector<std::uint8_t> theirBytes (theirs.data.begin(), theirs.data.end());
        if (mine.bytes() != theirBytes) ++differ;
        CHECK_EQ (mine.getNumEvents(), theirs.getNumEvents());
        CHECK_EQ (mine.getFirstEventTime(), theirs.getFirstEventTime());
        CHECK_EQ (mine.getLastEventTime(), theirs.getLastEventTime());
        CHECK_EQ (mine.isEmpty(), theirs.isEmpty());
        const int from = (int) (rng() % 64);
        const auto a = mine.findNextSamplePosition (from);
        const auto b = theirs.findNextSamplePosition (from);
        CHECK_EQ (a == mine.end(), b == theirs.cend());
        if (a != mine.end() && b != theirs.cend()) CHECK_EQ ((*a).samplePosition, (*b).samplePosition);
    }
    CHECK_EQ (differ, 0);
}
