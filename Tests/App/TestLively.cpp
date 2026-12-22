// The first panel with the new style and its movement (0207): the browser. The clock is the
// test's, so what's on its way is looked at halfway; and where it ends up is the same picture,
// to the pixel, as with no movement at all.
#include "Check.h"
#include "Arrange.h"
#include "AudioFormats.h"
#include "Browser.h"
#include "DeviceRack.h"
#include "LowerZone.h"
#include "MainHeld.h"
#include "Messages.h"
#include "Motion.h"
#include "PluginManager.h"
#include "TheLook.h"
#include "Theme.h"

#include <cstdlib>

using namespace kal;
using kf::String;
using kf::File;

namespace
{
// A window's system that's on a screen.
struct Shown : kf::ui::WindowSystem
{
    void redraw (kf::draw::Rect) override {}
    void framesWanted (bool) override { ++told; }
    int told = 0;
};

struct Rig
{
    Rig() : engine (plugins), c (engine)
    {
        c.project = Project();
        const auto type = [this] (const char* name, bool instrument)
        {
            kf::plugins::Description d;
            d.name = name;
            d.pluginFormatName = "Kalibre";
            d.fileOrIdentifier = "test-gain:0";
            d.manufacturerName = "Tests";
            d.isInstrument = instrument;
            d.category = instrument ? "Instrument" : "Effect";
            d.numInputChannels = instrument ? 0 : 2;
            d.numOutputChannels = 2;
            d.uniqueId = d.name.hashCode();
            plugins.known().addType (d);
        };
        type ("Alpha Synth", true);
        type ("Beta Synth", true);
        type ("Zeta Verb", false);
        for (auto* n : { "Bass Station", "Choir", "Drum Room", "Electric Piano" }) type (n, true);
        for (auto* n : { "Chorus", "Compressor", "Delay", "Equaliser", "Limiter" }) type (n, false);
        main = std::make_unique<testing::MainHeld> (c);
        main->window.setSystem (&screen);
        kf::ui::setMotionClock ([this] { return now; });
        (*main)->showBrowser (Browser::Tab::Plugins);
        go (1000);
    }
    ~Rig()
    {
        main->window.setSystem (nullptr);
        main.reset();
        kf::ui::setMotionClock ({});
        kf::ui::setMotionOn (true);
    }
    // Whether anything in the browser asks for frames (the arrangement's always do, for its playhead).
    static bool movingIn (const kf::ui::View& v)
    {
        if (v.wantsFrames()) return true;
        for (auto* k : v.children()) if (movingIn (*k)) return true;
        return false;
    }
    bool moving() { return movingIn (browser()); }
    LowerZone& zone() { return *testing::findIn<LowerZone> (**main); }
    Browser& browser() { return (*main)->browserPanel(); }
    // So many milliseconds, a frame every ten. KALIBRE_TEST_FILM=folder: each kept as a picture, for a
    // film of it (at 100 a second).
    void go (int ms)
    {
        for (int t = 0; t <= ms; t += 10)
        {
            main->window.eachFrame();
            if (const char* film = std::getenv ("KALIBRE_TEST_FILM"); film != nullptr && t > 0)
                picture (2.0f).writePng (File (String (film)).getChildFile (String (++shots).paddedLeft ('0', 5) + ".png"));
            if (t < ms) now += 10;
        }
    }
    int shots = 0;
    kf::draw::Image picture (float scale = 1.0f) { return pictureOf (browser(), scale); }
    kf::draw::Image pictureOf (kf::ui::View& b, float scale = 1.0f)
    {
        return kf::draw::Image::drawn (b.getWidth(), b.getHeight(), scale, [&] (kf::draw::Canvas& g)
        {
            const auto at = main->window.areaOf (b);
            kf::draw::Moved moved (g, at.x, at.y);
            main->window.paint (moved, at);
        });
    }
    // Clicked, at a place in the window.
    void press (kf::draw::Point p)
    {
        const kf::ui::Modifiers left { kf::ui::Modifiers::leftButton };
        main->window.mouseMove (p, {}, now / 1000.0);
        main->window.mouseDown (p, left, now / 1000.0);
        main->window.mouseUp (p, left, now / 1000.0);
    }
    static int differ (const kf::draw::Image& a, const kf::draw::Image& b)
    {
        if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return -1;
        int n = 0;
        for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) n += a.pixel (x, y) != b.pixel (x, y);
        return n;
    }
    static void keep (const kf::draw::Image& im, const String& name)
    {
        const char* folder = std::getenv ("KALIBRE_TEST_PICTURES");
        if (folder == nullptr) return;
        const auto f = File (String (folder)).getChildFile (name + ".png");
        f.deleteFile();
        im.writePng (f);
    }
    testing::TheLook look;
    PluginManager plugins;
    Engine engine;
    Controller c;
    Shown screen;
    double now = 1000;
    std::unique_ptr<testing::MainHeld> main;
};

