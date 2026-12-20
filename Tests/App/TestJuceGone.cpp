// Stage 6, JUCE gone (decision 0199): Kalibre's own parts by default, JUCE's
// way behind a switch until each is deleted.
#include "References.h"   // KALIBRE_TESTS_ASK_JUCE: JUCE's side, while JUCE is here
#include "Check.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "JuceForTests.h"   // JUCE, which Kalibre's headers no longer bring (an API move)
#endif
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

#include "Theme.h"
#include "Uikf.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "UiJuce.h"
 #include "JuceLook.h"
 // JUCE's look as the default while JUCE's components may still be made (none in the app since piece 7).
 #define JUCE_LOOK_FOR_THE_TEST kal::theme::JuceLook juceLook; juce::LookAndFeel::setDefaultLookAndFeel (&juceLook)
 #define JUCE_LOOK_GONE juce::LookAndFeel::setDefaultLookAndFeel (nullptr)
 // Not JUCE's: nothing of JUCE's is in front.
 #define NOTHING_OF_JUCES_IN_FRONT CHECK (juce::Component::getCurrentlyModalComponent() == nullptr)
#else
 #define JUCE_LOOK_FOR_THE_TEST (void) 0
 #define JUCE_LOOK_GONE (void) 0
 #define NOTHING_OF_JUCES_IN_FRONT (void) 0
#endif

TEST ("stage 6 (0199, layer 2): a menu Kalibre opens is Kalibre's own, the Mac's own there and drawn by Kalibre on Windows and Linux (layer 5) (in the tests held open, not put on the screen, as JUCE's waits); KALIBRE_JUCE_MENUS=on and KALIBRE_OWN_MENUS=off no longer bring JUCE's back (layer 7)")
{
    Switch own ("KALIBRE_OWN_MENUS", nullptr), theirs ("KALIBRE_JUCE_MENUS", nullptr);
    JUCE_LOOK_FOR_THE_TEST;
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
            NOTHING_OF_JUCES_IN_FRONT;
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
    JUCE_LOOK_GONE;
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
    using namespace kal;
    JUCE_LOOK_FOR_THE_TEST;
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
        if (main == nullptr) { CHECK (false); window.setVisible (false); JUCE_LOOK_GONE; return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
        kf::messages::runDispatchLoopUntil (100);
        kf::ui::Question q ("Rename the Track", {});
        q.addText ("name", "Track 1").addButton ("OK", 1, kf::ui::Question::Key::returnKey).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        int result = -1;
        kf::String typed;
        uikf::ask (q, [&] (int r, const kf::ui::Question& a) { result = r; typed = a.text ("name"); });
        auto* asked = uikf::askedOnScreen();
        CHECK (asked != nullptr);
        NOTHING_OF_JUCES_IN_FRONT;
        auto* own = kf::ui::Window::modal();
        CHECK (own != nullptr && own != main);
        if (asked != nullptr && own != nullptr)
        {
            CHECK (kf::ui::Window::holding (*asked) == own);
           #if KALIBRE_TESTS_ASK_JUCE
            CHECK (uikf::componentOf (*asked) == nullptr);
           #endif
            // M in the main window: the question's (typed in its box), not Kalibre's (mute).
            const bool muted = c.project.track (t)->mute;
            CHECK (window.keyPressed (kf::ui::Key ('m', {}, U'm')));
            CHECK_EQ (c.project.track (t)->mute, muted);
            CHECK (result < 0);
            // Return answers it, with what was typed.
            CHECK (own->key (kf::ui::Key (kf::ui::Key::enter)));
            for (int i = 0; i < 100 && result < 0; ++i) kf::messages::runDispatchLoopUntil (20);
            CHECK_EQ (result, 1);
            CHECK_EQ (typed, kf::String ("m"));
            CHECK (kf::ui::Window::modal() == nullptr);
            CHECK (uikf::askedOnScreen() == nullptr);
            // The main window's keys are its own again.
            CHECK (window.keyPressed (kf::ui::Key ('m')));
            CHECK (c.project.track (t)->mute != muted);
        }
        window.setVisible (false);
    }
    JUCE_LOOK_GONE;
}

#if KF_MAC
#include "Controls.h"

TEST ("stage 6 (0199, layer 5): on the Mac an Open or Save panel is the Mac's own, set as JUCE's set it, with no JUCE; Kalibre's windows wait while it's open; held open in the tests and answered with what was chosen (JUCE's way back, KALIBRE_JUCE_FILE_PANELS=on, gone in layer 7)")
{
    using namespace kal;
    using P = kf::ui::FilePanel;
    const auto dir = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-panels-" + kf::String (kf::time::nowMs()));
    dir.createDirectory();
    const auto path = dir.getFullPathName();
    auto said = [] (const P& p)
    {
        kf::String lines;
        for (auto& line : uikf::describeMacPanel (p)) lines += (lines.isEmpty() ? "" : " | ") + line;
        return lines;
    };
    // As JUCE's FileChooser sets its NSOpenPanel and NSSavePanel (juce_FileChooser_mac.mm).
    CHECK_EQ (said ({ P::Kind::open, "Import Audio", dir, "*.wav;*.aif", true }),
              "open | title: Import Audio | message: Import Audio | types: wav aif | files | several | resolves aliases | in: " + path + " | level: modal panel");
    CHECK_EQ (said ({ P::Kind::folder, "Library Folder", dir }),
              "open | title: Library Folder | message: Library Folder | types: any | folders | new folders | resolves aliases | in: " + path + " | level: modal panel");
    CHECK_EQ (said ({ P::Kind::save, "Export", dir.getChildFile ("song.wav"), "*.wav" }),
              "save | title: Export | types: wav | new folders | in: " + path + " | name: song.wav | level: modal panel");
    // What it lets be chosen: the kinds of file asked for, and folders (not packages) to go into.
    const P audio { P::Kind::open, "Import", dir, "*.wav;*.aif" };
    CHECK (uikf::macPanelEnables (audio, dir.getChildFile ("a.wav")));
    CHECK (uikf::macPanelEnables (audio, dir.getChildFile ("B.WAV")));
    CHECK (! uikf::macPanelEnables (audio, dir.getChildFile ("a.txt")));
    CHECK (uikf::macPanelEnables (audio, dir));

    // Opened: held in the tests; Kalibre's own windows wait meanwhile; answered with what was chosen.
    JUCE_LOOK_FOR_THE_TEST;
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
        const auto song = dir.getChildFile ("song.wav");
        panels.open ({ P::Kind::save, "Export", song, "*.wav" }, [&] (const P::Chosen& c) { got = c; answered = true; });
        for (int i = 0; i < 20 && ! uikf::filePanelOpen(); ++i) kf::messages::runDispatchLoopUntil (10);
        CHECK (uikf::filePanelOpen());
        CHECK (uikf::heldFilePanel() != nullptr);
        if (auto* held = uikf::heldFilePanel()) CHECK_EQ (held->title, kf::String ("Export"));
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
    JUCE_LOOK_GONE;
    dir.deleteRecursively();
}
#endif

#if KF_MAC
#include "Controls.h"
#include "WindowMac.h"

TEST ("stage 6 (0199, layer 2): a combo box's list in a window of Kalibre's own is the Mac's own, as a pop-up button's (0199 layer 5); with KALIBRE_DRAWN_MENUS=on Kalibre's drawn one, held the same in the tests (JUCE's list, KALIBRE_JUCE_MENUS=on, gone in layer 7)")
{
    using namespace kal;
    JUCE_LOOK_FOR_THE_TEST;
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
    JUCE_LOOK_GONE;
}
#endif

#include "MidiBuffer.h"
#include <random>

namespace refs = kal::testing::references;

