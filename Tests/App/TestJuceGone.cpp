// Stage 6, JUCE gone (decision 0199): Kalibre's own parts by default, JUCE's
// way behind a switch until each is deleted.
#include "Check.h"
#include "JuceForTests.h"   // JUCE, which Kalibre's headers no longer bring (an API move)
#include "Messages.h"
#include "MadeDevice.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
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
       #if KF_WINDOWS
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

TEST ("stage 6 (0199, layer 7): Kalibre's own sound and MIDI ports are the only ones; KALIBRE_JUCE_DEVICES and KALIBRE_OWN_DEVICES no longer bring JUCE's back")
{
    // Layer 2 made them the default with JUCE's as the way back; layer 7, piece 5b, took the way
    // back away (JUCE's device manager is gone): whatever the switches say, the engine's kinds
    // of device are Kalibre's own, and so are its MIDI inputs where the system has them.
    Switch own ("KALIBRE_OWN_DEVICES", "off"), juce ("KALIBRE_JUCE_DEVICES", "on");
    const auto kinds = kal::owndevices::makeTypes();
    CHECK (! kinds.empty());
    for (auto& k : kinds) CHECK_EQ (kal::owndevices::ownTypeFor (k->getTypeName()), k->getTypeName());
   #if KF_MAC || KF_WINDOWS
    CHECK (kal::ownmidi::wanted());
   #endif
}

#include "UiJuce.h"
#include "Theme.h"
#include "JuceLook.h"

TEST ("stage 6 (0199, layer 2): a menu Kalibre opens is Kalibre's own, the Mac's own there and drawn by Kalibre on Windows and Linux (layer 5) (in the tests held open, not put on the screen, as JUCE's waits); KALIBRE_JUCE_MENUS=on and KALIBRE_OWN_MENUS=off no longer bring JUCE's back (layer 7)")
{
    using namespace juce;
    Switch own ("KALIBRE_OWN_MENUS", nullptr), theirs ("KALIBRE_JUCE_MENUS", nullptr);
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        kf::ui::Menu m;
        m.addItem (3, "Three");
        m.addItem (4, "Four");
        auto open = [&] (int& answered)
        {
            answered = -1;
            kal::uikf::show (m, [&answered] (int r) { answered = r; });
            for (int i = 0; i < 40 && ! kal::uikf::menuOpen(); ++i) kf::messages::runDispatchLoopUntil (25);
        };
        int answered = -1;
        // Kalibre's own: the Mac's own there, drawn by Kalibre on Windows and Linux (0199
        // layer 5; turned round with the musician's OK, 15 December); JUCE's way back,
        // KALIBRE_JUCE_MENUS=on or KALIBRE_OWN_MENUS=off, gone in layer 7 (piece 6).
        auto ownAndHeld = [&]
        {
            CHECK (kal::uikf::ownMenus());
           #if KF_MAC
            CHECK (kal::uikf::macMenusOn() || kal::uikf::drawnMenus());   // drawn when KALIBRE_DRAWN_MENUS=on
           #else
            CHECK (kal::uikf::drawnMenus());
           #endif
            open (answered);
            CHECK (kal::uikf::menuOpen());
            CHECK (Component::getCurrentlyModalComponent() == nullptr);   // not JUCE's
            CHECK (kal::uikf::heldMenu() != nullptr);
            if (auto* held = kal::uikf::heldMenu()) CHECK_EQ (held->describe().size(), m.describe().size());
            // Another opens: the first is let go of, answering 0, as JUCE's.
            int second = -1;
            kal::uikf::show (m, [&second] (int r) { second = r; });
            kf::messages::runDispatchLoopUntil (50);
            CHECK_EQ (answered, 0);
            CHECK (kal::uikf::menuOpen());
            // Chosen in.
            kal::uikf::chooseInHeldMenu (4);
            for (int i = 0; i < 40 && second < 0; ++i) kf::messages::runDispatchLoopUntil (25);
            CHECK_EQ (second, 4);
            CHECK (! kal::uikf::menuOpen());
        };
        ownAndHeld();
        theirs.set ("on");
        ownAndHeld();
        theirs.set (nullptr);
        own.set ("off");
        ownAndHeld();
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
    theme::JuceLook look;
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
        if (main == nullptr) { CHECK (false); window.setVisible (false); LookAndFeel::setDefaultLookAndFeel (nullptr); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
        kf::messages::runDispatchLoopUntil (100);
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
            for (int i = 0; i < 100 && result < 0; ++i) kf::messages::runDispatchLoopUntil (20);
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

#if KF_MAC
#include "Controls.h"

TEST ("stage 6 (0199, layer 5): on the Mac an Open or Save panel is the Mac's own, set as JUCE's set it, with no JUCE; Kalibre's windows wait while it's open; held open in the tests and answered with what was chosen (JUCE's way back, KALIBRE_JUCE_FILE_PANELS=on, gone in layer 7)")
{
    using namespace juce;
    using namespace kal;
    using P = kf::ui::FilePanel;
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
    theme::JuceLook look;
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
        for (int i = 0; i < 20 && ! uikf::filePanelOpen(); ++i) kf::messages::runDispatchLoopUntil (10);
        CHECK (uikf::filePanelOpen());
        CHECK (uikf::heldFilePanel() != nullptr);
        if (auto* held = uikf::heldFilePanel()) CHECK_EQ (String (held->title), String ("Export"));
        click (1.0);
        CHECK_EQ (clicked, 0);
        uikf::answerHeldFilePanel ({ { song } });
        for (int i = 0; i < 40 && ! answered; ++i) kf::messages::runDispatchLoopUntil (10);
        CHECK (answered);
        CHECK_EQ (got.files.size(), size_t (1));
        CHECK (got.getResult() == song);
        CHECK (! uikf::filePanelOpen());
        click (2.0);
        CHECK_EQ (clicked, 1);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
    dir.deleteRecursively();
}
#endif

#if KF_MAC
#include "Controls.h"
#include "WindowMac.h"

TEST ("stage 6 (0199, layer 2): a combo box's list in a window of Kalibre's own is the Mac's own, as a pop-up button's (0199 layer 5); with KALIBRE_DRAWN_MENUS=on Kalibre's drawn one, held the same in the tests (JUCE's list, KALIBRE_JUCE_MENUS=on, gone in layer 7)")
{
    using namespace juce;
    using namespace kal;
    theme::JuceLook look;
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
            kf::messages::runDispatchLoopUntil (50);
            box.showPopup();
            for (int i = 0; i < 100 && ! uikf::menuOpen(); ++i) kf::messages::runDispatchLoopUntil (10);
            CHECK (uikf::menuOpen());
            // The Mac's own, or Kalibre's drawn one with KALIBRE_DRAWN_MENUS=on: either is held
            // off the screen in the tests (its place and width are checked on the screen by
            // "Kalibre's own combo box is clicked…" and the drawn menus' own tests).
            CHECK (uikf::heldMenu() != nullptr);
            if (auto* held = uikf::heldMenu()) CHECK_EQ ((int) held->items().size(), 3);
            uikf::dismissMenus();
            for (int i = 0; i < 100 && uikf::menuOpen(); ++i) kf::messages::runDispatchLoopUntil (10);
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

#include "AudioBuffer.h"
#include <cstring>

namespace
{
// The same random changes to Kalibre's buffer and JUCE's; how many times they then differ.
template <typename T>
int audioBuffersDiffer (unsigned seed)
{
    std::mt19937 rng (seed);
    auto value = [&] { return (T) ((int) (rng() % 20001) - 10000) / (T) 7919; };
    auto gain = [&] { return (T) ((int) (rng() % 4001) - 1000) / (T) 1709; };
    int differ = 0;
    for (int round = 0; round < 60; ++round)
    {
        const int ch = 1 + (int) (rng() % 3), n = 1 + (int) (rng() % 37);
        juce::AudioBuffer<T> theirs (ch, n), theirSource (ch, n);
        kf::audio::Buffer<T> mine (ch, n), mySource (ch, n);
        theirs.clear(); mine.clear();
        for (int c = 0; c < ch; ++c)
            for (int i = 0; i < n; ++i) { const T v = value(); theirSource.setSample (c, i, v); mySource.setSample (c, i, v); }
        std::vector<T> raw ((size_t) n + 8);
        for (int step = 0; step < 80; ++step)
        {
            for (auto& r : raw) r = value();
            const int c = (int) (rng() % (unsigned) mine.getNumChannels());
            const int cs = (int) (rng() % (unsigned) ch);
            const int len = mine.getNumSamples(), srcLen = n;
            const int start = (int) (rng() % (unsigned) len);
            const int count = (int) (rng() % (unsigned) (std::min (len, srcLen) - std::min (start, std::min (len, srcLen) - 1)));
            const int from = (int) (rng() % (unsigned) (srcLen - count + 1));
            const T g = gain(), g2 = gain();
            switch (rng() % 20)
            {
                case 0: { const T v = value(); const int i = (int) (rng() % (unsigned) len); theirs.setSample (c, i, v); mine.setSample (c, i, v); break; }
                case 1: { const T v = value(); const int i = (int) (rng() % (unsigned) len); theirs.addSample (c, i, v); mine.addSample (c, i, v); break; }
                case 2: theirs.applyGain (c, start, count, g); mine.applyGain (c, start, count, g); break;
                case 3: theirs.applyGain (g); mine.applyGain (g); break;
                case 4: theirs.applyGainRamp (c, start, count, g, g2); mine.applyGainRamp (c, start, count, g, g2); break;
                case 5: theirs.addFrom (c, start, theirSource, cs, from, count, g); mine.addFrom (c, start, mySource, cs, from, count, g); break;
                case 6: theirs.addFrom (c, start, raw.data(), count, g); mine.addFrom (c, start, raw.data(), count, g); break;
                case 7: theirs.addFromWithRamp (c, start, raw.data(), count, g, g2); mine.addFromWithRamp (c, start, raw.data(), count, g, g2); break;
                case 8: theirs.copyFrom (c, start, theirSource, cs, from, count); mine.copyFrom (c, start, mySource, cs, from, count); break;
                case 9: theirs.copyFrom (c, start, raw.data(), count); mine.copyFrom (c, start, raw.data(), count); break;
                case 10: theirs.copyFrom (c, start, raw.data(), count, g); mine.copyFrom (c, start, raw.data(), count, g); break;
                case 11: theirs.copyFromWithRamp (c, start, raw.data(), count, g, g2); mine.copyFromWithRamp (c, start, raw.data(), count, g, g2); break;
                case 12: if (rng() % 4 == 0) { theirs.clear(); mine.clear(); } break;
                case 13: theirs.clear (start, count); mine.clear (start, count); break;
                case 14: theirs.clear (c, start, count); mine.clear (c, start, count); break;
                case 15: theirs.reverse (c, start, count); mine.reverse (c, start, count); break;
                case 16: if (rng() % 3 == 0) { theirs.setNotClear(); mine.setNotClear(); } break;
                case 17:
                {
                    // Resized keeping what's there (new room silence), its room reused or not.
                    const int nc = 1 + (int) (rng() % 3), nn = 1 + (int) (rng() % 37);
                    const bool reuse = rng() % 2;
                    theirs.setSize (nc, nn, true, true, reuse); mine.setSize (nc, nn, true, true, reuse);
                    break;
                }
                case 18:
                {
                    // Not kept: what's there is undefined until cleared.
                    const int nc = 1 + (int) (rng() % 3), nn = 1 + (int) (rng() % 37);
                    const bool reuse = rng() % 2;
                    theirs.setSize (nc, nn, false, false, reuse); mine.setSize (nc, nn, false, false, reuse);
                    if (theirs.hasBeenCleared() != mine.hasBeenCleared()) ++differ;
                    if (! theirs.hasBeenCleared()) { theirs.clear(); mine.clear(); }
                    break;
                }
                default: { const T v = value(); const int i = (int) (rng() % (unsigned) len); theirs.getWritePointer (c)[i] = v; mine.getWritePointer (c)[i] = v; break; }
            }
            if (theirs.getNumChannels() != mine.getNumChannels() || theirs.getNumSamples() != mine.getNumSamples()
                || theirs.hasBeenCleared() != mine.hasBeenCleared()) { ++differ; break; }
            for (int k = 0; k < mine.getNumChannels(); ++k)
                if (std::memcmp (theirs.getReadPointer (k), mine.getReadPointer (k), sizeof (T) * (size_t) mine.getNumSamples()) != 0) { ++differ; break; }
            const int k = (int) (rng() % (unsigned) mine.getNumChannels());
            if (theirs.getMagnitude (0, mine.getNumSamples()) != mine.getMagnitude (0, mine.getNumSamples())
                || theirs.getRMSLevel (k, 0, mine.getNumSamples()) != mine.getRMSLevel (k, 0, mine.getNumSamples())
                || theirs.findMinMax (k, 0, mine.getNumSamples()).getStart() != mine.findMinMax (k, 0, mine.getNumSamples()).getStart())
                ++differ;
        }
    }
    return differ;
}
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre's own audio buffer gives the same samples, bit for bit, and the same cleared mark as JUCE's AudioBuffer after the same random changes, in float and double")
{
    CHECK_EQ (audioBuffersDiffer<float> (1), 0);
    CHECK_EQ (audioBuffersDiffer<float> (2), 0);
    CHECK_EQ (audioBuffersDiffer<double> (3), 0);
}

#include "OwnProcessor.h"

namespace
{
// Halves the left channel, says a note off after what came in, and can say it's later now.
struct Halver : kf::audio::Processor
{
    bool touch = true;
    kf::String getName() const override { return "Halver"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        if (touch) b.applyGain (0, 0, b.getNumSamples(), 0.5f);
        const std::uint8_t off[] { 0x80, 60, 0 };
        m.addEvent (off, 3, 7);
    }
    std::vector<std::uint8_t> getState() const override { return { 1, 2, 3 }; }
    std::vector<std::uint8_t> given;
    void setState (const std::uint8_t* d, std::size_t n) override { given.assign (d, d + n); }
};
} // namespace

TEST ("stage 6 (0199, layer 3): a processor of Kalibre's own, held for JUCE's graph, plays JUCE's very samples and MIDI and gives them back, keeps JUCE's cleared mark, says its latency, keeps its state")
{
    using namespace juce;
    auto made = std::make_unique<Halver>();
    auto* halver = made.get();
    kal::OwnProcessor held (std::move (made));
    CHECK_EQ (held.getName(), String ("Halver"));
    CHECK_EQ (held.getTotalNumInputChannels(), 2);
    CHECK_EQ (held.getTotalNumOutputChannels(), 2);
    CHECK (kal::kfOf<Halver> (&held) == halver);
    held.prepareToPlay (48000, 64);
    AudioBuffer<float> b (2, 64);
    for (int i = 0; i < 64; ++i) { b.setSample (0, i, 0.25f * (float) i); b.setSample (1, i, -0.5f); }
    MidiBuffer m;
    m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 3);
    const auto* left = b.getReadPointer (0);
    held.processBlock (b, m);
    CHECK (b.getReadPointer (0) == left);   // the same samples, not a copy
    CHECK_EQ (b.getSample (0, 10), 1.25f);
    CHECK_EQ (b.getSample (1, 10), -0.5f);
    MidiBuffer wanted;
    wanted.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 3);
    wanted.addEvent (MidiMessage::noteOff (1, 60, (uint8) 0), 7);
    CHECK (std::vector<uint8> (m.data.begin(), m.data.end()) == std::vector<uint8> (wanted.data.begin(), wanted.data.end()));
    // Silence in, left alone: still marked silence. Written to: no longer.
    b.clear();
    halver->touch = false;
    held.processBlock (b, m);
    CHECK (b.hasBeenCleared());
    halver->touch = true;
    b.clear();
    b.setNotClear();
    held.processBlock (b, m);
    CHECK (! b.hasBeenCleared());
    // Its latency, told to JUCE's graph as it changes.
    halver->setLatencySamples (128);
    CHECK_EQ (held.getLatencySamples(), 128);
    // Its state.
    MemoryBlock state;
    held.getStateInformation (state);
    CHECK_EQ ((int) state.getSize(), 3);
    held.setStateInformation (state.getData(), (int) state.getSize());
    CHECK ((halver->given == std::vector<std::uint8_t> { 1, 2, 3 }));
}

#include "TrackProcessors.h"

TEST ("stage 6 (0199, layer 3): an FX track's gate and blend and a switched-off plug-in's delay are processors of Kalibre's own in the engine's graph")
{
    using namespace juce;
    using namespace kal;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Track");
    edit::addTrack (c.project, TrackKind::Fx, "FX");
    const Id dev = edit::addDevice (c.project, t, { "Kalibre", "test-latency:300", "Latency" }, DeviceRole::AudioFx);
    c.refresh();
    c.setDeviceActive (dev, false);
    int gates = 0, blends = 0, delays = 0, delayLength = 0;
    for (auto* n : engine.audioGraph().getNodes())
    {
        if (kfOf<FxGate> (n->getProcessor())) ++gates;
        if (kfOf<FxBlend> (n->getProcessor())) ++blends;
        if (auto* d = kfOf<HeldDelay> (n->getProcessor())) { ++delays; delayLength = d->length; }
    }
    CHECK_EQ (gates, 1);
    CHECK_EQ (blends, 1);
    CHECK_EQ (delays, 1);
    CHECK_EQ (delayLength, 300);
}

#include "Gain.h"

TEST ("stage 6 (0199, layer 3): Kalibre's own decibels and smoothed level give JUCE's values to the last bit, after the same random targets, ramps and jumps, in float and double")
{
    auto differ = [] (auto zero, unsigned seed)
    {
        using T = decltype (zero);
        std::mt19937 rng (seed);
        int apart = 0;
        for (int i = 0; i < 20000; ++i)
        {
            const T db = (T) ((int) (rng() % 30001) - 20000) / (T) 137;
            if (kf::audio::decibelsToGain (db) != juce::Decibels::decibelsToGain (db)) ++apart;
            if (kf::audio::decibelsToGain (db, (T) -60) != juce::Decibels::decibelsToGain (db, (T) -60)) ++apart;
        }
        juce::SmoothedValue<T> theirs;
        kf::audio::Smoothed<T> mine;
        for (int i = 0; i < 20000; ++i)
        {
            const T v = (T) ((int) (rng() % 4001) - 2000) / (T) 1013;
            switch (rng() % 8)
            {
                case 0: { const double rate = 8000.0 * (1 + rng() % 24); const double secs = (double) (rng() % 50) / 1000.0; theirs.reset (rate, secs); mine.reset (rate, secs); break; }
                case 1: { const int n = (int) (rng() % 40); theirs.reset (n); mine.reset (n); break; }
                case 2: theirs.setCurrentAndTargetValue (v); mine.setCurrentAndTargetValue (v); break;
                case 3: { const T same = theirs.getTargetValue(); theirs.setTargetValue (same); mine.setTargetValue (same); break; }
                default: theirs.setTargetValue (v); mine.setTargetValue (v); break;
            }
            for (int k = (int) (rng() % 50); k > 0; --k)
                if (theirs.getNextValue() != mine.getNextValue()) ++apart;
            if (theirs.isSmoothing() != mine.isSmoothing() || theirs.getCurrentValue() != mine.getCurrentValue()
                || theirs.getTargetValue() != mine.getTargetValue()) ++apart;
        }
        return apart;
    };
    CHECK_EQ (differ (0.0f, 1), 0);
    CHECK_EQ (differ (0.0, 2), 0);
}

TEST ("stage 6 (0199, layer 3): a track's fader, a send's level and the metronome are processors of Kalibre's own in the engine's graph")
{
    using namespace juce;
    using namespace kal;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Track");
    const Id r = edit::addTrack (c.project, TrackKind::Return, "Return");
    edit::addSend (c.project, t, r);
    c.refresh();
    int faders = 0, sends = 0, metronomes = 0;
    for (auto* n : engine.audioGraph().getNodes())
    {
        if (kfOf<Fader> (n->getProcessor())) ++faders;
        if (kfOf<SendGain> (n->getProcessor())) ++sends;
        if (kfOf<Metronome> (n->getProcessor())) ++metronomes;
    }
    CHECK (faders >= 3);   // the track's, the return's, the master's
    CHECK_EQ (sends, 1);
    CHECK_EQ (metronomes, 1);
    CHECK (engine.fader (t) != nullptr);
}

#include "Parameter.h"

TEST ("stage 6 (0199, layer 3): Kalibre's own parameters give JUCE's values, steps and words: ranges with intervals and skews, knobs, switches, choices and whole numbers, on values and words made by chance")
{
    using namespace juce;
    std::mt19937 rng (11);
    auto uniform = [&] { return (float) (rng() % 1000001) / 1000000.0f; };
    int apart = 0;
    auto base = [] (AudioProcessorParameter& p) -> AudioProcessorParameter& { return p; };
    auto same = [&] (const String& a, const kf::String& b) { if (a != kal::toJuce (b)) ++apart; };
    // Texts to read back: numbers, words, nonsense.
    auto someText = [&] (float near) -> String
    {
        switch (rng() % 6)
        {
            case 0: return String (near, (int) (rng() % 4));
            case 1: return String ((int) std::lround (near));
            case 2: return StringArray { "on", "Off", "YES", "no", "true", "False", "2", "3", "4", "x", "" }[(int) (rng() % 11)];
            case 3: return String (near) + " dB";
            case 4: return "-" + String (uniform() * 100.0f, 2);
            default: return String (uniform(), 5);
        }
    };

    // Ranges on their own.
    for (int i = 0; i < 3000; ++i)
    {
        const float start = (float) ((int) (rng() % 2001) - 1000) / 10.0f, end = start + 0.5f + uniform() * 500.0f;
        const float interval = rng() % 3 == 0 ? 0.0f : std::vector<float> { 0.001f, 0.01f, 0.1f, 0.25f, 1.0f, 5.0f }[rng() % 6];
        const float skew = rng() % 2 ? 1.0f : 0.2f + uniform() * 3.0f;
        const bool symmetric = rng() % 4 == 0;
        NormalisableRange<float> theirs (start, end, interval, skew, symmetric);
        kf::audio::Range<float> mine (start, end, interval, skew, symmetric);
        for (int k = 0; k < 10; ++k)
        {
            const float p = uniform(), v = start + (end - start) * (uniform() * 1.2f - 0.1f);
            if (theirs.convertFrom0to1 (p) != mine.convertFrom0to1 (p)) ++apart;
            if (theirs.convertTo0to1 (jlimit (start, end, v)) != mine.convertTo0to1 (jlimit (start, end, v))) ++apart;
            if (theirs.snapToLegalValue (v) != mine.snapToLegalValue (v)) ++apart;
        }
        if (rng() % 5 == 0)
        {
            const float centre = start + (end - start) * (0.05f + 0.9f * uniform());
            theirs.setSkewForCentre (centre); mine.setSkewForCentre (centre);
            if (theirs.skew != mine.skew || theirs.convertFrom0to1 (0.3f) != mine.convertFrom0to1 (0.3f)) ++apart;
        }
    }

    // Knobs.
    for (int i = 0; i < 1500; ++i)
    {
        const float start = (float) ((int) (rng() % 2001) - 1000) / 10.0f, end = start + 0.5f + uniform() * 500.0f;
        const float interval = rng() % 3 == 0 ? 0.0f : std::vector<float> { 0.001f, 0.01f, 0.1f, 0.25f, 1.0f, 5.0f, 0.05f }[rng() % 7];
        const float skew = rng() % 2 ? 1.0f : 0.2f + uniform() * 3.0f;
        const float def = start + (end - start) * uniform();
        std::unique_ptr<AudioParameterFloat> theirs;
        std::unique_ptr<kf::audio::ParameterFloat> mine;
        if (rng() % 4 == 0)
        {
            theirs = std::make_unique<AudioParameterFloat> (ParameterID { "k", 1 }, "Knob", start, end, def);
            mine = std::make_unique<kf::audio::ParameterFloat> ("k", 1, "Knob", start, end, def);
        }
        else
        {
            theirs = std::make_unique<AudioParameterFloat> (ParameterID { "k", 1 }, "Knob", NormalisableRange<float> (start, end, interval, skew), def,
                                                            AudioParameterFloatAttributes().withLabel ("dB"));
            mine = std::make_unique<kf::audio::ParameterFloat> ("k", 1, "Knob", kf::audio::Range<float> (start, end, interval, skew), def,
                                                                kf::audio::ParameterAttributes { "dB" });
        }
        auto tp = [&]() -> AudioProcessorParameter& { return *theirs; };
        if (tp().getDefaultValue() != mine->getDefaultValue() || tp().getValue() != mine->getValue()
            || tp().getNumSteps() != mine->getNumSteps() || tp().isDiscrete() != mine->isDiscrete()) ++apart;
        same (theirs->getLabel(), mine->getLabel());
        for (int k = 0; k < 8; ++k)
        {
            const float p = uniform();
            tp().setValue (p); mine->setValue (p);
            if (theirs->get() != mine->get() || tp().getValue() != mine->getValue()) ++apart;
            const int length = (int) (rng() % 4) * 3;
            same (tp().getText (p, length), mine->getText (p, length));
            const auto text = someText (theirs->get());
            if (tp().getValueForText (text) != mine->getValueForText (kal::own (text))) ++apart;
            const float to = start + (end - start) * uniform();
            *theirs = to; *mine = to;
            if (theirs->get() != mine->get()) ++apart;
        }
    }

    // Switches, choices, whole numbers.
    for (int i = 0; i < 500; ++i)
    {
        AudioParameterBool tb (ParameterID { "b", 1 }, "Switch", rng() % 2 == 0);
        kf::audio::ParameterBool mb ("b", 1, "Switch", tb.get());
        StringArray words;
        std::vector<kf::String> myWords;
        for (int n = 2 + (int) (rng() % 6), k = 0; k < n; ++k) { words.add (String (k + 2) + (k % 2 ? " Bands" : "")); myWords.push_back (kal::own (words[k])); }
        const int choiceDefault = (int) (rng() % (unsigned) words.size());
        AudioParameterChoice tc (ParameterID { "c", 1 }, "Choice", words, choiceDefault);
        kf::audio::ParameterChoice mc ("c", 1, "Choice", myWords, choiceDefault);
        const int lo = (int) (rng() % 200) - 100, hi = lo + 1 + (int) (rng() % 300), intDefault = lo + (int) (rng() % (unsigned) (hi - lo + 1));
        AudioParameterInt ti (ParameterID { "i", 1 }, "Number", lo, hi, intDefault);
        kf::audio::ParameterInt mi ("i", 1, "Number", lo, hi, intDefault);
        auto compare = [&] (const AudioProcessorParameter& t, const kf::audio::Parameter& m)
        {
            if (t.getValue() != m.getValue() || t.getDefaultValue() != m.getDefaultValue() || t.getNumSteps() != m.getNumSteps()
                || t.isDiscrete() != m.isDiscrete() || t.isBoolean() != m.isBoolean()) ++apart;
            const float p = uniform();
            const int length = (int) (rng() % 3) * 2;
            same (t.getText (p, length), m.getText (p, length));
            const auto text = someText (p * 10.0f);
            if (t.getValueForText (text) != m.getValueForText (kal::own (text))) ++apart;
            const auto theirAll = t.getAllValueStrings();
            const auto myAll = m.getAllValueStrings();
            if ((int) myAll.size() != theirAll.size()) ++apart;
            else for (int k = 0; k < theirAll.size(); ++k) same (theirAll[k], myAll[(size_t) k]);
        };
        for (int k = 0; k < 6; ++k)
        {
            const float p = uniform();
            base (tb).setValue (p); mb.setValue (p);
            base (tc).setValue (p); mc.setValue (p);
            base (ti).setValue (p); mi.setValue (p);
            if (tb.get() != mb.get() || tc.getIndex() != mc.getIndex() || ti.get() != mi.get()) ++apart;
            same (tc.getCurrentChoiceName(), mc.getCurrentChoiceName());
            compare (tb, mb); compare (tc, mc); compare (ti, mi);
            const int idx = (int) (rng() % (unsigned) (words.size() + 2)) - 1;
            tc = idx; mc = idx;
            const int n = lo - 5 + (int) (rng() % (unsigned) (hi - lo + 11));
            ti = n; mi = n;
            if (tc.getIndex() != mc.getIndex() || ti.get() != mi.get()) ++apart;
        }
    }
    std::printf ("    %d differences\n", apart);
    CHECK_EQ (apart, 0);
}

namespace
{
// A processor of Kalibre's own with a knob, a switch and a choice.
struct Knobbed : kf::audio::Processor
{
    Knobbed()
    {
        addParameter (std::make_unique<kf::audio::ParameterFloat> ("gain", 1, "Volume", kf::audio::Range<float> (-60.0f, 12.0f, 0.1f, 2.5f), 0.0f,
                                                                   kf::audio::ParameterAttributes { "dB" }));
        addParameter (std::make_unique<kf::audio::ParameterBool> ("on", 1, "On", true));
        addParameter (std::make_unique<kf::audio::ParameterChoice> ("mode", 1, "Mode", std::vector<kf::String> { "Left", "Middle", "Right" }, 1));
    }
    kf::String getName() const override { return "Knobbed"; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
};

struct Said : juce::AudioProcessorParameter::Listener, kf::audio::Parameter::Listener
{
    std::vector<std::string> log;
    void parameterValueChanged (int i, float v) override { log.push_back ("value " + std::to_string (i) + " " + std::to_string (v)); }
    void parameterGestureChanged (int i, bool on) override { log.push_back ("gesture " + std::to_string (i) + (on ? " on" : " off")); }
};
} // namespace

TEST ("stage 6 (0199, layer 3): a processor of Kalibre's own shows JUCE its parameters, the same values, words, steps and range; a change on either side is heard on the other, once")
{
    using namespace juce;
    auto made = std::make_unique<Knobbed>();
    auto& mine = *made;
    kal::OwnProcessor held (std::move (made));
    auto& theirs = held.getParameters();
    CHECK_EQ (theirs.size(), 3);
    if (theirs.size() != 3) return;
    for (int i = 0; i < 3; ++i)
    {
        auto* t = theirs[i];
        auto* m = mine.getParameters()[(size_t) i];
        CHECK (kal::kfParameterOf (t) == m);
        CHECK_EQ (t->getParameterIndex(), i);
        CHECK_EQ (m->getParameterIndex(), i);
        CHECK_EQ (t->getName (100), kal::toJuce (m->getName()));
        CHECK_EQ (t->getLabel(), kal::toJuce (m->getLabel()));
        CHECK_EQ (t->getValue(), m->getValue());
        CHECK_EQ (t->getDefaultValue(), m->getDefaultValue());
        CHECK_EQ (t->getNumSteps(), m->getNumSteps());
        CHECK_EQ (t->isDiscrete(), m->isDiscrete());
        CHECK_EQ (t->isBoolean(), m->isBoolean());
        CHECK_EQ (t->getText (0.37f, 0), kal::toJuce (m->getText (0.37f, 0)));
        auto* ranged = dynamic_cast<RangedAudioParameter*> (t);
        CHECK (ranged != nullptr);
        if (ranged != nullptr)
            for (float p : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f })
                CHECK_EQ (ranged->convertFrom0to1 (p), dynamic_cast<kf::audio::RangedParameter*> (m)->convertFrom0to1 (p));
        if (auto* id = dynamic_cast<AudioProcessorParameterWithID*> (t)) CHECK_EQ (id->getParameterID(), kal::toJuce (m->getParameterID()));
    }
    // A host's change, through JUCE's: Kalibre's own value and its listeners.
    Said onJuce, onMine;
    auto* tGain = theirs[0];
    auto* mGain = mine.getParameters()[0];
    tGain->addListener (&onJuce);
    mGain->addListener (&onMine);
    tGain->beginChangeGesture();
    tGain->setValueNotifyingHost (1.0f);
    tGain->endChangeGesture();
    CHECK_EQ (dynamic_cast<kf::audio::ParameterFloat*> (mGain)->get(), 12.0f);
    const std::vector<std::string> once { "gesture 0 on", "value 0 1.000000", "gesture 0 off" };
    CHECK (onJuce.log == once);
    CHECK (onMine.log == once);
    // Kalibre's own change: JUCE's listeners.
    onJuce.log.clear();
    onMine.log.clear();
    mGain->beginChangeGesture();
    mGain->setValueNotifyingHost (0.0f);
    mGain->endChangeGesture();
    CHECK_EQ (tGain->getValue(), 0.0f);
    CHECK (onJuce.log == (std::vector<std::string> { "gesture 0 on", "value 0 0.000000", "gesture 0 off" }));
    CHECK (onMine.log == onJuce.log);
    tGain->removeListener (&onJuce);
    mGain->removeListener (&onMine);
}

#include "MorphProcessor.h"

TEST ("stage 6 (0199, layer 3): the built-in test devices (gain, latency, busy, the parameter gain, the crash) are processors of Kalibre's own, held as JUCE plug-ins")
{
    using namespace kal;
    PluginManager pm;
    for (auto* id : { "test-gain:-6", "test-latency:100", "test-busy:0.1", "test-param-gain", "test-crash" })
    {
        PluginRef ref;
        ref.format = "Kalibre";
        ref.identifier = id;
        testing::Made p = makeBuiltIn (ref, pm);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        auto* held = dynamic_cast<OwnProcessor*> (p.get());
        if (held == nullptr) std::printf ("    %s is still JUCE's\n", id);
        CHECK (held != nullptr);
        juce::PluginDescription d;
        p->fillInPluginDescription (d);
        CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
        CHECK_EQ (d.name, p->getName());
    }
}

#include "NoteSplitter.h"

namespace
{
struct StillHead : juce::AudioPlayHead
{
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (playing);
        p.setBpm (120.0);
        p.setPpqPosition (4.0);
        return p;
    }
};
} // namespace

TEST ("stage 6 (0199, layer 3): the Note Splitter is a processor of Kalibre's own, as the plug-in list knew it, a MIDI effect, and ends what it sent when the transport stops")
{
    using namespace kal;
    PluginManager pm;
    testing::Made p = makeBuiltIn (noteSplitterRef(), pm);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    auto* splitter = kfOf<NoteSplitterProcessor> (p.get());
    CHECK (splitter != nullptr);
    if (splitter == nullptr) return;
    juce::PluginDescription d;
    p->fillInPluginDescription (d);
    CHECK_EQ (d.name, juce::String ("Note Splitter"));
    CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, juce::String ("note-splitter"));
    CHECK_EQ (d.category, juce::String ("MIDI Effect"));
    CHECK (! d.isInstrument);
    CHECK_EQ (d.numInputChannels, 0);
    CHECK_EQ (d.numOutputChannels, 0);
    CHECK (p->isMidiEffect());
    CHECK (p->acceptsMidi());
    CHECK (p->producesMidi());

    // A two-note chord while playing, then the transport stops: both ended.
    StillHead head;
    p->setPlayHead (&head);
    p->prepareToPlay (48000, 256);
    juce::AudioBuffer<float> audio (0, 256);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
    midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0);
    for (int i = 0; i < 10; ++i) { p->processBlock (audio, midi); midi.clear(); }   // past the chord's moment
    int on = 0;
    head.playing = false;
    p->processBlock (audio, midi);
    for (auto& m : splitter->routed)
        if ((m.bytes[0] & 0xF0) == 0x80 || ((m.bytes[0] & 0xF0) == 0x90 && m.bytes[2] == 0)) ++on;
    CHECK_EQ (on, 2);
}