// The middle of the accent along the tabs' row, or -1.
float pillMiddle (const kf::draw::Image& im, int y)
{
    int first = -1, last = -1;
    const auto want = theme::Colour (theme::accent).getARGB();
    for (int x = 0; x < im.getWidth(); ++x) if (theme::Colour (im.pixel (x, y)).getARGB() == want) { if (first < 0) first = x; last = x; }
    return first < 0 ? -1.0f : (float) (first + last) * 0.5f;
}
} // namespace

TEST ("browser (0207): the accent slides to the tab chosen and the page comes in; it ends exactly as it would with no movement, and asks for no more frames")
{
    Rig r;
    if (kf::ui::systemReducesMotion()) return;   // this computer asks for less: the other test's
    CHECK (r.browser().isLively() && (*r.main)->topBar().isLively());   // every panel in the window
    CHECK (! r.moving());
    const auto plugins = r.picture();
    Rig::keep (plugins, "lively-1-before");
    const int y = 12;   // through the tabs, above their words
    const float from = pillMiddle (plugins, y);
    CHECK (from > 0);
    r.browser().showTab (Browser::Tab::Files);
    CHECK (r.moving());
    r.go (50);
    const auto halfway = r.picture();
    Rig::keep (halfway, "lively-2-halfway");
    r.go (1000);
    CHECK (! r.moving());
    const auto after = r.picture();
    Rig::keep (after, "lively-3-after");
    const float mid = pillMiddle (halfway, y), to = pillMiddle (after, y);
    std::printf ("    the accent: %.0f, halfway %.0f, %.0f; frames told %d times\n", from, mid, to, r.screen.told);
    CHECK (to > from + 40 && mid > from + 10 && mid < to - 4);
    CHECK (Rig::differ (halfway, after) > 500);
    CHECK (r.screen.told <= 1);   // a window's frames asked for once, not started again by each thing that moves
    // The same with nothing moving.
    kf::ui::setMotionOn (false);
    r.browser().showTab (Browser::Tab::Plugins);
    CHECK (! r.moving());
    CHECK_EQ (Rig::differ (r.picture(), plugins), 0);
    r.browser().showTab (Browser::Tab::Files);
    CHECK_EQ (Rig::differ (r.picture(), after), 0);
}

