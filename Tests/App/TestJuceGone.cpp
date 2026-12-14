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