#include "JsfxDevice.h"

TEST ("stage 6 (0199, layer 3): every JSFX device is a processor of Kalibre's own, known to the plug-in list as before, its sliders JUCE's parameters still, its settings kept and given back")
{
    using namespace kal;
    for (auto& s : jsfxDevices())
    {
        testing::Made p = makeJsfx (jsfxRef (s));
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        const bool own = dynamic_cast<OwnProcessor*> (p.get()) != nullptr;
        if (! own) std::printf ("    %s is still JUCE's\n", s.name);
        CHECK (own);
        CHECK_EQ (jsfxIdOf (*p), juce::String (s.id));
        CHECK_EQ (jsfxLoadError (*p), juce::String());
        juce::PluginDescription d;
        p->fillInPluginDescription (d);
        CHECK_EQ (d.name, juce::String (s.name));
        CHECK_EQ (d.descriptiveName, juce::String (s.name));
        CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
        CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
        CHECK_EQ (d.fileOrIdentifier, juce::String ("jsfx:") + s.id);
        CHECK_EQ (d.isInstrument, s.role == DeviceRole::Instrument);
        CHECK_EQ (d.numInputChannels, s.role == DeviceRole::AudioFx ? 2 : 0);
        CHECK_EQ (d.numOutputChannels, s.role == DeviceRole::MidiFx ? 0 : 2);
        CHECK_EQ (p->isMidiEffect(), s.role == DeviceRole::MidiFx);
        CHECK_EQ (p->getTotalNumInputChannels(), d.numInputChannels);
        CHECK_EQ (p->getTotalNumOutputChannels(), d.numOutputChannels);
        CHECK (testing::hasWindow (*p));
        auto& params = p->getParameters();
        for (auto* q : params)
        {
            auto* withId = dynamic_cast<juce::HostedAudioProcessorParameter*> (q);
            CHECK (withId != nullptr && withId->getParameterID().startsWith ("slider"));
        }
        if (params.isEmpty()) continue;
        // A slider moved in its own units, then the settings kept and given to another.
        double v = 0, lo = 0, hi = 0;
        CHECK (jsfxSliderValue (*kfParameterOf (params[0]), v, lo, hi));
        const double want = lo + (hi - lo) * 0.25;
        CHECK (setJsfxSlider (*kfParameterOf (params[0]), want));
        juce::MemoryBlock kept;
        p->getStateInformation (kept);
        testing::Made back = makeJsfx (jsfxRef (s));
        back->setStateInformation (kept.getData(), (int) kept.getSize());
        double got = 0;
        CHECK (jsfxSliderValue (*kfParameterOf (back->getParameters()[0]), got, lo, hi));
        CHECK_EQ (back->getParameters()[0]->getValue(), params[0]->getValue());
        CHECK_EQ (back->getParameters()[0]->getText (back->getParameters()[0]->getValue(), 100), params[0]->getText (params[0]->getValue(), 100));
        double was = 0;
        jsfxSliderValue (*kfParameterOf (params[0]), was, lo, hi);
        CHECK_EQ (got, was);
    }
}

#include "DrumMachine.h"

TEST ("stage 6 (0199, layer 3): Kalibre Drums is a processor of Kalibre's own, known to the plug-in list as before; a kit changed tells the engine its settings changed")
{
    using namespace kal;
    PluginManager plugins;
    testing::Made p = makeBuiltIn (drumsRef(), plugins);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    auto* drums = kfOf<DrumMachine> (p.get());
    CHECK (drums != nullptr);
    if (drums == nullptr) return;
    juce::PluginDescription d;
    p->fillInPluginDescription (d);
    CHECK_EQ (d.name, juce::String ("Kalibre Drums"));
    CHECK_EQ (d.descriptiveName, juce::String ("Kalibre Drums: a kit of samples and plug-ins, and a step pattern"));
    CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, juce::String ("drums"));
    CHECK (d.isInstrument);
    CHECK_EQ (d.numInputChannels, 0);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    CHECK_EQ (p->getTailLengthSeconds(), 2.0);
    CHECK (testing::hasWindow (*p));

    // A kit changed: told as a device's own settings changing, as the engine listens for.
    struct Hears : juce::AudioProcessorListener
    {
        int settings = 0;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { if (d.nonParameterStateChanged) ++settings; }
    } hears;
    p->addListener (&hears);
    auto k = drums->kit();
    k.pads[0].volumeDb = -3.0;
    drums->setKit (k);
    CHECK (hears.settings > 0);
    p->removeListener (&hears);
}

#include "DrumPadsDevice.h"