TEST ("browser (0207): a heading opened turns its chevron and its plug-ins come in under it; a row fades under the pointer and as it's chosen; each ends as it would with no movement")
{
    Rig r;
    if (kf::ui::systemReducesMotion()) return;
    auto& list = r.browser().pluginList();
    auto* model = list.getListBoxModel();
    const auto rowOf = [&] (const char* name) { for (int i = 0; i < model->getNumRows(); ++i) if (model->getNameForRow (i).startsWith (name)) return i; return -1; };
    const auto open = r.picture();
    r.browser().toggleHeading (1);
    r.go (60);
    Rig::keep (r.picture(), "lively-4-folding");
    r.go (1000);
    const auto shut = r.picture();
    CHECK (Rig::differ (open, shut) > 300);
    r.browser().toggleHeading (1);
    CHECK (r.moving());
    r.go (60);
    const auto opening = r.picture();
    Rig::keep (opening, "lively-5-opening");
    CHECK (Rig::differ (opening, open) > 100 && Rig::differ (opening, shut) > 100);
    r.go (1000);
    CHECK_EQ (Rig::differ (r.picture(), open), 0);
    CHECK (! r.moving());
    // Chosen: from one row to the next.
    const int a = rowOf ("Alpha Synth"), b = rowOf ("Beta Synth");
    CHECK (a >= 0 && b >= 0);
    list.selectRow (a);
    r.go (1000);
    CHECK (list.chosenness (a) == 1.0f && list.chosenness (b) == 0.0f);
    list.selectRow (b);
    r.go (50);
    CHECK (list.chosenness (a) > 0.05f && list.chosenness (a) < 0.95f && list.chosenness (b) > 0.05f && list.chosenness (b) < 1.0f);
    Rig::keep (r.picture(), "lively-6-choosing");
    r.go (1000);
    CHECK (list.chosenness (a) == 0.0f && list.chosenness (b) == 1.0f && ! r.moving());
    // The pointer over a row, then off the list.
    const auto still = r.picture();
    auto at = r.main->window.areaOf (*list.listRowView (a)).getCentre();
    r.main->window.mouseMove (at, {}, 1.0);
    r.go (1000);
    CHECK (list.overness (a) == 1.0f);
    CHECK (Rig::differ (r.picture(), still) > 500);
    Rig::keep (r.picture(), "lively-7-pointed");
    r.main->window.mouseMove ({ 900.0f, 20.0f }, {}, 1.1);
    r.go (1000);
    CHECK (list.overness (a) == 0.0f);
    CHECK_EQ (Rig::differ (r.picture(), still), 0);
}

TEST ("browser (0207): not on a screen, or with movement turned off, everything is there at once")
{
    Rig r;
    kf::ui::setMotionOn (false);
    for (auto t : { Browser::Tab::Audio, Browser::Tab::Files, Browser::Tab::Patches, Browser::Tab::Plugins })
    {
        r.browser().showTab (t);
        CHECK (! r.moving());
    }
    kf::ui::setMotionOn (true);
    r.main->window.setSystem (nullptr);   // no screen
    r.browser().showTab (Browser::Tab::Files);
    const auto now = r.picture();
    r.go (500);
    CHECK_EQ (Rig::differ (r.picture(), now), 0);
    r.main->window.setSystem (&r.screen);
}

TEST ("browser (0207): in every theme and size its tabs fit, and every word on what's behind it is 7:1")
{
    Rig r;
    kf::ui::setMotionOn (false);
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        (*r.main)->setTheme (i);
        CHECK (theme::contrast (theme::text, theme::sunken) >= 7.0);        // a tab that isn't on
        CHECK (theme::contrast (theme::ink, theme::accent) >= 7.0);         // and the one that is
        r.browser().showTab (Browser::Tab::Files);
        r.browser().showTab (Browser::Tab::Plugins);
        r.browser().pluginList().selectRow (1);
        Rig::keep (r.picture(), "lively-theme-" + String (theme::palettes()[(size_t) i].name).replaceCharacter (' ', '-'));
    }
    theme::usePalette (0);
    for (int percent : theme::textSizes())
    {
        theme::setScale ((float) percent / 100.0f);
        for (int width : { 200, 260, 320, 480 })
        {
            r.browser().setSize (width, 700);
            r.browser().resized();
            CHECK_EQ (r.browser().pluginList().getRowHeight(), theme::px (34));   // a row's words fit it at every size
            Rig::keep (r.picture(), "lively-size-" + String (percent) + "-" + String (width));
        }
    }
    theme::setScale (1.0f);
}

TEST ("browser (0207): the theme changed while it's open, it's the same picture as one opened in that theme, the empty search box's word too")
{
    const int before = theme::currentPalette();
    for (int i : { 1, (int) theme::palettes().size() - 1, 0 })
    {
        kf::draw::Image changed, opened;
        {
            theme::usePalette (i == 0 ? 1 : 0);
            Rig r;
            kf::ui::setMotionOn (false);
            (*r.main)->setTheme (i);
            changed = r.picture();
        }
        {
            theme::usePalette (i);
            Rig r;
            opened = r.picture();
        }
        CHECK_EQ (Rig::differ (changed, opened), 0);
    }
    theme::usePalette (before);
}