namespace
{
// Either side's MIDI buffer (kf::midi::Buffer, JUCE's MidiBuffer) after the same random adds,
// clears and copies: a line a round, its bytes and what it says of itself. JUCE's answers
// are kept in Tests/App/References/juce-gone/ (0199 layer 7, piece 8).
// The bytes as each keeps them (JUCE's MidiBuffer::data, Kalibre's bytes()).
inline const std::vector<std::uint8_t>& bytesOf (const kf::midi::Buffer& b) { return b.bytes(); }
#if KALIBRE_TESTS_ASK_JUCE
inline const juce::Array<juce::uint8>& bytesOf (const juce::MidiBuffer& b) { return b.data; }
#endif

template <typename MidiBuffer>
std::vector<std::string> midiBufferRounds()
{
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
    std::vector<std::string> out;
    for (int round = 0; round < 200; ++round)
    {
        MidiBuffer buffer, other;
        std::vector<std::uint8_t> m;
        std::string added;
        for (int step = 0; step < 60; ++step)
        {
            const int what = (int) (rng() % 10);
            if (what < 6)
            {
                randomMessage (m);
                const int at = (int) (rng() % 64) - 4;
                const int max = (int) (rng() % 4 == 0 ? 1 + rng() % m.size() : m.size());
                added += buffer.addEvent (m.data(), max, at) ? '1' : '0';
                randomMessage (m);
                const int at2 = (int) (rng() % 64);
                other.addEvent (m.data(), (int) m.size(), at2);
            }
            else if (what == 6)
            {
                const int start = (int) (rng() % 64) - 4, n = (int) (rng() % 30);
                buffer.clear (start, n);
            }
            else if (what == 7)
            {
                const int start = (int) (rng() % 64), n = (int) (rng() % 40) - 5, delta = (int) (rng() % 20) - 10;
                buffer.addEvents (other, start, n, delta);
            }
            else if (what == 8 && rng() % 10 == 0)
                buffer.clear();
        }
        std::string bytes;
        char hex[4];
        for (auto byte : bytesOf (buffer)) { std::snprintf (hex, sizeof (hex), "%02x", (unsigned) byte); bytes += hex; }
        const int from = (int) (rng() % 64);
        const auto next = buffer.findNextSamplePosition (from);
        out.push_back ("added " + added + " bytes " + bytes + " events " + std::to_string (buffer.getNumEvents())
                       + " first " + std::to_string (buffer.getFirstEventTime()) + " last " + std::to_string (buffer.getLastEventTime())
                       + (buffer.isEmpty() ? " empty" : " not empty") + " next after " + std::to_string (from) + ": "
                       + (next == buffer.cend() ? std::string ("none") : std::to_string ((*next).samplePosition)));
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre's own MIDI buffer keeps the same bytes as JUCE's MidiBuffer, and reads back the same messages, after the same random adds, clears and copies")
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("juce-gone/midi-buffer.txt", midiBufferRounds<juce::MidiBuffer>());
   #endif
    CHECK_EQ (refs::differingLines ("juce-gone/midi-buffer.txt", midiBufferRounds<kf::midi::Buffer>()), 0);
}

#include "AudioBuffer.h"
#include <cstring>

namespace
{
// The same random changes to either side's buffer (kf::audio::Buffer, JUCE's AudioBuffer): a
// line a round, each step's samples, sizes and cleared mark, magnitude, level and lowest.
// Kept a file per system: JUCE adds and multiplies through each system's vector maths
// (Accelerate on the Mac), as Kalibre's does.
template <template <typename> class AudioBuffer, typename T>
std::vector<std::string> audioBufferRounds (unsigned seed)
{
    std::mt19937 rng (seed);
    auto value = [&] { return (T) ((int) (rng() % 20001) - 10000) / (T) 7919; };
    auto gain = [&] { return (T) ((int) (rng() % 4001) - 1000) / (T) 1709; };
    auto bitsOf = [] (auto v) { return std::string ((const char*) &v, sizeof (v)); };
    std::vector<std::string> out;
    for (int round = 0; round < 60; ++round)
    {
        const int ch = 1 + (int) (rng() % 3), n = 1 + (int) (rng() % 37);
        AudioBuffer<T> buffer (ch, n), source (ch, n);
        buffer.clear();
        for (int c = 0; c < ch; ++c)
            for (int i = 0; i < n; ++i) { const T v = value(); source.setSample (c, i, v); }
        std::vector<T> raw ((size_t) n + 8);
        std::string line;
        for (int step = 0; step < 80; ++step)
        {
            for (auto& r : raw) r = value();
            const int c = (int) (rng() % (unsigned) buffer.getNumChannels());
            const int cs = (int) (rng() % (unsigned) ch);
            const int len = buffer.getNumSamples(), srcLen = n;
            const int start = (int) (rng() % (unsigned) len);
            const int count = (int) (rng() % (unsigned) (std::min (len, srcLen) - std::min (start, std::min (len, srcLen) - 1)));
            const int from = (int) (rng() % (unsigned) (srcLen - count + 1));
            const T g = gain(), g2 = gain();
            switch (rng() % 20)
            {
                case 0: { const T v = value(); const int i = (int) (rng() % (unsigned) len); buffer.setSample (c, i, v); break; }
                case 1: { const T v = value(); const int i = (int) (rng() % (unsigned) len); buffer.addSample (c, i, v); break; }
                case 2: buffer.applyGain (c, start, count, g); break;
                case 3: buffer.applyGain (g); break;
                case 4: buffer.applyGainRamp (c, start, count, g, g2); break;
                case 5: buffer.addFrom (c, start, source, cs, from, count, g); break;
                case 6: buffer.addFrom (c, start, raw.data(), count, g); break;
                case 7: buffer.addFromWithRamp (c, start, raw.data(), count, g, g2); break;
                case 8: buffer.copyFrom (c, start, source, cs, from, count); break;
                case 9: buffer.copyFrom (c, start, raw.data(), count); break;
                case 10: buffer.copyFrom (c, start, raw.data(), count, g); break;
                case 11: buffer.copyFromWithRamp (c, start, raw.data(), count, g, g2); break;
                case 12: if (rng() % 4 == 0) buffer.clear(); break;
                case 13: buffer.clear (start, count); break;
                case 14: buffer.clear (c, start, count); break;
                case 15: buffer.reverse (c, start, count); break;
                case 16: if (rng() % 3 == 0) buffer.setNotClear(); break;
                case 17:
                {
                    // Resized keeping what's there (new room silence), its room reused or not.
                    const int nc = 1 + (int) (rng() % 3), nn = 1 + (int) (rng() % 37);
                    const bool reuse = rng() % 2;
                    buffer.setSize (nc, nn, true, true, reuse);
                    break;
                }
                case 18:
                {
                    // Not kept: what's there is undefined until cleared (marked silent or
                    // not, it may hold what the memory held before), so it's cleared for
                    // certain before its samples are kept.
                    const int nc = 1 + (int) (rng() % 3), nn = 1 + (int) (rng() % 37);
                    const bool reuse = rng() % 2;
                    buffer.setSize (nc, nn, false, false, reuse);
                    line += buffer.hasBeenCleared() ? "c" : "n";
                    buffer.setNotClear();
                    buffer.clear();
                    break;
                }
                default: { const T v = value(); const int i = (int) (rng() % (unsigned) len); buffer.getWritePointer (c)[i] = v; break; }
            }
            line += "|" + std::to_string (buffer.getNumChannels()) + "x" + std::to_string (buffer.getNumSamples()) + (buffer.hasBeenCleared() ? "c" : "n");
            for (int k = 0; k < buffer.getNumChannels(); ++k)
                line += std::string ((const char*) buffer.getReadPointer (k), sizeof (T) * (size_t) buffer.getNumSamples());
            const int k = (int) (rng() % (unsigned) buffer.getNumChannels());
            // The level, loudest and lowest as values (the first test compared them with ==):
            // a stretch holding both -0 and +0 gives either as its lowest (Accelerate's
            // order on the Mac), and they're the same value; adding 0 makes -0 +0.
            line += bitsOf (buffer.getMagnitude (0, buffer.getNumSamples()) + T()) + bitsOf (buffer.getRMSLevel (k, 0, buffer.getNumSamples()) + T())
                  + bitsOf (buffer.findMinMax (k, 0, buffer.getNumSamples()).getStart() + T());
        }
        out.push_back (line);
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre's own audio buffer gives the same samples, bit for bit, and the same cleared mark as JUCE's AudioBuffer after the same random changes, in float and double")
{
    std::vector<std::string> ours, juces;
    for (auto lines : { audioBufferRounds<kf::audio::Buffer, float> (1), audioBufferRounds<kf::audio::Buffer, float> (2), audioBufferRounds<kf::audio::Buffer, double> (3) })
        ours.insert (ours.end(), lines.begin(), lines.end());
   #if KALIBRE_TESTS_ASK_JUCE
    for (auto lines : { audioBufferRounds<juce::AudioBuffer, float> (1), audioBufferRounds<juce::AudioBuffer, float> (2), audioBufferRounds<juce::AudioBuffer, double> (3) })
        juces.insert (juces.end(), lines.begin(), lines.end());
    refs::keepOnThisSystem ("juce-gone/audio-buffer", juces);
   #endif
    CHECK_EQ (refs::differingOnThisSystem ("juce-gone/audio-buffer", ours, juces), 0);
}

#if KALIBRE_TESTS_ASK_JUCE
 #include "OwnProcessor.h"
#endif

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

// The tests' own view of a device for JUCE's graph (OwnProcessor), while JUCE's graph is
// still there to hold one (it goes with JUCE in step e).
#if KALIBRE_TESTS_ASK_JUCE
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
#endif

#include "TrackProcessors.h"

TEST ("stage 6 (0199, layer 3): an FX track's gate and blend and a switched-off plug-in's delay are processors of Kalibre's own in the engine's graph")
{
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

namespace
{
// Either side's decibels and smoothed level after the same random targets, ramps and jumps:
// a line a thousand values, their bits. Kept a file per system (decibels are a power: each
// system's maths library rounds its last bit its own way).
struct OwnLevels
{
    template <typename T> static T gain (T db) { return kf::audio::decibelsToGain (db); }
    template <typename T> static T gain (T db, T floor) { return kf::audio::decibelsToGain (db, floor); }
    template <typename T> using Smoothed = kf::audio::Smoothed<T>;
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceLevels
{
    template <typename T> static T gain (T db) { return juce::Decibels::decibelsToGain (db); }
    template <typename T> static T gain (T db, T floor) { return juce::Decibels::decibelsToGain (db, floor); }
    template <typename T> using Smoothed = juce::SmoothedValue<T>;
};
#endif

template <typename Side, typename T>
std::vector<std::string> levelLines (unsigned seed)
{
    auto bitsOf = [] (auto v) { return std::string ((const char*) &v, sizeof (v)); };
    std::mt19937 rng (seed);
    std::vector<std::string> out;
    std::string line;
    for (int i = 0; i < 20000; ++i)
    {
        const T db = (T) ((int) (rng() % 30001) - 20000) / (T) 137;
        line += bitsOf (Side::gain (db)) + bitsOf (Side::gain (db, (T) -60));
        if (i % 1000 == 999) { out.push_back (line); line.clear(); }
    }
    typename Side::template Smoothed<T> smoothed;
    for (int i = 0; i < 20000; ++i)
    {
        const T v = (T) ((int) (rng() % 4001) - 2000) / (T) 1013;
        switch (rng() % 8)
        {
            case 0: { const double rate = 8000.0 * (1 + rng() % 24); const double secs = (double) (rng() % 50) / 1000.0; smoothed.reset (rate, secs); break; }
            case 1: { const int n = (int) (rng() % 40); smoothed.reset (n); break; }
            case 2: smoothed.setCurrentAndTargetValue (v); break;
            case 3: { const T same = smoothed.getTargetValue(); smoothed.setTargetValue (same); break; }
            default: smoothed.setTargetValue (v); break;
        }
        for (int k = (int) (rng() % 50); k > 0; --k) line += bitsOf (smoothed.getNextValue());
        line += (smoothed.isSmoothing() ? "s" : "-") + bitsOf (smoothed.getCurrentValue()) + bitsOf (smoothed.getTargetValue());
        if (i % 1000 == 999) { out.push_back (line); line.clear(); }
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre's own decibels and smoothed level give JUCE's values to the last bit, after the same random targets, ramps and jumps, in float and double")
{
    std::vector<std::string> ours, juces;
    for (auto lines : { levelLines<OwnLevels, float> (1), levelLines<OwnLevels, double> (2) }) ours.insert (ours.end(), lines.begin(), lines.end());
   #if KALIBRE_TESTS_ASK_JUCE
    for (auto lines : { levelLines<JuceLevels, float> (1), levelLines<JuceLevels, double> (2) }) juces.insert (juces.end(), lines.begin(), lines.end());
    refs::keepOnThisSystem ("juce-gone/levels", juces);
   #endif
    CHECK_EQ (refs::differingOnThisSystem ("juce-gone/levels", ours, juces), 0);
}

TEST ("stage 6 (0199, layer 3): a track's fader, a send's level and the metronome are processors of Kalibre's own in the engine's graph")
{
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

namespace
{
// Either side's parameters (kf::audio's, JUCE's), made and asked the same way. Texts to read
// back are made with Kalibre's own words for numbers (JUCE's String's, proven in the text
// tests) and given to each side as its own text.
struct OwnParameters
{
    using Range = kf::audio::Range<float>;
    using Base = kf::audio::Parameter;
    using Float = kf::audio::ParameterFloat;
    using Bool = kf::audio::ParameterBool;
    using Choice = kf::audio::ParameterChoice;
    using Int = kf::audio::ParameterInt;
    static std::unique_ptr<Float> knob (float start, float end, float def) { return std::make_unique<Float> ("k", 1, "Knob", start, end, def); }
    static std::unique_ptr<Float> knob (const Range& r, float def) { return std::make_unique<Float> ("k", 1, "Knob", r, def, kf::audio::ParameterAttributes { "dB" }); }
    static std::unique_ptr<Bool> boolean (bool def) { return std::make_unique<Bool> ("b", 1, "Switch", def); }
    static std::unique_ptr<Choice> choice (const std::vector<std::string>& words, int def)
    {
        std::vector<kf::String> own;
        for (auto& w : words) own.push_back (kf::String (w));
        return std::make_unique<Choice> ("c", 1, "Choice", own, def);
    }
    static std::unique_ptr<Int> whole (int lo, int hi, int def) { return std::make_unique<Int> ("i", 1, "Number", lo, hi, def); }
    static Base& base (Base& p) { return p; }
    static const Base& base (const Base& p) { return p; }
    static std::string words (const kf::String& s) { return s.toStdString(); }
    static float forText (const Base& p, const std::string& t) { return p.getValueForText (kf::String (t)); }
    static std::string all (const Base& p) { std::string out; for (auto& w : p.getAllValueStrings()) out += w.toStdString() + "|"; return out; }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceParameters
{
    using Range = juce::NormalisableRange<float>;
    using Base = juce::AudioProcessorParameter;
    using Float = juce::AudioParameterFloat;
    using Bool = juce::AudioParameterBool;
    using Choice = juce::AudioParameterChoice;
    using Int = juce::AudioParameterInt;
    static std::unique_ptr<Float> knob (float start, float end, float def) { return std::make_unique<Float> (juce::ParameterID { "k", 1 }, "Knob", start, end, def); }
    static std::unique_ptr<Float> knob (const Range& r, float def)
    {
        return std::make_unique<Float> (juce::ParameterID { "k", 1 }, "Knob", r, def, juce::AudioParameterFloatAttributes().withLabel ("dB"));
    }
    static std::unique_ptr<Bool> boolean (bool def) { return std::make_unique<Bool> (juce::ParameterID { "b", 1 }, "Switch", def); }
    static std::unique_ptr<Choice> choice (const std::vector<std::string>& words, int def)
    {
        juce::StringArray all;
        for (auto& w : words) all.add (juce::String::fromUTF8 (w.c_str()));
        return std::make_unique<Choice> (juce::ParameterID { "c", 1 }, "Choice", all, def);
    }
    static std::unique_ptr<Int> whole (int lo, int hi, int def) { return std::make_unique<Int> (juce::ParameterID { "i", 1 }, "Number", lo, hi, def); }
    static Base& base (Base& p) { return p; }
    static const Base& base (const Base& p) { return p; }
    static std::string words (const juce::String& s) { return s.toStdString(); }
    static float forText (const Base& p, const std::string& t) { return p.getValueForText (juce::String::fromUTF8 (t.c_str())); }
    static std::string all (const Base& p) { std::string out; for (auto& w : p.getAllValueStrings()) out += w.toStdString() + "|"; return out; }
};
#endif

// The same ranges, knobs, switches, choices and whole numbers made by chance on either side:
// a line each, every answer (numbers by their bits).
template <typename Side>
std::vector<std::string> parameterLines()
{
    std::mt19937 rng (11);
    auto uniform = [&] { return (float) (rng() % 1000001) / 1000000.0f; };
    auto bits = [] (auto v) { return std::string ((const char*) &v, sizeof (v)); };
    // Texts to read back: numbers, words, nonsense.
    auto someText = [&] (float near) -> std::string
    {
        switch (rng() % 6)
        {
            case 0: return kf::String (near, (int) (rng() % 4)).toStdString();
            case 1: return kf::String ((int) std::lround (near)).toStdString();
            case 2: return std::vector<std::string> { "on", "Off", "YES", "no", "true", "False", "2", "3", "4", "x", "" }[rng() % 11];
            case 3: return (kf::String (near) + " dB").toStdString();
            case 4: return "-" + kf::String (uniform() * 100.0f, 2).toStdString();
            default: return kf::String (uniform(), 5).toStdString();
        }
    };
    std::vector<std::string> out;

    // Ranges on their own.
    for (int i = 0; i < 3000; ++i)
    {
        std::string line = "range ";
        const float start = (float) ((int) (rng() % 2001) - 1000) / 10.0f, end = start + 0.5f + uniform() * 500.0f;
        const float interval = rng() % 3 == 0 ? 0.0f : std::vector<float> { 0.001f, 0.01f, 0.1f, 0.25f, 1.0f, 5.0f }[rng() % 6];
        const float skew = rng() % 2 ? 1.0f : 0.2f + uniform() * 3.0f;
        const bool symmetric = rng() % 4 == 0;
        typename Side::Range range (start, end, interval, skew, symmetric);
        for (int k = 0; k < 10; ++k)
        {
            const float p = uniform(), v = start + (end - start) * (uniform() * 1.2f - 0.1f);
            line += bits (range.convertFrom0to1 (p)) + bits (range.convertTo0to1 (std::clamp (v, start, end))) + bits (range.snapToLegalValue (v));
        }
        if (rng() % 5 == 0)
        {
            const float centre = start + (end - start) * (0.05f + 0.9f * uniform());
            range.setSkewForCentre (centre);
            line += bits (range.skew) + bits (range.convertFrom0to1 (0.3f));
        }
        out.push_back (line);
    }

    // Knobs.
    for (int i = 0; i < 1500; ++i)
    {
        std::string line = "knob ";
        const float start = (float) ((int) (rng() % 2001) - 1000) / 10.0f, end = start + 0.5f + uniform() * 500.0f;
        const float interval = rng() % 3 == 0 ? 0.0f : std::vector<float> { 0.001f, 0.01f, 0.1f, 0.25f, 1.0f, 5.0f, 0.05f }[rng() % 7];
        const float skew = rng() % 2 ? 1.0f : 0.2f + uniform() * 3.0f;
        const float def = start + (end - start) * uniform();
        auto knob = rng() % 4 == 0 ? Side::knob (start, end, def) : Side::knob (typename Side::Range (start, end, interval, skew), def);
        auto& base = Side::base (*knob);
        line += bits (base.getDefaultValue()) + bits (base.getValue()) + std::to_string (base.getNumSteps()) + (base.isDiscrete() ? "d" : "c")
              + Side::words (knob->getLabel());
        for (int k = 0; k < 8; ++k)
        {
            const float p = uniform();
            base.setValue (p);
            line += bits (knob->get()) + bits (base.getValue());
            const int length = (int) (rng() % 4) * 3;
            line += "'" + Side::words (base.getText (p, length)) + "'";
            const auto text = someText (knob->get());
            line += bits (Side::forText (base, text));
            const float to = start + (end - start) * uniform();
            *knob = to;
            line += bits (knob->get());
        }
        out.push_back (line);
    }

    // Switches, choices, whole numbers.
    for (int i = 0; i < 500; ++i)
    {
        std::string line = "switch, choice and number ";
        auto boolean = Side::boolean (rng() % 2 == 0);
        std::vector<std::string> words;
        for (int n = 2 + (int) (rng() % 6), k = 0; k < n; ++k) words.push_back (std::to_string (k + 2) + (k % 2 ? " Bands" : ""));
        const int choiceDefault = (int) (rng() % (unsigned) words.size());
        auto choice = Side::choice (words, choiceDefault);
        const int lo = (int) (rng() % 200) - 100, hi = lo + 1 + (int) (rng() % 300), intDefault = lo + (int) (rng() % (unsigned) (hi - lo + 1));
        auto whole = Side::whole (lo, hi, intDefault);
        auto said = [&] (const typename Side::Base& t)
        {
            line += bits (t.getValue()) + bits (t.getDefaultValue()) + std::to_string (t.getNumSteps()) + (t.isDiscrete() ? "d" : "c") + (t.isBoolean() ? "b" : "-");
            const float p = uniform();
            const int length = (int) (rng() % 3) * 2;
            line += "'" + Side::words (t.getText (p, length)) + "'";
            const auto text = someText (p * 10.0f);
            line += bits (Side::forText (t, text)) + Side::all (t);
        };
        for (int k = 0; k < 6; ++k)
        {
            const float p = uniform();
            Side::base (*boolean).setValue (p);
            Side::base (*choice).setValue (p);
            Side::base (*whole).setValue (p);
            line += (boolean->get() ? "on " : "off ") + std::to_string (choice->getIndex()) + " " + std::to_string (whole->get()) + " "
                  + Side::words (choice->getCurrentChoiceName());
            said (Side::base (*boolean));
            said (Side::base (*choice));
            said (Side::base (*whole));
            const int idx = (int) (rng() % (unsigned) (words.size() + 2)) - 1;
            *choice = idx;
            const int n = lo - 5 + (int) (rng() % (unsigned) (hi - lo + 11));
            *whole = n;
            line += " " + std::to_string (choice->getIndex()) + " " + std::to_string (whole->get());
        }
        out.push_back (line);
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre's own parameters give JUCE's values, steps and words: ranges with intervals and skews, knobs, switches, choices and whole numbers, on values and words made by chance")
{
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = parameterLines<JuceParameters>();
    refs::keepOnThisSystem ("juce-gone/parameters", juces);   // (a skew is a power: per system)
   #endif
    const int apart = refs::differingOnThisSystem ("juce-gone/parameters", parameterLines<OwnParameters>(), juces);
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

#if KALIBRE_TESTS_ASK_JUCE
struct Said : juce::AudioProcessorParameter::Listener, kf::audio::Parameter::Listener
{
    std::vector<std::string> log;
    void parameterValueChanged (int i, float v) override { log.push_back ("value " + std::to_string (i) + " " + std::to_string (v)); }
    void parameterGestureChanged (int i, bool on) override { log.push_back ("gesture " + std::to_string (i) + (on ? " on" : " off")); }
};
#endif
} // namespace

// What the tests' view of a device for JUCE shows JUCE (OwnProcessor, gone with JUCE in step e).
#if KALIBRE_TESTS_ASK_JUCE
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
#endif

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
        auto* held = p.get();
        if (held == nullptr) std::printf ("    %s is still JUCE's\n", id);
        CHECK (held != nullptr);
        const auto d = p->getPluginDescription();
        CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
        CHECK_EQ (d.name, p->getName());
    }
}

#include "NoteSplitter.h"

namespace
{
struct StillHead : kf::audio::PlayHead
{
    bool playing = true;
    std::optional<kf::audio::Position> getPosition() const override
    {
        kf::audio::Position p;
        p.playing = playing;
        p.bpm = 120.0;
        p.ppq = 4.0;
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
    const auto d = p->getPluginDescription();
    CHECK_EQ (d.name, kf::String ("Note Splitter"));
    CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, kf::String ("note-splitter"));
    CHECK_EQ (d.category, kf::String ("MIDI Effect"));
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
    kf::audio::Buffer<float> audio (0, 256);
    kf::midi::Buffer midi;
    midi.addEvent (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100), 0);
    midi.addEvent (kf::midi::Message::noteOn (1, 64, (std::uint8_t) 100), 0);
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
        const bool own = p.get() != nullptr;
        if (! own) std::printf ("    %s is still JUCE's\n", s.name);
        CHECK (own);
        CHECK_EQ (jsfxIdOf (*p), kf::String (s.id));
        CHECK_EQ (jsfxLoadError (*p), kf::String());
        const auto d = p->getPluginDescription();
        CHECK_EQ (d.name, kf::String (s.name));
        CHECK_EQ (d.descriptiveName, kf::String (s.name));
        CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
        CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
        CHECK_EQ (d.fileOrIdentifier, kf::String ("jsfx:") + s.id);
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
            CHECK (q->getParameterID().startsWith ("slider"));
        }
        if (params.empty()) continue;
        // A slider moved in its own units, then the settings kept and given to another.
        double v = 0, lo = 0, hi = 0;
        CHECK (jsfxSliderValue (*params[0], v, lo, hi));
        const double want = lo + (hi - lo) * 0.25;
        CHECK (setJsfxSlider (*params[0], want));
        const auto kept = p->getStateInformation();
        testing::Made back = makeJsfx (jsfxRef (s));
        back->setStateInformation (kept.data(), (int) kept.size());
        double got = 0;
        CHECK (jsfxSliderValue (*back->getParameters()[0], got, lo, hi));
        CHECK_EQ (back->getParameters()[0]->getValue(), params[0]->getValue());
        CHECK_EQ (back->getParameters()[0]->getText (back->getParameters()[0]->getValue(), 100), params[0]->getText (params[0]->getValue(), 100));
        double was = 0;
        jsfxSliderValue (*params[0], was, lo, hi);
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
    const auto d = p->getPluginDescription();
    CHECK_EQ (d.name, kf::String ("Kalibre Drums"));
    CHECK_EQ (d.descriptiveName, kf::String ("Kalibre Drums: a kit of samples and plug-ins, and a step pattern"));
    CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, kf::String ("drums"));
    CHECK (d.isInstrument);
    CHECK_EQ (d.numInputChannels, 0);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    CHECK_EQ (p->getTailLengthSeconds(), 2.0);
    CHECK (testing::hasWindow (*p));

    // A kit changed: told as a device's own settings changing, as the engine listens for.
    struct Hears : DeviceInstance::Listener
    {
        int settings = 0;
        void audioProcessorParameterChanged (DeviceInstance*, int, float) override {}
        void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails& d) override { if (d.nonParameterStateChanged) ++settings; }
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
    const auto d = p->getPluginDescription();
    CHECK_EQ (d.name, kf::String ("Drum Pads"));
    CHECK_EQ (d.descriptiveName, kf::String ("Drum Pads: 128 pads of samples and plug-ins"));
    CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, kf::String ("drum-pads"));
    CHECK (d.isInstrument);
    CHECK_EQ (d.numInputChannels, 0);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    CHECK_EQ (p->getTailLengthSeconds(), 2.0);
    CHECK (testing::hasWindow (*p));
    struct Hears : DeviceInstance::Listener
    {
        int settings = 0;
        void audioProcessorParameterChanged (DeviceInstance*, int, float) override {}
        void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails& c) override { if (c.nonParameterStateChanged) ++settings; }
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
    const auto d = p->getPluginDescription();
    CHECK_EQ (d.name, kf::String ("Clip Launcher"));
    CHECK_EQ (d.descriptiveName, kf::String ("Clip Launcher: clips that play in time with the song"));
    CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, kf::String ("clip-launcher"));
    CHECK (d.isInstrument);
    CHECK_EQ (d.numInputChannels, 0);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    CHECK (testing::hasWindow (*p));
}

#include "BuiltinInstruments.h"
#include "Base64.h"
#include "Files.h"

namespace
{
// What a host, the automation lanes and a saved song see of an instrument, as one
// number: every parameter's id, name, unit, steps and words at five places, its
// presets, and the settings it saves when new (FNV-1a, the same on every system).
// `ranges`: a ranged parameter's range too (off for a device whose parameters
// weren't JUCE's ranged kind: their stand-ins are, with the same 0 to 1).
kf::String seenFromOutside (kal::DeviceInstance& p, bool ranges = true)
{
    kf::String s;
    for (auto* q : p.getParameters())
    {
        auto* r = ranges ? dynamic_cast<kf::audio::RangedParameter*> (q) : nullptr;
        s << (r ? r->getParameterID() : ranges ? kf::String ("?") : q->getParameterID()) << "|" << q->getName (64) << "|" << q->getLabel() << "|" << q->getNumSteps() << "|"
          << (int) q->isDiscrete() << (int) q->isBoolean() << (int) q->isAutomatable() << "|" << q->getDefaultValue() << "|";
        for (float v : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f }) s << q->getText (v, 64) << ";" << q->getValueForText (q->getText (v, 64)) << ";";
        if (r) s << r->convertFrom0to1 (0.3f) << ";" << r->convertTo0to1 (r->convertFrom0to1 (0.6f));
        s << "\n";
    }
    s << p.getNumPrograms() << ":";
    for (int i = 0; i < p.getNumPrograms(); ++i) s << p.getProgramName (i) << ",";
    const auto state = p.getStateInformation();
    s << "\n" << kf::base64::blockToText (state.data(), state.size());
    return s;
}

// A zero written with a minus ("-0.00") as a plain one: the same arithmetic lands a hair
// below zero on the Mac and on it elsewhere (CI run 49302022536), which isn't Kalibre's.
kf::String unsignedZeros (const kf::String& s)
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
    return kf::String (out);
}

std::uint64_t fnv (const kf::String& s)
{
    std::uint64_t h = 1469598103934665603ull;
    for (auto c : s.toStdString()) { h ^= (unsigned char) c; h *= 1099511628211ull; }
    return h;
}
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre Synth, Kalibre Sampler and Trombolese are processors of Kalibre's own, seen from outside as before: knobs, words, presets, saved settings")
{
    using namespace kal;
    PluginManager plugins;
    struct Want { PluginRef ref; const char* name; const char* id; double tail; std::uint64_t seen; };
    for (const auto& w : { Want { synthRef(), "Kalibre Synth", "synth", 4.0, 11765857356300605185ull },
                           Want { samplerRef(), "Kalibre Sampler", "sampler", 4.0, 15021244687168419863ull },
                           Want { tromboleseRef(), "Trombolese", "trombolese", 1.0, 2106405044829824853ull } })
    {
        testing::Made p = makeBuiltIn (w.ref, plugins);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        CHECK (kfOf<BuiltinInstrument> (p.get()) != nullptr);
        const auto d = p->getPluginDescription();
        CHECK_EQ (d.name, kf::String (w.name));
        CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
        CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
        CHECK_EQ (d.fileOrIdentifier, kf::String (w.id));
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
        if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) kf::File (to).getChildFile (kf::String (w.id) + ".txt").replaceWithText (text);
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
    struct Want { PluginRef ref; const char* name; const char* id; std::uint64_t seen; };
    for (const auto& w : { Want { multibandRef(), "Multiband", "multiband", 9857894980051025878ull },
                           Want { stereoSplitRef(), "Stereo Split", "stereo-split", 14992647595046168680ull } })
    {
        testing::Made p = makeBuiltIn (w.ref, plugins);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        CHECK (kfOf<SplitProcessor> (p.get()) != nullptr);
        const auto d = p->getPluginDescription();
        CHECK_EQ (d.name, kf::String (w.name));
        CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
        CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
        CHECK_EQ (d.fileOrIdentifier, kf::String (w.id));
        CHECK_EQ (d.category, kf::String ("Effect"));
        CHECK (! d.isInstrument);
        CHECK_EQ (d.numInputChannels, 2);
        CHECK_EQ (d.numOutputChannels, 2);
        CHECK (! p->acceptsMidi());
        CHECK (! p->producesMidi());
        CHECK (testing::hasWindow (*p));
        const auto text = seenFromOutside (*p);
        if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) kf::File (to).getChildFile (kf::String (w.id) + ".txt").replaceWithText (text);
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
    const auto d = p->getPluginDescription();
    CHECK_EQ (d.name, kf::String ("Container"));
    CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, kf::String ("container"));
    CHECK_EQ (d.category, kf::String ("Effect"));
    CHECK (! d.isInstrument);
    CHECK_EQ (d.numInputChannels, 2);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (! p->acceptsMidi());
    CHECK (testing::hasWindow (*p));
    const auto text = unsignedZeros (seenFromOutside (*p));
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) kf::File (to).getChildFile ("container.txt").replaceWithText (text);
    if (fnv (text) != 10229945007157401019ull) std::printf ("  the Container, as seen here:\n%s\n", text.toRawUTF8());
    CHECK_EQ (fnv (text), (std::uint64_t) 10229945007157401019ull);   // recorded from JUCE's (zeros unsigned)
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
    const auto d = p->getPluginDescription();
    CHECK_EQ (d.name, kf::String ("X/Y Morph"));
    CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, kf::String ("xy-morph"));
    CHECK_EQ (d.category, kf::String ("Effect"));
    CHECK_EQ (d.numInputChannels, 2);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    CHECK_EQ (p->getTailLengthSeconds(), 2.0);
    CHECK (testing::hasWindow (*p));
    const auto text = seenFromOutside (*p, false);
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) kf::File (to).getChildFile ("xy-morph.txt").replaceWithText (text);
    CHECK_EQ (fnv (text), (std::uint64_t) 16833319288560209009ull);   // recorded from JUCE's
}

TEST ("stage 6 (0199, layer 3): the tests' arpeggiator and sloppy library are processors of Kalibre's own, as they were: a MIDI effect, and an instrument")
{
    using namespace kal;
    PluginManager pm;
    auto make = [&] (const char* id) { PluginRef r; r.format = "Kalibre"; r.identifier = id; return testing::Made (makeBuiltIn (r, pm)); };
    auto arp = make ("test-arp"), sloppy = make ("test-sloppy");
    CHECK (arp != nullptr && sloppy != nullptr);
    if (arp == nullptr || sloppy == nullptr) return;
    CHECK (arp.get() != nullptr);
    CHECK (sloppy.get() != nullptr);
    CHECK_EQ (arp->getName(), kf::String ("Arp Test"));
    CHECK (arp->isMidiEffect() && arp->acceptsMidi() && arp->producesMidi());
    CHECK_EQ (sloppy->getName(), kf::String ("Sloppy Library Test"));
    const auto d = sloppy->getPluginDescription();
    CHECK (d.isInstrument);
    CHECK_EQ (sloppy->getTailLengthSeconds(), 1.0);
    // The arpeggiator: a C5 every quarter second, a tenth long, whatever comes in.
    arp->setPlayConfigDetails (0, 0, 48000, 12000);
    arp->prepareToPlay (48000, 12000);
    kf::audio::Buffer<float> none (0, 12000);
    kf::midi::Buffer m;
    m.addEvent (kf::midi::Message::noteOn (1, 40, (std::uint8_t) 90), 5);
    arp->processBlock (none, m);
    std::vector<std::pair<int, bool>> got;
    for (const auto e : m) { const kf::midi::Message msg (e.data, e.numBytes); got.push_back ({ e.samplePosition, msg.isNoteOn() && msg.getNoteNumber() == 72 }); }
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
    const auto d = p->getPluginDescription();
    CHECK_EQ (d.name, kf::String ("Hardware Insert"));
    CHECK_EQ (d.pluginFormatName, kf::String ("Kalibre"));
    CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
    CHECK_EQ (d.fileOrIdentifier, kf::String ("hardware-insert"));
    CHECK (! d.isInstrument);
    CHECK_EQ (d.numInputChannels, 2);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK (! p->acceptsMidi());
    CHECK (testing::hasWindow (*p));
    {
        auto panel = testing::openedWindow (*p);   // its panel: the channels, Ping, the gain (in a window of Kalibre's own, 0199 layer 7, piece 8)
        CHECK (*panel);
    }
    const auto text = seenFromOutside (*p);
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) kf::File (to).getChildFile ("hardware-insert.txt").replaceWithText (text);
    CHECK_EQ (fnv (text), (std::uint64_t) 7350787396192633856ull);   // recorded from JUCE's
}

#include "LuaTool/LuaTool.h"

TEST ("stage 6 (0199, layer 3): the family's ReaImGui and gfx tools are processors of Kalibre's own, seen from outside as before: description, MIDI, settings saved")
{
    using namespace kal;
    kf::String text;
    int made = 0;
    for (const auto& spec : luaTools())
    {
        testing::Made p = makeLuaTool (luaToolRef (spec));
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        ++made;
        CHECK (p.get() != nullptr);
        CHECK_EQ (luaToolError (*p), kf::String());
        const auto d = p->getPluginDescription();
        text << d.name << "|" << d.descriptiveName << "|" << d.pluginFormatName << "|" << d.manufacturerName << "|" << d.fileOrIdentifier << "|"
             << d.category << "|" << (int) d.isInstrument << "|" << d.numInputChannels << d.numOutputChannels << "|"
             << (int) p->acceptsMidi() << (int) p->producesMidi() << (int) p->isMidiEffect() << (int) testing::hasWindow (*p) << "|"
             << p->getTotalNumInputChannels() << p->getTotalNumOutputChannels() << "|" << p->getTailLengthSeconds() << "\n"
             << seenFromOutside (*p);
    }
    CHECK_EQ (made, (int) luaTools().size());
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) kf::File (to).getChildFile ("lua-tools.txt").replaceWithText (text);
    CHECK_EQ (fnv (text), (std::uint64_t) 11100990506717367936ull);   // recorded from JUCE's
}

#include "Dsp.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_dsp/juce_dsp.h>
#endif
#include "Chance.h"   // the same numbers on every system
#include <algorithm>

namespace
{
std::string bitsOfFloats (const float* v, size_t n) { return std::string ((const char*) v, sizeof (float) * n); }
template <typename T> std::string bitsOf (T v) { return std::string ((const char*) &v, sizeof (v)); }

// Either side's Lagrange resampler at every speed, the end wrapped or read as silence, added
// with a gain, call after call: a line a speed and way, every sample and count of input used.
// Kept a file per system, as every answer of sums of floats here: a compiler may fuse a
// multiply and an add on one system and not on another.
template <typename Lagrange>
std::vector<std::string> lagrangeLines()
{
    std::mt19937 rng (7);
    kal::testing::Uniform<float> sample (-1.0f, 1.0f);
    std::vector<float> in (6000);
    for (auto& v : in) v = sample (rng);
    std::vector<std::string> out;
    for (double ratio : { 0.25, 0.5, 0.731, 1.0, 1.0001, 1.25, 44100.0 / 48000.0, 48000.0 / 44100.0, 2.0, 3.7 })
        for (int kind = 0; kind < 4; ++kind)
        {
            Lagrange lagrange;
            std::string line;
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
                std::vector<float> got ((size_t) numOut, 0.25f);
                int used = 0;
                if (kind == 3) used = lagrange.processAdding (ratio, at, got.data(), numOut, available, wrap, 0.7f);
                else if (uncounted) used = lagrange.process (ratio, at, got.data(), numOut);
                else used = lagrange.process (ratio, at, got.data(), numOut, available, wrap);
                line += bitsOfFloats (got.data(), got.size()) + " used " + std::to_string (used) + "|";
                at += kind == 0 ? std::min (used, left) : 0;
                if (call == 2) lagrange.reset();
            }
            out.push_back (line);
        }
    return out;
}
} // namespace

TEST ("stage 6 (0199 layer 7, piece 6, step 11): Kalibre's own Lagrange resampler gives JUCE's samples to the last bit: every speed, the end wrapped or read as silence, added with a gain, call after call")
{
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = lagrangeLines<juce::LagrangeInterpolator>();
    refs::keepOnThisSystem ("juce-gone/lagrange", juces);
   #endif
    const auto ours = lagrangeLines<kf::dsp::LagrangeInterpolator>();
    CHECK_EQ (ours.size(), (size_t) 40);
    CHECK_EQ (refs::differingOnThisSystem ("juce-gone/lagrange", ours, juces), 0);
}

namespace
{
// Either side's Linkwitz-Riley crossover, cutoffs moving: a line a round, every sample out.
struct OwnCrossover
{
    template <typename T> using Filter = kf::dsp::LinkwitzRiley<T>;
    template <typename T> static void setType (Filter<T>& f, int type) { f.setType ((typename Filter<T>::Type) type); }
    template <typename T> static void prepare (Filter<T>& f, double rate, int channels) { f.prepare (rate, channels); }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceCrossover
{
    template <typename T> using Filter = juce::dsp::LinkwitzRileyFilter<T>;
    template <typename T> static void setType (Filter<T>& f, int type) { f.setType ((juce::dsp::LinkwitzRileyFilterType) type); }
    template <typename T> static void prepare (Filter<T>& f, double rate, int channels) { f.prepare ({ rate, 512, (juce::uint32) channels }); }
};
#endif

template <typename Side, typename T>
std::vector<std::string> crossoverLines (unsigned seed)
{
    std::mt19937 rng (seed);
    std::vector<std::string> out;
    for (int round = 0; round < 60; ++round)
    {
        const double rate = 22050.0 * (1 + rng() % 8);
        const int channels = 1 + (int) (rng() % 3);
        typename Side::template Filter<T> filter;
        const int type = (int) (rng() % 3);
        Side::setType (filter, type);
        std::string line = bitsOf (filter.getCutoffFrequency());
        Side::prepare (filter, rate, channels);
        for (int block = 0; block < 20; ++block)
        {
            if (rng() % 3 == 0)
            {
                const T hz = (T) (20.0 + (double) (rng() % 100000) / 100000.0 * (rate * 0.45 - 20.0));
                filter.setCutoffFrequency (hz);
            }
            if (rng() % 17 == 0) filter.reset();
            const bool both = rng() % 2 == 0;
            for (int i = 0; i < 256; ++i)
                for (int ch = 0; ch < channels; ++ch)
                {
                    const T x = (T) ((int) (rng() % 20001) - 10000) / (T) 9973;
                    if (both)
                    {
                        T low, high;
                        filter.processSample (ch, x, low, high);
                        line += bitsOf (low) + bitsOf (high);
                    }
                    else line += bitsOf (filter.processSample (ch, x));
                }
        }
        out.push_back (line);
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre's own crossover filter gives JUCE's Linkwitz-Riley samples to the last bit: low, high, all-pass and both at once, cutoffs moving, in float and double")
{
    std::vector<std::string> ours, juces;
    for (auto lines : { crossoverLines<OwnCrossover, float> (3), crossoverLines<OwnCrossover, double> (4) }) ours.insert (ours.end(), lines.begin(), lines.end());
   #if KALIBRE_TESTS_ASK_JUCE
    for (auto lines : { crossoverLines<JuceCrossover, float> (3), crossoverLines<JuceCrossover, double> (4) }) juces.insert (juces.end(), lines.begin(), lines.end());
    refs::keepOnThisSystem ("juce-gone/crossover", juces);
   #endif
    CHECK_EQ (refs::differingOnThisSystem ("juce-gone/crossover", ours, juces), 0);
}

namespace
{
// Either side's FFT, every size from 1 to 8192: a line a size and round, each transform's
// numbers (the Mac's JUCE goes through Accelerate, as Kalibre's does there: per system).
struct OwnFft
{
    using FFT = kf::dsp::FFT;
    static void complex (FFT& f, const float* in, std::complex<float>* out, bool inverse) { f.perform (reinterpret_cast<const std::complex<float>*> (in), out, inverse); }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceFft
{
    using FFT = juce::dsp::FFT;
    static void complex (FFT& f, const float* in, std::complex<float>* out, bool inverse) { f.perform (reinterpret_cast<const juce::dsp::Complex<float>*> (in), out, inverse); }
};
#endif

template <typename Side>
std::vector<std::string> fftLines()
{
    std::mt19937 rng (5);
    std::vector<std::string> out;
    for (int order = 0; order <= 13; ++order)
    {
        const int n = 1 << order;
        typename Side::FFT fft (order);
        for (int round = 0; round < 4; ++round)
        {
            std::string line = "size " + std::to_string (fft.getSize()) + ": ";
            std::vector<float> in ((size_t) n * 2);
            for (auto& v : in) v = (float) ((int) (rng() % 20001) - 10000) / 7919.0f;
            for (bool inverse : { false, true })
            {
                std::vector<std::complex<float>> got ((size_t) n);
                Side::complex (fft, in.data(), got.data(), inverse);
                line += (inverse ? "complex back " : "complex forward ") + bitsOfFloats ((const float*) got.data(), (size_t) n * 2);
            }
            for (bool ignore : { false, true })
            {
                auto a = in;
                std::fill (a.begin() + n, a.end(), 0.0f);
                fft.performRealOnlyForwardTransform (a.data(), ignore);
                // (The half is n + 2 numbers, but no more than the buffer holds: size 1's is 2.)
                line += (ignore ? "real forward, half " : "real forward ") + bitsOfFloats (a.data(), (size_t) (ignore ? std::min (n + 2, n * 2) : n * 2));
                fft.performRealOnlyInverseTransform (a.data());
                line += "real back " + bitsOfFloats (a.data(), (size_t) n);
                auto c = in;
                std::fill (c.begin() + n, c.end(), 0.0f);
                fft.performFrequencyOnlyForwardTransform (c.data(), ignore);
                line += (ignore ? "magnitudes, half " : "magnitudes ") + bitsOfFloats (c.data(), (size_t) n * 2);
            }
            out.push_back (line);
        }
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 3): Kalibre's own FFT gives JUCE's results to the last bit: complex both ways, real forward and back, magnitudes, every size from 1 to 8192")
{
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = fftLines<JuceFft>();
    refs::keepOnThisSystem ("juce-gone/fft", juces);
   #endif
    CHECK_EQ (refs::differingOnThisSystem ("juce-gone/fft", fftLines<OwnFft>(), juces), 0);
}

TEST ("stage 6 (0199, layer 3): Kalibre's own mixed-radix FFT, used on Windows and Linux, agrees with JUCE's FFT here too, to a ten-thousandth of the loudest bin")
{
    // Against Kalibre's own FFT as it is on each system, which the test above holds to JUCE's
    // to the bit: on the Mac Accelerate's, as JUCE's there; elsewhere the mixed-radix one itself.
    std::mt19937 rng (6);
    double worst = 0;
    for (int order = 1; order <= 13; ++order)
    {
        const int n = 1 << order;
        kf::dsp::FFT juces (order);
        kf::dsp::FFT mine (order, true);
        std::vector<float> a ((size_t) n * 2), b;
        for (int i = 0; i < n; ++i) a[(size_t) i] = (float) ((int) (rng() % 20001) - 10000) / 7919.0f;
        b = a;
        juces.performRealOnlyForwardTransform (a.data());
        mine.performRealOnlyForwardTransform (b.data());
        float loudest = 1.0e-9f;
        for (auto v : a) loudest = std::max (loudest, std::abs (v));
        for (size_t i = 0; i < a.size(); ++i) worst = std::max (worst, (double) std::abs (a[i] - b[i]) / loudest);
        juces.performRealOnlyInverseTransform (a.data());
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
    kf::String text;
    for (const auto& ref : { multibandRef(), stereoSplitRef(), containerRef() })
    {
        testing::Made p = makeBuiltIn (ref, plugins);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        std::mt19937 rng (7);
        for (auto* q : p->getParameters()) q->setValue ((float) (rng() % 1001) / 1000.0f);
        p->setPlayConfigDetails (2, 2, 48000, 512);
        p->prepareToPlay (48000, 512);
        std::uint64_t h = 1469598103934665603ull;
        kf::audio::Buffer<float> b (2, 512);
        kf::midi::Buffer m;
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
        text << ref.identifier << " " << kf::String (h) << "\n";
    }
    if (auto* to = std::getenv ("KALIBRE_SEEN_TO")) kf::File (to).getChildFile ("dsp-sound.txt").replaceWithText (text);
    // Recorded with JUCE's crossover and FFT in the Mac's debug build, and only that build's
    // to hold it to: an optimised build, or another system's compiler, rounds the same sums
    // a little differently (CI's Mac, Windows and Linux, layer 3's run), with JUCE's as with
    // Kalibre's. There, the two tests above compare Kalibre's crossover and FFT with JUCE's
    // in the same program, which is what this one rests on.
   #if KF_MAC && KF_DEBUG
    CHECK_EQ (fnv (text), (std::uint64_t) 4395420263040138270ull);   // recorded with JUCE's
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
        auto seen = [] (DeviceInstance& p)
    {
        kf::String s;
        for (bool in : { true, false })
        {
            s << (in ? "in:" : " out:");
            for (int i = 0; i < p.getBusCount (in); ++i)
                s << " " << p.getBus (in, i)->getName() << "=" << p.getBus (in, i)->getNumberOfChannels()
                  << (p.getBus (in, i)->isEnabledByDefault() ? "" : "(off at first)");
        }
        return s;
    };
    CHECK_EQ (seen (*multi), kf::String ("in: out: Main=2 Aux=0(off at first)"));
    CHECK_EQ (seen (*side), kf::String ("in: In=2 Sidechain=0(off at first) out: Out=2"));
    CHECK_EQ (seen (*arp), kf::String ("in: out:"));

    // The layouts they take.
    auto l = multi->getBusesLayout();
    l.outputs[1] = 2;
    CHECK (multi->checkBusesLayoutSupported (l));
    l.outputs[1] = 1;
    CHECK (! multi->checkBusesLayoutSupported (l));
    l.outputs[1] = 2;
    CHECK (multi->setBusesLayout (l));
    auto s = side->getBusesLayout();
    s.inputs[1] = 2;
    CHECK (side->setBusesLayout (s));

    // What they play: the multi-output silence on its first pair, 0.25 on its second;
    // the sidechain its sidechain.
    multi->prepareToPlay (48000, 64);
    kf::audio::Buffer<float> b (4, 64);
    kf::midi::Buffer m;
    for (int ch = 0; ch < 4; ++ch) for (int i = 0; i < 64; ++i) b.setSample (ch, i, 0.9f);
    multi->processBlock (b, m);
    CHECK (b.getSample (0, 10) == 0.0f && b.getSample (1, 63) == 0.0f && b.getSample (2, 0) == 0.25f && b.getSample (3, 63) == 0.25f);
    side->prepareToPlay (48000, 64);
    for (int ch = 0; ch < 4; ++ch) for (int i = 0; i < 64; ++i) b.setSample (ch, i, (float) (ch + 1) / 10.0f + (float) i / 1000.0f);
    side->processBlock (b, m);
    CHECK (b.getSample (0, 5) == 0.3f + 0.005f && b.getSample (1, 7) == 0.4f + 0.007f);
}

#include "PluginDescription.h"
#include "PluginList.h"
#include "PluginManager.h"
#include "Answers.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "OwnPlugins.h"
#endif

namespace
{
// A description made by chance, as plain values, to make both sides' from.
struct Made
{
    std::string name, descriptiveName, format, category, manufacturer, version, file;
    std::int64_t modified = 0, updated = 0;
    int deprecatedUid = 0, uniqueId = 0, ins = 0, outs = 0;
    bool instrument = false, shared = false, ara = false;

    kf::plugins::Description own() const
    {
        kf::plugins::Description d;
        d.name = kf::String (name);
        d.descriptiveName = kf::String (descriptiveName);
        d.pluginFormatName = kf::String (format);
        d.category = kf::String (category);
        d.manufacturerName = kf::String (manufacturer);
        d.version = kf::String (version);
        d.fileOrIdentifier = kf::String (file);
        d.lastFileModTime = modified;
        d.lastInfoUpdateTime = updated;
        d.deprecatedUid = deprecatedUid;
        d.uniqueId = uniqueId;
        d.isInstrument = instrument;
        d.numInputChannels = ins;
        d.numOutputChannels = outs;
        d.hasSharedContainer = shared;
        d.hasARAExtension = ara;
        return d;
    }
   #if KALIBRE_TESTS_ASK_JUCE
    juce::PluginDescription juces() const
    {
        juce::PluginDescription d;
        d.name = juce::String::fromUTF8 (name.c_str());
        d.descriptiveName = juce::String::fromUTF8 (descriptiveName.c_str());
        d.pluginFormatName = juce::String::fromUTF8 (format.c_str());
        d.category = juce::String::fromUTF8 (category.c_str());
        d.manufacturerName = juce::String::fromUTF8 (manufacturer.c_str());
        d.version = juce::String::fromUTF8 (version.c_str());
        d.fileOrIdentifier = juce::String::fromUTF8 (file.c_str());
        d.lastFileModTime = juce::Time (modified);
        d.lastInfoUpdateTime = juce::Time (updated);
        d.deprecatedUid = deprecatedUid;
        d.uniqueId = uniqueId;
        d.isInstrument = instrument;
        d.numInputChannels = ins;
        d.numOutputChannels = outs;
        d.hasSharedContainer = shared;
        d.hasARAExtension = ara;
        return d;
    }
   #endif
};
std::string said (const kf::String& s) { return s.toStdString(); }
#if KALIBRE_TESTS_ASK_JUCE
std::string said (const juce::String& s) { return s.toStdString(); }
#endif
} // namespace

TEST ("stage 6 (0199, layer 4): Kalibre's own plug-in description gives JUCE's identifier, duplicates, matches and saved XML, and reads JUCE's back, on descriptions made by chance")
{
    refs::Answers k ("juce-gone/plugin-descriptions");
    std::mt19937 rng (8);
    auto word = [&]
    {
        static const char* parts[] { "Serum", "Kontakt 8", "Pro-Q 4", "ValhallaRoom", "Ünïcödé Ⓡ", "SINE Player", "a&b<c>\"d'", "", " spaced ", "Été", "日本語" };
        std::string s = parts[rng() % std::size (parts)];
        if (rng() % 3 == 0) s += std::to_string ((int) (rng() % 1000));
        return s;
    };
    int apart = 0;
    for (int i = 0; i < 2000; ++i)
    {
        Made m;
        m.name = word();
        m.descriptiveName = rng() % 2 ? m.name : word();
        static const char* formats[] { "VST3", "AudioUnit", "CLAP", "LV2", "LADSPA", "Kalibre" };
        m.format = formats[rng() % std::size (formats)];
        m.category = word();
        m.manufacturer = word();
        const auto major = (int) (rng() % 10);
        const auto minor = (int) (rng() % 20);
        m.version = std::to_string (major) + "." + std::to_string (minor);
        m.file = "/Library/Audio/Plug-Ins/" + word() + ".vst3";
        const auto seconds = (std::int64_t) rng();
        m.modified = seconds * 1000 + (std::int64_t) (rng() % 1000);
        m.updated = (std::int64_t) rng() * 997;
        m.deprecatedUid = (int) rng();
        m.uniqueId = rng() % 4 == 0 ? 0 : (int) rng();
        m.instrument = rng() % 2;
        m.ins = (int) (rng() % 9);
        m.outs = (int) (rng() % 9);
        m.shared = rng() % 5 == 0;
        m.ara = rng() % 7 == 0;

        const auto d = m.own();
       #if KALIBRE_TESTS_ASK_JUCE
        const auto j = m.juces();
       #endif
        k.same (said (d.createIdentifierString()) JUCES(, said (j.createIdentifierString())));
        k.same (said (d.createXml()->toString()) JUCES(, said (j.createXml()->toString())));
        // As songs keep it: on one line, without a header.
        k.same (said (d.createXml()->toString (kf::XmlElement::TextFormat().singleLine().withoutHeader()))
                JUCES(, said (j.createXml()->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()))));
        // Its own identifier and XML read back (JUCE's, as they're the same).
        if (! d.matchesIdentifierString (d.createIdentifierString())) ++apart;
        kf::plugins::Description back;
        auto x = kf::parseXML (d.createXml()->toString());
        if (x == nullptr || ! back.loadFromXml (*x) || ! (back == d)) ++apart;
       #if KALIBRE_TESTS_ASK_JUCE
        // JUCE's read by Kalibre's, and Kalibre's by JUCE's, while JUCE is here.
        if (! d.matchesIdentifierString (kal::own (j.createIdentifierString()))) ++apart;
        auto jx = kf::parseXML (kal::own (j.createXml()->toString()));
        if (jx == nullptr || ! back.loadFromXml (*jx) || ! (back == d)) ++apart;
        juce::PluginDescription forth;
        auto kx = juce::parseXML (kal::toJuce (d.createXml()->toString()));
        if (kx == nullptr || ! forth.loadFromXml (*kx) || ! (kal::own (forth) == d)) ++apart;
       #endif
        // Duplicates, as JUCE's says.
        const bool other = rng() % 2;
        auto d2 = d;
        if (other) d2.uniqueId ^= 1;
       #if KALIBRE_TESTS_ASK_JUCE
        auto j2 = j;
        if (other) j2.uniqueId ^= 1;
       #endif
        k.same (d2.isDuplicateOf (d) JUCES(, j2.isDuplicateOf (j)));
    }
    CHECK_EQ (apart, 0);
}

TEST ("stage 6 (0199, layer 4): Kalibre's own plug-in list keeps JUCE's order, finds, blocks, saves and reads as JUCE's, after adding, replacing and removing by chance; its watchers told once, later")
{
    refs::Answers k ("juce-gone/plugin-lists");
    std::mt19937 rng (9);
    auto make = [&]
    {
        Made d;
        const int file = (int) (rng() % 30);
        d.file = "/P/" + std::to_string (file) + ".vst3";
        d.uniqueId = (int) (rng() % 3);
        d.deprecatedUid = (int) (rng() % 2);
        d.name = "Plug " + std::to_string (file) + "." + std::to_string (d.uniqueId) + std::to_string (d.deprecatedUid);   // the same plug-in, the same name
        d.format = rng() % 2 ? "VST3" : "AudioUnit";
        d.manufacturer = "M" + std::to_string ((int) (rng() % 5));
        return d;
    };
   #if KALIBRE_TESTS_ASK_JUCE
    juce::KnownPluginList theirs;
   #endif
    kf::plugins::List mine;
    struct Watcher : kf::ChangeListener { int told = 0; void changeListenerCallback (kf::ChangeBroadcaster*) override { ++told; } } watcher;
    mine.addChangeListener (&watcher);
    auto found = [] (const auto& d) { return d == nullptr ? std::string ("none") : said (d->createXml()->toString()); };
    for (int i = 0; i < 3000; ++i)
    {
        const auto m = make();
        const auto d = m.own();
       #if KALIBRE_TESTS_ASK_JUCE
        const auto j = m.juces();
       #endif
        switch (rng() % 8)
        {
            case 0: case 1: case 2:
                k.same (mine.addType (d) JUCES(, theirs.addType (j)));
                break;
            case 3: mine.removeType (d); JUCES (theirs.removeType (j);) break;
            case 4: mine.addToBlacklist (d.fileOrIdentifier); JUCES (theirs.addToBlacklist (j.fileOrIdentifier);) break;
            case 5: mine.removeFromBlacklist (d.fileOrIdentifier); JUCES (theirs.removeFromBlacklist (j.fileOrIdentifier);) break;
            case 6:
                k.same (found (mine.getTypeForFile (d.fileOrIdentifier)) JUCES(, found (theirs.getTypeForFile (j.fileOrIdentifier))));
                k.same (found (mine.getTypeForIdentifierString (d.createIdentifierString())) JUCES(, found (theirs.getTypeForIdentifierString (j.createIdentifierString()))));
                break;
            default:
            {
                // Saved and read back, each by its own XML (JUCE's, as they're the same; while
                // JUCE is here Kalibre's reads JUCE's).
                auto x = mine.createXml()->toString();
               #if KALIBRE_TESTS_ASK_JUCE
                const auto theirsSaved = theirs.createXml()->toString();
                theirs.recreateFromXml (*juce::parseXML (theirsSaved));
                x = kal::own (theirsSaved);
               #endif
                mine.recreateFromXml (*kf::parseXML (x));
                break;
            }
        }
        // The list as it saves it: its order, every description and the blocked files.
        k.same (said (mine.createXml()->toString()) JUCES(, said (theirs.createXml()->toString())));
        k.same (mine.getNumTypes() JUCES(, theirs.getNumTypes()));
        k.same ((int) mine.getBlacklistedFiles().size() JUCES(, theirs.getBlacklistedFiles().size()));
    }
    // Told later, on the message thread, once for many changes.
    watcher.told = 0;
    mine.addType (make().own());
    mine.addToBlacklist ("/somewhere/else.vst3");
    CHECK_EQ (watcher.told, 0);
    kf::messages::runDispatchLoopUntil (50);
    CHECK_EQ (watcher.told, 1);
    mine.removeChangeListener (&watcher);
}

TEST ("stage 6 (0199, layer 4): the plug-in manager keeps its list in Kalibre's own; a list file JUCE's wrote is read and saved as JUCE's would have")
{
    CHECK ((std::is_same_v<std::decay_t<decltype (std::declval<kal::PluginManager&>().known())>, kf::plugins::List>));
    // The list file JUCE's wrote, and what JUCE's list saves having read it: kept whole.
    const kf::String wroteName = "juce-gone/plugin-manager-juce-wrote.xml", savesName = "juce-gone/plugin-manager-juce-saves.xml";
    std::mt19937 rng (10);
   #if KALIBRE_TESTS_ASK_JUCE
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
    const auto written = kal::own (theirs.createXml()->toString());
    juce::KnownPluginList expected;
    expected.recreateFromXml (*juce::parseXML (kal::toJuce (written)));
    const auto wouldSave = kal::own (expected.createXml()->toString());
    refs::keepText (wroteName, written);
    refs::keepText (savesName, wouldSave);
   #else
    const auto written = refs::kept (wroteName);
    const auto wouldSave = refs::kept (savesName);
   #endif
    const auto folder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("Kalibre list " + kf::String ((int) rng()));
    folder.createDirectory();
    CHECK (folder.getChildFile ("Plug-ins.xml").replaceWithText (written, false, false, nullptr));
    {
        kal::PluginManager pm (folder);
        CHECK_EQ (pm.known().getNumTypes(), 60);
        pm.save();
    }
    auto back = kf::parseXML (folder.getChildFile ("Plug-ins.xml").loadFileAsString());
    CHECK (back != nullptr);
    if (back != nullptr)
    {
        for (auto* name : { "KALIBRE_BLOCKED", "KALIBRE_TRAITS", "KALIBRE_FILED" })
            if (auto* e = back->getChildByName (name)) back->removeChildElement (e, true);
        // What JUCE's list would have saved, having read that file.
        CHECK (back->toString() == wouldSave);
    }
    folder.deleteRecursively();
}

#include "Vst3Host.h"
#include "AuHost.h"
#include "ClapFormat.h"

namespace
{
// A description as kept: on one line, the test's own paths named for what they are (they're
// this computer's), its file's time as how far it is from the file's own (a build makes the
// file anew), and when it was described left out.
std::string describedAs (kf::plugins::Description d, const std::vector<std::pair<kf::String, kf::String>>& paths)
{
    d.lastInfoUpdateTime = 0;
    std::string modified = "modified " + std::to_string (d.lastFileModTime);
    if (d.lastFileModTime != 0 && kf::File::isAbsolutePath (d.fileOrIdentifier))
        modified = "modified, from its file's time, " + std::to_string (d.lastFileModTime - kf::File (d.fileOrIdentifier).getLastModificationTime());
    else if (d.lastFileModTime != 0)
        modified = "modified (given)";
    d.lastFileModTime = 0;
    auto line = d.createXml()->toString (kf::XmlElement::TextFormat().singleLine()).toStdString();
    for (auto& [path, said] : paths)
        for (size_t at; ! path.isEmpty() && (at = line.find (path.toStdString())) != std::string::npos;)
            line.replace (at, path.toStdString().size(), said.toStdString());
    return line + " " + modified;
}
#if KALIBRE_TESTS_ASK_JUCE
// JUCE's description in JUCE's own words, as kept (JUCE's XML, not Kalibre's).
std::string describedAs (juce::PluginDescription d, const std::vector<std::pair<kf::String, kf::String>>& paths)
{
    d.lastInfoUpdateTime = juce::Time();
    const auto time = d.lastFileModTime.toMilliseconds();
    std::string modified = "modified " + std::to_string (time);
    if (time != 0 && juce::File::isAbsolutePath (d.fileOrIdentifier))
        modified = "modified, from its file's time, " + std::to_string (time - juce::File (d.fileOrIdentifier).getLastModificationTime().toMilliseconds());
    else if (time != 0)
        modified = "modified (given)";
    d.lastFileModTime = juce::Time();
    auto line = d.createXml()->toString (juce::XmlElement::TextFormat().singleLine()).toStdString();
    for (auto& [path, said] : paths)
        for (size_t at; ! path.isEmpty() && (at = line.find (path.toStdString())) != std::string::npos;)
            line.replace (at, path.toStdString().size(), said.toStdString());
    return line + " " + modified;
}
#endif
template <typename Description>
std::string describedAs (const std::vector<Description>& found, const std::vector<std::pair<kf::String, kf::String>>& paths)
{
    std::string out = std::to_string (found.size()) + " found";
    for (auto& d : found) out += "\n" + describedAs (d, paths);
    return out;
}

// A folder (a plug-in's bundle) copied whole, as JUCE's File::copyDirectoryTo copied it.
bool copiedFolder (const kf::File& from, const kf::File& to)
{
    if (! to.createDirectory()) return false;
    for (auto& f : from.findChildFiles (kf::File::findFilesAndDirectories, false))
        if (! (f.isDirectory() ? copiedFolder (f, to.getChildFile (f.getFileName())) : f.copyFileTo (to.getChildFile (f.getFileName()))))
            return false;
    return true;
}

// Two descriptions the same but for when they were made.
std::string whereApart (kf::plugins::Description mine, kf::plugins::Description theirs)
{
    mine.lastInfoUpdateTime = theirs.lastInfoUpdateTime = 0;
    if (mine == theirs) return {};
    return "Kalibre's: " + mine.createXml()->toString (kf::XmlElement::TextFormat().singleLine()).toStdString()
         + "\n    JUCE's:    " + theirs.createXml()->toString (kf::XmlElement::TextFormat().singleLine()).toStdString();
}

#if KALIBRE_TESTS_ASK_JUCE
// What JUCE's VST3 or Audio Unit scan says a file holds: as JUCE has them, and as Kalibre's.
std::vector<juce::PluginDescription> juceFound (juce::AudioPluginFormat& format, const kf::String& file)
{
    juce::OwnedArray<juce::PluginDescription> theirs;
    format.findAllTypesForFile (theirs, kal::toJuce (file));
    std::vector<juce::PluginDescription> out;
    for (auto* d : theirs) out.push_back (*d);
    return out;
}
std::vector<kf::plugins::Description> juceDescribed (juce::AudioPluginFormat& format, const kf::String& file)
{
    std::vector<kf::plugins::Description> out;
    for (auto& d : juceFound (format, file)) out.push_back (kal::own (d));
    return out;
}
#endif

// Kalibre's descriptions of a file and JUCE's, each line apart said.
int apartIn (const kf::String& file, const std::vector<kf::plugins::Description>& mine, const std::vector<kf::plugins::Description>& theirs)
{
    if (mine.size() != theirs.size() || theirs.empty())
    {
        std::printf ("  %s: %d found by Kalibre's, %d by JUCE's\n", file.toRawUTF8(), (int) mine.size(), (int) theirs.size());
        return 1;
    }
    int apart = 0;
    for (size_t i = 0; i < mine.size(); ++i)
        if (const auto why = whereApart (mine[i], theirs[i]); ! why.empty())
        {
            std::printf ("  %s\n    %s\n", file.toRawUTF8(), why.c_str());
            ++apart;
        }
    return apart;
}
} // namespace

TEST ("stage 6 (0199, layer 4): Kalibre's own VST3 scan finds and describes plug-ins as JUCE's: the test plug-ins from their moduleinfo.json and by loading them, ARA's too, and the .vst3 files in the usual folders")
{
    refs::Answers k ("juce-gone/vst3-scan");
   #if KALIBRE_TESTS_ASK_JUCE
    juce::VST3PluginFormat format;
   #endif
    int looked = 0;
    std::vector<std::pair<kf::String, kf::String>> files;   // a test plug-in, and what it's called in the kept answers
   #ifdef KALIBRE_TEST_VST3
    files.push_back ({ KALIBRE_TEST_VST3, "(the test VST3)" });
   #endif
   #ifdef KALIBRE_ARA_TEST_VST3
    files.push_back ({ KALIBRE_ARA_TEST_VST3, "(the ARA test VST3)" });
   #endif
    const auto temp = kf::File::getSpecialLocation (kf::File::tempDirectory);
    for (auto& [file, called] : files)
    {
        // As it is, from its moduleinfo.json.
        const std::vector<std::pair<kf::String, kf::String>> paths { { file, called }, { temp.getFullPathName(), "(temp)" } };
        const auto mine = kal::vst3::describe (file, true);
        k.same (describedAs (mine, paths) JUCES(, describedAs (juceFound (format, file), paths)));
       #if KALIBRE_TESTS_ASK_JUCE
        CHECK_EQ (apartIn (file, mine, juceDescribed (format, file)), 0);
       #endif
        // Without one: both load it and ask. A copy, so the built one keeps its own.
        const auto copy = temp.getChildFile ("Kalibre VST3 scan " + kf::String (looked++)).getChildFile (kf::File (file).getFileName());
        copy.getParentDirectory().deleteRecursively();
        copy.getParentDirectory().createDirectory();
        CHECK (copiedFolder (kf::File (file), copy));
        copy.getChildFile ("Contents/Resources/moduleinfo.json").deleteFile();
        copy.getChildFile ("Contents/moduleinfo.json").deleteFile();
        const std::vector<std::pair<kf::String, kf::String>> copied { { copy.getFullPathName(), called + " (a copy without its moduleinfo.json)" }, { temp.getFullPathName(), "(temp)" } };
        const auto loaded = kal::vst3::describe (copy.getFullPathName(), true);
        k.same (describedAs (loaded, copied) JUCES(, describedAs (juceFound (format, copy.getFullPathName()), copied)));
       #if KALIBRE_TESTS_ASK_JUCE
        CHECK_EQ (apartIn (copy.getFullPathName(), loaded, juceDescribed (format, copy.getFullPathName())), 0);
       #endif
        copy.getParentDirectory().deleteRecursively();
    }
    CHECK (looked > 0);

    // The .vst3 files in VST3_PATH and the usual folders (only listed: none is opened):
    // this computer's own, so asked of JUCE while it's here, not kept.
    const auto found = kal::vst3::findFiles();
    std::vector<kf::String> b (found.begin(), found.end());
    std::sort (b.begin(), b.end());
   #if KALIBRE_TESTS_ASK_JUCE
    {
        auto theirs = format.searchPathsForPlugins (format.getDefaultLocationsToSearch(), true, false);
        std::vector<kf::String> a;
        for (auto& f : theirs) a.push_back (kal::own (f));
        std::sort (a.begin(), a.end());
        if (a != b)
            for (auto& f : a) if (std::find (b.begin(), b.end(), f) == b.end()) std::printf ("  only JUCE's found %s\n", f.toRawUTF8());
        CHECK ((a == b));
        std::printf ("  %d .vst3 files found here, the same both ways\n", (int) b.size());
    }
   #endif

    // Those that come with a moduleinfo.json, described from it alone both ways: none is opened
    // (JUCE's reads that file first too, and opens a plug-in only when it has none or it's empty).
    int read = 0, readApart = 0;
    for (auto& f : b)
    {
        // None, empty or unreadable: JUCE's would open it, so it's left out here.
        const auto mine = kal::vst3::describeFromInfoFile (f);
        if (mine.empty()) continue;
        ++read;
       #if KALIBRE_TESTS_ASK_JUCE
        readApart += apartIn (f, kal::vst3::describe (f, true), juceDescribed (format, f));
       #endif
    }
    std::printf ("  %d of %d described from their moduleinfo.json, %d apart from JUCE's\n", read, (int) b.size(), readApart);
    CHECK_EQ (readApart, 0);
}

TEST ("stage 6 (0199, layer 4): Kalibre's own Audio Unit scan finds and describes them as JUCE's: every one the Mac knows listed, and the test plug-in's and the Mac's own described, the same")
{
   #if KF_MAC
    refs::Answers k ("juce-gone/au-scan");
    kf::plugins::Description registered;
    kf::String error;
   #ifdef KALIBRE_TEST_AU
    if (! kal::au::registerFile (kf::File (KALIBRE_TEST_AU), registered, error)) std::printf ("  the test AU: %s\n", error.toRawUTF8());
   #endif
   #if KALIBRE_TESTS_ASK_JUCE
    juce::AudioUnitPluginFormat format;
   #endif

    // The test plug-in, described by opening it: kept.
    CHECK (registered.fileOrIdentifier.isNotEmpty());
    if (registered.fileOrIdentifier.isNotEmpty())
    {
        const auto mine = kal::au::describe (registered.fileOrIdentifier);
        k.same (describedAs (mine, {}) JUCES(, describedAs (juceFound (format, registered.fileOrIdentifier), {})));
       #if KALIBRE_TESTS_ASK_JUCE
        CHECK_EQ (apartIn (registered.fileOrIdentifier, mine, juceDescribed (format, registered.fileOrIdentifier)), 0);
       #endif
    }

    // What this Mac has is its own: asked of JUCE while it's here, not kept.
    const auto all = kal::au::findIdentifiers (true);
    CHECK (all.size() > 1);
    CHECK (! kal::au::describe ("AudioUnit:Effects/aufx,dely,appl").empty());   // Apple's AUDelay, part of the system
   #if KALIBRE_TESTS_ASK_JUCE
    // Every one listed, with AUv3s and without (only listed: none is opened).
    for (bool withAUv3 : { true, false })
    {
        std::vector<kf::String> a, b;
        for (auto& id : format.searchPathsForPlugins ({}, true, withAUv3)) a.push_back (kal::own (id));
        for (auto& id : kal::au::findIdentifiers (withAUv3)) b.push_back (id);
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

    // Described by opening them: the Mac's own (Apple's, part of the system).
    std::vector<kf::String> opened;
    for (auto& id : format.searchPathsForPlugins ({}, true, false))
        if (id.endsWith (",appl")) opened.push_back (kal::own (id));
    int apart = 0;
    for (auto& id : opened) apart += apartIn (id, kal::au::describe (id), juceDescribed (format, id));
    std::printf ("  %d of Apple's described by opening them, %d apart\n", (int) opened.size(), apart);
    CHECK (opened.size() > 1);
    CHECK_EQ (apart, 0);
   #endif
   #endif
}

TEST ("stage 6 (0199, layer 4): the plug-in manager scans with Kalibre's own VST3 and Audio Unit scans: it looks at what JUCE's would, and the test plug-in and Apple's AUDelay come out of its helper as JUCE's describe them")
{
    refs::Answers k ("juce-gone/manager-scans");
    struct Seen
    {
        std::vector<kf::String> items;
        std::vector<kf::plugins::Description> types;
       #if KALIBRE_TESTS_ASK_JUCE
        std::vector<juce::PluginDescription> juceTypes;   // JUCE's, as JUCE has them
       #endif
    };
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
        const auto folder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("Kalibre own scan");
        folder.deleteRecursively();
        Seen seen;
        {
            kal::PluginManager pm (folder);
            for (auto& i : pm.wouldScan()) seen.items.push_back (i.format + " " + i.file + " " + i.name);
            bool finished = false;
            pm.rescan (files, [&] (float p, const kf::String&) { if (p >= 1.0f) finished = true; });
            const auto until = kf::time::nowMs() + 60000;
            while (! finished && kf::time::nowMs() < until)
                kf::messages::runDispatchLoopUntil (20);
            CHECK (finished);
            seen.types = pm.known().getTypes();
        }
        folder.deleteRecursively();
        return seen;
    };
   #if KALIBRE_TESTS_ASK_JUCE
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
                seen.items.push_back (kal::own (f->getName() + " " + id + " "
                                                + (juce::File::isAbsolutePath (id) ? juce::File (id).getFileNameWithoutExtension() : f->getNameOfPluginFromIdentifier (id))));
        for (auto& id : kal::clap::findFiles())
            seen.items.push_back ("CLAP " + id + " " + kf::File (id).getFileNameWithoutExtension());
        for (auto& [format, file] : files)
            for (auto& f : formats)
                if (kal::own (f->getName()) == format)
                    for (auto& d : juceFound (*f, file))
                    {
                        seen.types.push_back (kal::own (d));
                        seen.juceTypes.push_back (d);
                    }
        return seen;
    };
    auto juces = scanJuce();
   #endif
    auto mine = scanOwn();
    // The manager's list keeps its own order; JUCE's are as each file gave them.
    auto byIdentity = [] (std::vector<kf::plugins::Description>& v)
    {
        std::sort (v.begin(), v.end(), [] (const auto& a, const auto& b) { return a.createIdentifierString() < b.createIdentifierString(); });
    };
    byIdentity (mine.types);
    // The test plug-in, as the helper described it: kept (Apple's is the system's own, and
    // what would be looked at this computer's: those asked of JUCE while it's here).
    auto testPlugIns = [&] (const auto& types)
    {
        std::decay_t<decltype (types)> out;
        for (auto& d : types) if (d.pluginFormatName == "VST3") out.push_back (d);
        auto byName = [] (const auto& a, const auto& b) { return a.createIdentifierString() < b.createIdentifierString(); };
        std::sort (out.begin(), out.end(), byName);
        return out;
    };
    std::vector<std::pair<kf::String, kf::String>> paths;
   #ifdef KALIBRE_TEST_VST3
    paths.push_back ({ KALIBRE_TEST_VST3, "(the test VST3)" });
   #endif
   #if KALIBRE_TESTS_ASK_JUCE
    byIdentity (juces.types);
   #endif
    k.same (describedAs (testPlugIns (mine.types), paths) JUCES(, describedAs (testPlugIns (juces.juceTypes), paths)));
    CHECK (mine.types.size() >= 1);
   #if KF_MAC
    CHECK (std::any_of (mine.types.begin(), mine.types.end(), [] (const auto& d) { return d.pluginFormatName == "AudioUnit"; }));
   #endif
    std::printf ("  %d would be looked at\n", (int) mine.items.size());

   #if KALIBRE_TESTS_ASK_JUCE
    CHECK ((mine.items == juces.items));
    if (mine.items != juces.items)
    {
        for (auto& i : juces.items) if (std::find (mine.items.begin(), mine.items.end(), i) == mine.items.end()) std::printf ("  only JUCE's would look at %s\n", i.toRawUTF8());
        for (auto& i : mine.items) if (std::find (juces.items.begin(), juces.items.end(), i) == juces.items.end()) std::printf ("  only Kalibre's would look at %s\n", i.toRawUTF8());
        std::printf ("  Kalibre's %d, JUCE's %d\n", (int) mine.items.size(), (int) juces.items.size());
        for (size_t n = 0; n < std::min (mine.items.size(), juces.items.size()); ++n)
            if (mine.items[n] != juces.items[n])
            {
                std::printf ("  the first in another place, %d: Kalibre's %s, JUCE's %s\n", (int) n, mine.items[n].toRawUTF8(), juces.items[n].toRawUTF8());
                break;
            }
    }
    CHECK_EQ (mine.types.size(), juces.types.size());
    int apart = 0;
    for (size_t i = 0; i < std::min (mine.types.size(), juces.types.size()); ++i)
        if (const auto why = whereApart (mine.types[i], juces.types[i]); ! why.empty())
        {
            std::printf ("  %s\n", why.c_str());
            ++apart;
        }
    CHECK_EQ (apart, 0);
   #endif
}

#include "Plugin.h"
#include "MadeDevice.h"

TEST ("stage 6 (0199, layer 4): Kalibre's own VST3 and AU hosting makes Kalibre's own plug-ins (kf::plugins::Plugin), held for the graph as the built-in devices are")
{
    std::vector<std::pair<kf::plugins::Description, bool>> made;
   #ifdef KALIBRE_TEST_VST3
    {
        const auto found = kal::vst3::describe (KALIBRE_TEST_VST3);
        CHECK (! found.empty());
        if (! found.empty()) made.push_back ({ found[0], true });
    }
   #endif
   #ifdef KALIBRE_TEST_AU
    {
        kf::plugins::Description d;
        kf::String error;
        if (kal::au::registerFile (kf::File (KALIBRE_TEST_AU), d, error)) made.push_back ({ d, false });
    }
   #endif
    CHECK (! made.empty());
    for (auto& [d, isVst3] : made)
    {
        kf::String error;
        kal::testing::Made p = isVst3 ? kal::vst3::create (d, 48000.0, 256, error) : kal::au::create (d, 48000.0, 256, error);
        CHECK (p.get() != nullptr);
        if (p.get() == nullptr) continue;
        auto* own = p->asPlugin();
        std::printf ("  %s: %s\n", d.pluginFormatName.toRawUTF8(), own != nullptr ? "Kalibre's own plug-in" : "not Kalibre's own");
        CHECK (own != nullptr);
        CHECK ((isVst3 ? kal::vst3::isOwn (*p) : kal::au::isOwn (*p)));
        if (own == nullptr) continue;
        // Described as the plug-in list knows it, and its knobs the ones the plug-in has.
        CHECK_EQ (p->getPluginDescription().createIdentifierString(), d.createIdentifierString());
        CHECK_EQ (own->getParameters().size(), p->getParameters().size());
       #if KALIBRE_TESTS_ASK_JUCE
        CHECK_EQ (p.juce()->getParameters().size(), (int) p->getParameters().size());   // JUCE's face for it: the same knobs
       #endif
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
// rather than read: what Kalibre's own collector is held to. On Kalibre's own MIDI buffer
// and message since piece 8 (each held to JUCE's in the tests above and in TestOwnSoundTypes).
struct JuceCollectorSums
{
    double sampleRate = 0, lastCallbackTime = 0;
    kf::midi::Buffer incomingMessages;
    void reset (double rate, double now) { sampleRate = rate; incomingMessages.clear(); lastCallbackTime = now; }
    void addMessageToQueue (const kf::midi::Message& message)
    {
        auto sampleNumber = (int) ((message.getTimeStamp() - 0.001 * lastCallbackTime) * sampleRate);
        incomingMessages.addEvent (message, sampleNumber);
        if (sampleNumber > sampleRate) incomingMessages.clear (0, sampleNumber - (int) sampleRate);
    }
    void removeNextBlockOfMessages (kf::midi::Buffer& destBuffer, const int numSamples, double timeNow)
    {
        auto msElapsed = timeNow - lastCallbackTime;
        lastCallbackTime = timeNow;
        if (incomingMessages.isEmpty()) return;
        int numSourceSamples = std::max (1, kf::roundToInt (msElapsed * 0.001 * sampleRate));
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
            std::for_each (iter, incomingMessages.cend(), [&] (const kf::midi::Event& meta)
            {
                const auto pos = ((meta.samplePosition - startSample) * scale) >> 10;
                destBuffer.addEvent (meta.data, meta.numBytes, kf::limit (0, numSamples - 1, pos));
            });
        }
        else
        {
            startSample = numSamples - numSourceSamples;
            for (const auto metadata : incomingMessages)
                destBuffer.addEvent (metadata.data, metadata.numBytes, kf::limit (0, numSamples - 1, metadata.samplePosition + startSample));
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
                // (Each draw a statement of its own: an argument's order is the compiler's.)
                const int channel = 1 + (int) (random() % 16);
                const int note = (int) (random() % 128);
                const auto m = kf::midi::Message::noteOn (channel, note, (std::uint8_t) (1 + random() % 127));
                auto stamped = m;
                stamped.setTimeStamp (fakeMs * 0.001);
                juce.addMessageToQueue (stamped);
                own.add (m.getRawData(), m.getRawDataSize());
            }
            fakeMs += (double) (random() % 400) * 0.0731;
            const int n = 32 << (random() % 6);
            kf::midi::Buffer juceBlock;
            kf::midi::Buffer ownBlock;
            juce.removeNextBlockOfMessages (juceBlock, n, fakeMs);
            own.take (ownBlock, n);
            const std::vector<std::uint8_t> juceBytes = juceBlock.bytes();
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
#if KALIBRE_TESTS_ASK_JUCE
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
#endif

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

#if KALIBRE_TESTS_ASK_JUCE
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
#endif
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
    // What JUCE's played is kept: its samples as numbers (Answers.h), a file per system.
    refs::Answers k ("juce-gone/player");
    const std::pair<int, int> layouts[] { { 2, 2 }, { 1, 2 }, { 0, 2 }, { 2, 4 }, { 1, 3 } };
    for (const auto& [ins, outs] : layouts)
    {
        Played byOwn;
        build (byOwn);
        kal::OwnPlayer own;
        own.setGraph (&byOwn.graph);
        own.aboutToStart (48000, 256, ins, outs);
       #if KALIBRE_TESTS_ASK_JUCE
        Played byJuce;
        build (byJuce);
        GraphForJuce forJuce (byJuce.graph);
        Device device (ins, outs);
        juce::AudioProcessorPlayer juce;
        juce.setProcessor (&forJuce);
        juce.audioDeviceAboutToStart (&device);
        kf::audio::Buffer<float> outJuce (4, 256);
        std::vector<float> heardJuce;
       #endif
        kf::messages::runDispatchLoopUntil (50);
        kf::audio::Buffer<float> in (2, 256), outOwn (4, 256);
        std::vector<float> heardOwn;
        int sounding = 0;
        for (int b = 0; b < 40; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i) in.setSample (ch, i, std::sin (0.01f * (float) (b * 256 + i) * (float) (ch + 1)));
            if (b == 20)
            {
                const auto note = kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100);
                own.getCollector().add (note.getRawData(), note.getRawDataSize());
               #if KALIBRE_TESTS_ASK_JUCE
                juce.getMidiMessageCollector().addMessageToQueue (juce::MidiMessage (note.getRawData(), note.getRawDataSize(), juce::Time::getMillisecondCounterHiRes() * 0.001));
               #endif
            }
            for (int ch = 0; ch < 4; ++ch)
                for (int i = 0; i < 256; ++i)
                {
                    outOwn.setSample (ch, i, 9.0f);   // what was there before: gone either way
                    JUCES (outJuce.setSample (ch, i, 9.0f);)
                }
            const float* inputs[] { in.getReadPointer (0), in.getReadPointer (1) };
            float* ownOuts[] { outOwn.getWritePointer (0), outOwn.getWritePointer (1), outOwn.getWritePointer (2), outOwn.getWritePointer (3) };
            own.play (inputs, ins, ownOuts, outs, 256);
           #if KALIBRE_TESTS_ASK_JUCE
            float* juceOuts[] { outJuce.getWritePointer (0), outJuce.getWritePointer (1), outJuce.getWritePointer (2), outJuce.getWritePointer (3) };
            juce.audioDeviceIOCallbackWithContext (inputs, ins, juceOuts, outs, 256, {});
           #endif
            for (int ch = 0; ch < outs; ++ch)
                for (int i = 0; i < 256; ++i)
                {
                    heardOwn.push_back (outOwn.getSample (ch, i));
                    JUCES (heardJuce.push_back (outJuce.getSample (ch, i));)
                    sounding += outOwn.getSample (ch, i) != 0.0f ? 1 : 0;
                }
            kf::messages::runDispatchLoopUntil (1);
        }
        // To the last bit on the Mac (a file for each kind of build: an optimised build
        // rounds the test's own sines its own way), within a millionth of the loudest elsewhere.
        k.numbers ("sound", heardOwn JUCES(, heardJuce), 1.0e-6);
        k.same (byOwn.shaper->notes.load() JUCES(, byJuce.shaper->notes.load()));
       #if KALIBRE_TESTS_ASK_JUCE
        int differ = 0;
        for (size_t n = 0; n < heardOwn.size(); ++n) differ += heardOwn[n] != heardJuce[n] ? 1 : 0;
        std::printf ("    %d in, %d out: %d samples differ from JUCE's, %d sounding; notes heard: JUCE's %d, Kalibre's %d\n",
                     ins, outs, differ, sounding, byJuce.shaper->notes.load(), byOwn.shaper->notes.load());
        CHECK_EQ (differ, 0);
        CHECK_EQ (byJuce.shaper->notes.load(), 1);
        juce.audioDeviceStopped();
        juce.setProcessor (nullptr);
       #endif
        CHECK (sounding > 1000);
        CHECK_EQ (byOwn.shaper->notes.load(), 1);
        own.stopped();
        own.setGraph (nullptr);
    }

    // The engine: Kalibre's own player with Kalibre's own graph, the only ones (0199 layer 7, piece 5c).
    kal::PluginManager plugins;
    kal::Engine engine (plugins);
    CHECK (engine.ownPlayer());
}

#include "Maths.h"

namespace
{
// Either side's maths helpers, asked the same: answers as words (a number by its bits, any
// not-a-number as "nan": each processor makes its own).
struct OwnMaths
{
    template <typename... T> static auto largest (T... v) { return kf::largest (v...); }
    template <typename... T> static auto smallest (T... v) { return kf::smallest (v...); }
    template <typename T> static T limit (T lo, T hi, T v) { return kf::limit (lo, hi, v); }
    template <typename T> static int round (T v) { return kf::roundToInt (v); }
    template <typename... T> static auto map (T... v) { return kf::map (v...); }
    template <typename T> static bool near (T a, T b) { return kf::approximatelyEqual (a, b); }
    static int nextPowerOfTwo (int n) { return kf::nextPowerOfTwo (n); }
    template <typename T> static std::vector<T> constants() { return { kf::pi<T>, kf::twoPi<T>, kf::halfPi<T>, kf::euler<T>, kf::sqrt2<T> }; }
    using Random = kf::Random;
    static int between (Random& r, int lo, int hi) { return r.nextInt (lo, hi); }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceMaths
{
    template <typename... T> static auto largest (T... v) { return juce::jmax (v...); }
    template <typename... T> static auto smallest (T... v) { return juce::jmin (v...); }
    // Crossed limits: JUCE's rule as written (it only asserts in a debug build).
    template <typename T> static T limit (T lo, T hi, T v) { return lo <= hi ? juce::jlimit (lo, hi, v) : (v < lo ? lo : (hi < v ? hi : v)); }
    template <typename T> static int round (T v) { return juce::roundToInt (v); }
    template <typename... T> static auto map (T... v) { return juce::jmap (v...); }
    template <typename T> static bool near (T a, T b) { return juce::approximatelyEqual (a, b); }
    static int nextPowerOfTwo (int n) { return juce::nextPowerOfTwo (n); }
    template <typename T> static std::vector<T> constants()
    {
        using M = juce::MathConstants<T>;
        return { M::pi, M::twoPi, M::halfPi, M::euler, M::sqrt2 };
    }
    using Random = juce::Random;
    static int between (Random& r, int lo, int hi) { return r.nextInt (juce::Range<int> (lo, hi)); }
};
#endif

template <typename T> std::string said (T v)
{
    if constexpr (std::is_floating_point_v<T>) { if (std::isnan (v)) return "nan "; }
    return std::string ((const char*) &v, sizeof (v)) + " ";
}

template <typename M>
std::vector<std::string> mathsLines()
{
    std::mt19937_64 random (6);
    auto aDouble = [&]
    {
        switch (random() % 8)
        {
            case 0: return (double) ((std::int64_t) (random() % 4001) - 2000) + 0.5;                 // a half
            case 1: { const double m = (double) (random() % 1000000) - 500000.0; return std::ldexp (m, (int) (random() % 50)); } // huge
            case 2: return std::numeric_limits<double>::quiet_NaN();
            case 3: return random() % 2 ? std::numeric_limits<double>::infinity() : -std::numeric_limits<double>::infinity();
            case 4: return (double) ((std::int64_t) (random() % 21) - 10);
            default: return kal::testing::Uniform<double> (-1.0e4, 1.0e4) (random);
        }
    };
    std::vector<std::string> out;
    std::string line;
    for (int i = 0; i < 200000; ++i)
    {
        const double a = aDouble(), b = aDouble(), c = aDouble(), d = aDouble();
        const float fa = (float) a, fb = (float) b, fc = (float) c;
        const int ia = (int) (random() % 2001) - 1000, ib = (int) (random() % 2001) - 1000, ic = (int) (random() % 2001) - 1000;
        // Rounding: JUCE's own range is an int's; what's beyond it comes out as JUCE's trick gives it.
        line += said (M::round (a)) + said (M::round (fa));
        line += said (M::largest (a, b)) + said (M::smallest (a, b)) + said (M::largest (a, b, c)) + said (M::smallest (a, b, c));
        line += said (M::largest (a, b, c, d)) + said (M::smallest (a, b, c, d)) + said (M::largest (fa, fb)) + said (M::smallest (fa, fb, fc));
        line += said (M::largest (ia, ib, ic)) + said (M::smallest (ia, ib));
        // Limits either way round.
        line += said (M::limit (a, b, c)) + said (M::limit (ia, ib, ic)) + said (M::limit (fa, fb, fc));
        line += said (M::map (a, b, c)) + said (M::near (a, b)) + said (M::near (fa, fb)) + said (M::near (a, a + a * 1.0e-17)) + said (M::near (ia, ib));
        if (a != b) line += said (M::map (c, a, b, d, a));
        if (i % 1000 == 999) { out.push_back (line); line.clear(); }
    }
    for (int n = -5; n <= 1 << 17; ++n)
    {
        line += said (M::nextPowerOfTwo (n));
        if (n % 4096 == 0) { out.push_back (line); line.clear(); }
    }
    out.push_back (line);
    line.clear();
    for (auto v : M::template constants<double>()) line += said (v);
    for (auto v : M::template constants<float>()) line += said (v);
    out.push_back (line);
    // The random numbers: from the same seed, every kind asked for in turn.
    for (const std::int64_t seed : { (std::int64_t) 0, (std::int64_t) 1, (std::int64_t) 42, (std::int64_t) -5, (std::int64_t) 1000000000000LL, (std::int64_t) 0x7fffffffffffffffLL })
    {
        typename M::Random r (seed);
        line.clear();
        for (int i = 0; i < 20000; ++i)
            switch (i % 7)
            {
                case 0: line += said (r.nextInt()); break;
                case 1: line += said (r.nextInt (1 + i % 1000)); break;
                case 2: line += said ((std::int64_t) r.nextInt64()); break;
                case 3: line += said (r.nextBool()); break;
                case 4: line += said (r.nextFloat()); break;
                case 5: line += said (r.nextDouble()); break;
                default: line += said (M::between (r, -50, 70)); break;
            }
        line += said ((std::int64_t) r.getSeed());
        out.push_back (line);
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 6): Kalibre's maths helpers give JUCE's answers, bit for bit: largest and smallest, limit (limits crossed too), rounding (halves, huge, not-a-number), map, powers of two, the constants, and the random numbers from every seed")
{
    // A file per system: the random numbers' doubles and the roundings rest on the system's
    // own maths library (Build 910: Linux's JUCE answered otherwise than the Mac's).
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = mathsLines<JuceMaths>();
    refs::keepOnThisSystem ("juce-gone/maths", juces);
   #endif
    const auto ours = mathsLines<OwnMaths>();
    const int apart = refs::differingOnThisSystem ("juce-gone/maths", ours, juces);
    std::printf ("    %zu lines of rounding, largest, smallest, limit, map, powers of two, constants and random numbers: %d differ\n", ours.size(), apart);
    CHECK_EQ (apart, 0);
    // Seeded from the clock: two made at once differ, as JUCE's do.
    kf::Random one, two;
    CHECK (one.nextInt64() != two.nextInt64());
}

#include "Controls.h"

TEST ("stage 6 (0199, layer 6): a slider of Kalibre's own shows a whole-number value as JUCE's showed it, halves rounded to even (2.5 is 2, 3.5 is 4)")
{
    kf::ui::Slider own;
    own.setNumDecimalPlacesToDisplay (0);
    std::vector<std::string> ours, juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juce::Slider theirs;
    theirs.setNumDecimalPlacesToDisplay (0);
   #endif
    for (const double v : { 2.5, 3.5, -2.5, -0.5, 0.5, 1.4999, 1.5, 7.0, 1000.5, -1000.5 })
    {
        ours.push_back (own.getTextFromValue (v).toStdString());
       #if KALIBRE_TESTS_ASK_JUCE
        juces.push_back (theirs.getTextFromValue (v).toStdString());
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepText ("juce-gone/slider-words.txt", refs::joined (juces));
   #endif
    CHECK_EQ (refs::differingWords ("juce-gone/slider-words.txt", ours), 0);
}

#include "Clock.h"
#include "OneZone.h"
#include "System.h"

#include <chrono>

namespace
{
// Either side's moments, in one time zone (London's: OneZone.h), so the days and hours kept
// are every computer's: a line a hundred moments, every part and word.
template <typename Time>
std::vector<std::string> momentLines()
{
    const OneZone zone;
    std::mt19937_64 dice (199);
    // 1900 to 2100; on Windows from 1970, as Windows' own local time (_localtime64_s,
    // JUCE's and Kalibre's alike) takes nothing earlier and ends the program when
    // given it (CI's Windows, Build 883; corrected 15 December, the test new).
   #if KF_WINDOWS
    kal::testing::Uniform<long long> when (0LL, 4'102'444'800'000LL);
   #else
    kal::testing::Uniform<long long> when (-2'208'988'800'000LL, 4'102'444'800'000LL);
   #endif
    const char* formats[] = { "%Y-%m-%d %H%M%S", "%Y-%m-%d %H.%M.%S.", "%Y-%m-%d %H:%M:%S", "%a %d %b %Y %I%p %j %U %Z %z", "%%", "" };
    std::vector<std::string> out;
    std::string line;
    for (int round = 0; round < 20'000; ++round)
    {
        long long ms = when (dice);
        if (round % 4 == 1) ms -= ms % 1000;       // whole seconds
        if (round % 4 == 2) ms = (ms / 1000) * 1000 + 999;
        const Time t (ms);
        line += std::to_string (ms) + ": " + std::to_string (t.getYear()) + " " + std::to_string (t.getMonth()) + " " + std::to_string (t.getDayOfMonth())
              + " " + std::to_string (t.getDayOfWeek()) + " " + std::to_string (t.getHours()) + " " + std::to_string (t.getMinutes())
              + " " + std::to_string (t.getSeconds()) + " " + std::to_string (t.getMilliseconds()) + " " + std::to_string (t.getHoursInAmPmFormat())
              + (t.isAfternoon() ? " pm " : " am ") + std::to_string (t.getUTCOffsetSeconds())
              + " " + t.getUTCOffsetString (true).toStdString() + " " + t.getUTCOffsetString (false).toStdString()
              + " " + t.getMonthName (true).toStdString() + " " + t.getMonthName (false).toStdString()
              + " " + t.toISO8601 (true).toStdString() + " " + t.toISO8601 (false).toStdString();
        for (int b = 0; b < 16; ++b) line += "|" + t.toString (b & 1, b & 2, b & 4, b & 8).toStdString();
        if (round % 10 == 0)
            for (auto* f : formats) line += "|" + t.formatted (f).toStdString();
        line += "\n";
        if (round % 100 == 99) { out.push_back (line); line.clear(); }
    }
    out.push_back (Time::getMonthName (13, false).toStdString());
    return out;
}

template <typename Ticks>
std::vector<std::string> tickLines (Ticks ticks)
{
    std::vector<std::string> out;
    char seconds[40];
    for (const long long t : { 0LL, 1LL, 24'000'000LL, 123'456'789'012LL, -5LL })
    {
        std::snprintf (seconds, sizeof (seconds), "%.17g", ticks.toSeconds (t));
        out.push_back ("ticks " + std::to_string (t) + " " + seconds);
    }
    for (const double s : { 0.0, 0.001, 1.5, 3600.25, -2.0 }) out.push_back ("seconds " + std::to_string (s) + " " + std::to_string (ticks.toTicks (s)));
    out.push_back ("a second's ticks " + std::to_string (ticks.perSecond()));
    return out;
}
struct OwnTicks
{
    static double toSeconds (long long t) { return kf::time::ticksToSeconds (t); }
    static long long toTicks (double s) { return kf::time::secondsToTicks (s); }
    static long long perSecond() { return kf::time::ticksPerSecond(); }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceTicks
{
    static double toSeconds (long long t) { return juce::Time::highResolutionTicksToSeconds (t); }
    static long long toTicks (double s) { return juce::Time::secondsToHighResolutionTicks (s); }
    static long long perSecond() { return juce::Time::getHighResolutionTicksPerSecond(); }
};
#endif
} // namespace

TEST ("stage 6 (0199, layer 6): Kalibre's own clock and dates give JUCE's: the same clocks, the same day, hour and words for moments over three centuries, before 1970 too")
{
    // The dates: the same parts and words, in one time zone.
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = momentLines<juce::Time>();
    refs::keepOnThisSystem ("juce-gone/moments", juces);   // (Windows reads London's zone its own way)
   #endif
    const auto ours = momentLines<kf::Time>();
    const int differ = refs::differingOnThisSystem ("juce-gone/moments", ours, juces);
    std::printf ("    20000 moments, a hundred a line: %d lines differ\n", differ);
    CHECK_EQ (differ, 0);

    // Sums on moments.
    kf::Time a (1000), b (250);
    a += 5;  CHECK_EQ (a.toMilliseconds(), 1005LL);
    CHECK_EQ (a - b, 755LL);
    CHECK (b < a);

    // The clocks: ticks as JUCE's give them on this system, the same sums.
    std::vector<std::string> juceTicks;
   #if KALIBRE_TESTS_ASK_JUCE
    juceTicks = tickLines (JuceTicks());
   #endif
    CHECK_EQ (tickLines (OwnTicks()), refs::juceWordsOnThisSystem ("juce-gone/ticks", juceTicks));
    // The time now: the system's own, falling between two readings of the system's clock.
    int outside = 0;
    for (int i = 0; i < 2000; ++i)
    {
        const auto n0 = std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::system_clock::now().time_since_epoch()).count();
        const auto n = kf::time::nowMs();
        const auto c = kf::Time::now().toMilliseconds();
        const auto n1 = std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::system_clock::now().time_since_epoch()).count();
        if (! (n0 <= n && n <= n1 && n0 <= c && c <= n1)) ++outside;
    }
    CHECK_EQ (outside, 0);
   #if KALIBRE_TESTS_ASK_JUCE
    // While JUCE is here: the very same clocks, so Kalibre's reading falls between two of JUCE's.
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
        const auto j0 = juce::Time::currentTimeMillis();
        const auto n = kf::time::nowMs();
        const auto j1 = juce::Time::currentTimeMillis();
        if (! (t0 <= t && t <= t1 && h0 <= h && h <= h1 && m0 <= m && m <= m1 && j0 <= n && n <= j1)) ++outside;
    }
    CHECK_EQ (outside, 0);
   #endif
}

TEST ("stage 6 (0199, layer 6): Kalibre's own computer details give JUCE's words: the system's name, the processor, the computer's name, the counts of processors and cores, environment variables")
{
    // This computer's own: asked of JUCE live while it's here (they can't be kept: each
    // computer's are its own); after, what any computer's must be.
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK_EQ (kf::system::operatingSystemName().toStdString(), juce::SystemStats::getOperatingSystemName().toStdString());
    CHECK_EQ (kf::system::cpuModel().toStdString(), juce::SystemStats::getCpuModel().toStdString());
    CHECK_EQ (kf::system::computerName().toStdString(), juce::SystemStats::getComputerName().toStdString());
    CHECK_EQ (kf::system::numCpus(), juce::SystemStats::getNumCpus());
    CHECK_EQ (kf::system::numPhysicalCpus(), juce::SystemStats::getNumPhysicalCpus());
   #endif
    CHECK (kf::system::operatingSystemName().isNotEmpty());
    CHECK (kf::system::computerName().isNotEmpty());
    CHECK (kf::system::numPhysicalCpus() >= 1);
    CHECK (kf::system::numCpus() >= kf::system::numPhysicalCpus());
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
   #if KALIBRE_TESTS_ASK_JUCE
    for (const char* name : { "KALIBRE_SYSTEM_TEST_SET", "KALIBRE_SYSTEM_TEST_EMPTY", "KALIBRE_SYSTEM_TEST_NEVER_SET", "PATH", "HOME" })
        for (const char* otherwise : { "", "fallback" })
            CHECK_EQ (kf::system::environment (name, otherwise).toStdString(),
                      juce::SystemStats::getEnvironmentVariable (name, otherwise).toStdString());
   #endif
    // JUCE's answers, as its source gives them: what's set, else what's given otherwise.
    CHECK_EQ (kf::system::environment ("KALIBRE_SYSTEM_TEST_SET").toStdString(), std::string ("caf\xc3\xa9 \xe2\x99\xab"));
    CHECK_EQ (kf::system::environment ("KALIBRE_SYSTEM_TEST_SET", "fallback").toStdString(), std::string ("caf\xc3\xa9 \xe2\x99\xab"));
    CHECK_EQ (kf::system::environment ("KALIBRE_SYSTEM_TEST_NEVER_SET", "fallback").toStdString(), std::string ("fallback"));
    CHECK_EQ (kf::system::environment ("KALIBRE_SYSTEM_TEST_NEVER_SET").toStdString(), std::string());
   #if ! KF_WINDOWS
    CHECK_EQ (kf::system::environment ("KALIBRE_SYSTEM_TEST_EMPTY", "fallback").toStdString(), std::string());
    CHECK_EQ (kf::system::environment ("PATH").toStdString(), std::string (std::getenv ("PATH")));
   #endif
}

#if KF_MAC
 #include "DrawMac.h"
#endif

#include "KeptUi.h"
#include <array>

TEST ("stage 6 (0199, layer 4): a font of Kalibre's own can name its typeface, as ScaleView's original asks for Segoe UI on Windows: drawn in it as JUCE draws it, measured in it on the Mac, the default sans-serif when not named")
{
    namespace kept = kal::testing::keptUi;
    // The monospaced face this system has, as JUCE found it: kept a file per system.
    const kf::String faceFile = refs::perSystem ("juce-gone/font-face");
    kf::String face;
   #if KALIBRE_TESTS_ASK_JUCE
    for (auto name : { "Courier New", "DejaVu Sans Mono", "Liberation Mono" })
        if (juce::Font::findAllTypefaceNames().contains (name)) { face = name; break; }
    refs::keepText (faceFile, face);
   #else
    face = refs::kept (faceFile);
   #endif
    if (face.isEmpty()) { std::printf ("  no monospaced face here to try\n"); return; }

    kf::draw::Font named;
    named.height = 20.0f;
    named.face = face.toStdString();
    auto drawn = [] (const kf::draw::Font& font)
    {
        return kf::draw::Image::drawn (240, 40, 1.0f, [&] (kf::draw::Canvas& c)
        {
            c.setColour (kf::draw::Colour (0xff000000u));
            c.fillAll();
            c.setColour (kf::draw::Colour (0xffffffffu));
            c.setFont (font);
            c.drawText ("Hamburgefonstiv", { 0, 0, 240, 40 }, kf::draw::centred, false);
        });
    };
    const auto ours = drawn (named);
    const auto plain = drawn ({ 20.0f });
    kf::draw::Image juces;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        juce::Image image (juce::Image::ARGB, 240, 40, true, juce::SoftwareImageType());
        juce::Graphics g (image);
        g.fillAll (juce::Colours::black);
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions().withName (kal::toJuce (face)).withPointHeight (20.0f)));
        g.drawText ("Hamburgefonstiv", juce::Rectangle<float> (0, 0, 240, 40), juce::Justification::centred, false);
        juces = kept::kfPicture (image);
    }
   #endif
    // Drawn by the system's own drawing as Kalibre's windows draw, where JUCE's own drawing
    // drew it before (0199 layer 7: JuceCanvas, JUCE drawing Kalibre's words, goes with
    // JUCE). Courier's strokes are a pixel thin, each smoothed its own way (the musician's
    // word: that's fine), so it's where the ink lies that's held to JUCE's: the word's
    // every edge within a pixel of JUCE's, its ground and ink JUCE's; the default face's
    // word lies elsewhere.
    const auto theirs = kept::juceDrew ("juce-gone/font", juces);
    kept::show ("juce-gone/font-own", ours);
    auto inkOf = [] (const kf::draw::Image& im)
    {
        int left = im.getWidth(), right = -1, top = im.getHeight(), bottom = -1;
        for (int y = 0; y < im.getHeight(); ++y)
            for (int x = 0; x < im.getWidth(); ++x)
                if (kept::channelsApart (im.pixel (x, y), 0xff000000u) > 96)
                {
                    left = std::min (left, x); right = std::max (right, x);
                    top = std::min (top, y); bottom = std::max (bottom, y);
                }
        return std::array<int, 4> { left, right, top, bottom };
    };
    auto furthest = [] (std::array<int, 4> a, std::array<int, 4> b)
    {
        int most = 0;
        for (size_t i = 0; i < 4; ++i) most = std::max (most, std::abs (a[i] - b[i]));
        return most;
    };
    const auto juceInk = inkOf (theirs), ownInk = inkOf (ours), plainInk = inkOf (plain);
    std::printf ("  the word's edges: JUCE's %d-%d, %d-%d; Kalibre's %d-%d, %d-%d; the default face's %d-%d, %d-%d\n",
                 juceInk[0], juceInk[1], juceInk[2], juceInk[3], ownInk[0], ownInk[1], ownInk[2], ownInk[3], plainInk[0], plainInk[1], plainInk[2], plainInk[3]);
    CHECK (juceInk[1] > juceInk[0]);
    CHECK (furthest (ownInk, juceInk) <= 1);
    CHECK (furthest (plainInk, juceInk) > 3);
    CHECK (kept::coloursApart (ours, theirs) <= 16);

   #if KF_MAC
    // The Mac's own drawing measures it in that face: monospaced, every letter as wide.
    auto& m = kf::draw::macMeasurer();
    CHECK (std::abs (m.layOut ("iiii", named).width - m.layOut ("MMMM", named).width) < 0.01f);
    CHECK (m.layOut ("iiii", { 20.0f }).width < m.layOut ("MMMM", { 20.0f }).width);
   #endif
}

#include "Locks.h"
#include <thread>

namespace
{
// Either side's lock-free queue after the same random writes, reads, resets and sizes: a line
// a size, each step's places and counts.
template <typename Fifo>
std::vector<std::string> fifoLines()
{
    std::mt19937 dice (19906);
    std::vector<std::string> out;
    for (const int size : { 1, 2, 3, 7, 64, 1000, 2048 })
    {
        Fifo fifo (size);
        std::string line;
        auto say = [&] (int v) { line += std::to_string (v) + " "; };
        for (int i = 0; i < 20'000; ++i)
        {
            const int n = (int) (dice() % (unsigned) (size * 2 + 2)) - 1;
            int a[4] {};
            switch (dice() % 9)
            {
                case 0: case 1: case 2:
                    fifo.prepareToWrite (n, a[0], a[1], a[2], a[3]);
                    for (int v : a) say (v);
                    if (dice() % 2) fifo.finishedWrite (a[1] + a[3]);
                    break;
                case 3: case 4: case 5:
                    fifo.prepareToRead (n, a[0], a[1], a[2], a[3]);
                    for (int v : a) say (v);
                    if (dice() % 2) fifo.finishedRead (a[1] + a[3]);
                    break;
                case 6:
                    line += "at ";
                    if (dice() % 2) fifo.write (n).forEach ([&] (int k) { say (k); });
                    else            fifo.read (n).forEach ([&] (int k) { say (k); });
                    break;
                case 7: if (dice() % 50 == 0) fifo.reset(); break;
                default: if (dice() % 200 == 0) { const int s = 1 + (int) (dice() % 300); fifo.setTotalSize (s); } break;
            }
            line += "| ";
            say (fifo.getNumReady());
            say (fifo.getFreeSpace());
            say (fifo.getTotalSize());
            line += "\n";
        }
        out.push_back (line);
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 6): Kalibre's own lock-free queue gives JUCE's AbstractFifo's places after the same random writes, reads, resets and sizes; one writer and one reader on two threads lose and reorder nothing")
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("juce-gone/fifo.txt", fifoLines<juce::AbstractFifo>());
   #endif
    const int differ = refs::differingLines ("juce-gone/fifo.txt", fifoLines<kf::AbstractFifo>());
    std::printf ("    7 sizes, 20,000 steps each: %d differ\n", differ);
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

   #if KALIBRE_TESTS_ASK_JUCE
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
   #endif
}

#include "Draw.h"

namespace
{
template <typename R> std::string rectSaid (const R& r) { return "[" + said (r.getX()) + said (r.getY()) + said (r.getWidth()) + said (r.getHeight()) + "]"; }
template <typename P> std::string pointSaid (const P& p) { return "(" + said (p.x) + said (p.y) + ")"; }

// Either side's rectangles and points (kf::draw's, JUCE's) through every call the views use,
// on rectangles and amounts made by chance: a line a hundred, every answer.
template <typename IntR, typename FloatR>
std::vector<std::string> rectangleLines()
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
            case 3: { const float m = (float) (random() % 1000) - 500.0f; return std::ldexp (m, (int) (random() % 20)); }   // huge
            default: return kal::testing::Uniform<float> (-400.0f, 400.0f) (random);
        }
    };
    std::vector<std::string> out;
    auto rectangles = [&] (auto make, auto amount, auto type)
    {
        using R = decltype (type);
        using P = decltype (R().getTopLeft());
        std::string line;
        for (int i = 0; i < 100000; ++i)
        {
            const auto [x, y, w, h] = make();
            const R o (x, y, w, h);
            const auto d = amount(), e = amount();
            const auto [x2, y2, w2, h2] = make();
            const R o2 (x2, y2, w2, h2);
            line += rectSaid (o) + said (o.isEmpty()) + said (o.getRight()) + said (o.getBottom());
            line += said (o.getCentreX()) + said (o.getCentreY()) + pointSaid (o.getCentre());
            line += pointSaid (o.getTopLeft()) + pointSaid (o.getBottomRight()) + pointSaid (o.getTopRight()) + pointSaid (o.getBottomLeft());
            line += rectSaid (o.reduced (d)) + rectSaid (o.reduced (d, e)) + rectSaid (o.expanded (d)) + rectSaid (o.expanded (d, e));
            line += rectSaid (o.withTrimmedLeft (d)) + rectSaid (o.withTrimmedRight (d)) + rectSaid (o.withTrimmedTop (d)) + rectSaid (o.withTrimmedBottom (d));
            line += rectSaid (o.withX (d)) + rectSaid (o.withY (d)) + rectSaid (o.withWidth (d)) + rectSaid (o.withHeight (d)) + rectSaid (o.withSize (d, e))
                  + rectSaid (o.withLeft (d)) + rectSaid (o.withTop (d)) + rectSaid (o.withRight (d)) + rectSaid (o.withBottom (d))
                  + rectSaid (o.withRightX (d)) + rectSaid (o.withBottomY (d)) + rectSaid (o.withPosition (d, e)) + rectSaid (o.withZeroOrigin());
            line += rectSaid (o.withSizeKeepingCentre (d, e)) + rectSaid (o.withCentre ({ d, e })) + rectSaid (o.translated (d, e))
                  + rectSaid (o + P (d, e)) + rectSaid (o - P (d, e));
            {
                auto oa = o, ob = o, oc = o, od = o;
                line += rectSaid (oa.removeFromTop (d)) + rectSaid (oa);
                line += rectSaid (ob.removeFromLeft (d)) + rectSaid (ob);
                line += rectSaid (oc.removeFromRight (d)) + rectSaid (oc);
                line += rectSaid (od.removeFromBottom (d)) + rectSaid (od);
                oa = o; oa.setLeft (d); line += rectSaid (oa);
                oa = o; oa.setTop (d); line += rectSaid (oa);
                oa = o; oa.setRight (d); line += rectSaid (oa);
                oa = o; oa.setBottom (d); line += rectSaid (oa);
                oa = o; oa.setCentre (d, e); line += rectSaid (oa);
                oa = o; oa.reduce (d, e); line += rectSaid (oa);
                oa = o; oa.expand (d, e); line += rectSaid (oa);
                oa = o; oa.translate (d, e); line += rectSaid (oa);
                oa = o2; line += said (o.intersectRectangle (oa)) + rectSaid (oa);
            }
            line += said (o.contains (d, e)) + said (o.contains (P (d, e))) + said (o.contains (o2)) + said (o.intersects (o2));
            line += rectSaid (o.getIntersection (o2)) + rectSaid (o.getUnion (o2)) + rectSaid (o.constrainedWithin (o2));
            line += pointSaid (o.getConstrainedPoint ({ d, e }));
            line += said (o.proportionOfWidth (0.37f)) + said (o.proportionOfHeight (0.5f)) + pointSaid (o.getRelativePoint (0.25f, 0.75f));
            line += rectSaid (o.getSmallestIntegerContainer()) + rectSaid (o.getLargestIntegerWithin()) + rectSaid (o.toNearestInt())
                  + rectSaid (o.toNearestIntEdges()) + rectSaid (o.toFloat());
            line += rectSaid (o * 0.73f) + rectSaid (o * 2.5f) + rectSaid (o / 3.0f) + rectSaid (o * 2);
            line += said (o == o2) + said (o == o) + rectSaid (R::leftTopRightBottom (x, y, x2, y2)) + rectSaid (R (P (x, y), P (x2, y2))) + "\n";
            if (i % 100 == 99) { out.push_back (line); line.clear(); }
        }
    };
    rectangles ([&] { return std::array<int, 4> { anInt(), anInt(), anInt(), anInt() }; }, anInt, IntR());
    rectangles ([&] { return std::array<float, 4> { aFloat(), aFloat(), aFloat(), aFloat() }; }, aFloat, FloatR());

    // Points.
    using IP = decltype (IntR().getTopLeft());
    using FP = decltype (FloatR().getTopLeft());
    std::string line;
    for (int i = 0; i < 100000; ++i)
    {
        // (Each draw a statement of its own: an argument's order is the compiler's.)
        const int ix = anInt(), iy = anInt(), ix2 = anInt(), iy2 = anInt();
        const float fx = aFloat(), fy = aFloat(), fx2 = aFloat(), fy2 = aFloat();
        const IP oi (ix, iy), oi2 (ix2, iy2);
        const FP of (fx, fy), of2 (fx2, fy2);
        const float s = aFloat(), angle = kal::testing::Uniform<float> (-7.0f, 7.0f) (random);
        line += pointSaid (oi + oi2) + pointSaid (oi - oi2) + pointSaid (-oi) + said (oi == oi2);
        line += pointSaid (oi * 3) + pointSaid (oi * 0.4f) + pointSaid (oi.translated (2, -3));
        line += said (oi.getDistanceFrom (oi2)) + said (oi.getDistanceFromOrigin()) + said (oi.getDistanceSquaredFrom (oi2));
        line += pointSaid (of + of2) + pointSaid (of - of2) + pointSaid (of * s) + pointSaid (of / 3.0f) + pointSaid (of * of2);
        line += said (of.getDistanceFrom (of2)) + said (of.getDistanceFromOrigin()) + said (of.getAngleToPoint (of2)) + said (oi.getAngleToPoint (oi2))
              + pointSaid (of.getPointOnCircumference (s, angle)) + pointSaid (of.getPointOnCircumference (s, 2.0f, angle)) + said (of.getDotProduct (of2));
        line += pointSaid (of.roundToInt()) + pointSaid (of.toInt()) + pointSaid (oi.toFloat()) + "\n";
        if (i % 100 == 99) { out.push_back (line); line.clear(); }
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 5): Kalibre's own rectangles and points give JUCE's answers, whole numbers and not: every call the views use, on rectangles and amounts made by chance (empty, crossed, huge, halves)")
{
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = rectangleLines<juce::Rectangle<int>, juce::Rectangle<float>>();
    refs::keepOnThisSystem ("juce-gone/rectangles", juces);   // (angles and distances: the system's maths)
   #endif
    const int differ = refs::differingOnThisSystem ("juce-gone/rectangles", rectangleLines<kf::draw::IntRect, kf::draw::Rect>(), juces);
    std::printf ("    200000 rectangles through every call and 100000 pairs of points, a hundred a line: %d lines differ\n", differ);
    CHECK_EQ (differ, 0);
}

namespace
{
// Either side's colours through every call, on colours and amounts made by chance: a line a
// hundred, every answer.
inline uint32_t premultipliedOf (const kf::draw::Colour& c) { return c.premultiplied(); }
#if KALIBRE_TESTS_ASK_JUCE
inline uint32_t premultipliedOf (const juce::Colour& c) { return c.getPixelARGB().getInARGBMaskOrder(); }
#endif

template <typename C>
std::vector<std::string> colourLines()
{
    std::mt19937_64 random (55);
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
            case 2: return kal::testing::Uniform<float> (-0.5f, 1.5f) (random);
            default: return kal::testing::Uniform<float> (0.0f, 1.0f) (random);
        }
    };
    std::vector<std::string> out;
    std::string line;
    for (int i = 0; i < 200000; ++i)
    {
        const auto a = aColour(), b = aColour();
        const C o (a), o2 (b);
        const float p = anAmount(), q = std::abs (anAmount()) * 3.0f;
        const float p01 = kf::limit (0.0f, 1.0f, p);
        line += said (o.getARGB()) + said (o.isOpaque()) + said (o.isTransparent()) + said (o.getFloatRed()) + said (o.getFloatAlpha());
        line += said (o.withAlpha (p01).getARGB()) + said (o.withAlpha ((uint8_t) (b >> 24)).getARGB());
        line += said (o.interpolatedWith (o2, p).getARGB()) + said (o.overlaidWith (o2).getARGB());
        line += said (o.brighter (q).getARGB()) + said (o.darker (q).getARGB()) + said (o.brighter().getARGB()) + said (o.darker().getARGB());
        line += said (o.contrasting (p01).getARGB()) + said (o.getPerceivedBrightness());
        line += said (o.getHue()) + said (o.getSaturation()) + said (o.getBrightness()) + said (o.getLightness());
        float h, sat, l;
        o.getHSL (h, sat, l);
        line += said (h) + said (sat) + said (l);
        o.getHSB (h, sat, l);
        line += said (h) + said (sat) + said (l);
        line += said (o.withHue (p).getARGB()) + said (o.withSaturation (p).getARGB()) + said (o.withBrightness (p).getARGB())
              + said (o.withRotatedHue (p).getARGB()) + said (o.withMultipliedSaturation (q).getARGB()) + said (o.withMultipliedBrightness (q).getARGB());
        const float hue = anAmount() * 3.0f - 1.0f, s = anAmount(), light = anAmount(), alpha = anAmount();
        line += said (C::fromHSL (hue, s, light, alpha).getARGB()) + said (C::fromHSV (hue, s, light, alpha).getARGB())
              + said (C::fromFloatRGBA (hue, s, light, alpha).getARGB()) + said (C::greyLevel (light).getARGB()) + said (premultipliedOf (o));
        // The one Kalibre's colour had before (0197): JUCE's for every amount it's given.
        line += said (o.withMultipliedAlpha (q).getARGB()) + "\n";
        if (i % 100 == 99) { out.push_back (line); line.clear(); }
    }
    for (const float m : { 0.0f, 0.25f, 0.5f, 0.6f, 0.75f, 1.0f })
    {
        for (uint32_t alpha = 0; alpha < 256; ++alpha) line += said (C ((alpha << 24) | 0x123456u).withMultipliedAlpha (m).getARGB());
        out.push_back (line);
        line.clear();
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 5): Kalibre's own colours give JUCE's to the bit: alpha set and multiplied, blends, brighter and darker, hue, saturation, brightness and lightness, made from them, overlaid, contrasting")
{
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = colourLines<juce::Colour>();
    refs::keepOnThisSystem ("juce-gone/colours", juces);
   #endif
    const int differ = refs::differingOnThisSystem ("juce-gone/colours", colourLines<kf::draw::Colour>(), juces);
    std::printf ("    200000 colours through every call, a hundred a line, and alpha multiplied: %d lines differ\n", differ);
    CHECK_EQ (differ, 0);
}

namespace
{
// Either side's path of lines, made by chance: a line each, its lines (JUCE's as a Pen hands
// them on, kal::pathOf), whether it's empty and its bounds.
inline std::vector<kf::draw::Path::Piece> piecesOf (const kf::draw::Path& p) { return p.pieces; }
#if KALIBRE_TESTS_ASK_JUCE
inline std::vector<kf::draw::Path::Piece> piecesOf (const juce::Path& p) { return kal::pathOf (p).pieces; }
#endif

template <typename Path>
std::vector<std::string> pathLines()
{
    std::mt19937_64 random (555);
    kal::testing::Uniform<float> f (-300.0f, 300.0f);
    std::vector<std::string> out;
    for (int i = 0; i < 20000; ++i)
    {
        Path path;
        bool begun = false;   // (a line only after a start: JUCE's own would make one at 0, 0)
        const int steps = (int) (random() % 12);
        for (int s = 0; s < steps; ++s)
        {
            const float a = f (random), b = f (random), c = f (random), d = f (random), e = f (random), g = f (random);
            switch (random() % 6)
            {
                case 0: path.startNewSubPath (a, b); begun = true; break;
                case 1: if (begun) path.lineTo (a, b); break;
                case 2: path.closeSubPath(); break;
                case 3: path.addTriangle (a, b, c, d, e, g); begun = true; break;
                case 4: path.addRectangle (a, b, c, d); begun = true; break;
                default: path.addRectangle (a, b, std::abs (c), std::abs (d)); begun = true; break;
            }
        }
        std::string line = said (path.isEmpty());
        const auto pieces = piecesOf (path);
        for (auto& piece : pieces)
        {
            line += piece.closed ? "closed:" : "open:";
            for (auto& pt : piece.points) line += pointSaid (pt);
        }
        if (! pieces.empty()) line += rectSaid (path.getBounds());
        out.push_back (line);
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 5): Kalibre's own path of lines is JUCE's: each move, line, close, triangle and rectangle in JUCE's order, its bounds, and whether it's empty")
{
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = pathLines<juce::Path>();
    refs::keepOnThisSystem ("juce-gone/paths", juces);
   #endif
    const int differ = refs::differingOnThisSystem ("juce-gone/paths", pathLines<kf::draw::Path>(), juces);
    std::printf ("    20000 paths of lines made by chance: %d differ\n", differ);
    CHECK_EQ (differ, 0);
    // A stroke made as JUCE's PathStrokeType is.
    CHECK (kf::draw::Stroke (1.5f) == (kf::draw::Stroke { 1.5f, kf::draw::Stroke::Joint::Mitered, kf::draw::Stroke::End::Butt }));
}

// Layer 7, piece 2: Kalibre's own names for the system it's built for, in place of
// JUCE's (Platform.h), each as JUCE's juce_TargetPlatform.h decides it.
TEST ("stage 6 (0199, layer 7): kf's names for the system and a debug build are JUCE's")
{
    // JUCE's rule, from juce_TargetPlatform.h, on the compiler's own marks: what's asked once
    // JUCE has gone (while it's here, its own names as well).
   #if defined (_WIN32) || defined (_WIN64)
    CHECK_EQ (KF_WINDOWS, 1);
   #elif defined (__APPLE__)
    CHECK_EQ (KF_MAC, 1);   // (Kalibre builds for no iPhone)
   #elif defined (__linux__)
    CHECK_EQ (KF_LINUX, 1);
   #elif defined (__FreeBSD__) || defined (__NetBSD__) || defined (__OpenBSD__)
    CHECK_EQ (KF_BSD, 1);
   #endif
   #if defined (DEBUG) || defined (_DEBUG) || ! (defined (NDEBUG) || defined (_NDEBUG))
    CHECK_EQ (KF_DEBUG, 1);
   #else
    CHECK_EQ (KF_DEBUG, 0);
   #endif
    CHECK_EQ (KF_MAC + KF_WINDOWS + KF_LINUX + KF_BSD, 1);
   #if KALIBRE_TESTS_ASK_JUCE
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
   #endif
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
    JUCE_LOOK_FOR_THE_TEST;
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
    JUCE_LOOK_GONE;
}

//==============================================================================
TEST ("stage 6 (0199, layer 7): an Open or Save panel is never JUCE's: KALIBRE_JUCE_FILE_PANELS=on no longer brings JUCE's FileChooser back; Linux with neither kdialog nor zenity has Kalibre's drawn one, which holds the other windows back until it's answered")
{
    using namespace kal;
    using P = kf::ui::FilePanel;
    Switch theirs ("KALIBRE_JUCE_FILE_PANELS", "on");
    const auto dir = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-panels-layer-7");
    dir.createDirectory();
    {
        uikf::FilePanels panels;
        bool answered = false;
        const auto song = dir.getChildFile ("song.wav");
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
        auto* lookBefore = kf::ui::look();
       #if KALIBRE_TESTS_ASK_JUCE
        theme::JuceLook look;
        juce::LookAndFeel::setDefaultLookAndFeel (&look);
       #else
        theme::LookAndFeel look;
       #endif
        kf::ui::setLook (&look);
        const auto take = dir.getChildFile ("take.wav");
        take.replaceWithText ("x", false, false, nullptr);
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
        const P importing { P::Kind::open, "Import Audio", dir, "*.wav" };
        auto close = uikf::showDrawnFilePanel (importing, [&] (const P::Chosen& c) { got = c; answered = true; });
        CHECK (uikf::drawnFilePanel() != nullptr);
        CHECK (uikf::filePanelOpen());
        CHECK (! uikf::systemFilePanelOpen());
        click (1.0);
        CHECK_EQ (clicked, 0);
        if (auto* box = uikf::drawnFilePanel())
        {
            CHECK_EQ (box->okButton().getButtonText(), kf::String ("Open"));
            CHECK (! box->okButton().isEnabledItself());
            box->browser().list().selectRow (0);
            CHECK (box->okButton().isEnabledItself());
            box->okPressed();
        }
        CHECK (answered);
        CHECK_EQ (got.files.size(), size_t (1));
        CHECK (got.getResult() == take);
        CHECK (uikf::drawnFilePanel() == nullptr);
        CHECK (! uikf::filePanelOpen());
        click (2.0);
        CHECK_EQ (clicked, 1);
        // Cancelled: answered with nothing.
        answered = false;
        got = { { take } };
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
        JUCE_LOOK_GONE;
    }
    dir.deleteRecursively();
}