TEST ("stage 6 (0199, layer 3): Drum Pads is a processor of Kalibre's own, known to the plug-in list as before; a kit changed tells the engine its settings changed")
{
    using namespace kal;
    PluginManager plugins;
    testing::Made p = makeBuiltIn (drumPadsRef(), plugins);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    auto* pads = kfOf<DrumPadsProcessor> (p.get());
    CHECK (pads != nullptr);
    if (pads == nullptr) return;
    juce::PluginDescription d;
    p->fillInPluginDescription (d);
    CHECK_EQ (d.name, juce::String ("Drum Pads"));
    CHECK_EQ (d.descriptiveName, juce::String ("Drum Pads: 128 pads of samples and plug-ins"));
    CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, juce::String ("drum-pads"));
    CHECK (d.isInstrument);
    CHECK_EQ (d.numInputChannels, 0);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    CHECK_EQ (p->getTailLengthSeconds(), 2.0);
    CHECK (testing::hasWindow (*p));
    struct Hears : juce::AudioProcessorListener
    {
        int settings = 0;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& c) override { if (c.nonParameterStateChanged) ++settings; }
    } hears;
    p->addListener (&hears);
    auto k = pads->kit();
    k.pads[0].volumeDb = -3.0;
    pads->setKit (k);
    CHECK (hears.settings > 0);
    p->removeListener (&hears);
}

#include "ClipLauncherDevice.h"

TEST ("stage 6 (0199, layer 3): the Clip Launcher is a processor of Kalibre's own, known to the plug-in list as before")
{
    using namespace kal;
    PluginManager plugins;
    testing::Made p = makeBuiltIn (clipLauncherRef(), plugins);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    CHECK (kfOf<ClipLauncherProcessor> (p.get()) != nullptr);
    juce::PluginDescription d;
    p->fillInPluginDescription (d);
    CHECK_EQ (d.name, juce::String ("Clip Launcher"));
    CHECK_EQ (d.descriptiveName, juce::String ("Clip Launcher: clips that play in time with the song"));
    CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, juce::String ("clip-launcher"));
    CHECK (d.isInstrument);
    CHECK_EQ (d.numInputChannels, 0);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    CHECK (testing::hasWindow (*p));
}

#include "BuiltinInstruments.h"

namespace
{
// What a host, the automation lanes and a saved song see of an instrument, as one
// number: every parameter's id, name, unit, steps and words at five places, its
// presets, and the settings it saves when new (FNV-1a, the same on every system).
// `ranges`: a ranged parameter's range too (off for a device whose parameters
// weren't JUCE's ranged kind: their stand-ins are, with the same 0 to 1).
juce::String seenFromOutside (juce::AudioPluginInstance& p, bool ranges = true)
{
    juce::String s;
    for (auto* q : p.getParameters())
    {
        auto* r = ranges ? dynamic_cast<juce::RangedAudioParameter*> (q) : nullptr;
        auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (q);
        s << (r ? r->getParameterID() : ranges || hosted == nullptr ? juce::String ("?") : hosted->getParameterID()) << "|" << q->getName (64) << "|" << q->getLabel() << "|" << q->getNumSteps() << "|"
          << (int) q->isDiscrete() << (int) q->isBoolean() << (int) q->isAutomatable() << "|" << q->getDefaultValue() << "|";
        for (float v : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f }) s << q->getText (v, 64) << ";" << q->getValueForText (q->getText (v, 64)) << ";";
        if (r) s << r->convertFrom0to1 (0.3f) << ";" << r->convertTo0to1 (r->convertFrom0to1 (0.6f));
        s << "\n";
    }
    s << p.getNumPrograms() << ":";
    for (int i = 0; i < p.getNumPrograms(); ++i) s << p.getProgramName (i) << ",";
    juce::MemoryBlock state;
    p.getStateInformation (state);
    s << "\n" << state.toBase64Encoding();
    return s;
}

// A zero written with a minus ("-0.00") as a plain one: the same arithmetic lands a hair
// below zero on the Mac and on it elsewhere (CI run 49302022536), which isn't Kalibre's.
juce::String unsignedZeros (const juce::String& s)
{
    const auto t = s.toStdString();
    std::string out;
    for (size_t i = 0; i < t.size(); ++i)
    {
        if (t[i] == '-' && i + 1 < t.size() && t[i + 1] == '0')
        {
            size_t j = i + 1;
            while (j < t.size() && (t[j] == '0' || t[j] == '.')) ++j;
            if (j >= t.size() || ! std::isdigit ((unsigned char) t[j])) continue;   // all zeros: the minus dropped
        }
        out += t[i];
    }
    return juce::String (out);
}

juce::uint64 fnv (const juce::String& s)
{
    juce::uint64 h = 1469598103934665603ull;
    for (auto c : s.toStdString()) { h ^= (unsigned char) c; h *= 1099511628211ull; }
    return h;
}
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre Synth, Kalibre Sampler and Trombolese are processors of Kalibre's own, seen from outside as before: knobs, words, presets, saved settings")
{
    using namespace kal;
    PluginManager plugins;
    struct Want { PluginRef ref; const char* name; const char* id; double tail; juce::uint64 seen; };
    for (const auto& w : { Want { synthRef(), "Kalibre Synth", "synth", 4.0, 11765857356300605185ull },
                           Want { samplerRef(), "Kalibre Sampler", "sampler", 4.0, 15021244687168419863ull },
                           Want { tromboleseRef(), "Trombolese", "trombolese", 1.0, 2106405044829824853ull } })
    {
        testing::Made p = makeBuiltIn (w.ref, plugins);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        CHECK (kfOf<BuiltinInstrument> (p.get()) != nullptr);
        juce::PluginDescription d;
        p->fillInPluginDescription (d);
        CHECK_EQ (d.name, juce::String (w.name));
        CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
        CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
        CHECK_EQ (d.fileOrIdentifier, juce::String (w.id));
        CHECK (d.isInstrument);
        CHECK_EQ (d.numInputChannels, 0);
        CHECK_EQ (d.numOutputChannels, 2);
        CHECK (p->acceptsMidi());
        CHECK (! p->producesMidi());
        CHECK_EQ (p->getTailLengthSeconds(), w.tail);
        CHECK (testing::hasWindow (*p));
        const auto text = unsignedZeros (seenFromOutside (*p));
        const auto seen = fnv (text);
        // Where they differ: KALIBRE_SEEN_TO names a folder for the whole of it.
        if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) juce::File (to).getChildFile (juce::String (w.id) + ".txt").replaceWithText (text);
        // Recorded from JUCE's on the Mac; where it differs, the whole of it in the log, to see why.
        if (seen != w.seen) std::printf ("  %s, as seen here:\n%s\n", w.id, text.toRawUTF8());
        CHECK_EQ (seen, w.seen);
    }
}

#include "MultibandProcessor.h"
#include "StereoSplitProcessor.h"

TEST ("stage 6 (0199, layer 3): the Multiband and Stereo Split are processors of Kalibre's own, seen from outside as before: knobs, words, saved settings")
{
    using namespace kal;
    PluginManager plugins;
    struct Want { PluginRef ref; const char* name; const char* id; juce::uint64 seen; };
    for (const auto& w : { Want { multibandRef(), "Multiband", "multiband", 9857894980051025878ull },
                           Want { stereoSplitRef(), "Stereo Split", "stereo-split", 14992647595046168680ull } })
    {
        testing::Made p = makeBuiltIn (w.ref, plugins);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        CHECK (kfOf<SplitProcessor> (p.get()) != nullptr);
        juce::PluginDescription d;
        p->fillInPluginDescription (d);
        CHECK_EQ (d.name, juce::String (w.name));
        CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
        CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
        CHECK_EQ (d.fileOrIdentifier, juce::String (w.id));
        CHECK_EQ (d.category, juce::String ("Effect"));
        CHECK (! d.isInstrument);
        CHECK_EQ (d.numInputChannels, 2);
        CHECK_EQ (d.numOutputChannels, 2);
        CHECK (! p->acceptsMidi());
        CHECK (! p->producesMidi());
        CHECK (testing::hasWindow (*p));
        const auto text = seenFromOutside (*p);
        if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) juce::File (to).getChildFile (juce::String (w.id) + ".txt").replaceWithText (text);
        CHECK_EQ (fnv (text), w.seen);
    }
}

#include "ContainerProcessor.h"

TEST ("stage 6 (0199, layer 3): the Container is a processor of Kalibre's own, seen from outside as before: knobs, words, saved settings")
{
    using namespace kal;
    PluginManager plugins;
    testing::Made p = makeBuiltIn (containerRef(), plugins);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    CHECK (kfOf<ContainerProcessor> (p.get()) != nullptr);
    juce::PluginDescription d;
    p->fillInPluginDescription (d);
    CHECK_EQ (d.name, juce::String ("Container"));
    CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, juce::String ("container"));
    CHECK_EQ (d.category, juce::String ("Effect"));
    CHECK (! d.isInstrument);
    CHECK_EQ (d.numInputChannels, 2);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (! p->acceptsMidi());
    CHECK (testing::hasWindow (*p));
    const auto text = unsignedZeros (seenFromOutside (*p));
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) juce::File (to).getChildFile ("container.txt").replaceWithText (text);
    if (fnv (text) != 10229945007157401019ull) std::printf ("  the Container, as seen here:\n%s\n", text.toRawUTF8());
    CHECK_EQ (fnv (text), (juce::uint64) 10229945007157401019ull);   // recorded from JUCE's (zeros unsigned)
}

#include "MorphProcessor.h"

TEST ("stage 6 (0199, layer 3): XY Morph is a processor of Kalibre's own, seen from outside as before: X and Y, their words, saved settings")
{
    using namespace kal;
    PluginManager plugins;
    testing::Made p = makeBuiltIn (morphRef(), plugins);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    CHECK (kfOf<MorphProcessor> (p.get()) != nullptr);
    juce::PluginDescription d;
    p->fillInPluginDescription (d);
    CHECK_EQ (d.name, juce::String ("X/Y Morph"));
    CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, juce::String ("xy-morph"));
    CHECK_EQ (d.category, juce::String ("Effect"));
    CHECK_EQ (d.numInputChannels, 2);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    CHECK_EQ (p->getTailLengthSeconds(), 2.0);
    CHECK (testing::hasWindow (*p));
    const auto text = seenFromOutside (*p, false);
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) juce::File (to).getChildFile ("xy-morph.txt").replaceWithText (text);
    CHECK_EQ (fnv (text), (juce::uint64) 16833319288560209009ull);   // recorded from JUCE's
}

TEST ("stage 6 (0199, layer 3): the tests' arpeggiator and sloppy library are processors of Kalibre's own, as they were: a MIDI effect, and an instrument")
{
    using namespace kal;
    PluginManager pm;
    auto make = [&] (const char* id) { PluginRef r; r.format = "Kalibre"; r.identifier = id; return testing::Made (makeBuiltIn (r, pm)); };
    auto arp = make ("test-arp"), sloppy = make ("test-sloppy");
    CHECK (arp != nullptr && sloppy != nullptr);
    if (arp == nullptr || sloppy == nullptr) return;
    CHECK (dynamic_cast<OwnProcessor*> (arp.get()) != nullptr);
    CHECK (dynamic_cast<OwnProcessor*> (sloppy.get()) != nullptr);
    CHECK_EQ (arp->getName(), juce::String ("Arp Test"));
    CHECK (arp->isMidiEffect() && arp->acceptsMidi() && arp->producesMidi());
    CHECK_EQ (sloppy->getName(), juce::String ("Sloppy Library Test"));
    juce::PluginDescription d;
    sloppy->fillInPluginDescription (d);
    CHECK (d.isInstrument);
    CHECK_EQ (sloppy->getTailLengthSeconds(), 1.0);
    // The arpeggiator: a C5 every quarter second, a tenth long, whatever comes in.
    arp->setPlayConfigDetails (0, 0, 48000, 12000);
    arp->prepareToPlay (48000, 12000);
    juce::AudioBuffer<float> none (0, 12000);
    juce::MidiBuffer m;
    m.addEvent (juce::MidiMessage::noteOn (1, 40, (juce::uint8) 90), 5);
    arp->processBlock (none, m);
    std::vector<std::pair<int, bool>> got;
    for (const auto e : m) got.push_back ({ e.samplePosition, e.getMessage().isNoteOn() && e.getMessage().getNoteNumber() == 72 });
    CHECK ((got == std::vector<std::pair<int, bool>> { { 0, true }, { 4800, false } }));
}

#include "HardwareInsert.h"
#include "Engine.h"
#include "Editors.h"

TEST ("stage 6 (0199, layer 3): the Hardware Insert is a processor of Kalibre's own, seen from outside as before, and still played on its own")
{
    using namespace kal;
    PluginManager plugins;
    testing::Made p = makeBuiltIn (hardwareInsertRef(), plugins);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    CHECK (kfOf<HardwareInsert> (p.get()) != nullptr);
    CHECK (mustRunAlone (*p.device));   // it shares the interface's channels: one at a time (0078)
    PluginRef gain;
    gain.format = "Kalibre";
    gain.identifier = "test-gain:-6";
    testing::Made other = makeBuiltIn (gain, plugins);
    CHECK (other != nullptr && ! mustRunAlone (*other.device));
    juce::PluginDescription d;
    p->fillInPluginDescription (d);
    CHECK_EQ (d.name, juce::String ("Hardware Insert"));
    CHECK_EQ (d.pluginFormatName, juce::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, juce::String ("hardware-insert"));
    CHECK (! d.isInstrument);
    CHECK_EQ (d.numInputChannels, 2);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (! p->acceptsMidi());
    CHECK (testing::hasWindow (*p));
    {
        testing::Shown panel (testing::openWindow (*p));   // its panel: the channels, Ping, the gain
        CHECK (panel != nullptr);
    }
    const auto text = seenFromOutside (*p);
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) juce::File (to).getChildFile ("hardware-insert.txt").replaceWithText (text);
    CHECK_EQ (fnv (text), (juce::uint64) 7350787396192633856ull);   // recorded from JUCE's
}

#include "LuaTool/LuaTool.h"

TEST ("stage 6 (0199, layer 3): the family's ReaImGui and gfx tools are processors of Kalibre's own, seen from outside as before: description, MIDI, settings saved")
{
    using namespace kal;
    juce::String text;
    int made = 0;
    for (const auto& spec : luaTools())
    {
        testing::Made p = makeLuaTool (luaToolRef (spec));
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        ++made;
        CHECK (dynamic_cast<OwnProcessor*> (p.get()) != nullptr);
        CHECK_EQ (luaToolError (*p), juce::String());
        juce::PluginDescription d;
        p->fillInPluginDescription (d);
        text << d.name << "|" << d.descriptiveName << "|" << d.pluginFormatName << "|" << d.manufacturerName << "|" << d.fileOrIdentifier << "|"
             << d.category << "|" << (int) d.isInstrument << "|" << d.numInputChannels << d.numOutputChannels << "|"
             << (int) p->acceptsMidi() << (int) p->producesMidi() << (int) p->isMidiEffect() << (int) testing::hasWindow (*p) << "|"
             << p->getTotalNumInputChannels() << p->getTotalNumOutputChannels() << "|" << p->getTailLengthSeconds() << "\n"
             << seenFromOutside (*p);
    }
    CHECK_EQ (made, (int) luaTools().size());
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) juce::File (to).getChildFile ("lua-tools.txt").replaceWithText (text);
    CHECK_EQ (fnv (text), (juce::uint64) 11100990506717367936ull);   // recorded from JUCE's
}

#include "Dsp.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>

TEST ("stage 6 (0199 layer 7, piece 6, step 11): Kalibre's own Lagrange resampler gives JUCE's samples to the last bit: every speed, the end wrapped or read as silence, added with a gain, call after call")
{
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> sample (-1.0f, 1.0f);
    std::vector<float> in (6000);
    for (auto& v : in) v = sample (rng);
    long compared = 0, apart = 0, usedApart = 0;
    auto same = [&] (const std::vector<float>& a, const std::vector<float>& b)
    {
        for (size_t i = 0; i < a.size(); ++i, ++compared)
            if (std::memcmp (&a[i], &b[i], sizeof (float)) != 0) ++apart;
    };
    for (double ratio : { 0.25, 0.5, 0.731, 1.0, 1.0001, 1.25, 44100.0 / 48000.0, 48000.0 / 44100.0, 2.0, 3.7 })
        for (int kind = 0; kind < 4; ++kind)
        {
            juce::LagrangeInterpolator theirs;
            kf::dsp::LagrangeInterpolator ours;
            const float* at = in.data();
            for (int call = 0; call < 5; ++call)
            {
                // Never read past the input (Build 906's Windows crash: at 44.1 kHz to 1 Hz, the
                // call with no count read 1.6 million samples of a 6000): the calls with a count
                // are given what's left, the one without asks only for what that holds.
                const int left = (int) in.size() - (int) (at - in.data());
                const bool uncounted = kind == 0 && call % 2 == 1 && (int) ((left - 8) / ratio) >= 1;
                const int numOut = uncounted ? std::min (37 + call * 211, (int) ((left - 8) / ratio)) : 37 + call * 211;
                const int available = kind == 0 ? left : 50 + call * 97;   // past the end in most
                const int wrap = kind == 2 ? 17 : 0;
                std::vector<float> a ((size_t) numOut, 0.25f), b ((size_t) numOut, 0.25f);
                int ua = 0, ub = 0;
                if (kind == 3) { ua = theirs.processAdding (ratio, at, a.data(), numOut, available, wrap, 0.7f); ub = ours.processAdding (ratio, at, b.data(), numOut, available, wrap, 0.7f); }
                else if (uncounted) { ua = theirs.process (ratio, at, a.data(), numOut); ub = ours.process (ratio, at, b.data(), numOut); }
                else { ua = theirs.process (ratio, at, a.data(), numOut, available, wrap); ub = ours.process (ratio, at, b.data(), numOut, available, wrap); }
                same (a, b);
                if (ua != ub) ++usedApart;
                at += kind == 0 ? std::min (ua, left) : 0;
                if (call == 2) { theirs.reset(); ours.reset(); }
            }
        }
    std::printf ("    %ld samples compared, %ld apart; %ld counts of input used apart\n", compared, apart, usedApart);
    CHECK (compared > 50000);
    CHECK_EQ (apart, 0L);
    CHECK_EQ (usedApart, 0L);
}

TEST ("stage 6 (0199, layer 3): Kalibre's own crossover filter gives JUCE's Linkwitz-Riley samples to the last bit: low, high, all-pass and both at once, cutoffs moving, in float and double")
{
    auto differ = [] (auto zero, unsigned seed)
    {
        using T = decltype (zero);
        std::mt19937 rng (seed);
        int apart = 0;
        for (int round = 0; round < 60; ++round)
        {
            const double rate = 22050.0 * (1 + rng() % 8);
            const int channels = 1 + (int) (rng() % 3);
            juce::dsp::LinkwitzRileyFilter<T> theirs;
            kf::dsp::LinkwitzRiley<T> mine;
            const int type = (int) (rng() % 3);
            theirs.setType ((juce::dsp::LinkwitzRileyFilterType) type);
            mine.setType ((typename kf::dsp::LinkwitzRiley<T>::Type) type);
            if (theirs.getCutoffFrequency() != mine.getCutoffFrequency()) ++apart;
            theirs.prepare ({ rate, 512, (juce::uint32) channels });
            mine.prepare (rate, channels);
            for (int block = 0; block < 20; ++block)
            {
                if (rng() % 3 == 0)
                {
                    const T hz = (T) (20.0 + (double) (rng() % 100000) / 100000.0 * (rate * 0.45 - 20.0));
                    theirs.setCutoffFrequency (hz);
                    mine.setCutoffFrequency (hz);
                }
                if (rng() % 17 == 0) { theirs.reset(); mine.reset(); }
                const bool both = rng() % 2 == 0;
                for (int i = 0; i < 256; ++i)
                    for (int ch = 0; ch < channels; ++ch)
                    {
                        const T x = (T) ((int) (rng() % 20001) - 10000) / (T) 9973;
                        if (both)
                        {
                            T l1, h1, l2, h2;
                            theirs.processSample (ch, x, l1, h1);
                            mine.processSample (ch, x, l2, h2);
                            if (l1 != l2 || h1 != h2) ++apart;
                        }
                        else if (theirs.processSample (ch, x) != mine.processSample (ch, x)) ++apart;
                    }
            }
        }
        return apart;
    };
    CHECK_EQ (differ (0.0f, 3), 0);
    CHECK_EQ (differ (0.0, 4), 0);
}