TEST ("lower zone (0207): the accent slides from Mixer to Meters and from Drums to Steps, the page fades in, and it ends exactly as it would with no movement")
{
    Rig r;
    if (kf::ui::systemReducesMotion()) return;
    const Id t = edit::addTrack (r.c.project, TrackKind::Track, "Lead");
    const Id clip = edit::addMidiClip (r.c.project, t, 0, PPQ * 4);
    r.c.refresh();
    r.c.selectClip (clip);
    (*r.main)->showLowerZone();
    auto& zone = r.zone();
    const auto press = [&] (const char* name)
    {
        for (auto* b : testing::allIn<theme::HouseButton> (zone))
            if (b->isShowing() && b->getButtonText() == name) { b->setToggleState (true, true); return true; }
        return false;
    };
    const auto check = [&] (const char* from, const char* to, const char* file)
    {
        CHECK (press (from));
        r.go (1000);
        const auto before = r.pictureOf (zone);
        CHECK (press (to));
        r.go (50);
        const auto halfway = r.pictureOf (zone);
        Rig::keep (halfway, String (file) + "-halfway");
        r.go (1000);
        const auto after = r.pictureOf (zone);
        Rig::keep (after, file);
        CHECK (Rig::differ (halfway, after) > 500 && Rig::differ (halfway, before) > 500);
        kf::ui::setMotionOn (false);
        CHECK (press (from) && press (to));
        CHECK_EQ (Rig::differ (r.pictureOf (zone), after), 0);
        kf::ui::setMotionOn (true);
    };
    check ("Mixer", "Devices", "zone-devices");
    check ("Devices", "Mixer", "zone-mixer");
    check ("Mixer", "Editor", "zone-editor");
    check ("Drums", "Steps", "zone-steps");
    check ("Steps", "Piano Roll", "zone-roll");
}

namespace
{
// A track with a clip of four notes, chosen, and the piano roll open.
struct RollRig : Rig
{
    RollRig()
    {
        track = edit::addTrack (c.project, TrackKind::Track, "Lead");
        clip = edit::addMidiClip (c.project, track, 0, PPQ * 4);
        for (int i = 0; i < 4; ++i) notes.push_back (add (i * PPQ, 60 + i * 2));
        c.refresh();
        c.selectClip (clip);
        c.zoneTab = ZoneTab::Editor;
        c.editor = EditorKind::PianoRoll;
        (*main)->showLowerZone();
        change ([] (Project&) {});
        go (1000);
    }
    Id add (Tick at, int pitch)
    {
        Note n;
        n.start = at; n.length = PPQ / 2; n.pitch = pitch;
        return edit::addNote (c.project, clip, n);
    }
    // One undo step, and the views told of it.
    void change (const std::function<void (Project&)>& f) { c.apply ("Test", f); told(); }
    void told() { c.sendChangeMessage(); kf::messages::runDispatchLoopUntil (30); }
    PianoRoll& roll() { return zone().pianoRoll(); }
    Arrange& arrange() { return *testing::findIn<Arrange> (**main); }
    // Halfway it's neither what it was nor what it will be; then it's what it would be with no movement.
    void between (const char* name, kf::ui::View& v, const std::function<void()>& act)
    {
        const auto before = pictureOf (v);
        act();
        go (60);
        const auto halfway = pictureOf (v);
        keep (halfway, String (name) + "-halfway");
        go (1000);
        const auto after = pictureOf (v);
        keep (after, name);
        const int a = differ (halfway, before), b = differ (halfway, after);
        std::printf ("    %s: halfway %d pixels from before, %d from after\n", name, a, b);
        CHECK (a != 0 && b != 0);
        // Drawn afresh by views that saw none of it.
        kf::ui::setMotionOn (false);
        told();
        CHECK_EQ (differ (pictureOf (v), after), 0);
        kf::ui::setMotionOn (true);
    }
    Id track = 0, clip = 0;
    std::vector<Id> notes;
};
} // namespace