TEST ("stage 6 (0199, layer 3): Kalibre's own FFT gives JUCE's results to the last bit: complex both ways, real forward and back, magnitudes, every size from 1 to 8192")
{
    std::mt19937 rng (5);
    int apart = 0;
    const char* what = "";
    int now = 0;
    auto same = [&] (const float* a, const float* b, int n)
    {
        for (int i = 0; i < n; ++i)
            if (std::memcmp (&a[i], &b[i], sizeof (float)) != 0)
            {
                // Where, to see why: the size, the transform, the place, both values.
                std::printf ("  size %d, %s, at %d: JUCE's %.9g, Kalibre's %.9g\n", now, what, i, (double) a[i], (double) b[i]);
                ++apart;
                return;
            }
    };
    for (int order = 0; order <= 13; ++order)
    {
        const int n = 1 << order;
        now = n;
        juce::dsp::FFT theirs (order);
        kf::dsp::FFT mine (order);
        if (mine.getSize() != n) ++apart;
        for (int round = 0; round < 4; ++round)
        {
            std::vector<float> in ((size_t) n * 2);
            for (auto& v : in) v = (float) ((int) (rng() % 20001) - 10000) / 7919.0f;
            for (bool inverse : { false, true })
            {
                std::vector<std::complex<float>> a ((size_t) n), b ((size_t) n);
                theirs.perform (reinterpret_cast<const juce::dsp::Complex<float>*> (in.data()), a.data(), inverse);
                mine.perform (reinterpret_cast<const std::complex<float>*> (in.data()), b.data(), inverse);
                what = inverse ? "complex back" : "complex forward";
                same ((const float*) a.data(), (const float*) b.data(), n * 2);
            }
            for (bool ignore : { false, true })
            {
                auto a = in, b = in;
                std::fill (a.begin() + n, a.end(), 0.0f);
                std::fill (b.begin() + n, b.end(), 0.0f);
                theirs.performRealOnlyForwardTransform (a.data(), ignore);
                mine.performRealOnlyForwardTransform (b.data(), ignore);
                what = ignore ? "real forward, half" : "real forward";
                // (The half is n + 2 numbers, but no more than the buffer holds: size 1's is 2.)
                same (a.data(), b.data(), ignore ? std::min (n + 2, n * 2) : n * 2);
                // and back
                theirs.performRealOnlyInverseTransform (a.data());
                mine.performRealOnlyInverseTransform (b.data());
                what = "real back";
                same (a.data(), b.data(), n);
                auto c = in, d = in;
                std::fill (c.begin() + n, c.end(), 0.0f);
                std::fill (d.begin() + n, d.end(), 0.0f);
                theirs.performFrequencyOnlyForwardTransform (c.data(), ignore);
                mine.performFrequencyOnlyForwardTransform (d.data(), ignore);
                what = ignore ? "magnitudes, half" : "magnitudes";
                same (c.data(), d.data(), n * 2);
            }
        }
    }
    CHECK_EQ (apart, 0);
}

TEST ("stage 6 (0199, layer 3): Kalibre's own mixed-radix FFT, used on Windows and Linux, agrees with JUCE's FFT here too, to a ten-thousandth of the loudest bin")
{
    std::mt19937 rng (6);
    double worst = 0;
    for (int order = 1; order <= 13; ++order)
    {
        const int n = 1 << order;
        juce::dsp::FFT theirs (order);
        kf::dsp::FFT mine (order, true);
        std::vector<float> a ((size_t) n * 2), b;
        for (int i = 0; i < n; ++i) a[(size_t) i] = (float) ((int) (rng() % 20001) - 10000) / 7919.0f;
        b = a;
        theirs.performRealOnlyForwardTransform (a.data());
        mine.performRealOnlyForwardTransform (b.data());
        float loudest = 1.0e-9f;
        for (auto v : a) loudest = std::max (loudest, std::abs (v));
        for (size_t i = 0; i < a.size(); ++i) worst = std::max (worst, (double) std::abs (a[i] - b[i]) / loudest);
        theirs.performRealOnlyInverseTransform (a.data());
        mine.performRealOnlyInverseTransform (b.data());
        for (int i = 0; i < n; ++i) worst = std::max (worst, (double) std::abs (a[(size_t) i] - b[(size_t) i]));
    }
    std::printf ("    furthest apart: %g\n", worst);
    CHECK (worst < 1.0e-4);
}

#include "MultibandProcessor.h"
#include "StereoSplitProcessor.h"
#include "ContainerProcessor.h"

TEST ("stage 6 (0199, layer 3): the Multiband, Stereo Split and Container sound as they did with JUCE's crossover and FFT, to the last bit, every knob set by chance")
{
    using namespace kal;
    PluginManager plugins;
    juce::String text;
    for (const auto& ref : { multibandRef(), stereoSplitRef(), containerRef() })
    {
        testing::Made p = makeBuiltIn (ref, plugins);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        std::mt19937 rng (7);
        for (auto* q : p->getParameters()) q->setValue ((float) (rng() % 1001) / 1000.0f);
        p->setPlayConfigDetails (2, 2, 48000, 512);
        p->prepareToPlay (48000, 512);
        juce::uint64 h = 1469598103934665603ull;
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        for (int block = 0; block < 200; ++block)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i) b.setSample (ch, i, (float) ((int) (rng() % 20001) - 10000) / 20000.0f);
            m.clear();
            p->processBlock (b, m);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                {
                    std::uint32_t bits;
                    const float v = b.getSample (ch, i);
                    std::memcpy (&bits, &v, 4);
                    h = (h ^ bits) * 1099511628211ull;
                }
        }
        p->releaseResources();
        text << ref.identifier << " " << juce::String (h) << "\n";
    }
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) juce::File (to).getChildFile ("dsp-sound.txt").replaceWithText (text);
    // Recorded with JUCE's crossover and FFT in the Mac's debug build, and only that build's
    // to hold it to: an optimised build, or another system's compiler, rounds the same sums
    // a little differently (CI's Mac, Windows and Linux, layer 3's run), with JUCE's as with
    // Kalibre's. There, the two tests above compare Kalibre's crossover and FFT with JUCE's
    // in the same program, which is what this one rests on.
   #if KF_MAC && KF_DEBUG
    CHECK_EQ (fnv (text), (juce::uint64) 4395420263040138270ull);   // recorded with JUCE's
   #else
    std::printf ("  not this build's to check (recorded in the Mac's debug build): %s", text.toRawUTF8());
   #endif
}

TEST ("stage 6 (0199, layer 3): the tests' multi-output, sidechain and arpeggiator devices are Kalibre's own, their sets of channels as before: names, on or off, the layouts they take, what they play")
{
    using namespace kal;
    PluginManager pm;
    auto make = [&] (const char* id) { PluginRef r; r.format = "Kalibre"; r.identifier = id; return testing::Made (makeBuiltIn (r, pm)); };
    auto multi = make ("test-multiout"), side = make ("test-sidechain"), arp = make ("test-arp");
    CHECK (multi != nullptr && side != nullptr && arp != nullptr);
    if (multi == nullptr || side == nullptr || arp == nullptr) return;
    for (auto* p : { multi.get(), side.get(), arp.get() }) CHECK (dynamic_cast<OwnProcessor*> (p) != nullptr);
    using juce::AudioChannelSet;
    auto seen = [] (juce::AudioProcessor& p)
    {
        juce::String s;
        for (bool in : { true, false })
        {
            s << (in ? "in:" : " out:");
            for (int i = 0; i < p.getBusCount (in); ++i)
                s << " " << p.getBus (in, i)->getName() << "=" << p.getBus (in, i)->getNumberOfChannels()
                  << (p.getBus (in, i)->isEnabledByDefault() ? "" : "(off at first)");
        }
        return s;
    };
    CHECK_EQ (seen (*multi), juce::String ("in: out: Main=2 Aux=0(off at first)"));
    CHECK_EQ (seen (*side), juce::String ("in: In=2 Sidechain=0(off at first) out: Out=2"));
    CHECK_EQ (seen (*arp), juce::String ("in: out:"));

    // The layouts they take.
    auto l = multi->getBusesLayout();
    l.outputBuses.getReference (1) = AudioChannelSet::stereo();
    CHECK (multi->checkBusesLayoutSupported (l));
    l.outputBuses.getReference (1) = AudioChannelSet::mono();
    CHECK (! multi->checkBusesLayoutSupported (l));
    l.outputBuses.getReference (1) = AudioChannelSet::stereo();
    CHECK (multi->setBusesLayout (l));
    auto s = side->getBusesLayout();
    s.inputBuses.getReference (1) = AudioChannelSet::stereo();
    CHECK (side->setBusesLayout (s));

    // What they play: the multi-output silence on its first pair, 0.25 on its second;
    // the sidechain its sidechain.
    multi->prepareToPlay (48000, 64);
    juce::AudioBuffer<float> b (4, 64);
    juce::MidiBuffer m;
    for (int ch = 0; ch < 4; ++ch) for (int i = 0; i < 64; ++i) b.setSample (ch, i, 0.9f);
    multi->processBlock (b, m);
    CHECK (b.getSample (0, 10) == 0.0f && b.getSample (1, 63) == 0.0f && b.getSample (2, 0) == 0.25f && b.getSample (3, 63) == 0.25f);
    side->prepareToPlay (48000, 64);
    for (int ch = 0; ch < 4; ++ch) for (int i = 0; i < 64; ++i) b.setSample (ch, i, (float) (ch + 1) / 10.0f + (float) i / 1000.0f);
    side->processBlock (b, m);
    CHECK (b.getSample (0, 5) == 0.3f + 0.005f && b.getSample (1, 7) == 0.4f + 0.007f);
}

#include "PluginDescription.h"
#include "OwnPlugins.h"

TEST ("stage 6 (0199, layer 4): Kalibre's own plug-in description gives JUCE's identifier, duplicates, matches and saved XML, and reads JUCE's back, on descriptions made by chance")
{
    using kal::own;
    using kal::toJuce;
    std::mt19937 rng (8);
    auto word = [&]
    {
        static const char* parts[] { "Serum", "Kontakt 8", "Pro-Q 4", "ValhallaRoom", "Ünïcödé Ⓡ", "SINE Player", "a&b<c>\"d'", "", " spaced ", "Été", "日本語" };
        juce::String s = juce::String::fromUTF8 (parts[rng() % std::size (parts)]);
        if (rng() % 3 == 0) s << juce::String ((int) (rng() % 1000));
        return s;
    };
    int apart = 0;
    for (int i = 0; i < 2000; ++i)
    {
        juce::PluginDescription j;
        j.name = word();
        j.descriptiveName = rng() % 2 ? j.name : word();
        static const char* formats[] { "VST3", "AudioUnit", "CLAP", "LV2", "LADSPA", "Kalibre" };
        j.pluginFormatName = formats[rng() % std::size (formats)];
        j.category = word();
        j.manufacturerName = word();
        j.version = juce::String ((int) (rng() % 10)) + "." + juce::String ((int) (rng() % 20));
        j.fileOrIdentifier = "/Library/Audio/Plug-Ins/" + word() + ".vst3";
        j.lastFileModTime = juce::Time ((juce::int64) rng() * 1000 + (juce::int64) (rng() % 1000));
        j.lastInfoUpdateTime = juce::Time ((juce::int64) rng() * 997);
        j.deprecatedUid = (int) rng();
        j.uniqueId = rng() % 4 == 0 ? 0 : (int) rng();
        j.isInstrument = rng() % 2;
        j.numInputChannels = (int) (rng() % 9);
        j.numOutputChannels = (int) (rng() % 9);
        j.hasSharedContainer = rng() % 5 == 0;
        j.hasARAExtension = rng() % 7 == 0;

        const auto k = kal::own (j);
        if (toJuce (k.createIdentifierString()) != j.createIdentifierString()) ++apart;
        if (! k.matchesIdentifierString (own (j.createIdentifierString()))) ++apart;
        if (toJuce (k.createXml()->toString()) != j.createXml()->toString()) ++apart;
        // As songs keep it: on one line, without a header.
        if (toJuce (k.createXml()->toString (kf::XmlElement::TextFormat().singleLine().withoutHeader()))
              != j.createXml()->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader())) ++apart;
        // JUCE's XML read by Kalibre's, and Kalibre's by JUCE's.
        kf::plugins::Description back;
        auto jx = kf::parseXML (own (j.createXml()->toString()));
        if (jx == nullptr || ! back.loadFromXml (*jx) || ! (back == k)) ++apart;
        juce::PluginDescription forth;
        auto kx = juce::parseXML (toJuce (k.createXml()->toString()));
        if (kx == nullptr || ! forth.loadFromXml (*kx) || ! (kal::own (forth) == k)) ++apart;
        if (toJuce (k).createIdentifierString() != j.createIdentifierString()) ++apart;
        // Duplicates, as JUCE's says.
        auto j2 = j;
        if (rng() % 2) j2.uniqueId ^= 1;
        if (kal::own (j2).isDuplicateOf (k) != j2.isDuplicateOf (j)) ++apart;
    }
    CHECK_EQ (apart, 0);
}

#include "PluginList.h"

TEST ("stage 6 (0199, layer 4): Kalibre's own plug-in list keeps JUCE's order, finds, blocks, saves and reads as JUCE's, after adding, replacing and removing by chance; its watchers told once, later")
{
    using kal::own;
    using kal::toJuce;
    std::mt19937 rng (9);
    auto make = [&]
    {
        juce::PluginDescription d;
        const int file = (int) (rng() % 30);
        d.fileOrIdentifier = "/P/" + juce::String (file) + ".vst3";
        d.uniqueId = (int) (rng() % 3);
        d.deprecatedUid = (int) (rng() % 2);
        d.name = "Plug " + juce::String (file) + "." + juce::String (d.uniqueId) + juce::String (d.deprecatedUid);   // the same plug-in, the same name
        d.pluginFormatName = rng() % 2 ? "VST3" : "AudioUnit";
        d.manufacturerName = "M" + juce::String ((int) (rng() % 5));
        d.isInstrument = false;
        return d;
    };
    juce::KnownPluginList theirs;
    kf::plugins::List mine;
    struct Watcher : kf::ChangeListener { int told = 0; void changeListenerCallback (kf::ChangeBroadcaster*) override { ++told; } } watcher;
    mine.addChangeListener (&watcher);
    int apart = 0;
    auto same = [&]
    {
        const auto a = theirs.getTypes();
        const auto b = mine.getTypes();
        if ((size_t) a.size() != b.size()) { ++apart; return; }
        for (int i = 0; i < a.size(); ++i) if (! (own (a[i]) == b[(size_t) i])) { ++apart; return; }
        if (theirs.getBlacklistedFiles().size() != (int) mine.getBlacklistedFiles().size()) ++apart;
        for (int i = 0; i < theirs.getBlacklistedFiles().size(); ++i)
            if (own (theirs.getBlacklistedFiles()[i]) != mine.getBlacklistedFiles()[(size_t) i]) ++apart;
        if (toJuce (mine.createXml()->toString()) != theirs.createXml()->toString()) ++apart;
    };
    for (int i = 0; i < 3000; ++i)
    {
        const auto d = make();
        switch (rng() % 8)
        {
            case 0: case 1: case 2:
                if (theirs.addType (d) != mine.addType (own (d))) ++apart;
                break;
            case 3: theirs.removeType (d); mine.removeType (own (d)); break;
            case 4: theirs.addToBlacklist (d.fileOrIdentifier); mine.addToBlacklist (own (d.fileOrIdentifier)); break;
            case 5: theirs.removeFromBlacklist (d.fileOrIdentifier); mine.removeFromBlacklist (own (d.fileOrIdentifier)); break;
            case 6:
            {
                auto a = theirs.getTypeForFile (d.fileOrIdentifier);
                auto b = mine.getTypeForFile (own (d.fileOrIdentifier));
                if ((a == nullptr) != (b == nullptr) || (a != nullptr && ! (own (*a) == *b))) ++apart;
                auto c = theirs.getTypeForIdentifierString (d.createIdentifierString());
                auto e = mine.getTypeForIdentifierString (own (d.createIdentifierString()));
                if ((c == nullptr) != (e == nullptr) || (c != nullptr && ! (own (*c) == *e))) ++apart;
                break;
            }
            default:
            {
                // Saved and read back, each by the other's XML.
                const auto x = theirs.createXml()->toString();
                theirs.recreateFromXml (*juce::parseXML (x));
                mine.recreateFromXml (*kf::parseXML (own (x)));
                break;
            }
        }
        same();
        if (theirs.getNumTypes() != mine.getNumTypes()) ++apart;
    }
    CHECK_EQ (apart, 0);
    // Told later, on the message thread, once for many changes.
    watcher.told = 0;
    mine.addType (own (make()));
    mine.addToBlacklist ("/somewhere/else.vst3");
    CHECK_EQ (watcher.told, 0);
    kf::messages::runDispatchLoopUntil (50);
    CHECK_EQ (watcher.told, 1);
    mine.removeChangeListener (&watcher);
}

#include "PluginManager.h"

TEST ("stage 6 (0199, layer 4): the plug-in manager keeps its list in Kalibre's own; a list file JUCE's wrote is read and saved as JUCE's would have")
{
    CHECK ((std::is_same_v<std::decay_t<decltype (std::declval<kal::PluginManager&>().known())>, kf::plugins::List>));
    std::mt19937 rng (10);
    juce::KnownPluginList theirs;
    for (int i = 0; i < 60; ++i)
    {
        juce::PluginDescription d;
        d.fileOrIdentifier = "/Library/Audio/Plug-Ins/VST3/P" + juce::String (i) + ".vst3";
        d.name = juce::String::fromUTF8 ("Plüg ") + juce::String (i);
        d.pluginFormatName = "VST3";
        d.manufacturerName = "M" + juce::String ((int) (rng() % 5));
        d.uniqueId = (int) rng();
        d.lastFileModTime = juce::Time ((juce::int64) rng() * 1000);
        theirs.addType (d);
        if (i % 7 == 0) theirs.addToBlacklist ("/Library/Audio/Plug-Ins/VST3/Off" + juce::String (i) + ".vst3");
    }
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Kalibre list " + juce::String ((int) rng()));
    folder.createDirectory();
    CHECK (theirs.createXml()->writeTo (folder.getChildFile ("Plug-ins.xml")));
    const auto written = folder.getChildFile ("Plug-ins.xml").loadFileAsString();
    {
        kal::PluginManager pm (folder);
        CHECK_EQ (pm.known().getNumTypes(), 60);
        pm.save();
    }
    auto back = juce::parseXML (folder.getChildFile ("Plug-ins.xml"));
    CHECK (back != nullptr);
    for (auto* k : { "KALIBRE_BLOCKED", "KALIBRE_TRAITS", "KALIBRE_FILED" })
        if (auto* e = back->getChildByName (k)) back->removeChildElement (e, true);
    // What JUCE's list would have saved, having read that file.
    juce::KnownPluginList expected;
    expected.recreateFromXml (*juce::parseXML (written));
    CHECK (back->toString() == expected.createXml()->toString());
    folder.deleteRecursively();
}

#include "Vst3Host.h"

namespace
{
// Two descriptions the same but for when they were made.
juce::String whereApart (kf::plugins::Description mine, kf::plugins::Description theirs)
{
    mine.lastInfoUpdateTime = theirs.lastInfoUpdateTime = 0;
    if (mine == theirs) return {};
    return "Kalibre's: " + kal::toJuce (mine.createXml()->toString (kf::XmlElement::TextFormat().singleLine()))
         + "\n    JUCE's:    " + kal::toJuce (theirs.createXml()->toString (kf::XmlElement::TextFormat().singleLine()));
}

// What JUCE's VST3 scan says a file holds, and Kalibre's, the same in every part.
int vst3Apart (const juce::String& file, bool readInfoFile)
{
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> theirs;
    format.findAllTypesForFile (theirs, file);
    const auto mine = kal::vst3::describe (kal::own (file), readInfoFile);
    int apart = 0;
    if ((int) mine.size() != theirs.size() || theirs.isEmpty())
    {
        std::printf ("  %s: %d found by Kalibre's, %d by JUCE's\n", file.toRawUTF8(), (int) mine.size(), theirs.size());
        return 1;
    }
    for (size_t i = 0; i < mine.size(); ++i)
        if (const auto why = whereApart (mine[i], kal::own (*theirs[(int) i])); why.isNotEmpty())
        {
            std::printf ("  %s\n    %s\n", file.toRawUTF8(), why.toRawUTF8());
            ++apart;
        }
    return apart;
}
} // namespace