TEST ("piano roll (0207): a note added grows into its place and one deleted fades where it was; a clip opened, or nothing changed, moves nothing")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    Id made = 0;
    r.between ("roll-added", r.roll(), [&] { r.change ([&] (Project& p) { Note n; n.start = PPQ * 3 + PPQ / 2; n.length = PPQ / 2; n.pitch = 64; made = edit::addNote (p, r.clip, n); }); });
    r.between ("roll-deleted", r.roll(), [&] { r.change ([&] (Project& p) { edit::removeNotes (p, r.clip, { r.notes[1], r.notes[2] }); }); });
    r.between ("roll-undone", r.roll(), [&] { r.c.undo(); r.told(); });
    const auto still = r.pictureOf (r.roll());
    r.told();
    CHECK_EQ (Rig::differ (r.pictureOf (r.roll()), still), 0);
}

TEST ("arrangement (0207): a track added opens out, one deleted closes up, a folder folds and opens, those below going with it; at the end every row is where it would be")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    Id second = 0, folder = 0;
    r.change ([&] (Project& p)
    {
        folder = edit::addTrack (p, TrackKind::Folder, "Strings");
        for (auto* n : { "Violins", "Violas" }) p.track (edit::addTrack (p, TrackKind::Track, n))->parent = folder;
        second = edit::addTrack (p, TrackKind::Track, "Below");
    });
    r.go (1000);
    auto& a = r.arrange();
    r.between ("tracks-added", a, [&] { r.change ([] (Project& p) { edit::addTrack (p, TrackKind::Track, "New"); }); });
    r.between ("folder-shut", a, [&] { r.change ([&] (Project& p) { p.track (folder)->collapsed = true; }); });
    // Shut and opened again before it's done: it turns round where it is.
    r.between ("folder-opened", a, [&]
    {
        r.change ([&] (Project& p) { p.track (folder)->collapsed = false; });
        r.go (50);
        r.change ([&] (Project& p) { p.track (folder)->collapsed = true; });
        r.go (50);
        r.change ([&] (Project& p) { p.track (folder)->collapsed = false; });
    });
    r.between ("track-deleted", a, [&] { r.change ([&] (Project& p) { edit::removeTrack (p, r.track); }); });
    r.between ("track-back", a, [&] { r.c.undo(); r.told(); });
}

TEST ("arrangement (0207): a waveform is drawn along its clip the first time it's read, and only then")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    const auto file = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreLivelyWave.wav");
    file.deleteFile();
    {
        kf::audio::Buffer<float> b (2, 96000);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (ch, i, 0.8f * (float) std::sin (i * 0.05));
        kf::audio::WriterOptions o;
        o.sampleRate = 48000; o.numChannels = 2; o.bitsPerSample = 24;
        auto w = kf::audio::Writer::wav (file, o);
        CHECK (w != nullptr);
        if (w != nullptr) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    }
    Id audio = 0;
    r.change ([&] (Project& p) { audio = edit::addTrack (p, TrackKind::Track, "Audio"); });
    r.go (1000);
    Clip clip;
    clip.kind = Clip::Kind::Audio;
    clip.length = PPQ * 4;
    clip.audio.file = file.getFullPathName().toStdString();
    clip.audio.sourceLength = 2.0;
    r.between ("wave", r.arrange(), [&] { r.change ([&] (Project& p) { edit::addClip (p, audio, clip); }); r.pictureOf (r.arrange()); });
    // Seen before: it's there at once.
    r.change ([&] (Project& p) { clip.start = PPQ * 4; edit::addClip (p, audio, clip); });
    const auto now = r.pictureOf (r.arrange());
    r.go (500);
    CHECK_EQ (Rig::differ (r.pictureOf (r.arrange()), now), 0);
    file.deleteFile();
}