TEST ("stage 6 (0199, layer 4): Kalibre's own VST3 scan finds and describes plug-ins as JUCE's: the test plug-ins from their moduleinfo.json and by loading them, ARA's too, and the .vst3 files in the usual folders")
{
    int apart = 0, looked = 0;
    std::vector<juce::String> files;
   #ifdef KALIBRE_TEST_VST3
    files.push_back (KALIBRE_TEST_VST3);
   #endif
   #ifdef KALIBRE_ARA_TEST_VST3
    files.push_back (KALIBRE_ARA_TEST_VST3);
   #endif
    for (auto& file : files)
    {
        // As it is, from its moduleinfo.json.
        apart += vst3Apart (file, true);
        // Without one: both load it and ask. A copy, so the built one keeps its own.
        const auto copy = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("Kalibre VST3 scan " + juce::String (looked++)).getChildFile (juce::File (file).getFileName());
        copy.getParentDirectory().deleteRecursively();
        copy.getParentDirectory().createDirectory();
        CHECK (juce::File (file).copyDirectoryTo (copy));
        copy.getChildFile ("Contents/Resources/moduleinfo.json").deleteFile();
        copy.getChildFile ("Contents/moduleinfo.json").deleteFile();
        apart += vst3Apart (copy.getFullPathName(), true);
    }
    CHECK (looked > 0);
    CHECK_EQ (apart, 0);

    // The .vst3 files in VST3_PATH and the usual folders (only listed: none is opened).
    juce::VST3PluginFormat format;
    auto theirs = format.searchPathsForPlugins (format.getDefaultLocationsToSearch(), true, false);
    auto mine = kal::vst3::findFiles();
    std::vector<juce::String> a, b;
    for (auto& f : theirs) a.push_back (f);
    for (auto& f : mine) b.push_back (kal::toJuce (f));
    std::sort (a.begin(), a.end());
    std::sort (b.begin(), b.end());
    if (a != b)
        for (auto& f : a) if (std::find (b.begin(), b.end(), f) == b.end()) std::printf ("  only JUCE's found %s\n", f.toRawUTF8());
    CHECK ((a == b));
    std::printf ("  %d .vst3 files found here, the same both ways\n", (int) b.size());

    // Those that come with a moduleinfo.json, described from it alone both ways: none is opened
    // (JUCE's reads that file first too, and opens a plug-in only when it has none or it's empty).
    int read = 0, readApart = 0;
    for (auto& f : b)
    {
        // None, empty or unreadable: JUCE's would open it, so it's left out here.
        if (kal::vst3::describeFromInfoFile (kal::own (f)).empty()) continue;
        ++read;
        readApart += vst3Apart (f, true);
    }
    std::printf ("  %d of them described from their moduleinfo.json, %d apart\n", read, readApart);
    CHECK_EQ (readApart, 0);
}

#include "AuHost.h"

TEST ("stage 6 (0199, layer 4): Kalibre's own Audio Unit scan finds and describes them as JUCE's: every one the Mac knows listed, and the test plug-in's and the Mac's own described, the same")
{
   #if KF_MAC
    juce::PluginDescription registered;
    juce::String error;
   #ifdef KALIBRE_TEST_AU
    if (! kal::au::registerFile (juce::File (KALIBRE_TEST_AU), registered, error)) std::printf ("  the test AU: %s\n", error.toRawUTF8());
   #endif
    juce::AudioUnitPluginFormat format;

    // Every one listed, with AUv3s and without (only listed: none is opened).
    for (bool withAUv3 : { true, false })
    {
        std::vector<juce::String> a, b;
        for (auto& id : format.searchPathsForPlugins ({}, true, withAUv3)) a.push_back (id);
        for (auto& id : kal::au::findIdentifiers (withAUv3)) b.push_back (kal::toJuce (id));
        if (a != b)
            for (auto& id : a) if (std::find (b.begin(), b.end(), id) == b.end()) std::printf ("  only JUCE's found %s\n", id.toRawUTF8());
        CHECK ((a == b));
        if (withAUv3) std::printf ("  %d Audio Units found here, the same both ways\n", (int) b.size());
    }

    // Each one's name, whether it's there and whether it needs another look, read without opening it.
    int namesApart = 0;
    for (auto& id : format.searchPathsForPlugins ({}, true, true))
    {
        juce::PluginDescription d;
        d.fileOrIdentifier = id;
        d.version = "0.0.0";
        auto own = kal::own (d);
        if (format.getNameOfPluginFromIdentifier (id) != kal::toJuce (kal::au::nameOf (kal::own (id)))
            || format.fileMightContainThisPluginType (id) != kal::au::mightBe (kal::own (id))
            || format.pluginNeedsRescanning (d) != kal::au::needsRescanning (own)
            || format.doesPluginStillExist (d) != kal::au::stillExists (own))
        {
            std::printf ("  %s: its name, presence or age read differently\n", id.toRawUTF8());
            ++namesApart;
        }
    }
    CHECK_EQ (namesApart, 0);

    // Described by opening them: the test plug-in and the Mac's own (Apple's, part of the system).
    std::vector<juce::String> opened;
    if (registered.fileOrIdentifier.isNotEmpty()) opened.push_back (registered.fileOrIdentifier);
    for (auto& id : format.searchPathsForPlugins ({}, true, false))
        if (id.endsWith (",appl")) opened.push_back (id);
    int apart = 0;
    for (auto& id : opened)
    {
        juce::OwnedArray<juce::PluginDescription> theirs;
        format.findAllTypesForFile (theirs, id);
        const auto mine = kal::au::describe (kal::own (id));
        if ((int) mine.size() != theirs.size())
        {
            std::printf ("  %s: %d found by Kalibre's, %d by JUCE's\n", id.toRawUTF8(), (int) mine.size(), theirs.size());
            ++apart;
            continue;
        }
        for (size_t i = 0; i < mine.size(); ++i)
            if (const auto why = whereApart (mine[i], kal::own (*theirs[(int) i])); why.isNotEmpty())
            {
                std::printf ("  %s\n    %s\n", id.toRawUTF8(), why.toRawUTF8());
                ++apart;
            }
    }
    std::printf ("  %d described by opening them, %d apart\n", (int) opened.size(), apart);
    CHECK (opened.size() > 1);
    CHECK_EQ (apart, 0);
   #endif
}

#include "ClapFormat.h"
#include "PluginManager.h"

TEST ("stage 6 (0199, layer 4): the plug-in manager scans with Kalibre's own VST3 and Audio Unit scans: it looks at what JUCE's would, and the test plug-in and Apple's AUDelay come out of its helper as JUCE's describe them")
{
    struct Seen { std::vector<juce::String> items; std::vector<kf::plugins::Description> types; };
    std::vector<std::pair<kf::String, kf::String>> files;
   #ifdef KALIBRE_TEST_VST3
    files.push_back ({ "VST3", KALIBRE_TEST_VST3 });
   #endif
   #if KF_MAC
    files.push_back ({ "AudioUnit", "AudioUnit:Effects/aufx,dely,appl" });
   #endif
    // Kalibre's: the manager, its scan in its helper.
    auto scanOwn = [&]
    {
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Kalibre own scan");
        folder.deleteRecursively();
        Seen seen;
        {
            kal::PluginManager pm (kal::own (folder));
            for (auto& i : pm.wouldScan()) seen.items.push_back (kal::toJuce (i.format + " " + i.file + " " + i.name));
            bool finished = false;
            pm.rescan (files, [&] (float p, const kf::String&) { if (p >= 1.0f) finished = true; });
            const auto until = juce::Time::getMillisecondCounter() + 60000;
            while (! finished && juce::Time::getMillisecondCounter() < until)
                kf::messages::runDispatchLoopUntil (20);
            CHECK (finished);
            seen.types = pm.known().getTypes();
        }
        folder.deleteRecursively();
        return seen;
    };
    // JUCE's, asked here (its scan, KALIBRE_JUCE_SCAN, is gone from the manager, 0199
    // layer 7, piece 5c): each of its formats in its default order, what it would look
    // at and what it calls each, then what each file holds. CLAP's was Kalibre's own
    // already (its folder walk compared with JUCE's in its own test).
    auto scanJuce = [&]
    {
        Seen seen;
        std::vector<std::unique_ptr<juce::AudioPluginFormat>> formats;
       #if KF_MAC
        formats.push_back (std::make_unique<juce::AudioUnitPluginFormat>());
       #endif
        formats.push_back (std::make_unique<juce::VST3PluginFormat>());
       #if KF_LINUX && JUCE_PLUGINHOST_LADSPA && JUCE_PLUGINHOST_LV2
        // Linux's LADSPA and LV2, after VST3 as JUCE's default formats were in the
        // manager (0199 layer 7: CI's Linux has LADSPA's own examples installed).
        formats.push_back (std::make_unique<juce::LADSPAPluginFormat>());
        formats.push_back (std::make_unique<juce::LV2PluginFormat>());
       #endif
        for (auto& f : formats)
            for (auto& id : f->searchPathsForPlugins (f->getDefaultLocationsToSearch(), true, false))
                seen.items.push_back (f->getName() + " " + id + " "
                                      + (juce::File::isAbsolutePath (id) ? juce::File (id).getFileNameWithoutExtension() : f->getNameOfPluginFromIdentifier (id)));
        for (auto& id : kal::clap::findFiles())
            seen.items.push_back ("CLAP " + kal::toJuce (id) + " " + kal::toJuce (kf::File (id).getFileNameWithoutExtension()));
        for (auto& [format, file] : files)
            for (auto& f : formats)
                if (f->getName() == kal::toJuce (format))
                {
                    juce::OwnedArray<juce::PluginDescription> found;
                    f->findAllTypesForFile (found, kal::toJuce (file));
                    for (auto* d : found) seen.types.push_back (kal::own (*d));
                }
        return seen;
    };
    auto juces = scanJuce();
    auto mine = scanOwn();
    // The manager's list keeps its own order; JUCE's are as each file gave them.
    auto byIdentity = [] (std::vector<kf::plugins::Description>& v)
    {
        std::sort (v.begin(), v.end(), [] (const auto& a, const auto& b) { return a.createIdentifierString() < b.createIdentifierString(); });
    };
    byIdentity (juces.types);
    byIdentity (mine.types);

    CHECK ((mine.items == juces.items));
    if (mine.items != juces.items)
    {
        for (auto& i : juces.items) if (std::find (mine.items.begin(), mine.items.end(), i) == mine.items.end()) std::printf ("  only JUCE's would look at %s\n", i.toRawUTF8());
        for (auto& i : mine.items) if (std::find (juces.items.begin(), juces.items.end(), i) == juces.items.end()) std::printf ("  only Kalibre's would look at %s\n", i.toRawUTF8());
        std::printf ("  Kalibre's %d, JUCE's %d\n", (int) mine.items.size(), (int) juces.items.size());
        for (size_t k = 0; k < std::min (mine.items.size(), juces.items.size()); ++k)
            if (mine.items[k] != juces.items[k])
            {
                std::printf ("  the first in another place, %d: Kalibre's %s, JUCE's %s\n", (int) k, mine.items[k].toRawUTF8(), juces.items[k].toRawUTF8());
                break;
            }
    }
    std::printf ("  %d would be looked at, the same both ways\n", (int) mine.items.size());

    CHECK_EQ (mine.types.size(), juces.types.size());
    CHECK (mine.types.size() >= 1);
    int apart = 0;
    for (size_t i = 0; i < std::min (mine.types.size(), juces.types.size()); ++i)
        if (const auto why = whereApart (mine.types[i], juces.types[i]); why.isNotEmpty())
        {
            std::printf ("  %s\n", why.toRawUTF8());
            ++apart;
        }
    CHECK_EQ (apart, 0);
}

#include "OwnProcessor.h"
#include "Plugin.h"

TEST ("stage 6 (0199, layer 4): Kalibre's own VST3 and AU hosting makes Kalibre's own plug-ins (kf::plugins::Plugin), held for the graph as the built-in devices are")
{
    std::vector<std::pair<juce::PluginDescription, bool>> made;
   #ifdef KALIBRE_TEST_VST3
    {
        juce::VST3PluginFormat format;
        juce::OwnedArray<juce::PluginDescription> found;
        format.findAllTypesForFile (found, KALIBRE_TEST_VST3);
        CHECK (! found.isEmpty());
        if (! found.isEmpty()) made.push_back ({ *found[0], true });
    }
   #endif
   #ifdef KALIBRE_TEST_AU
    {
        juce::PluginDescription d;
        juce::String error;
        if (kal::au::registerFile (juce::File (KALIBRE_TEST_AU), d, error)) made.push_back ({ d, false });
    }
   #endif
    CHECK (! made.empty());
    for (auto& [d, isVst3] : made)
    {
        juce::String error;
        kal::testing::Made p = isVst3 ? kal::vst3::create (d, 48000.0, 256, error) : kal::au::create (d, 48000.0, 256, error);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        auto* own = kal::kfOf<kf::plugins::Plugin> (p.get());
        std::printf ("  %s: %s\n", d.pluginFormatName.toRawUTF8(), own != nullptr ? "Kalibre's own plug-in" : "JUCE's plug-in type");
        CHECK (own != nullptr);
        CHECK ((isVst3 ? kal::vst3::isOwn (*p) : kal::au::isOwn (*p)));
        if (own == nullptr) continue;
        // Described as the plug-in list knows it, and its knobs the same ones JUCE's type shows.
        juce::PluginDescription said;
        p->fillInPluginDescription (said);
        CHECK_EQ (said.createIdentifierString(), d.createIdentifierString());
        CHECK_EQ ((int) own->getParameters().size(), p->getParameters().size());
    }
}

#include "Engine.h"
#include "ParallelGraph.h"
#include "PluginManager.h"

TEST ("stage 6 (0199, layer 7): Kalibre's own graph is the only one, on every system; KALIBRE_JUCE_GRAPH=on and KALIBRE_OWN_GRAPH=off no longer bring JUCE's back")
{
    // JUCE's graph is gone from Kalibre (0199 layer 7, piece 5c, part 4): the switches change nothing.
    Switch own ("KALIBRE_OWN_GRAPH", nullptr), juce ("KALIBRE_JUCE_GRAPH", nullptr);
    auto engineIsOwn = []
    {
        kal::PluginManager plugins;
        kal::Engine engine (plugins);
        return engine.ownPlayer();
    };
    CHECK (engineIsOwn());
    juce.set ("on");
    CHECK (engineIsOwn());
    juce.set (nullptr);
    own.set ("off");
    CHECK (engineIsOwn());
}

#include "MidiCollector.h"
#include "OwnPlayer.h"

#include <random>
#include <thread>