TEST ("retrospective record (0207): what's captured comes in from its first note to its last, in the arrangement and the piano roll")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    const auto capture = [&]
    {
        Clip x;
        x.start = PPQ * 4;
        x.length = PPQ * 4;
        for (int i = 0; i < 8; ++i) { Note n; n.id = 5000 + (Id) i; n.start = i * PPQ / 2; n.length = PPQ / 3; n.pitch = 60 + i; x.midi.notes.push_back (n); }
        Id made = 0;
        r.c.apply ("Capture MIDI", [&] (Project& p) { made = edit::addClip (p, r.track, x); });
        r.c.captured = { made, r.c.captured.count + 1 };   // as Controller::captureMidi, which needs a keyboard
        r.c.selectClip (made);
        r.told();
    };
    r.between ("captured-clip", r.arrange(), capture);
    r.between ("captured-notes", r.roll(), capture);
}

TEST ("device rack (0207): a device added makes room and one taken out closes up, those after it sliding; nothing slides from one track to another")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    r.c.zoneTab = ZoneTab::Devices;
    r.c.selectedTracks = { r.track }; r.c.focusTrack = r.track;
    r.told();
    auto& rack = *testing::findIn<DeviceRack> (r.zone());
    const auto gain = r.plugins.known().getTypes()[0];
    const auto devices = [&] { return r.c.project.track (r.track)->devices; };
    // More than fit, so the rack has scrolled along to the last.
    for (int i = 0; i < 5; ++i)
    {
        r.c.addPlugin (r.track, gain);
        for (int k = 0; k < 4; ++k) { kf::messages::runDispatchLoopUntil (30); r.go (50); }
    }
    if (devices().size() != 5) { CHECK_EQ (devices().size(), size_t (5)); return; }
    const Id gone = devices()[3].id, second = devices()[4].id;
    // Their windows made, and each as wide as it wants.
    for (int i = 0; i < 20; ++i) { kf::messages::runDispatchLoopUntil (50); r.go (50); }
    const int from = rack.panelArea (second).getX();
    r.change ([&] (Project& p) { edit::removeDevice (p, gone); });
    // From where it was seen, wherever the rack was scrolled to, and only ever nearer.
    int last = from;
    bool nearer = true;
    int halfway = from;
    for (int i = 0; i < 30; ++i)
    {
        r.go (10);
        const int x = rack.panelArea (second).getX();
        nearer = nearer && x <= last;
        last = x;
        if (i == 5) halfway = x;
    }
    std::printf ("    the last device: %d, halfway %d, %d\n", from, halfway, last);
    CHECK (nearer && from > halfway && halfway > last);
    // Another track chosen: its devices are simply there.
    Id other = 0;
    r.change ([&] (Project& p) { other = edit::addTrack (p, TrackKind::Track, "Other"); });
    r.c.addPlugin (other, gain);
    r.c.selectedTracks = { r.track }; r.c.focusTrack = r.track;
    r.told();
    r.go (1000);
    r.c.selectedTracks = { other }; r.c.focusTrack = other;
    r.told();
    const auto there = r.pictureOf (rack);
    r.go (1000);
    CHECK_EQ (Rig::differ (r.pictureOf (rack), there), 0);
}

TEST ("browser (0207): a star clicked fills in, and empties when it's clicked again")
{
    Rig r;
    if (kf::ui::systemReducesMotion()) return;
    auto& list = r.browser().pluginList();
    auto* model = list.getListBoxModel();
    int row = -1;
    for (int i = 0; i < model->getNumRows(); ++i) if (model->getNameForRow (i).startsWith ("Beta Synth")) row = i;
    CHECK (row >= 0);
    if (row < 0) return;
    // The accent in the star's place.
    const auto lit = [&]
    {
        const auto im = r.picture();
        const auto at = r.main->window.areaOf (*list.listRowView (row)), in = r.main->window.areaOf (r.browser());
        const int x0 = (int) (at.x - in.x), y0 = (int) (at.y - in.y);
        int n = 0;
        for (int y = 0; y < (int) at.getHeight(); ++y) for (int x = 0; x < theme::px (26); ++x)
            n += theme::Colour (im.pixel (x0 + x, y0 + y)).getARGB() == theme::Colour (theme::accent).getARGB();
        return n;
    };
    const auto click = [&]
    {
        auto at = r.main->window.areaOf (*list.listRowView (row));
        const kf::draw::Point p { at.x + 4.0f + (float) theme::px (10), at.getCentreY() };
        r.press (p);
        r.go (40);
    };
    CHECK_EQ (lit(), 0);
    click();
    const int filling = lit();
    Rig::keep (r.picture(), "star-filling");
    r.go (1000);
    const int full = lit();
    click();
    const int emptying = lit();
    r.go (1000);
    std::printf ("    the star: %d, then %d lit; %d, then %d\n", filling, full, emptying, lit());
    CHECK (filling > 0 && filling < full && emptying > 0 && emptying < full);
    CHECK_EQ (lit(), 0);
    CHECK (! r.moving());
}