namespace
{
double fakeMs = 0;
double fakeClock() { return fakeMs; }

// JUCE's MidiMessageCollector, line for line from its source, with its clock given
// rather than read: what Kalibre's own collector is held to.
struct JuceCollectorSums
{
    double sampleRate = 0, lastCallbackTime = 0;
    juce::MidiBuffer incomingMessages;
    void reset (double rate, double now) { sampleRate = rate; incomingMessages.clear(); lastCallbackTime = now; }
    void addMessageToQueue (const juce::MidiMessage& message)
    {
        auto sampleNumber = (int) ((message.getTimeStamp() - 0.001 * lastCallbackTime) * sampleRate);
        incomingMessages.addEvent (message, sampleNumber);
        if (sampleNumber > sampleRate) incomingMessages.clear (0, sampleNumber - (int) sampleRate);
    }
    void removeNextBlockOfMessages (juce::MidiBuffer& destBuffer, const int numSamples, double timeNow)
    {
        auto msElapsed = timeNow - lastCallbackTime;
        lastCallbackTime = timeNow;
        if (incomingMessages.isEmpty()) return;
        int numSourceSamples = juce::jmax (1, juce::roundToInt (msElapsed * 0.001 * sampleRate));
        int startSample = 0;
        int scale = 1 << 16;
        if (numSourceSamples > numSamples)
        {
            const int maxBlockLengthToUse = numSamples << 5;
            auto iter = incomingMessages.cbegin();
            if (numSourceSamples > maxBlockLengthToUse)
            {
                startSample = numSourceSamples - maxBlockLengthToUse;
                numSourceSamples = maxBlockLengthToUse;
                iter = incomingMessages.findNextSamplePosition (startSample);
            }
            scale = (numSamples << 10) / numSourceSamples;
            std::for_each (iter, incomingMessages.cend(), [&] (const juce::MidiMessageMetadata& meta)
            {
                const auto pos = ((meta.samplePosition - startSample) * scale) >> 10;
                destBuffer.addEvent (meta.data, meta.numBytes, juce::jlimit (0, numSamples - 1, pos));
            });
        }
        else
        {
            startSample = numSamples - numSourceSamples;
            for (const auto metadata : incomingMessages)
                destBuffer.addEvent (metadata.data, metadata.numBytes, juce::jlimit (0, numSamples - 1, metadata.samplePosition + startSample));
        }
        incomingMessages.clear();
    }
};
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre's own MIDI collector places live MIDI in the next block by JUCE's collector's sums, to the sample and byte; from many threads at once, with no lock, none lost and each thread's in order")
{
    // JUCE's sums: 400 random rounds of messages and blocks, short gaps and long
    // (a block late, many blocks late, seconds with no block at all).
    std::mt19937 random (199);
    int compared = 0, events = 0;
    for (int round = 0; round < 400; ++round)
    {
        const double rate = round % 3 == 0 ? 44100.0 : (round % 3 == 1 ? 48000.0 : 96000.0);
        fakeMs = 10000.0 + round * 3.7;
        kf::midi::Collector own (&fakeClock);
        JuceCollectorSums juce;
        own.reset (rate);
        juce.reset (rate, fakeMs);
        for (int step = 0; step < 12; ++step)
        {
            const int adds = (int) (random() % 5);
            for (int a = 0; a < adds; ++a)
            {
                fakeMs += (double) (random() % 1000) * (random() % 7 == 0 ? 3.0 : 0.013);
                const auto m = juce::MidiMessage::noteOn (1 + (int) (random() % 16), (int) (random() % 128), (juce::uint8) (1 + random() % 127));
                auto stamped = m;
                stamped.setTimeStamp (fakeMs * 0.001);
                juce.addMessageToQueue (stamped);
                own.add (m.getRawData(), m.getRawDataSize());
            }
            fakeMs += (double) (random() % 400) * 0.0731;
            const int n = 32 << (random() % 6);
            juce::MidiBuffer juceBlock;
            kf::midi::Buffer ownBlock;
            juce.removeNextBlockOfMessages (juceBlock, n, fakeMs);
            own.take (ownBlock, n);
            const std::vector<std::uint8_t> juceBytes (juceBlock.data.begin(), juceBlock.data.end());
            if (juceBytes != ownBlock.bytes())
            {
                CHECK (juceBytes == ownBlock.bytes());
                std::printf ("    round %d step %d: JUCE's %d events, Kalibre's %d\n", round, step, juceBlock.getNumEvents(), ownBlock.getNumEvents());
                for (const auto e : juceBlock) std::printf ("      JUCE's: %d %02x %02x %02x\n", e.samplePosition, e.data[0], e.data[1], e.data[2]);
                for (const auto e : ownBlock) std::printf ("      Kalibre's: %d %02x %02x %02x\n", e.samplePosition, e.data[0], e.data[1], e.data[2]);
                std::printf ("      block %d samples at %g Hz\n", n, rate);
                round = 400;
                break;
            }
            ++compared;
            events += juceBlock.getNumEvents();
        }
    }
    std::printf ("    %d blocks the same as JUCE's sums, %d messages placed\n", compared, events);
    CHECK (compared == 400 * 12);
    CHECK (events > 3000);

    // Four threads adding at once while the audio thread takes blocks.
    kf::midi::Collector live;
    live.reset (48000);
    constexpr int perThread = 900;
    std::atomic<bool> go { false };
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
        threads.emplace_back ([&, t]
        {
            while (! go.load()) std::this_thread::yield();
            for (int i = 0; i < perThread; ++i)
            {
                const std::uint8_t note[3] { (std::uint8_t) (0x90 | t), (std::uint8_t) (i % 128), (std::uint8_t) (1 + i / 128) };
                live.add (note, 3);
                if (i % 50 == 0) std::this_thread::yield();
            }
        });
    std::array<std::vector<int>, 4> seen;
    kf::midi::Buffer block;
    block.ensureSize (1 << 16);
    go.store (true);
    auto drain = [&]
    {
        block.clear();
        live.take (block, 256);
        for (const auto e : block) seen[(size_t) (e.data[0] & 0x0f)].push_back ((e.data[2] - 1) * 128 + e.data[1]);
    };
    for (auto& t : threads) { while (t.joinable()) { drain(); t.join(); } }
    drain();
    for (int t = 0; t < 4; ++t)
    {
        CHECK_EQ ((int) seen[(size_t) t].size(), perThread);
        bool inOrder = true;
        for (size_t i = 0; i < seen[(size_t) t].size(); ++i) inOrder = inOrder && seen[(size_t) t][i] == (int) i;
        CHECK (inOrder);
    }
    CHECK_EQ (live.dropped.load(), 0);
}

namespace
{
struct Device final : juce::AudioIODevice
{
    Device (int i, int o) : AudioIODevice ("Pretend", "Pretend"), ins (i), outs (o) {}
    int ins, outs;
    juce::StringArray getOutputChannelNames() override { return { "1", "2", "3", "4" }; }
    juce::StringArray getInputChannelNames() override { return { "1", "2" }; }
    juce::Array<double> getAvailableSampleRates() override { return { 48000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { 256 }; }
    int getDefaultBufferSize() override { return 256; }
    juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (juce::AudioIODeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 256; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return (1 << outs) - 1; }
    juce::BigInteger getActiveInputChannels() const override { return (1 << ins) - 1; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};

// Each channel shaped its own way, a little of the block count added, and the notes it's sent counted.
struct OwnShaper final : kf::audio::Processor
{
    int blocks = 0;
    std::atomic<int> notes { 0 };
    kf::String getName() const override { return "Shaper"; }
    bool acceptsMidi() const override { return true; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        for (const auto e : m) if (e.numBytes == 3 && (e.data[0] & 0xf0) == 0x90 && e.data[2] > 0) notes.fetch_add (1);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (ch, i, b.getSample (ch, i) * (0.5f + 0.25f * (float) ch) + 0.001f * (float) ((blocks * 7 + i) % 13));
        ++blocks;
    }
};

// Kalibre's graph seen as a JUCE processor, as it was one before 0199 layer 7 (piece 5c,
// part 4): JUCE's player plays it as it did, for its blocks to be compared with Kalibre's
// player's. Its sets, a JUCE graph's (JUCE's AudioProcessor()).
struct GraphForJuce final : juce::AudioProcessor
{
    explicit GraphForJuce (kal::ParallelGraph& g)
        : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), false).withOutput ("Output", juce::AudioChannelSet::stereo(), false)), graph (g) {}
    kal::ParallelGraph& graph;
    kf::midi::Buffer midi;
    void prepareToPlay (double r, int b) override
    {
        graph.setPlayConfigDetails (getTotalNumInputChannels(), getTotalNumOutputChannels(), r, b);
        graph.prepareToPlay (r, b);
    }
    void releaseResources() override { graph.releaseResources(); }
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override
    {
        midi.clear();
        for (const auto e : m) midi.addEvent (e.data, e.numBytes, e.samplePosition);
        kf::audio::Buffer<float> view (b.getArrayOfWritePointers(), b.getNumChannels(), b.getNumSamples());
        graph.playOwn (view, midi);
    }
    const juce::String getName() const override { return "Graph"; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre's own player plays the sound card's blocks through Kalibre's graph as JUCE's player does: the same samples out for one channel in, two or none and more out than the graph has, MIDI that came reaching it; the engine uses it with Kalibre's own graph, JUCE's with JUCE's")
{
    // Each player plays a graph of Kalibre's own, holding the same shaper: JUCE's sees it
    // as a JUCE processor, as it was one before 0199 layer 7 (piece 5c, part 4).
    struct Played { kal::ParallelGraph graph; OwnShaper* shaper = nullptr; };
    auto build = [] (Played& p)
    {
        using End = kal::GraphEnd;
        p.graph.setPlayConfigDetails (2, 2, 48000, 256);
        auto in = p.graph.addNode (std::make_unique<End> (End::audioInputNode));
        auto out = p.graph.addNode (std::make_unique<End> (End::audioOutputNode));
        auto midi = p.graph.addNode (std::make_unique<End> (End::midiInputNode));
        auto s = std::make_unique<OwnShaper>();
        p.shaper = s.get();
        auto node = p.graph.addNode (std::move (s));
        for (int ch = 0; ch < 2; ++ch)
        {
            p.graph.addConnection ({ { in->nodeID, ch }, { node->nodeID, ch } });
            p.graph.addConnection ({ { node->nodeID, ch }, { out->nodeID, ch } });
        }
        p.graph.addConnection ({ { midi->nodeID, kal::ParallelGraph::midiChannelIndex }, { node->nodeID, kal::ParallelGraph::midiChannelIndex } });
    };
    const std::pair<int, int> layouts[] { { 2, 2 }, { 1, 2 }, { 0, 2 }, { 2, 4 }, { 1, 3 } };
    for (const auto& [ins, outs] : layouts)
    {
        Played byJuce, byOwn;
        build (byJuce);
        build (byOwn);
        GraphForJuce forJuce (byJuce.graph);
        Device device (ins, outs);
        juce::AudioProcessorPlayer juce;
        kal::OwnPlayer own;
        juce.setProcessor (&forJuce);
        own.setGraph (&byOwn.graph);
        juce.audioDeviceAboutToStart (&device);
        own.aboutToStart (48000, 256, ins, outs);
        kf::messages::runDispatchLoopUntil (50);
        juce::AudioBuffer<float> in (2, 256), outJuce (4, 256), outOwn (4, 256);
        int differ = 0, sounding = 0;
        for (int b = 0; b < 40; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i) in.setSample (ch, i, std::sin (0.01f * (float) (b * 256 + i) * (float) (ch + 1)));
            if (b == 20)
            {
                const auto note = juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100);
                auto stamped = note;
                stamped.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
                juce.getMidiMessageCollector().addMessageToQueue (stamped);
                own.getCollector().add (note.getRawData(), note.getRawDataSize());
            }
            outJuce.clear();
            outOwn.clear();
            for (int ch = 0; ch < 4; ++ch)
                for (int i = 0; i < 256; ++i) { outJuce.setSample (ch, i, 9.0f); outOwn.setSample (ch, i, 9.0f); }   // what was there before: gone either way
            const float* inputs[] { in.getReadPointer (0), in.getReadPointer (1) };
            float* juceOuts[] { outJuce.getWritePointer (0), outJuce.getWritePointer (1), outJuce.getWritePointer (2), outJuce.getWritePointer (3) };
            float* ownOuts[] { outOwn.getWritePointer (0), outOwn.getWritePointer (1), outOwn.getWritePointer (2), outOwn.getWritePointer (3) };
            juce.audioDeviceIOCallbackWithContext (inputs, ins, juceOuts, outs, 256, {});
            own.play (inputs, ins, ownOuts, outs, 256);
            for (int ch = 0; ch < outs; ++ch)
                for (int i = 0; i < 256; ++i)
                {
                    differ += outJuce.getSample (ch, i) != outOwn.getSample (ch, i) ? 1 : 0;
                    sounding += outOwn.getSample (ch, i) != 0.0f ? 1 : 0;
                }
            kf::messages::runDispatchLoopUntil (1);
        }
        std::printf ("    %d in, %d out: %d samples differ, %d sounding; notes heard: JUCE's %d, Kalibre's %d\n",
                     ins, outs, differ, sounding, byJuce.shaper->notes.load(), byOwn.shaper->notes.load());
        CHECK_EQ (differ, 0);
        CHECK (sounding > 1000);
        CHECK_EQ (byJuce.shaper->notes.load(), 1);
        CHECK_EQ (byOwn.shaper->notes.load(), 1);
        juce.audioDeviceStopped();
        own.stopped();
        juce.setProcessor (nullptr);
        own.setGraph (nullptr);
    }