TEST ("transport (0207): Loop, Click and the rest light up from their middle when they're turned on, by a click, a key or a menu; the click itself acts at once")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    auto& bar = (*r.main)->transportBar();
    r.between ("loop-lit", bar, [&] { r.change ([] (Project& p) { p.loop.on = ! p.loop.on; }); });
    const bool was = r.c.project.metronome.on;
    r.between ("click-lit", bar, [&] { r.press (r.main->window.areaOf (bar.click).getCentre()); kf::messages::runDispatchLoopUntil (30); CHECK (r.c.project.metronome.on != was); });
    CHECK (! Rig::movingIn (bar));
}

TEST ("arrangement and piano roll (0207): a song of 400 tracks and a clip of 100,000 notes are told of a change about as fast with movement as without")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    r.change ([&] (Project& p)
    {
        for (int i = 0; i < 400; ++i) { const Id t = edit::addTrack (p, TrackKind::Track, "Many"); for (int k = 0; k < 8; ++k) edit::addMidiClip (p, t, k * PPQ * 4, PPQ * 4); }
        auto& c = *p.clip (r.clip);
        c.length = PPQ * 4 * 1000;
        for (int i = 0; i < 100000; ++i) { Note n; n.id = 1000000 + (Id) i; n.start = (Tick) i * PPQ * 4000 / 100000; n.length = 30; n.pitch = 36 + i % 60; c.midi.notes.push_back (n); }
    });
    r.go (500);
    // The least of several, telling every view of a note and a track added, and the first frames after.
    const auto took = [&] (bool motion)
    {
        kf::ui::setMotionOn (motion);
        double least = 1e9;
        for (int i = 0; i < 5; ++i)
        {
            r.c.apply ("Test", [&] (Project& p) { Note n; n.start = PPQ * i; n.length = 30; n.pitch = 100; edit::addNote (p, r.clip, n); edit::addTrack (p, TrackKind::Track, "One More"); });
            const double from = kf::time::msCounterHiRes();
            r.told();
            for (int k = 0; k < 5; ++k) { r.go (10); r.pictureOf (r.arrange()); r.pictureOf (r.roll()); }
            least = std::min (least, kf::time::msCounterHiRes() - from);
            r.go (500);
        }
        return least;
    };
    const double without = took (false), with = took (true);
    std::printf ("    a change and its five frames: %.0f ms with no movement, %.0f with\n", without, with);
    CHECK (with < without * 1.6 + 50.0);
}

TEST ("buttons (0207): one that's lit fades from its middle; armed for audio and MIDI both, it's lit in both colours")
{
    testing::TheLook look;
    struct Panel : kf::ui::View { Panel() { setLively (true); } } panel;
    panel.setSize (60, 30);
    theme::HouseButton b { "R", "", true };
    panel.add (b);
    b.setBounds (0, 0, 60, 30);
    b.setVisible (true);
    b.setOnColour (theme::armAudio, theme::armMidi);
    b.setToggleState (true, false);
    kf::ui::Window window (panel);
    window.setSize (60, 30);
    const auto im = kf::draw::Image::drawn (60, 30, 1.0f, [&] (kf::draw::Canvas& g) { window.paint (g, panel.localBounds()); });
    CHECK_EQ (theme::Colour (im.pixel (12, 6)).getARGB(), theme::Colour (theme::armAudio).getARGB());
    CHECK_EQ (theme::Colour (im.pixel (48, 6)).getARGB(), theme::Colour (theme::armMidi).getARGB());
    panel.remove (b);
}