    // The engine: Kalibre's own player with Kalibre's own graph, the only ones (0199 layer 7, piece 5c).
    kal::PluginManager plugins;
    kal::Engine engine (plugins);
    CHECK (engine.ownPlayer());
}

#include "Maths.h"

TEST ("stage 6 (0199, layer 6): Kalibre's maths helpers give JUCE's answers, bit for bit: largest and smallest, limit (limits crossed too), rounding (halves, huge, not-a-number), map, powers of two, the constants, and the random numbers from every seed")
{
    std::mt19937_64 random (6);
    auto same = [] (double a, double b) { return std::memcmp (&a, &b, sizeof a) == 0 || (std::isnan (a) && std::isnan (b)); };
    auto sameF = [] (float a, float b) { return std::memcmp (&a, &b, sizeof a) == 0 || (std::isnan (a) && std::isnan (b)); };
    auto aDouble = [&]
    {
        switch (random() % 8)
        {
            case 0: return (double) ((std::int64_t) (random() % 4001) - 2000) + 0.5;                 // a half
            case 1: return std::ldexp ((double) (random() % 1000000) - 500000.0, (int) (random() % 50)); // huge
            case 2: return std::numeric_limits<double>::quiet_NaN();
            case 3: return random() % 2 ? std::numeric_limits<double>::infinity() : -std::numeric_limits<double>::infinity();
            case 4: return (double) ((std::int64_t) (random() % 21) - 10);
            default: return std::uniform_real_distribution<double> (-1.0e4, 1.0e4) (random);
        }
    };
    int differ = 0, compared = 0;
    for (int i = 0; i < 200000; ++i)
    {
        const double a = aDouble(), b = aDouble(), c = aDouble(), d = aDouble();
        const float fa = (float) a, fb = (float) b, fc = (float) c;
        const int ia = (int) (random() % 2001) - 1000, ib = (int) (random() % 2001) - 1000, ic = (int) (random() % 2001) - 1000;
        bool ok = true;
        // Rounding: JUCE's own range is an int's; what's beyond it comes out as JUCE's trick gives it.
        ok = ok && kf::roundToInt (a) == juce::roundToInt (a) && kf::roundToInt (fa) == juce::roundToInt (fa);
        ok = ok && same (kf::largest (a, b), juce::jmax (a, b)) && same (kf::smallest (a, b), juce::jmin (a, b));
        ok = ok && same (kf::largest (a, b, c), juce::jmax (a, b, c)) && same (kf::smallest (a, b, c), juce::jmin (a, b, c));
        ok = ok && same (kf::largest (a, b, c, d), juce::jmax (a, b, c, d)) && same (kf::smallest (a, b, c, d), juce::jmin (a, b, c, d));
        ok = ok && sameF (kf::largest (fa, fb), juce::jmax (fa, fb)) && sameF (kf::smallest (fa, fb, fc), juce::jmin (fa, fb, fc));
        ok = ok && kf::largest (ia, ib, ic) == juce::jmax (ia, ib, ic) && kf::smallest (ia, ib) == juce::jmin (ia, ib);
        // Limits either way round, as JUCE answers them (it only asserts in a debug build).
        ok = ok && same (kf::limit (a, b, c), a <= b ? juce::jlimit (a, b, c) : (c < a ? a : (b < c ? b : c)));   // crossed: JUCE's rule as written
        ok = ok && kf::limit (ia, ib, ic) == (ic < ia ? ia : (ib < ic ? ib : ic));
        if (ia <= ib) ok = ok && kf::limit (ia, ib, ic) == juce::jlimit (ia, ib, ic);
        if (fa <= fb) ok = ok && sameF (kf::limit (fa, fb, fc), juce::jlimit (fa, fb, fc));
        ok = ok && same (kf::map (a, b, c), juce::jmap (a, b, c));
        ok = ok && kf::approximatelyEqual (a, b) == juce::approximatelyEqual (a, b) && kf::approximatelyEqual (fa, fb) == juce::approximatelyEqual (fa, fb);
        ok = ok && kf::approximatelyEqual (a, a + a * 1.0e-17) == juce::approximatelyEqual (a, a + a * 1.0e-17);
        ok = ok && kf::approximatelyEqual (ia, ib) == juce::approximatelyEqual (ia, ib);
        if (a != b) ok = ok && same (kf::map (c, a, b, d, a), juce::jmap (c, a, b, d, a));
        if (! ok && differ++ < 5) std::printf ("    differs: %.17g %.17g %.17g %.17g\n", a, b, c, d);
        ++compared;
    }
    std::printf ("    %d rounds of rounding, largest, smallest, limit and map: %d differ\n", compared, differ);
    CHECK_EQ (differ, 0);

    int powers = 0;
    for (int n = -5; n <= 1 << 17; ++n) powers += kf::nextPowerOfTwo (n) == juce::nextPowerOfTwo (n) ? 0 : 1;
    CHECK_EQ (powers, 0);
    CHECK (same (kf::pi<double>, juce::MathConstants<double>::pi) && sameF (kf::pi<float>, juce::MathConstants<float>::pi));
    CHECK (same (kf::twoPi<double>, juce::MathConstants<double>::twoPi) && sameF (kf::twoPi<float>, juce::MathConstants<float>::twoPi));
    CHECK (same (kf::halfPi<double>, juce::MathConstants<double>::halfPi) && sameF (kf::halfPi<float>, juce::MathConstants<float>::halfPi));
    CHECK (same (kf::euler<double>, juce::MathConstants<double>::euler) && sameF (kf::euler<float>, juce::MathConstants<float>::euler));
    CHECK (same (kf::sqrt2<double>, juce::MathConstants<double>::sqrt2) && sameF (kf::sqrt2<float>, juce::MathConstants<float>::sqrt2));

    // The random numbers: from the same seed, every kind asked for in turn, the same.
    int numbers = 0, randomDiffer = 0;
    for (const juce::int64 seed : { (juce::int64) 0, (juce::int64) 1, (juce::int64) 42, (juce::int64) -5, (juce::int64) 1000000000000LL, (juce::int64) 0x7fffffffffffffffLL })
    {
        kf::Random own (seed);
        juce::Random theirs (seed);
        for (int i = 0; i < 20000; ++i)
        {
            bool ok = true;
            switch (i % 7)
            {
                case 0: ok = own.nextInt() == theirs.nextInt(); break;
                case 1: { const int m = 1 + i % 1000; ok = own.nextInt (m) == theirs.nextInt (m); break; }
                case 2: ok = own.nextInt64() == theirs.nextInt64(); break;
                case 3: ok = own.nextBool() == theirs.nextBool(); break;
                case 4: ok = sameF (own.nextFloat(), theirs.nextFloat()); break;
                case 5: ok = same (own.nextDouble(), theirs.nextDouble()); break;
                default: ok = own.nextInt (-50, 70) == theirs.nextInt (juce::Range<int> (-50, 70)); break;
            }
            randomDiffer += ok ? 0 : 1;
            ++numbers;
        }
        CHECK (own.getSeed() == theirs.getSeed());
    }
    std::printf ("    %d random numbers from 6 seeds: %d differ\n", numbers, randomDiffer);
    CHECK_EQ (randomDiffer, 0);
    // Seeded from the clock: two made at once differ, as JUCE's do.
    kf::Random one, two;
    CHECK (one.nextInt64() != two.nextInt64());
}

#include "Controls.h"

TEST ("stage 6 (0199, layer 6): a slider of Kalibre's own shows a whole-number value as JUCE's showed it, halves rounded to even (2.5 is 2, 3.5 is 4)")
{
    kf::ui::Slider own;
    juce::Slider theirs;
    own.setNumDecimalPlacesToDisplay (0);
    theirs.setNumDecimalPlacesToDisplay (0);
    int differ = 0;
    for (const double v : { 2.5, 3.5, -2.5, -0.5, 0.5, 1.4999, 1.5, 7.0, 1000.5, -1000.5 })
    {
        const auto o = juce::String::fromUTF8 (own.getTextFromValue (v).toRawUTF8());
        const auto t = theirs.getTextFromValue (v);
        if (o != t) { ++differ; std::printf ("    %g: Kalibre's %s, JUCE's %s\n", v, o.toRawUTF8(), t.toRawUTF8()); }
    }
    CHECK_EQ (differ, 0);
}

#include "Clock.h"
#include "System.h"

TEST ("stage 6 (0199, layer 6): Kalibre's own clock and dates give JUCE's: the same clocks, the same day, hour and words for moments over three centuries, before 1970 too")
{
    // The dates: the same parts and words, in this computer's own time zone.
    std::mt19937_64 dice (199);
    // 1900 to 2100; on Windows from 1970, as Windows' own local time (_localtime64_s,
    // JUCE's and Kalibre's alike) takes nothing earlier and ends the program when
    // given it (CI's Windows, Build 883; corrected 15 December, the test new).
   #if KF_WINDOWS
    std::uniform_int_distribution<long long> when (0LL, 4'102'444'800'000LL);
   #else
    std::uniform_int_distribution<long long> when (-2'208'988'800'000LL, 4'102'444'800'000LL);
   #endif
    const char* formats[] = { "%Y-%m-%d %H%M%S", "%Y-%m-%d %H.%M.%S.", "%Y-%m-%d %H:%M:%S", "%a %d %b %Y %I%p %j %U %Z %z", "%%", "" };
    int differ = 0, moments = 0;
    for (int round = 0; round < 20'000; ++round)
    {
        long long ms = when (dice);
        if (round % 4 == 1) ms -= ms % 1000;       // whole seconds
        if (round % 4 == 2) ms = (ms / 1000) * 1000 + 999;
        const kf::Time own (ms);
        const juce::Time theirs (ms);
        bool ok = own.getYear() == theirs.getYear() && own.getMonth() == theirs.getMonth()
               && own.getDayOfMonth() == theirs.getDayOfMonth() && own.getDayOfWeek() == theirs.getDayOfWeek()
               && own.getHours() == theirs.getHours() && own.getMinutes() == theirs.getMinutes()
               && own.getSeconds() == theirs.getSeconds() && own.getMilliseconds() == theirs.getMilliseconds()
               && own.getHoursInAmPmFormat() == theirs.getHoursInAmPmFormat() && own.isAfternoon() == theirs.isAfternoon()
               && own.getUTCOffsetSeconds() == theirs.getUTCOffsetSeconds()
               && own.getUTCOffsetString (true).toStdString() == theirs.getUTCOffsetString (true).toStdString()
               && own.getUTCOffsetString (false).toStdString() == theirs.getUTCOffsetString (false).toStdString()
               && own.getMonthName (true).toStdString() == theirs.getMonthName (true).toStdString()
               && own.getMonthName (false).toStdString() == theirs.getMonthName (false).toStdString()
               && own.toISO8601 (true).toStdString() == theirs.toISO8601 (true).toStdString()
               && own.toISO8601 (false).toStdString() == theirs.toISO8601 (false).toStdString();
        for (int b = 0; b < 16; ++b)
            ok = ok && own.toString (b & 1, b & 2, b & 4, b & 8).toStdString() == theirs.toString (b & 1, b & 2, b & 4, b & 8).toStdString();
        if (round % 10 == 0)
            for (auto* f : formats)
                ok = ok && own.formatted (f).toStdString() == theirs.formatted (f).toStdString();
        if (! ok && differ < 5)
            std::printf ("    %lld: Kalibre's %s, JUCE's %s\n", ms, own.toString (true, true).toRawUTF8(), theirs.toString (true, true).toRawUTF8());
        differ += ok ? 0 : 1;
        ++moments;
    }
    std::printf ("    %d moments: %d differ\n", moments, differ);
    CHECK_EQ (differ, 0);
    CHECK_EQ (kf::Time::getMonthName (13, false).toStdString(), juce::Time::getMonthName (13, false).toStdString());

    // Sums on moments.
    kf::Time a (1000), b (250);
    a += 5;  CHECK_EQ (a.toMilliseconds(), 1005LL);
    CHECK_EQ (a - b, 755LL);
    CHECK (b < a);

    // The clocks: the very same ones, so Kalibre's reading falls between two of JUCE's.
    CHECK_EQ (kf::time::ticksPerSecond(), juce::Time::getHighResolutionTicksPerSecond());
    int outside = 0;
    for (int i = 0; i < 2000; ++i)
    {
        const auto t0 = juce::Time::getHighResolutionTicks();
        const auto t = kf::time::ticks();
        const auto t1 = juce::Time::getHighResolutionTicks();
        const auto h0 = juce::Time::getMillisecondCounterHiRes();
        const auto h = kf::time::msCounterHiRes();
        const auto h1 = juce::Time::getMillisecondCounterHiRes();
        const auto m0 = juce::Time::getMillisecondCounter();
        const auto m = kf::time::msCounter();
        const auto m1 = juce::Time::getMillisecondCounter();
        const auto n0 = juce::Time::currentTimeMillis();
        const auto n = kf::time::nowMs();
        const auto n1 = juce::Time::currentTimeMillis();
        const auto c0 = juce::Time::getCurrentTime().toMilliseconds();
        const auto c = kf::Time::now().toMilliseconds();
        const auto c1 = juce::Time::getCurrentTime().toMilliseconds();
        if (! (t0 <= t && t <= t1 && h0 <= h && h <= h1 && m0 <= m && m <= m1 && n0 <= n && n <= n1 && c0 <= c && c <= c1)) ++outside;
    }
    CHECK_EQ (outside, 0);
    for (const long long t : { 0LL, 1LL, 24'000'000LL, 123'456'789'012LL, -5LL })
        CHECK (kf::time::ticksToSeconds (t) == juce::Time::highResolutionTicksToSeconds (t));
    for (const double s : { 0.0, 0.001, 1.5, 3600.25, -2.0 })
        CHECK_EQ (kf::time::secondsToTicks (s), juce::Time::secondsToHighResolutionTicks (s));
}

TEST ("stage 6 (0199, layer 6): Kalibre's own computer details give JUCE's words: the system's name, the processor, the computer's name, the counts of processors and cores, environment variables")
{
    CHECK_EQ (kf::system::operatingSystemName().toStdString(), juce::SystemStats::getOperatingSystemName().toStdString());
    CHECK_EQ (kf::system::cpuModel().toStdString(), juce::SystemStats::getCpuModel().toStdString());
    CHECK_EQ (kf::system::computerName().toStdString(), juce::SystemStats::getComputerName().toStdString());
    CHECK_EQ (kf::system::numCpus(), juce::SystemStats::getNumCpus());
    CHECK_EQ (kf::system::numPhysicalCpus(), juce::SystemStats::getNumPhysicalCpus());
    std::printf ("    %s, %s, %d processors, %d cores\n", kf::system::operatingSystemName().toRawUTF8(),
                 kf::system::cpuModel().toRawUTF8(), kf::system::numCpus(), kf::system::numPhysicalCpus());

   #if KF_WINDOWS
    // Set as Unicode: _putenv_s takes its text in the system's code page, not UTF-8 (Build 885:
    // both JUCE's and kf's read back what it had made of the bytes).
    _wputenv_s (L"KALIBRE_SYSTEM_TEST_SET", L"caf\u00e9 \u266b");
   #else
    setenv ("KALIBRE_SYSTEM_TEST_SET", "caf\xc3\xa9 \xe2\x99\xab", 1);
    setenv ("KALIBRE_SYSTEM_TEST_EMPTY", "", 1);
   #endif
    for (const char* name : { "KALIBRE_SYSTEM_TEST_SET", "KALIBRE_SYSTEM_TEST_EMPTY", "KALIBRE_SYSTEM_TEST_NEVER_SET", "PATH", "HOME" })
        for (const char* otherwise : { "", "fallback" })
            CHECK_EQ (kf::system::environment (name, otherwise).toStdString(),
                      juce::SystemStats::getEnvironmentVariable (name, otherwise).toStdString());
    CHECK_EQ (kf::system::environment ("KALIBRE_SYSTEM_TEST_SET").toStdString(), std::string ("caf\xc3\xa9 \xe2\x99\xab"));
}

#include "DrawJuce.h"
#if KF_MAC
 #include "DrawMac.h"
#endif

TEST ("stage 6 (0199, layer 4): a font of Kalibre's own can name its typeface, as ScaleView's original asks for Segoe UI on Windows: drawn in it as JUCE draws it, measured in it on the Mac, the default sans-serif when not named")
{
    juce::String face;
    for (auto name : { "Courier New", "DejaVu Sans Mono", "Liberation Mono" })
        if (juce::Font::findAllTypefaceNames().contains (name)) { face = name; break; }
    if (face.isEmpty()) { std::printf ("  no monospaced face here to try\n"); return; }

    auto drawn = [] (std::function<void (juce::Graphics&)> paint)
    {
        juce::Image image (juce::Image::ARGB, 240, 40, true, juce::SoftwareImageType());
        juce::Graphics g (image);
        g.fillAll (juce::Colours::black);
        g.setColour (juce::Colours::white);
        paint (g);
        return image;
    };
    auto same = [] (const juce::Image& a, const juce::Image& b)
    {
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) return false;
        return true;
    };
    kf::draw::Font named;
    named.height = 20.0f;
    named.face = face.toStdString();
    const auto ours = drawn ([&] (juce::Graphics& g) { kal::JuceCanvas c (g); c.setColour (kf::draw::Colour (0xffffffffu)); c.setFont (named); c.drawText ("Hamburgefonstiv", { 0, 0, 240, 40 }, kf::draw::centred, false); });
    const auto juces = drawn ([&] (juce::Graphics& g) { g.setFont (juce::Font (juce::FontOptions().withName (face).withPointHeight (20.0f))); g.drawText ("Hamburgefonstiv", juce::Rectangle<float> (0, 0, 240, 40), juce::Justification::centred, false); });
    const auto plain = drawn ([&] (juce::Graphics& g) { kal::JuceCanvas c (g); c.setColour (kf::draw::Colour (0xffffffffu)); c.setFont ({ 20.0f }); c.drawText ("Hamburgefonstiv", { 0, 0, 240, 40 }, kf::draw::centred, false); });
    CHECK (same (ours, juces));
    CHECK (! same (ours, plain));

   #if KF_MAC
    // The Mac's own drawing measures it in that face: monospaced, every letter as wide.
    auto& m = kf::draw::macMeasurer();
    CHECK (std::abs (m.layOut ("iiii", named).width - m.layOut ("MMMM", named).width) < 0.01f);
    CHECK (m.layOut ("iiii", { 20.0f }).width < m.layOut ("MMMM", { 20.0f }).width);
   #endif
}

#include "Locks.h"
#include <thread>

TEST ("stage 6 (0199, layer 6): Kalibre's own lock-free queue gives JUCE's AbstractFifo's places after the same random writes, reads, resets and sizes; one writer and one reader on two threads lose and reorder nothing")
{
    std::mt19937 dice (19906);
    int differ = 0, steps = 0;
    for (const int size : { 1, 2, 3, 7, 64, 1000, 2048 })
    {
        kf::AbstractFifo own (size);
        juce::AbstractFifo theirs (size);
        for (int i = 0; i < 20'000; ++i, ++steps)
        {
            const int n = (int) (dice() % (unsigned) (size * 2 + 2)) - 1;
            int a[4] {}, b[4] {};
            bool ok = true;
            switch (dice() % 9)
            {
                case 0: case 1: case 2:
                    own.prepareToWrite (n, a[0], a[1], a[2], a[3]);
                    theirs.prepareToWrite (n, b[0], b[1], b[2], b[3]);
                    ok = std::equal (a, a + 4, b);
                    if (dice() % 2) { own.finishedWrite (a[1] + a[3]); theirs.finishedWrite (b[1] + b[3]); }
                    break;
                case 3: case 4: case 5:
                    own.prepareToRead (n, a[0], a[1], a[2], a[3]);
                    theirs.prepareToRead (n, b[0], b[1], b[2], b[3]);
                    ok = std::equal (a, a + 4, b);
                    if (dice() % 2) { own.finishedRead (a[1] + a[3]); theirs.finishedRead (b[1] + b[3]); }
                    break;
                case 6:
                {
                    std::vector<int> x, y;
                    if (dice() % 2) { own.write (n).forEach ([&] (int k) { x.push_back (k); }); theirs.write (n).forEach ([&] (int k) { y.push_back (k); }); }
                    else            { own.read (n).forEach ([&] (int k) { x.push_back (k); }); theirs.read (n).forEach ([&] (int k) { y.push_back (k); }); }
                    ok = x == y;
                    break;
                }
                case 7: if (dice() % 50 == 0) { own.reset(); theirs.reset(); } break;
                default: if (dice() % 200 == 0) { const int s = 1 + (int) (dice() % 300); own.setTotalSize (s); theirs.setTotalSize (s); } break;
            }
            ok = ok && own.getNumReady() == theirs.getNumReady() && own.getFreeSpace() == theirs.getFreeSpace()
                    && own.getTotalSize() == theirs.getTotalSize();
            differ += ok ? 0 : 1;
        }
    }
    std::printf ("    %d steps: %d differ\n", steps, differ);
    CHECK_EQ (differ, 0);

    // One writer, one reader, no lock: every number arrives, in order.
    kf::AbstractFifo fifo (257);
    std::vector<int> ring (257);
    constexpr int total = 2'000'000;
    std::thread writer ([&]
    {
        for (int next = 0; next < total;)
        {
            auto w = fifo.write (std::min (31, total - next));
            w.forEach ([&] (int i) { ring[(size_t) i] = next++; });
        }
    });
    int expected = 0, wrong = 0;
    while (expected < total)
    {
        auto r = fifo.read (64);
        r.forEach ([&] (int i) { wrong += ring[(size_t) i] == expected ? 0 : 1; ++expected; });
    }
    writer.join();
    CHECK_EQ (wrong, 0);
    CHECK_EQ (fifo.getNumReady(), 0);
}

TEST ("stage 6 (0199, layer 6): Kalibre's own locks keep threads apart as JUCE's do: the lock taken again by its holder and not by another, the spin lock not taken twice, tries that fail while held, scoped locks for JUCE's locks too")
{
    kf::CriticalSection cs;
    cs.enter();
    CHECK (cs.tryEnter());    // its holder may take it again
    bool other = true;
    std::thread ([&] { other = cs.tryEnter(); if (other) cs.exit(); }).join();
    CHECK (! other);
    cs.exit();
    std::thread ([&] { other = cs.tryEnter(); if (other) cs.exit(); }).join();
    CHECK (! other);          // still held once
    cs.exit();
    std::thread ([&] { other = cs.tryEnter(); if (other) cs.exit(); }).join();
    CHECK (other);

    kf::SpinLock spin;
    CHECK (spin.tryEnter());
    CHECK (! spin.tryEnter()); // not taken twice, as JUCE's
    spin.exit();
    {
        const kf::SpinLock::ScopedTryLockType t (spin);
        CHECK (t.isLocked());
        const kf::SpinLock::ScopedTryLockType u (spin);
        CHECK (! u.isLocked());
    }
    CHECK (spin.tryEnter());
    spin.exit();

    // Many threads, one count, nothing lost.
    long long counted = 0, spun = 0;
    std::vector<std::thread> threads;
    for (int t = 0; t < 6; ++t)
        threads.emplace_back ([&]
        {
            for (int i = 0; i < 100'000; ++i)
            {
                { const kf::ScopedLock sl (cs); const kf::ScopedLock again (cs); ++counted; }
                { const kf::SpinLock::ScopedLockType sl (spin); ++spun; }
            }
        });
    for (auto& t : threads) t.join();
    CHECK_EQ (counted, 600'000LL);
    CHECK_EQ (spun, 600'000LL);

    // A JUCE lock in Kalibre's scoped locks (a JUCE plug-in's own, until it goes).
    juce::CriticalSection theirs;
    {
        const kf::ScopedLock sl (theirs);
        std::thread ([&] { other = theirs.tryEnter(); if (other) theirs.exit(); }).join();
        CHECK (! other);
        const kf::ScopedUnlock un (theirs);
        std::thread ([&] { other = theirs.tryEnter(); if (other) theirs.exit(); }).join();
        CHECK (other);
    }
    const kf::ScopedTryLock t (theirs);
    CHECK (t.isLocked());
}

#include "Draw.h"

TEST ("stage 6 (0199, layer 5): Kalibre's own rectangles and points give JUCE's answers, whole numbers and not: every call the views use, on rectangles and amounts made by chance (empty, crossed, huge, halves)")
{
    std::mt19937_64 random (5);
    auto anInt = [&]
    {
        switch (random() % 6)
        {
            case 0: return 0;
            case 1: return (int) (random() % 5) - 2;
            case 2: return (int) (random() % 2000001) - 1000000;
            default: return (int) (random() % 801) - 400;
        }
    };
    auto aFloat = [&]
    {
        switch (random() % 7)
        {
            case 0: return 0.0f;
            case 1: return (float) ((int) (random() % 801) - 400) + 0.5f;    // a half
            case 2: return (float) ((int) (random() % 801) - 400);
            case 3: return std::ldexp ((float) (random() % 1000) - 500.0f, (int) (random() % 20));   // huge
            default: return std::uniform_real_distribution<float> (-400.0f, 400.0f) (random);
        }
    };
    auto sameF = [] (float a, float b) { return std::memcmp (&a, &b, sizeof a) == 0 || (std::isnan (a) && std::isnan (b)); };
    auto same = [&] (auto a, auto b)
    {
        if constexpr (std::is_same_v<decltype (a.x), float>)
            return sameF (a.x, b.getX()) && sameF (a.y, b.getY()) && sameF (a.w, b.getWidth()) && sameF (a.h, b.getHeight());
        else
            return a.x == b.getX() && a.y == b.getY() && a.w == b.getWidth() && a.h == b.getHeight();
    };
    auto samePoint = [&] (auto a, auto b)
    {
        if constexpr (std::is_same_v<decltype (a.x), float>) return sameF (a.x, b.x) && sameF (a.y, b.y);
        else return a.x == b.x && a.y == b.y;
    };

    int differ = 0, rounds = 0;
    auto rectangles = [&] (auto make, auto amount, auto ownType, auto juceType)
    {
        using Own = decltype (ownType);
        using Juce = decltype (juceType);
        using OwnPoint = decltype (Own().getTopLeft());
        using JucePoint = decltype (Juce().getTopLeft());
        for (int i = 0; i < 100000; ++i)
        {
            const auto [x, y, w, h] = make();
            const Own o (x, y, w, h);
            const Juce j (x, y, w, h);
            const auto d = amount(), e = amount();
            const auto [x2, y2, w2, h2] = make();
            const Own o2 (x2, y2, w2, h2);
            const Juce j2 (x2, y2, w2, h2);
            bool ok = same (o, j);
            ok = ok && o.isEmpty() == j.isEmpty() && o.getRight() == j.getRight() && o.getBottom() == j.getBottom();
            ok = ok && o.getCentreX() == j.getCentreX() && o.getCentreY() == j.getCentreY() && samePoint (o.getCentre(), j.getCentre());
            ok = ok && samePoint (o.getTopLeft(), j.getTopLeft()) && samePoint (o.getBottomRight(), j.getBottomRight())
                    && samePoint (o.getTopRight(), j.getTopRight()) && samePoint (o.getBottomLeft(), j.getBottomLeft());
            ok = ok && same (o.reduced (d), j.reduced (d)) && same (o.reduced (d, e), j.reduced (d, e))
                    && same (o.expanded (d), j.expanded (d)) && same (o.expanded (d, e), j.expanded (d, e));
            ok = ok && same (o.withTrimmedLeft (d), j.withTrimmedLeft (d)) && same (o.withTrimmedRight (d), j.withTrimmedRight (d))
                    && same (o.withTrimmedTop (d), j.withTrimmedTop (d)) && same (o.withTrimmedBottom (d), j.withTrimmedBottom (d));
            ok = ok && same (o.withX (d), j.withX (d)) && same (o.withY (d), j.withY (d)) && same (o.withWidth (d), j.withWidth (d))
                    && same (o.withHeight (d), j.withHeight (d)) && same (o.withSize (d, e), j.withSize (d, e))
                    && same (o.withLeft (d), j.withLeft (d)) && same (o.withTop (d), j.withTop (d))
                    && same (o.withRight (d), j.withRight (d)) && same (o.withBottom (d), j.withBottom (d))
                    && same (o.withRightX (d), j.withRightX (d)) && same (o.withBottomY (d), j.withBottomY (d))
                    && same (o.withPosition (d, e), j.withPosition (d, e)) && same (o.withZeroOrigin(), j.withZeroOrigin());
            ok = ok && same (o.withSizeKeepingCentre (d, e), j.withSizeKeepingCentre (d, e))
                    && same (o.withCentre ({ d, e }), j.withCentre ({ d, e })) && same (o.translated (d, e), j.translated (d, e))
                    && same (o + OwnPoint (d, e), j + JucePoint (d, e))
                    && same (o - OwnPoint (d, e), j - JucePoint (d, e));
            {
                auto oa = o, ob = o, oc = o, od = o;
                auto ja = j, jb = j, jc = j, jd = j;
                ok = ok && same (oa.removeFromTop (d), ja.removeFromTop (d)) && same (oa, ja);
                ok = ok && same (ob.removeFromLeft (d), jb.removeFromLeft (d)) && same (ob, jb);
                ok = ok && same (oc.removeFromRight (d), jc.removeFromRight (d)) && same (oc, jc);
                ok = ok && same (od.removeFromBottom (d), jd.removeFromBottom (d)) && same (od, jd);
                oa = o; ja = j; oa.setLeft (d); ja.setLeft (d); ok = ok && same (oa, ja);
                oa = o; ja = j; oa.setTop (d); ja.setTop (d); ok = ok && same (oa, ja);
                oa = o; ja = j; oa.setRight (d); ja.setRight (d); ok = ok && same (oa, ja);
                oa = o; ja = j; oa.setBottom (d); ja.setBottom (d); ok = ok && same (oa, ja);
                oa = o; ja = j; oa.setCentre (d, e); ja.setCentre (d, e); ok = ok && same (oa, ja);
                oa = o; ja = j; oa.reduce (d, e); ja.reduce (d, e); ok = ok && same (oa, ja);
                oa = o; ja = j; oa.expand (d, e); ja.expand (d, e); ok = ok && same (oa, ja);
                oa = o; ja = j; oa.translate (d, e); ja.translate (d, e); ok = ok && same (oa, ja);
                oa = o2; ja = j2; ok = ok && o.intersectRectangle (oa) == j.intersectRectangle (ja) && same (oa, ja);
            }
            ok = ok && o.contains (d, e) == j.contains (d, e) && o.contains (OwnPoint (d, e)) == j.contains (JucePoint (d, e))
                    && o.contains (o2) == j.contains (j2) && o.intersects (o2) == j.intersects (j2);
            ok = ok && same (o.getIntersection (o2), j.getIntersection (j2)) && same (o.getUnion (o2), j.getUnion (j2))
                    && same (o.constrainedWithin (o2), j.constrainedWithin (j2));
            ok = ok && samePoint (o.getConstrainedPoint ({ d, e }), j.getConstrainedPoint ({ d, e }));
            ok = ok && o.proportionOfWidth (0.37f) == j.proportionOfWidth (0.37f) && o.proportionOfHeight (0.5f) == j.proportionOfHeight (0.5f)
                    && samePoint (o.getRelativePoint (0.25f, 0.75f), j.getRelativePoint (0.25f, 0.75f));
            ok = ok && same (o.getSmallestIntegerContainer(), j.getSmallestIntegerContainer())
                    && same (o.getLargestIntegerWithin(), j.getLargestIntegerWithin())
                    && same (o.toNearestInt(), j.toNearestInt()) && same (o.toNearestIntEdges(), j.toNearestIntEdges())
                    && same (o.toFloat(), j.toFloat());
            ok = ok && same (o * 0.73f, j * 0.73f) && same (o * 2.5f, j * 2.5f) && same (o / 3.0f, j / 3.0f) && same (o * 2, j * 2);
            ok = ok && (o == o2) == (j == j2) && (o == o) && Own::leftTopRightBottom (x, y, x2, y2) == Own (Juce::leftTopRightBottom (x, y, x2, y2).getX(),
                Juce::leftTopRightBottom (x, y, x2, y2).getY(), Juce::leftTopRightBottom (x, y, x2, y2).getWidth(), Juce::leftTopRightBottom (x, y, x2, y2).getHeight());
            ok = ok && same (Own (OwnPoint (x, y), OwnPoint (x2, y2)), Juce (JucePoint (x, y), JucePoint (x2, y2)));
            if (! ok && differ++ < 5) std::printf ("    differs: %s and %s, by %s %s\n", j.toString().toRawUTF8(), j2.toString().toRawUTF8(),
                                                   juce::String (d).toRawUTF8(), juce::String (e).toRawUTF8());
            ++rounds;
        }
    };
    rectangles ([&] { return std::array<int, 4> { anInt(), anInt(), anInt(), anInt() }; }, anInt, kf::draw::IntRect(), juce::Rectangle<int>());
    rectangles ([&] { return std::array<float, 4> { aFloat(), aFloat(), aFloat(), aFloat() }; }, aFloat, kf::draw::Rect(), juce::Rectangle<float>());
    std::printf ("    %d rectangles, each through every call: %d differ\n", rounds, differ);
    CHECK_EQ (differ, 0);

    // Points.
    int pointsDiffer = 0;
    for (int i = 0; i < 100000; ++i)
    {
        const kf::draw::IntPoint oi (anInt(), anInt()), oi2 (anInt(), anInt());
        const juce::Point<int> ji (oi.x, oi.y), ji2 (oi2.x, oi2.y);
        const kf::draw::Point of (aFloat(), aFloat()), of2 (aFloat(), aFloat());
        const juce::Point<float> jf (of.x, of.y), jf2 (of2.x, of2.y);
        const float s = aFloat(), angle = std::uniform_real_distribution<float> (-7.0f, 7.0f) (random);
        bool ok = samePoint (oi + oi2, ji + ji2) && samePoint (oi - oi2, ji - ji2) && samePoint (-oi, -ji) && (oi == oi2) == (ji == ji2);
        ok = ok && samePoint (oi * 3, ji * 3) && samePoint (oi * 0.4f, ji * 0.4f) && samePoint (oi.translated (2, -3), ji.translated (2, -3));
        ok = ok && oi.getDistanceFrom (oi2) == ji.getDistanceFrom (ji2) && oi.getDistanceFromOrigin() == ji.getDistanceFromOrigin()
                && oi.getDistanceSquaredFrom (oi2) == ji.getDistanceSquaredFrom (ji2);
        ok = ok && samePoint (of + of2, jf + jf2) && samePoint (of - of2, jf - jf2) && samePoint (of * s, jf * s) && samePoint (of / 3.0f, jf / 3.0f)
                && samePoint (of * of2, jf * jf2);
        ok = ok && sameF (of.getDistanceFrom (of2), jf.getDistanceFrom (jf2)) && sameF (of.getDistanceFromOrigin(), jf.getDistanceFromOrigin())
                && sameF (of.getAngleToPoint (of2), jf.getAngleToPoint (jf2)) && sameF (oi.getAngleToPoint (oi2), ji.getAngleToPoint (ji2))
                && samePoint (of.getPointOnCircumference (s, angle), jf.getPointOnCircumference (s, angle))
                && samePoint (of.getPointOnCircumference (s, 2.0f, angle), jf.getPointOnCircumference (s, 2.0f, angle))
                && sameF (of.getDotProduct (of2), jf.getDotProduct (jf2));
        ok = ok && samePoint (of.roundToInt(), jf.roundToInt()) && samePoint (of.toInt(), jf.toInt()) && samePoint (oi.toFloat(), ji.toFloat());
        if (! ok && pointsDiffer++ < 5) std::printf ("    differs: %d,%d %d,%d; %g,%g %g,%g\n", oi.x, oi.y, oi2.x, oi2.y, of.x, of.y, of2.x, of2.y);
    }
    std::printf ("    100000 pairs of points, whole and not: %d differ\n", pointsDiffer);
    CHECK_EQ (pointsDiffer, 0);
}

TEST ("stage 6 (0199, layer 5): Kalibre's own colours give JUCE's to the bit: alpha set and multiplied, blends, brighter and darker, hue, saturation, brightness and lightness, made from them, overlaid, contrasting")
{
    std::mt19937_64 random (55);
    auto sameF = [] (float a, float b) { return std::memcmp (&a, &b, sizeof a) == 0; };
    auto aColour = [&]
    {
        switch (random() % 5)
        {
            case 0: return (uint32_t) random() | 0xff000000u;               // opaque
            case 1: return (uint32_t) random() & 0x00ffffffu;               // transparent
            case 2: { const auto v = (uint32_t) (random() % 256); return 0xff000000u | (v << 16) | (v << 8) | v; }   // a grey
            default: return (uint32_t) random();
        }
    };
    auto anAmount = [&]
    {
        switch (random() % 5)
        {
            case 0: return (float) (random() % 256) / 255.0f;
            case 1: return (float) (random() % 21) / 20.0f;
            case 2: return std::uniform_real_distribution<float> (-0.5f, 1.5f) (random);
            default: return std::uniform_real_distribution<float> (0.0f, 1.0f) (random);
        }
    };
    int differ = 0, multipliedDiffer = 0;
    for (int i = 0; i < 200000; ++i)
    {
        const auto a = aColour(), b = aColour();
        const kf::draw::Colour o (a), o2 (b);
        const juce::Colour j (a), j2 (b);
        const float p = anAmount(), q = std::abs (anAmount()) * 3.0f;
        const float p01 = kf::limit (0.0f, 1.0f, p);
        bool ok = o.getARGB() == j.getARGB() && o.isOpaque() == j.isOpaque() && o.isTransparent() == j.isTransparent();
        ok = ok && sameF (o.getFloatRed(), j.getFloatRed()) && sameF (o.getFloatAlpha(), j.getFloatAlpha());
        ok = ok && o.withAlpha (p01).getARGB() == j.withAlpha (p01).getARGB() && o.withAlpha ((uint8_t) (b >> 24)).getARGB() == j.withAlpha ((juce::uint8) (b >> 24)).getARGB();
        ok = ok && o.interpolatedWith (o2, p).getARGB() == j.interpolatedWith (j2, p).getARGB();
        ok = ok && o.overlaidWith (o2).getARGB() == j.overlaidWith (j2).getARGB();
        ok = ok && o.brighter (q).getARGB() == j.brighter (q).getARGB() && o.darker (q).getARGB() == j.darker (q).getARGB()
                && o.brighter().getARGB() == j.brighter().getARGB() && o.darker().getARGB() == j.darker().getARGB();
        ok = ok && o.contrasting (p01).getARGB() == j.contrasting (p01).getARGB() && sameF (o.getPerceivedBrightness(), j.getPerceivedBrightness());
        ok = ok && sameF (o.getHue(), j.getHue()) && sameF (o.getSaturation(), j.getSaturation()) && sameF (o.getBrightness(), j.getBrightness())
                && sameF (o.getLightness(), j.getLightness());
        float h1, s1, l1, h2, s2, l2;
        o.getHSL (h1, s1, l1); j.getHSL (h2, s2, l2);
        ok = ok && sameF (h1, h2) && sameF (s1, s2) && sameF (l1, l2);
        o.getHSB (h1, s1, l1); j.getHSB (h2, s2, l2);
        ok = ok && sameF (h1, h2) && sameF (s1, s2) && sameF (l1, l2);
        ok = ok && o.withHue (p).getARGB() == j.withHue (p).getARGB() && o.withSaturation (p).getARGB() == j.withSaturation (p).getARGB()
                && o.withBrightness (p).getARGB() == j.withBrightness (p).getARGB() && o.withRotatedHue (p).getARGB() == j.withRotatedHue (p).getARGB()
                && o.withMultipliedSaturation (q).getARGB() == j.withMultipliedSaturation (q).getARGB()
                && o.withMultipliedBrightness (q).getARGB() == j.withMultipliedBrightness (q).getARGB();
        const float hue = anAmount() * 3.0f - 1.0f, sat = anAmount(), light = anAmount(), alpha = anAmount();
        ok = ok && kf::draw::Colour::fromHSL (hue, sat, light, alpha).getARGB() == juce::Colour::fromHSL (hue, sat, light, alpha).getARGB();
        ok = ok && kf::draw::Colour::fromHSV (hue, sat, light, alpha).getARGB() == juce::Colour::fromHSV (hue, sat, light, alpha).getARGB();
        ok = ok && kf::draw::Colour::fromFloatRGBA (hue, sat, light, alpha).getARGB() == juce::Colour::fromFloatRGBA (hue, sat, light, alpha).getARGB();
        ok = ok && kf::draw::Colour::greyLevel (light).getARGB() == juce::Colour::greyLevel (light).getARGB();
        ok = ok && o.premultiplied() == j.getPixelARGB().getInARGBMaskOrder();
        if (! ok && differ++ < 5) std::printf ("    differs: %08x %08x by %g, %g\n", (unsigned) a, (unsigned) b, (double) p, (double) q);
        // The one Kalibre's colour had before (0197): JUCE's for every amount it's given.
        if (o.withMultipliedAlpha (q).getARGB() != j.withMultipliedAlpha (q).getARGB()) ++multipliedDiffer;
    }
    std::printf ("    200000 colours, each through every call: %d differ; alpha multiplied: %d differ\n", differ, multipliedDiffer);
    CHECK_EQ (differ, 0);
    CHECK_EQ (multipliedDiffer, 0);
    for (const float m : { 0.0f, 0.25f, 0.5f, 0.6f, 0.75f, 1.0f })
        for (uint32_t alpha = 0; alpha < 256; ++alpha)
            CHECK (kf::draw::Colour ((alpha << 24) | 0x123456u).withMultipliedAlpha (m).getARGB() == juce::Colour ((alpha << 24) | 0x123456u).withMultipliedAlpha (m).getARGB());
}

TEST ("stage 6 (0199, layer 5): Kalibre's own path of lines is JUCE's: each move, line, close, triangle and rectangle in JUCE's order, its bounds, and whether it's empty")
{
    std::mt19937_64 random (555);
    auto f = [&] { return std::uniform_real_distribution<float> (-300.0f, 300.0f) (random); };
    int differ = 0;
    for (int i = 0; i < 20000; ++i)
    {
        kf::draw::Path own;
        juce::Path theirs;
        const int steps = (int) (random() % 12);
        for (int s = 0; s < steps; ++s)
        {
            const float a = f(), b = f(), c = f(), d = f(), e = f(), g = f();
            switch (random() % 6)
            {
                case 0: own.startNewSubPath (a, b); theirs.startNewSubPath (a, b); break;
                case 1: if (! theirs.isEmpty() || own.pieces.size() > 0) { own.lineTo (a, b); theirs.lineTo (a, b); } break;
                case 2: own.closeSubPath(); theirs.closeSubPath(); break;
                case 3: own.addTriangle (a, b, c, d, e, g); theirs.addTriangle (a, b, c, d, e, g); break;
                case 4: own.addRectangle (a, b, c, d); theirs.addRectangle (a, b, c, d); break;
                default: own.addRectangle ({ a, b, std::abs (c), std::abs (d) }); theirs.addRectangle (a, b, std::abs (c), std::abs (d)); break;
            }
        }
        // JUCE's lines again, as a Pen hands them on.
        const auto back = kal::pathOf (theirs);
        bool ok = back.pieces.size() == own.pieces.size() && own.isEmpty() == theirs.isEmpty();
        for (size_t k = 0; ok && k < own.pieces.size(); ++k)
            ok = own.pieces[k].points == back.pieces[k].points && own.pieces[k].closed == back.pieces[k].closed;
        const auto ob = own.getBounds(); const auto jb = theirs.getBounds();
        ok = ok && (own.pieces.empty() || (ob.x == jb.getX() && ob.y == jb.getY() && ob.w == jb.getWidth() && ob.h == jb.getHeight()));
        if (! ok) ++differ;
    }
    std::printf ("    20000 paths of lines made by chance: %d differ\n", differ);
    CHECK_EQ (differ, 0);
    // A stroke made as JUCE's PathStrokeType is.
    CHECK (kf::draw::Stroke (1.5f) == (kf::draw::Stroke { 1.5f, kf::draw::Stroke::Joint::Mitered, kf::draw::Stroke::End::Butt }));
}

// Layer 7, piece 2: Kalibre's own names for the system it's built for, in place of
// JUCE's (Platform.h), each as JUCE's juce_TargetPlatform.h decides it.
TEST ("stage 6 (0199, layer 7): kf's names for the system and a debug build are JUCE's")
{
   #ifndef JUCE_MAC
    #define KF_TEST_JUCE_MAC 0
   #else
    #define KF_TEST_JUCE_MAC JUCE_MAC
   #endif
   #ifndef JUCE_WINDOWS
    #define KF_TEST_JUCE_WINDOWS 0
   #else
    #define KF_TEST_JUCE_WINDOWS JUCE_WINDOWS
   #endif
   #ifndef JUCE_LINUX
    #define KF_TEST_JUCE_LINUX 0
   #else
    #define KF_TEST_JUCE_LINUX JUCE_LINUX
   #endif
   #ifndef JUCE_BSD
    #define KF_TEST_JUCE_BSD 0
   #else
    #define KF_TEST_JUCE_BSD JUCE_BSD
   #endif
   #ifndef JUCE_DEBUG
    #define KF_TEST_JUCE_DEBUG 0
   #else
    #define KF_TEST_JUCE_DEBUG JUCE_DEBUG
   #endif
    std::printf ("    Mac %d %d, Windows %d %d, Linux %d %d, BSD %d %d, debug %d %d (kf's, JUCE's)\n",
                 KF_MAC, KF_TEST_JUCE_MAC, KF_WINDOWS, KF_TEST_JUCE_WINDOWS, KF_LINUX, KF_TEST_JUCE_LINUX,
                 KF_BSD, KF_TEST_JUCE_BSD, KF_DEBUG, KF_TEST_JUCE_DEBUG);
    CHECK_EQ (KF_MAC, KF_TEST_JUCE_MAC);
    CHECK_EQ (KF_WINDOWS, KF_TEST_JUCE_WINDOWS);
    CHECK_EQ (KF_LINUX, KF_TEST_JUCE_LINUX);
    CHECK_EQ (KF_BSD, KF_TEST_JUCE_BSD);
    CHECK_EQ (KF_DEBUG, KF_TEST_JUCE_DEBUG);
    CHECK_EQ (KF_MAC + KF_WINDOWS + KF_LINUX + KF_BSD, 1);
}

#include "MainWindow.h"
#include "SettingsWindow.h"
#include "ToolPicker.h"
#include "Window.h"

TEST ("stage 6 (0199, layer 7): every window is Kalibre's own, on every system; KALIBRE_JUCE_WINDOWS=on no longer brings JUCE's back")
{
    // JUCE's DocumentWindow was the way back (0197 layer 7); layer 7's piece 6 took it
    // away: the main window, a settings window and the toolbox are Kalibre's own whatever
    // the switch says.
    Switch juce ("KALIBRE_JUCE_WINDOWS", "on");
    kal::theme::JuceLook look;
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    {
        kal::SettingsWindow w ("Window", std::make_unique<kf::ui::View>(), 300, 200);
        CHECK (w.ownWindow() != nullptr);
    }
    {
        kal::PluginManager plugins;
        kal::Engine engine (plugins);
        kal::Controller c (engine);
        c.project = kal::Project();
        {
            kal::MainWindow window (c, false);
            CHECK (window.ownWindow() != nullptr);
            window.setVisible (false);
        }
        kal::ToolBox::show (c, kal::tools::Area::Arrange, { 300, 300 });
        CHECK (kf::ui::Window::popup() != nullptr);   // the toolbox in a pop-up of Kalibre's own
        if (auto* box = kal::ToolBox::open(); box != nullptr && box->closeWindow) box->closeWindow();
        kf::messages::runDispatchLoopUntil (50);
    }
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
TEST ("stage 6 (0199, layer 7): an Open or Save panel is never JUCE's: KALIBRE_JUCE_FILE_PANELS=on no longer brings JUCE's FileChooser back; Linux with neither kdialog nor zenity has Kalibre's drawn one, which holds the other windows back until it's answered")
{
    using namespace juce;
    using namespace kal;
    using P = kf::ui::FilePanel;
    Switch theirs ("KALIBRE_JUCE_FILE_PANELS", "on");
    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-panels-layer-7");
    dir.createDirectory();
    {
        uikf::FilePanels panels;
        bool answered = false;
        const auto song = kal::own (dir.getChildFile ("song.wav"));
        panels.open ({ P::Kind::save, "Export", song, "*.wav" }, [&] (const P::Chosen&) { answered = true; });
        // Kalibre's own, held open in the tests as every other is.
        CHECK (uikf::heldFilePanel() != nullptr);
        if (uikf::heldFilePanel() != nullptr) uikf::answerHeldFilePanel ({ { song } });
        CHECK (answered);
        CHECK (! uikf::filePanelOpen());
    }
    // Kalibre's drawn one, which Linux shows with neither kdialog nor zenity (as JUCE drew
    // its own then): shown here on any system, in a window of its own that holds the others back.
    {
        theme::JuceLook look;
        LookAndFeel::setDefaultLookAndFeel (&look);
        auto* lookBefore = kf::ui::look();
        kf::ui::setLook (&look);
        const auto take = dir.getChildFile ("take.wav");
        take.replaceWithText ("x");
        kf::ui::View root;
        kf::ui::Button go ("Go");
        int clicked = 0;
        go.onClick = [&] { ++clicked; };
        root.add (go);
        go.setBounds (0, 0, 60, 24);
        kf::ui::Window other (root);
        other.setSize (100, 100);
        auto click = [&] (double at)
        {
            other.mouseDown ({ 10, 10 }, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), at);
            other.mouseUp ({ 10, 10 }, {}, at + 0.05);
        };
        bool answered = false;
        P::Chosen got;
        const P importing { P::Kind::open, "Import Audio", kal::own (dir), "*.wav" };
        auto close = uikf::showDrawnFilePanel (importing, [&] (const P::Chosen& c) { got = c; answered = true; });
        CHECK (uikf::drawnFilePanel() != nullptr);
        CHECK (uikf::filePanelOpen());
        CHECK (! uikf::systemFilePanelOpen());
        click (1.0);
        CHECK_EQ (clicked, 0);
        if (auto* box = uikf::drawnFilePanel())
        {
            CHECK_EQ (String (box->okButton().getButtonText()), String ("Open"));
            CHECK (! box->okButton().isEnabledItself());
            box->browser().list().selectRow (0);
            CHECK (box->okButton().isEnabledItself());
            box->okPressed();
        }
        CHECK (answered);
        CHECK_EQ (got.files.size(), size_t (1));
        CHECK (got.getResult() == kal::own (take));
        CHECK (uikf::drawnFilePanel() == nullptr);
        CHECK (! uikf::filePanelOpen());
        click (2.0);
        CHECK_EQ (clicked, 1);
        // Cancelled: answered with nothing.
        answered = false;
        got = { { kal::own (take) } };
        uikf::showDrawnFilePanel (importing, [&] (const P::Chosen& c) { got = c; answered = true; });
        if (auto* box = uikf::drawnFilePanel()) box->cancelPressed();
        CHECK (answered);
        CHECK (got.files.empty());
        // Closed by what asked for it: not answered.
        answered = false;
        auto closeIt = uikf::showDrawnFilePanel (importing, [&] (const P::Chosen&) { answered = true; });
        closeIt();
        CHECK (! answered);
        CHECK (uikf::drawnFilePanel() == nullptr);
        kf::messages::runDispatchLoopUntil (50);
        (void) close;
        kf::ui::setLook (lookBefore);
        LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
    dir.deleteRecursively();
}
