// The first panel with the new style and its movement (0207): the browser. The clock is the
// test's, so what's on its way is looked at halfway; and where it ends up is the same picture,
// to the pixel, as with no movement at all.
#include "Check.h"
#include "Arrange.h"
#include "AudioFormats.h"
#include "Browser.h"
#include "DeviceRack.h"
#include "DrumMachine.h"
#include "Editors.h"
#include "GpuView.h"
#include "JsfxDevice.h"
#include "LuaTool.h"
#include "MadeDevice.h"
#include "LowerZone.h"
#include "MainHeld.h"
#include "WaitUntil.h"
#include "Messages.h"
#include "Motion.h"
#include "PatternEditors.h"
#include "PluginManager.h"
#include "SampleEditor.h"
#include "TheLook.h"
#include "Theme.h"

#include "ysfx.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <tuple>

using namespace kal;
using kf::String;
using kf::File;

namespace
{
// A window's system that's on a screen.
struct Shown : kf::ui::WindowSystem
{
    void redraw (kf::draw::Rect) override { ++asked; }
    int asked = 0;
    void framesWanted (bool) override { ++told; }
    float pixelScale() const override { return scale; }
    int told = 0;
    float scale = 1.0f;
};

struct Rig
{
    // Its made-up plug-ins in a folder of its own, not in the other tests' list.
    static kf::File ownFolder()
    {
        const auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreLivelyTests");
        f.deleteRecursively();
        f.createDirectory();
        return f;
    }
    Rig() : plugins (ownFolder()), engine (plugins), c (engine)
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
        inSoftware (**main);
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
    // The heavy views drawn by the software every time. Which draws a frame, it or the graphics card,
    // goes by the computer's speed then, and their soft edges are a shade apart: pictures compared
    // to the pixel are all to be the one's.
    static void inSoftware (kf::ui::View& v)
    {
        if (v.isDrawnOnCard()) for (bool over : { false, true }) v.cardDrawing (over).from = kf::gpu::ViewDrawing::byTime - 1;
        for (auto* k : v.children()) inSoftware (*k);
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
    // Until they have been: a message of its own comes after the change's.
    void told()
    {
        c.sendChangeMessage();
        const auto come = std::make_shared<bool> (false);
        kf::messages::post ([come] { *come = true; });
        testing::waitUntil ([&] { return *come; });
        kf::messages::runDispatchLoopUntil (30);
    }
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

TEST ("drums and steps (0207): a hit or a step added grows in, one taken away shrinks out, by a click, Random or Undo; another clip chosen is there at once")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    const auto show = [&] (EditorKind k) { r.c.editor = k; (*r.main)->showLowerZone(); r.told(); r.go (1000); };
    const auto hit = [&] (int pitch, int step, NoteFrom from) { return [&r, pitch, step, from] { r.change ([&] (Project& p) { Note n; n.start = r.c.grid * step; n.length = r.c.grid / 2; n.pitch = pitch; n.from = from; edit::addNote (p, r.clip, n); }); }; };
    show (EditorKind::Drums);
    auto& drums = *testing::findIn<DrumGrid> (r.zone());
    r.between ("drums-added", drums, hit (49, 3, NoteFrom::Drums));
    r.between ("drums-undone", drums, [&] { r.c.undo(); r.told(); });
    // By a click, in the first row's fifth step.
    const auto at = r.main->window.areaOf (drums);
    const float left = (float) theme::px (96), wide = (at.w - left) / 16.0f;
    r.between ("drums-clicked", drums, [&] { r.press ({ at.x + left + 4.5f * wide, at.y + (float) theme::px (34) + 4.0f + (float) theme::px (12) }); });
    show (EditorKind::Steps);
    auto& steps = *testing::findIn<StepSequencer> (r.zone());
    r.between ("steps-added", steps, hit (72, 5, NoteFrom::Steps));
    r.between ("steps-undone", steps, [&] { r.c.undo(); r.told(); });
    // Another clip: there at once.
    const Id other = edit::addMidiClip (r.c.project, r.track, PPQ * 8, PPQ * 4);
    { Note n; n.start = 0; n.length = PPQ / 4; n.pitch = 65; n.from = NoteFrom::Steps; edit::addNote (r.c.project, other, n); }
    r.c.selectClip (other);
    r.told();
    r.go (0);
    const auto first = r.pictureOf (steps);
    r.go (1000);
    CHECK_EQ (Rig::differ (first, r.pictureOf (steps)), 0);
}

TEST ("Euclidean (0207): hits that move and steps that come or go pass from one to the other; a drum added fades in")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    r.c.editor = EditorKind::Euclid;
    (*r.main)->showLowerZone();
    r.told();
    r.go (1000);
    auto& euclid = *testing::findIn<EuclidEditor> (r.zone());
    std::vector<kf::ui::Slider*> dials;
    const std::function<void (kf::ui::View&)> look = [&] (kf::ui::View& v) { if (auto* d = dynamic_cast<kf::ui::Slider*> (&v); d != nullptr && (d->getTitle() == "Steps" || d->getTitle() == "Hits" || d->getTitle() == "Rotate")) dials.push_back (d); for (auto* k : v.children()) look (*k); };
    look (euclid);
    CHECK_EQ ((int) dials.size(), 9);
    if (dials.size() < 9) return;
    r.between ("euclid-hits", euclid, [&] { dials[1]->setValue (7, kf::ui::Slider::Notify::sync); });
    r.between ("euclid-steps", euclid, [&] { dials[0]->setValue (11, kf::ui::Slider::Notify::sync); });
    r.between ("euclid-rotated", euclid, [&] { dials[2]->setValue (2, kf::ui::Slider::Notify::sync); });
    const int tall = euclid.preferredHeight();
    for (auto* k : euclid.children())
        if (auto* b = dynamic_cast<kf::ui::Button*> (k); b != nullptr && b->getButtonText() == "Add Drum") 
        {
            b->triggerClick();
            kf::messages::runDispatchLoopUntil (30);
            r.go (60);
            const auto halfway = r.pictureOf (euclid);
            Rig::keep (halfway, "euclid-drum-halfway");
            r.go (1000);
            CHECK (Rig::differ (halfway, r.pictureOf (euclid)) > 0);
            break;
        }
    CHECK (euclid.preferredHeight() > tall);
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
    // Seen before: moved along, it's there at once.
    r.change ([&] (Project& p) { p.track (audio)->clips().front().start = PPQ * 4; });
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

namespace
{
// A device's window as it is in the rack, in a lively window with the test's clock.
struct DeviceRig
{
    explicit DeviceRig (testing::Made made, float scale = 1.0f) : device (std::move (made))
    {
        screen.scale = scale;
        if (device == nullptr) return;
        device->prepareToPlay (48000, 512);
        kf::ui::setMotionClock ([this] { return now; });
        panel.reset (editors::open (*device));
        if (panel == nullptr) return;
        ground.setLively (true);
        ground.setSize ((float) panel->getWidth(), (float) panel->getHeight());
        ground.add (*panel);
        panel->setVisible (true);
        window = std::make_unique<kf::ui::Window> (ground);
        window->setSystem (&screen);
        window->setSize ((float) panel->getWidth(), (float) panel->getHeight());
        wait (600);
    }
    ~DeviceRig()
    {
        if (window) window->setSystem (nullptr);
        if (panel) ground.remove (*panel);
        window.reset();
        panel.reset();
        kf::ui::setMotionClock ({});
        kf::ui::setMotionOn (true);
    }
    // The script's own frames go by real time; what moves by the test's.
    void wait (int ms)
    {
        for (int t = 0; t < ms; t += 30)
        {
            // Played, as the engine would: Instant Virtual Instrument's articulation is the sound's to change.
            kf::audio::Buffer<float> b (kf::largest (2, device->getTotalNumInputChannels(), device->getTotalNumOutputChannels()), 512);
            b.clear();
            kf::midi::Buffer m;
            device->processBlock (b, m);
            kf::messages::runDispatchLoopUntil (30);
            go (0);
        }
    }
    void go (int ms) { for (int t = 0; t <= ms; t += 10) { window->eachFrame(); if (t < ms) now += 10; } }
    kf::draw::Image picture() { return kf::draw::Image::drawn ((int) ground.bounds().w, (int) ground.bounds().h, 1.0f, [&] (kf::draw::Canvas& g) { window->paint (g, ground.localBounds()); }); }
    void down (kf::draw::Point p) { window->mouseDown (p, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), now / 1000.0); }
    void up (kf::draw::Point p) { window->mouseUp (p, {}, now / 1000.0); }

    testing::Made device;
    Shown screen;
    double now = 1000;
    kf::ui::View ground;
    editors::Owned panel;
    std::unique_ptr<kf::ui::Window> window;
};

const JsfxSpec& scriptCalled (const char* id) { for (auto& s : jsfxDevices()) if (String (s.id) == id) return s; return jsfxDevices().front(); }
const LuaToolSpec& toolCalled (const char* id) { for (auto& s : luaTools()) if (String (s.id) == id) return s; return luaTools().front(); }
} // namespace

TEST ("devices (0207): a click in a script's window, Instant Virtual Instrument or the Drum Machine passes from how it was to how it is; a drag follows the hand at once; no movement, no fade")
{
    testing::TheLook look;
    if (kf::ui::systemReducesMotion()) return;
    PluginManager plugins;
    struct Try { const char* name; std::function<testing::Made()> make; kf::draw::Point at; };
    const std::vector<Try> tries {
        { "audio-drawer", [] { return testing::Made (makeJsfx (jsfxRef (scriptCalled ("audio-drawer")))); }, { 59, 373 } },          // the Smooth tool
        { "good-idea", [] { return testing::Made (makeLuaTool (luaToolRef (toolCalled ("good-idea")))); }, { 181, 81 } },            // Phrase
        { "orchestration-helper", [] { return testing::Made (makeLuaTool (luaToolRef (toolCalled ("orchestration-helper")))); }, { 96, 287 } },   // Woodwind
        { "instant-virtual-instrument", [] { return testing::Made (makeInstantVirtualInstrument()); }, { 221, 397 } },              // Legato
        { "drums", [&] { return testing::Made (std::make_unique<DeviceInstance> (std::make_unique<DrumMachine> (plugins))); }, { 700, 150 } },   // a step
    };
    for (auto& t : tries)
        for (bool moves : { true, false })
        {
            DeviceRig r (t.make());
            CHECK ((r.device != nullptr && r.window != nullptr));
            if (r.window == nullptr) continue;
            kf::ui::setMotionOn (moves);
            r.window->mouseMove (t.at, {}, r.now / 1000.0);
            r.wait (300);
            r.go (1000);
            const auto before = r.picture();
            r.down (t.at);
            r.wait (150);
            r.up (t.at);
            r.wait (300);
            r.go (70);
            const auto halfway = r.picture();
            r.go (1000);
            const auto after = r.picture();
            const int a = Rig::differ (halfway, before), b = Rig::differ (halfway, after);
            std::printf ("    %s%s: halfway %d pixels from before, %d from after\n", t.name, moves ? "" : ", no movement", a, b);
            if (moves)
            {
                Rig::keep (before, "device-" + String (t.name) + "-1");
                Rig::keep (halfway, "device-" + String (t.name) + "-2");
                Rig::keep (after, "device-" + String (t.name) + "-3");
            }
            CHECK (a > 300);
            if (moves) CHECK (b > 300); else CHECK (b < 60);   // a caret may blink
        }
    // Drawn with, by a drag: the script's picture itself, all the way.
    DeviceRig r (testing::Made (makeJsfx (jsfxRef (scriptCalled ("audio-drawer")))));
    if (r.window == nullptr) return;
    r.window->mouseMove ({ 300, 400 }, {}, r.now / 1000.0);
    r.wait (300);
    r.go (1000);
    r.down ({ 300, 400 });
    for (int x = 310; x < 500; x += 10) { r.window->mouseDrag ({ (float) x, 380 }, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), r.now / 1000.0); r.wait (30); }
    r.wait (200);
    const auto drawing = r.picture();
    r.go (500);
    Rig::keep (drawing, "drag-1");
    Rig::keep (r.picture(), "drag-2");
    CHECK_EQ (Rig::differ (r.picture(), drawing), 0);
    r.up ({ 500, 380 });
}

// Asked by the musician: "there are 2 that don't seem to fill the window properly" (22 December).
// Midular, the one script that doesn't ask for a sharp screen's pixels, was drawn at half its size there.
TEST ("devices (0205): every script device draws over its whole window, on an ordinary screen and a sharp one")
{
    testing::TheLook look;
    std::vector<std::pair<String, std::function<testing::Made()>>> all;
    for (auto& s : jsfxDevices()) all.push_back ({ s.id, [&s] { return testing::Made (makeJsfx (jsfxRef (s))); } });
    for (auto& t : luaTools()) all.push_back ({ t.id, [&t] { return testing::Made (makeLuaTool (luaToolRef (t))); } });
    for (auto& [id, make] : all)
        for (const float scale : { 1.0f, 2.0f })
        {
            DeviceRig r (make(), scale);
            CHECK ((r.device != nullptr && r.window != nullptr));
            if (r.window == nullptr) return;
            r.wait (900);
            const auto p = r.picture();
            // Its last column and row with anything drawn on its ground, as parts of the window.
            const int w = p.getWidth(), h = p.getHeight();
            std::map<std::uint32_t, int> colours;
            for (int y = 0; y < h; y += 4) for (int x = 0; x < w; x += 4) ++colours[p.pixel (x, y)];
            std::uint32_t ground = 0; int most = 0;
            for (auto& [c, n] : colours) if (n > most) { most = n; ground = c; }
            const auto drawn = [&] (int x, int y)
            {
                const kf::draw::Colour a (p.pixel (x, y)), b (ground);
                return std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()) > 24;
            };
            int right = 0, bottom = 0;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    if (drawn (x, y)) { right = kf::largest (right, x); bottom = y; }
            std::printf ("    %s at %.0f: to %.2f across, %.2f down\n", id.toRawUTF8(), (double) scale, (double) right / w, (double) bottom / h);
            Rig::keep (p, "fills-" + (id + (scale > 1.0f ? "-sharp" : "-plain")));
            CHECK ((double) right / w > (id == "legato-creator-midi" ? 0.5 : 0.8));   // that one's two lines of words, no more
            CHECK ((double) bottom / h > 0.7);
        }
}

// The scripts have Kalibre's themes and fades of their own now, for REAPER. Kalibre does both itself, from outside.
TEST ("devices (0210): a script's own theme and fades are left to Kalibre: no parameter for them, nothing turned twice, whatever it was left on")
{
    testing::TheLook look;
    theme::usePalette (0);
    int withThem = 0, own = 0;
    for (auto& s : jsfxDevices())
    {
        DeviceRig r (makeJsfx (jsfxRef (s)));
        CHECK ((r.device != nullptr && r.window != nullptr));
        if (r.window == nullptr) return;
        for (auto* p : r.device->getParameters())
        {
            const auto name = p->getName (100);
            if (name == "Theme" || name == "Fades") { std::printf ("  %s has a parameter called %s\n", s.id, name.toRawUTF8()); CHECK (false); }
        }
        auto* fx = jsfxEffect (*r.device);
        for (std::uint32_t i = 0; i < 256; ++i)
            if (ysfx_slider_exists (fx, i) && String::fromUTF8 (ysfx_slider_get_name (fx, i)).trimCharactersAtStart ("-") == "Theme") { ysfx_slider_set_value (fx, i, 4, true); ++withThem; }
        r.wait (300);
        CHECK_EQ (jsfxVariable (*r.device, "kt_host"), 1.0);
        CHECK_EQ (jsfxVariable (*r.device, "kt_n"), 0.0);
        ++own;
    }
    CHECK ((own >= 14 && withThem >= 14));
    for (auto [id, section] : { std::pair { "good-idea", "GoodIdea" }, { "starting-blocks", "StartingBlocks" }, { "starting-blocks-notation", "StartingBlocksNotation" },
                                { "midi-catalogue", "MidiCatalogue" }, { "orchestration-helper", "OrchestrationHelper" } })
        for (auto& t : luaTools())
        {
            if (String (t.id) != id) continue;
            testing::Made left = makeLuaTool (luaToolRef (t)), made = makeLuaTool (luaToolRef (t));
            luaToolRun (*left, "reaper.SetExtState ('" + String (section) + "', 'look', 'theme=4;fades=1', true)");
            const auto kept = left->getStateInformation();
            made->setStateInformation (kept.data(), (int) kept.size());
            CHECK_EQ (luaToolRun (*made, "return reaper.GetExtState ('" + String (section) + "', 'look')"), String ("theme=4;fades=1"));
            DeviceRig r (std::move (made));
            r.wait (600);
            const auto p = r.picture();
            int ground = 0;
            const auto want = theme::deviceColour (kf::draw::Colour (0xff23272E));
            for (int y = 0; y < p.getHeight(); y += 2) for (int x = 0; x < p.getWidth(); x += 2) ground += p.pixel (x, y) == want.getARGB();
            const double part = ground * 4.0 / (p.getWidth() * p.getHeight());
            std::printf ("    %s: %.0f%% its ground\n", id, part * 100);
            CHECK (part > 0.15);   // the light one's would leave none
        }
}

// Each script carries its own table of the themes, which nothing in Kalibre reads: a change to Theme.cpp must reach them all.
TEST ("devices (0243): every script's own table of themes is Kalibre's: every theme by name, in its place, colour for colour")
{
    testing::TheLook look;
    const auto& all = theme::palettes();
    // A script's greys: each theme's own of the first one's ten, by brightness. One out of its order
    // (a light theme's ground, lighter than its panels) is between those either side, as Kalibre has it.
    theme::Colour theme::Palette::* const roles[] { &theme::Palette::roll, &theme::Palette::sunken, &theme::Palette::lane, &theme::Palette::ground, &theme::Palette::rule,
                                                          &theme::Palette::scrollGrab, &theme::Palette::edge, &theme::Palette::textSecondary, &theme::Palette::text, &theme::Palette::playhead };
    std::vector<std::vector<theme::Colour>> want (all.size());   // the accent, then the ten
    for (size_t i = 1; i < all.size(); ++i)
    {
        const auto end = [&] (bool top) { return theme::Colour (top == all[i].light ? 0xff000000u : 0xffffffffu); };
        std::vector<std::pair<double, theme::Colour>> ramp { { 0.0, end (false) } };
        for (auto role : roles)
        {
            const double was = theme::luminance (ramp.back().second), is = theme::luminance (all[i].*role);
            if (ramp.size() == 1 || (all[i].light ? is <= was : is >= was)) ramp.push_back ({ theme::luminance (all.front().*role), all[i].*role });
        }
        ramp.push_back ({ 1.0, end (true) });
        want[i].push_back (all[i].accent);
        std::printf ("    %s%s:", all[i].name, all[i].light ? " (light)" : "");
        for (auto role : roles)
        {
            const double y = theme::luminance (all.front().*role);
            size_t k = 1;
            while (k + 1 < ramp.size() && ramp[k].first < y) ++k;
            want[i].push_back (ramp[k - 1].second.interpolatedWith (ramp[k].second, (float) ((y - ramp[k - 1].first) / (ramp[k].first - ramp[k - 1].first))));
        }
        for (auto c : want[i]) std::printf (" 0x%06X", (unsigned) (c.getARGB() & 0xffffffu));
        std::printf ("\n");
    }
    int tables = 0;
    for (auto& f : File (KALIBRE_SOURCE_DIR).getChildFile ("Engines").findChildFiles (File::findFiles, true))
    {
        const bool lua = f.hasFileExtension ("lua");
        if (! lua && ! f.hasFileExtension ("jsfx;jsfx-inc")) continue;
        auto text = f.loadFileAsString().toStdString();
        text.erase (std::remove (text.begin(), text.end(), '\r'), text.end());   // Windows' git checks them out with its own line ends
        const auto table = lua ? text.find ("local THEMES = {") : text.find ("function kt_pick(n)");
        if (table == std::string::npos) continue;
        ++tables;
        size_t at = table;
        int wrong = 0;
        for (size_t i = 1; i < all.size(); ++i)
        {
            // JSFX: "( // Name", then its colours. Lua: "accent = 0x..., -- Name", then black, its greys and white.
            const auto line = text.find (std::string (lua ? "-- " : "( // ") + all[i].name + "\n", at);
            if (line == std::string::npos) { ++wrong; continue; }
            size_t from = lua ? text.rfind ("accent", line) : line;
            for (size_t k = 0; k < want[i].size(); ++k)
            {
                from = text.find ("0x", from + 1);
                if (lua && k == 1) from = text.find ("0x", from + 1);   // black (white in a light one)
                const theme::Colour has (from == std::string::npos ? 0u : (std::uint32_t) std::strtoul (text.substr (from, 8).c_str(), nullptr, 16)), w = want[i][k];
                wrong += from == std::string::npos || std::max ({ std::abs (has.getRed() - w.getRed()), std::abs (has.getGreen() - w.getGreen()), std::abs (has.getBlue() - w.getBlue()) }) > 1;
            }
            at = line;
        }
        if (wrong) std::printf ("  %s: %d wrong\n", f.getFileName().toRawUTF8(), wrong);
        CHECK_EQ (wrong, 0);
    }
    std::printf ("    %d tables\n", tables);
    CHECK (tables >= 20);
}

// What someone sees in REAPER is what they see in Kalibre: some of the script's own themes beside Kalibre's.
TEST ("devices (0210): in REAPER, a script's own themes show it as Kalibre's do")
{
    testing::TheLook look;
    const std::map<String, String> sections { { "good-idea", "GoodIdea" }, { "starting-blocks", "StartingBlocks" }, { "starting-blocks-notation", "StartingBlocksNotation" },
                                              { "midi-catalogue", "MidiCatalogue" }, { "orchestration-helper", "OrchestrationHelper" } };
    std::vector<std::pair<String, std::function<testing::Made()>>> all;
    for (auto& s : jsfxDevices()) all.push_back ({ s.id, [&s] { return testing::Made (makeJsfx (jsfxRef (s))); } });
    for (auto& t : luaTools()) if (sections.count (t.id)) all.push_back ({ t.id, [&t] { return testing::Made (makeLuaTool (luaToolRef (t))); } });
    CHECK (all.size() >= 19);
    for (auto& [id, make] : all)
        for (const int theme : { 4, 7, 11, 14, 19 })   // a pale blue, Ember Gold; and a mid grey, a slate and a cream (0243)
        {
            kf::draw::Image kalibres, own;
            {
                theme::usePalette (theme);
                DeviceRig r (make(), 2.0f);
                r.wait (300);
                kalibres = r.picture();
            }
            {
                theme::setScriptsOwnLook (true);   // the slider panel over it is Kalibre's, in the theme either way
                auto made = make();
                if (auto* fx = jsfxEffect (*made))
                {
                    for (std::uint32_t i = 0; i < 256; ++i)
                        if (ysfx_slider_exists (fx, i) && String::fromUTF8 (ysfx_slider_get_name (fx, i)).trimCharactersAtStart ("-") == "Theme") ysfx_slider_set_value (fx, i, theme, true);
                }
                else
                {
                    luaToolRun (*made, "reaper.SetExtState ('" + sections.at (id) + "', 'look', 'theme=" + String (theme) + ";fades=1', true)");
                    const auto kept = made->getStateInformation();
                    made->setStateInformation (kept.data(), (int) kept.size());
                }
                DeviceRig r (std::move (made), 2.0f);
                // Legato Creator MIDI has no menu: it's in the theme of the Legato Creator on its track, which says so here.
                if (id == "legato-creator-midi")
                {
                    auto* said = jsfxGmem ("LegatoCreator", (unsigned int) jsfxVariable (*r.device, "base") + 4);
                    CHECK (said != nullptr);
                    if (said != nullptr) *said = theme;
                }
                r.wait (300);
                own = r.picture();
                theme::setScriptsOwnLook (false);
            }
            CHECK ((kalibres.getWidth() == own.getWidth() && kalibres.getHeight() == own.getHeight()));
            if (kalibres.getWidth() != own.getWidth() || kalibres.getHeight() != own.getHeight()) return;
            const String name = id + "-" + theme::palettes()[(size_t) theme].name;
            Rig::keep (kalibres, "look-kalibre-" + name);
            Rig::keep (own, "look-own-" + name);
            int apart = 0;
            for (int y = 0; y < own.getHeight(); ++y)
                for (int x = 0; x < own.getWidth(); ++x)
                {
                    const kf::draw::Colour a (own.pixel (x, y)), b (kalibres.pixel (x, y));
                    apart += std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()) > 24;
                }
            const double part = 100.0 * apart / (own.getWidth() * own.getHeight());
            std::printf ("    %s: %.2f%% apart\n", name.toRawUTF8(), part);
            // A see-through fill is turned before it's laid on by the script, after by Kalibre: a shade apart
            // over AutoCC's curve, Midular's notes and MIDI Production Center's slices (which keep their own
            // colours there), and Midular has a button for its themes. More of it shows in the stronger
            // colours of 0243: every theme's own colours are held exactly by the test above.
            // Silver Lagoon's blue grounds show it most: Reverberator's rings and meters, the slices, and the
            // soft edges of Legato Creator MIDI's few words (looked at, 0245).
            const bool blue = theme == 4;
            CHECK (part < (id == "midular" ? 30.0 : id == "autocc" ? 20.0 : id == "midi-production-center" ? (blue ? 20.0 : 12.0) : blue ? 6.0 : 4.0));
        }
}

namespace
{
double brightness (std::uint32_t argb) { return ((argb >> 16) & 255) * 0.3 + ((argb >> 8) & 255) * 0.59 + (argb & 255) * 0.11; }
// How much lighter (in all) one picture is than another in a part of it, 0 to 1 of the width across.
double lighter (const kf::draw::Image& a, const kf::draw::Image& b, double from = 0, double to = 1)
{
    double sum = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = (int) (a.getWidth() * from); x < (int) (a.getWidth() * to); ++x) sum += brightness (a.pixel (x, y)) - brightness (b.pixel (x, y));
    return sum;
}
} // namespace

TEST ("coming and going (0207): a clip, a marker, a section, a chord, a tempo and an automation point, each added, taken away and undone, passes from one to the other in the arrangement")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    auto& a = r.arrange();
    const auto each = [&] (const char* name, const std::function<void (Project&)>& add)
    {
        r.between ((String (name) + "-added").toRawUTF8(), a, [&] { r.change (add); });
        r.between ((String (name) + "-undone").toRawUTF8(), a, [&] { r.c.undo(); r.told(); });
        r.between ((String (name) + "-redone").toRawUTF8(), a, [&] { r.c.redo(); r.told(); });
    };
    each ("clip", [&] (Project& p) { edit::addMidiClip (p, r.track, PPQ * 8, PPQ * 4); });
    each ("marker", [&] (Project& p) { p.markers.push_back ({ p.newId(), PPQ * 4, "Verse" }); });
    each ("section", [&] (Project& p) { Section s; s.id = p.newId(); s.name = "Chorus"; s.start = PPQ * 4; s.end = PPQ * 12; p.sections.push_back (s); });
    each ("chord", [&] (Project& p) { ChordRegion ch; ch.id = p.newId(); ch.start = PPQ * 4; ch.end = PPQ * 8; ch.name = "Cm7"; p.chords.push_back (ch); });
    r.change ([&] (Project& p)
    {
        auto& lane = edit::laneFor (*p.track (r.track), AutoTarget {}, 0.5);
        lane.shown = true;
        edit::addPoint (lane, { 0, 0.2 });
        edit::addPoint (lane, { PPQ * 12, 0.8 });
    });
    r.go (500);
    each ("automation", [&] (Project& p) { edit::addPoint (edit::laneFor (*p.track (r.track), AutoTarget {}, 0.5), { PPQ * 6, 0.9 }); });
    each ("loop", [&] (Project& p) { p.loop.on = ! p.loop.on; });
    // The lanes above the tracks.
    const auto lane = [&] (const char* name, bool& shown) { r.between (name, a, [&] { shown = ! shown; r.c.viewChanged(); r.told(); }); };
    lane ("lane-tempo-opened", r.c.showTempoLane);
    each ("tempo", [&] (Project& p) { p.tempo.setTempoAt (PPQ * 8, 90.0); });
    lane ("lane-sections-shut", r.c.showSectionLane);
    lane ("lane-sections-opened", r.c.showSectionLane);
    lane ("lane-chords-shut", r.c.showChordLane);
    lane ("lane-tempo-shut", r.c.showTempoLane);
}

TEST ("coming and going (0207): a clip cut in two, glued, or copied by dragging is simply there; another song moves nothing")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    auto& a = r.arrange();
    const auto atOnce = [&] (const std::function<void()>& act)
    {
        act();
        r.go (20);
        const auto first = r.pictureOf (a);
        r.go (1000);
        CHECK_EQ (Rig::differ (first, r.pictureOf (a)), 0);
    };
    atOnce ([&] { r.change ([&] (Project& p) { edit::splitClip (p, r.clip, PPQ * 2); }); });
    atOnce ([&] { r.c.undo(); r.told(); });
    atOnce ([&]
    {
        Project other;
        const Id t = edit::addTrack (other, TrackKind::Track, "Other");
        edit::addMidiClip (other, t, PPQ * 4, PPQ * 4);
        other.markers.push_back ({ other.newId(), PPQ * 4, "Here" });
        r.c.project = other;
        r.c.history.clear();
        r.c.refresh();
        r.told();
    });
}

TEST ("coming and going (0207): a strip added to the mixer makes room and one deleted closes up; a send opens its place in a strip and shuts it")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    r.c.zoneTab = ZoneTab::Mixer;
    (*r.main)->showLowerZone();
    r.told();
    r.go (1000);
    auto& zone = r.zone();
    Id second = 0, verb = 0;
    r.between ("strip-added", zone, [&] { r.change ([&] (Project& p) { second = edit::addTrack (p, TrackKind::Track, "Second"); }); });
    r.between ("strip-return", zone, [&] { r.change ([&] (Project& p) { verb = edit::addTrack (p, TrackKind::Return, "Reverb"); }); });
    r.between ("send-added", zone, [&] { r.change ([&] (Project& p) { edit::addSend (p, r.track, verb); }); });
    r.between ("send-undone", zone, [&] { r.c.undo(); r.told(); });
    r.between ("strip-deleted", zone, [&] { r.change ([&] (Project& p) { edit::removeTrack (p, second); }); });
}

TEST ("coming and going (0207): in the piano roll a controller lane and the articulation lane open and shut, and a note's articulation comes and goes; in the notation a note passes in and out")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    r.between ("cc-opened", r.roll(), [&] { r.change ([&] (Project& p) { p.track (r.track)->ccLanes = { 1 }; }); });
    r.between ("cc-second", r.roll(), [&] { r.change ([&] (Project& p) { p.track (r.track)->ccLanes = { 1, 11 }; }); });
    r.between ("cc-undone", r.roll(), [&] { r.c.undo(); r.told(); });
    r.between ("artic-opened", r.roll(), [&]
    {
        r.change ([&] (Project& p)
        {
            ArticulationMap map;
            map.id = p.newId();
            map.name = "Strings";
            for (auto* n : { "Legato", "Staccato" }) { Articulation x; x.name = n; map.articulations.push_back (x); }
            p.articulationMaps.push_back (map);
            p.track (r.track)->articulationMap = map.id;
        });
    });
    r.between ("artic-given", r.roll(), [&] { r.change ([&] (Project& p) { edit::setArticulation (p, r.clip, { r.notes[0], r.notes[1] }, 1); }); });
    r.between ("artic-taken", r.roll(), [&] { r.c.undo(); r.told(); });
    r.c.editor = EditorKind::Notation;
    r.told();
    r.go (1000);
    auto& zone = r.zone();
    r.between ("notation-added", zone, [&] { r.change ([&] (Project& p) { Note n; n.start = PPQ / 2; n.length = PPQ / 2; n.pitch = 72; edit::addNote (p, r.clip, n); }); });
    r.between ("notation-undone", zone, [&] { r.c.undo(); r.told(); });
}

TEST ("coming and going (0207): a modulator added to a track makes room in the rack")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    r.c.zoneTab = ZoneTab::Devices;
    r.c.focusOn (r.track);
    (*r.main)->showLowerZone();
    r.told();
    r.go (1000);
    r.between ("modulator-added", r.zone(), [&] { r.c.addModulator (r.track, ModKind::Lfo); r.told(); });
    r.between ("modulator-undone", r.zone(), [&] { r.c.undo(); r.told(); });
}

TEST ("playing (0207): a note or a clip is lit while the playhead's on it, and fades in the quarter of a second after; from where playing began, and not before it")
{
    kf::ui::View v;
    theme::Playing p (v);
    TempoMap tempo;   // 120: a quarter note is half a second
    CHECK (! p.any());
    p.at (tempo, PPQ * 2.0, true);
    CHECK (p.any());
    CHECK_EQ (p.lit (PPQ, PPQ * 2), 0.0f);        // it ended as playing began: it wasn't played
    CHECK (p.lit (PPQ, PPQ * 3) > 0.0f);          // playing began inside it
    p.at (tempo, PPQ * 2.5, true);
    CHECK_EQ (p.lit (PPQ * 2, PPQ * 3), 1.0f);
    CHECK_EQ (p.lit (PPQ * 3, PPQ * 4), 0.0f);
    p.at (tempo, PPQ * 3.25, true);               // an eighth of a second after it
    CHECK (std::abs (p.lit (PPQ * 2, PPQ * 3) - (kf::ui::motionOn() ? 0.5f : 0.0f)) < 0.01f);   // with no movement (CI's Windows), it doesn't fade
    p.at (tempo, PPQ * 3.6, true);
    CHECK_EQ (p.lit (PPQ * 2, PPQ * 3), 0.0f);
    p.at (tempo, PPQ * 1.0, true);                // round a loop: from here again
    CHECK_EQ (p.lit (PPQ * 3, PPQ * 4), 0.0f);
    CHECK_EQ (p.lit (0, PPQ), 0.0f);
    p.at (tempo, PPQ * 1.0, false);               // stopped, and not on a screen: at once
    CHECK (! p.any());
    CHECK_EQ (p.lit (PPQ, PPQ * 2), 0.0f);
}

TEST ("playing (0207): the note, the hit, the step and the sample under the playhead are lighter, in every editor and the arrangement; nothing on a muted track is, and stopping leaves all as it was")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("playing");
    folder.createDirectory();
    const auto wav = folder.getChildFile ("Steady.wav");
    {
        kf::audio::Buffer<float> b (2, 48000);
        for (int i = 0; i < 48000; ++i) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.5f * (float) std::sin (i * 0.05));
        wav.deleteFile();
        kf::audio::WriterOptions o;
        o.sampleRate = 48000;
        o.numChannels = 2;
        o.bitsPerSample = 24;
        if (auto w = kf::audio::Writer::wav (wav, o)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    }
    Id sound = 0;
    r.change ([&] (Project& p)
    {
        sound = edit::addTrack (p, TrackKind::Track, "Loop");
        Clip a;
        a.id = p.newId();
        a.kind = Clip::Kind::Audio;
        a.name = "Steady";
        a.start = PPQ; a.length = PPQ * 2;
        a.audio.file = wav.getFullPathName().toStdString();
        p.track (sound)->clips().push_back (a);
        for (auto [step, from, pitch] : { std::tuple { 4, NoteFrom::Drums, 49 }, { 4, NoteFrom::Steps, 60 }, { 0, NoteFrom::Euclid, 36 }, { 4, NoteFrom::Euclid, 36 } })
        { Note n; n.start = r.c.grid * step; n.length = r.c.grid; n.pitch = pitch; n.from = from; edit::addNote (p, r.clip, n); }
    });
    r.go (1000);
    const auto stopped = [&] { r.c.engine.stop(); r.c.engine.locate (0); r.go (20); kf::messages::runDispatchLoopUntil (60); r.go (600); };
    // The second beat of four, and both its first notes: 0.5 s in.
    const auto at = [&] (double seconds) { r.c.engine.stop(); r.c.engine.locate (seconds); r.c.engine.play(); kf::messages::runDispatchLoopUntil (60); r.go (400); };
    for (const auto& [name, kind] : { std::pair { "roll", EditorKind::PianoRoll }, { "drums", EditorKind::Drums }, { "steps", EditorKind::Steps }, { "euclid", EditorKind::Euclid } })
    {
        r.c.editor = kind;
        (*r.main)->showLowerZone();
        r.told();
        stopped();
        kf::ui::View& v = kind == EditorKind::PianoRoll ? (kf::ui::View&) r.roll() : kind == EditorKind::Drums ? (kf::ui::View&) *testing::findIn<DrumGrid> (r.zone())
                        : kind == EditorKind::Steps ? (kf::ui::View&) *testing::findIn<StepSequencer> (r.zone()) : (kf::ui::View&) *testing::findIn<EuclidEditor> (r.zone());
        const auto still = r.pictureOf (v);
        // Muted, the playhead alone; and with another track soloed the same.
        r.change ([&] (Project& p) { p.track (r.track)->mute = true; });
        at (0.55);
        const auto plain = r.pictureOf (v);
        r.change ([&] (Project& p) { p.track (r.track)->mute = false; p.track (sound)->solo = true; });
        at (0.55);
        CHECK_EQ (Rig::differ (r.pictureOf (v), plain), 0);
        r.change ([&] (Project& p) { p.track (sound)->solo = false; });
        at (0.55);
        const auto lit = r.pictureOf (v);
        Rig::keep (lit, String ("playing-") + name);
        std::printf ("    %s: %.0f lighter lit\n", name, lighter (lit, plain));
        CHECK (lighter (lit, plain) > 300.0);
        stopped();
        CHECK_EQ (Rig::differ (r.pictureOf (v), still), 0);
    }
    auto& a = r.arrange();
    stopped();
    r.pictureOf (a);   // the sample read, and its waveform drawn in
    r.go (600);
    const auto still = r.pictureOf (a);
    const auto mute = [&] (Id t, bool m) { r.change ([&] (Project& p) { p.track (t)->mute = m; }); at (0.55); return r.pictureOf (a); };
    mute (r.track, true);
    const auto plain = mute (sound, true), clipLit = mute (sound, false);
    mute (sound, true);
    const auto notesLit = mute (r.track, false);
    mute (sound, false);
    if (std::getenv ("KALIBRE_TEST_PICTURES") != nullptr)
    {
        const int was = theme::currentPalette();
        for (int i = 0; i < (int) theme::palettes().size(); ++i)
        {
            theme::usePalette (i);
            Rig::keep (r.pictureOf (a, 2.0f), "playing-arrange-" + String (i));
            r.c.editor = EditorKind::PianoRoll;
            Rig::keep (r.pictureOf (r.zone(), 2.0f), "playing-zone-" + String (i));
        }
        theme::usePalette (was);
    }
    // Past the headers, whose own Mute buttons change.
    std::printf ("    arrangement: %.0f lighter for the sample, %.0f for the notes\n", lighter (clipLit, plain, 0.21), lighter (notesLit, plain, 0.21));
    CHECK (lighter (clipLit, plain, 0.21) > 1000.0);
    CHECK (lighter (notesLit, plain, 0.21) > 100.0);
    stopped();
    CHECK_EQ (Rig::differ (r.pictureOf (a), still), 0);
}

TEST ("playing (0207): the arrangement draws again only what's lit as it changes: a held note asks for nothing but the playhead's strip, and a song of 400 tracks is followed in a moment")
{
    RollRig r;
    if (kf::ui::systemReducesMotion()) return;
    Id many = 0;
    r.change ([&] (Project& p)
    {
        for (int t = 0; t < 400; ++t)
        {
            many = edit::addTrack (p, TrackKind::Track, "Many");
            const Id c = edit::addMidiClip (p, many, 0, PPQ * 4 * 64);
            for (int i = 0; i < 2000; ++i) { Note n; n.id = p.newId(); n.start = (Tick) i * PPQ / 8; n.length = PPQ / 10; n.pitch = 40 + i % 40; p.clip (c)->midi.notes.push_back (n); }
        }
    });
    r.go (500);
    r.c.engine.locate (4.03);
    r.c.engine.play();
    const auto frames = [&] { const double from = kf::time::msCounterHiRes(); for (int i = 0; i < 50; ++i) r.main->window.eachFrame(); return (kf::time::msCounterHiRes() - from) / 50.0; };
    frames();
    const double playing = frames();
    r.c.engine.stop();
    r.go (500);
    const double stopped = frames();
    std::printf ("    a frame's following: %.2f ms playing, %.2f stopped\n", playing, stopped);
    CHECK (playing < 8.0);
    // Still as the song stands still: what's asked to be drawn again is nothing.
    r.c.engine.play();
    r.go (400);
    r.screen.asked = 0;
    r.go (100);
    CHECK_EQ (r.screen.asked, 0);
    r.arrange().repaint();
    CHECK (r.screen.asked > 0);   // it does hear what's asked
}

TEST ("playing (0207): a lit note's name is still 7:1 on it in every theme, and a lit note is lighter than it was")
{
    testing::TheLook look;
    const int was = theme::currentPalette();
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        for (auto colour : { theme::Colour (theme::accent), theme::underWords (kf::draw::Colour (0xff3366aa), 0.8f, theme::ink), theme::underWords (kf::draw::Colour (0xffaa4433), 1.0f, theme::ink), theme::underWords (kf::draw::Colour (0xff66bb66), 0.55f, theme::ink) })
        {
            const auto lit = theme::lit (colour, 1.0f);
            CHECK (theme::contrast (lit, theme::ink) >= 7.0);
            CHECK (brightness (lit.getARGB()) > brightness (colour.getARGB()));
        }
    }
    theme::usePalette (was);
}

//==============================================================================
// Asked for by the musician trying Build 946 (0212).
namespace
{
// A steady sound of so many seconds, half as loud as it can be, in a file.
File steadyFile (const String& name, int seconds)
{
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("clips");
    folder.createDirectory();
    const auto wav = folder.getChildFile (name + ".wav");
    kf::audio::Buffer<float> b (2, 48000 * seconds);
    for (int i = 0; i < b.getNumSamples(); ++i) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.25f * (float) std::sin (i * 0.05));
    wav.deleteFile();
    kf::audio::WriterOptions o;
    o.sampleRate = 48000;
    o.numChannels = 2;
    o.bitsPerSample = 24;
    if (auto w = kf::audio::Writer::wav (wav, o)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    return wav;
}
// RollRig with a track of one audio clip, from the first beat, two beats a second.
struct SoundRig : RollRig
{
    explicit SoundRig (int seconds)
    {
        const auto wav = steadyFile ("Steady " + String (seconds), seconds);
        change ([&] (Project& p)
        {
            sound = edit::addTrack (p, TrackKind::Track, "Loop");
            Clip a;
            a.kind = Clip::Kind::Audio;
            a.name = "Steady";
            a.start = 0; a.length = PPQ * 2 * seconds;
            a.audio.file = wav.getFullPathName().toStdString();
            piece = edit::addClip (p, sound, a);
        });
        go (1000);
        pictureOf (arrange());   // the sample read, and its waveform drawn in
        go (600);
    }
    // Where the clip's row is in the arrangement: a strip of its waveform, under its name, across from x0 to x1.
    double light (const kf::draw::Image& im, float x0, float x1)
    {
        const auto r = arrange().clipArea (piece);
        double sum = 0;
        int n = 0;
        for (int y = (int) r.getCentreY(); y < (int) r.getBottom() - 3; ++y)
            for (int x = (int) x0; x < (int) x1; ++x, ++n) sum += brightness (im.pixel (x, y));
        return sum / std::max (1, n);
    }
// Playing to so many seconds, from a little before: sound made a block at a time, and thrown away.
    void at (double seconds) { c.engine.stop(); c.engine.locate (seconds - 0.6); c.engine.play(); on (0.6); }
    void on (double seconds)
    {
        for (int blocks = (int) (seconds * c.engine.sampleRate() / 512.0); blocks > 0; --blocks)
        {
            c.engine.audioDeviceIOCallback (nullptr, 0, outs, 2, 512);
            if (blocks % 4 == 0) main->window.eachFrame();
        }
        kf::messages::runDispatchLoopUntil (300);   // the playhead, smoothed between blocks, still again
        main->window.eachFrame();
    }
    std::vector<float> left = std::vector<float> (512), right = std::vector<float> (512);
    float* outs[2] { left.data(), right.data() };
    Id sound = 0, piece = 0;
};
} // namespace

TEST ("clips (0212): the part of a waveform the playhead has just run over is lit, and goes along with it; stopping leaves the clip as it was")
{
    SoundRig r (6);
    if (kf::ui::systemReducesMotion()) return;
    auto& a = r.arrange();
    a.timeline.pixelsPerTick = 100.0 / PPQ;
    r.told();
    r.go (400);
    const auto still = r.pictureOf (a);
    for (double seconds : { 1.5, 3.0 })
    {
        r.at (seconds);
        const float x = a.xOfTick ((Tick) r.c.playheadExact());
        const auto lit = r.pictureOf (a);
        Rig::keep (r.pictureOf (a, 2.0f), "waveform-lit-" + String (seconds, 1));
        const double behind = r.light (lit, x - 6.0f, x - 2.0f), before = r.light (lit, x - 90.0f, x - 60.0f), ahead = r.light (lit, x + 20.0f, x + 50.0f);
        std::printf ("    at %.1f s: %.1f just behind the playhead, %.1f long behind, %.1f ahead\n", seconds, behind, before, ahead);
        CHECK (behind > ahead + 20.0);
        CHECK (std::abs (before - ahead) < 4.0);
    }
    // It's drawn again as it goes, though the clip is lit throughout.
    r.screen.asked = 0;
    r.on (0.05);
    CHECK (r.screen.asked > 0);
    r.c.engine.stop();
    r.c.engine.locate (0);
    kf::messages::runDispatchLoopUntil (60);
    r.go (600);
    // As it was, but for the shade or two between the software's drawing and the card's, which it may have gone to.
    const auto after = r.pictureOf (a);
    int off = 0;
    for (int y = 0; y < still.getHeight(); ++y) for (int x = 0; x < still.getWidth(); ++x) off += std::abs (brightness (after.pixel (x, y)) - brightness (still.pixel (x, y))) > 3.0;
    CHECK (off < 100);
}

TEST ("clips (0212): a clip is shaded a little from its top to its bottom; a bar line shows through a chosen one, its name bar too, and not through the others, in every theme")
{
    SoundRig r (6);
    auto& a = r.arrange();
    a.timeline.pixelsPerTick = 100.0 / PPQ;
    r.told();
    r.go (400);
    const int was = theme::currentPalette();
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        const auto area = a.clipArea (r.piece);
        // Solid, but for the one chosen (the musician's change of mind, 23 December, 0215).
        for (const bool chosen : { false, true })
        {
            r.c.selectedClips.clear();
            if (chosen) r.c.selectedClips.insert (r.piece);
            r.told();
            r.go (100);
            const auto im = r.pictureOf (a);
            if (chosen) Rig::keep (r.pictureOf (a, 2.0f), "clips-" + String (i));
            const auto at = [&] (float x, float y) { return brightness (im.pixel ((int) x, (int) y)); };
            const float between = a.xOfTick (PPQ * 5 + PPQ / 8), bar = a.xOfTick (PPQ * 4) + 0.5f;
            const double top = at (between, area.getY() + 20.0f), bottom = at (between, area.getBottom() - 4.0f);
            const auto through = [&] (float y) { double most = 0; for (float x = bar - 1.0f; x <= bar + 1.0f; x += 1.0f) most = std::max (most, std::abs (at (x, y) - at (bar - 6.0f, y))); return most; };
            std::printf ("    theme %d, %s: %.1f at the top, %.1f at the bottom; the bar line %.1f from what's beside it, in the name bar %.1f\n", i, chosen ? "chosen" : "not", top, bottom, through (area.getBottom() - 6.0f), through (area.getY() + 4.0f));
            CHECK (std::abs (top - bottom) > 5.0);
            CHECK (std::abs (top - bottom) < 45.0);
            if (chosen) CHECK (through (area.getBottom() - 6.0f) > 2.0); else CHECK (through (area.getBottom() - 6.0f) < 0.5);
            if (chosen) CHECK (through (area.getY() + 4.0f) > 2.0); else CHECK (through (area.getY() + 4.0f) < 0.5);
        }
    }
    theme::usePalette (was);
}

TEST ("clips (0212): the sample editor's waveform is as tall as the clip's gain makes it, as in the arrangement; its spectrum as bright")
{
    SoundRig r (2);
    r.c.selectClip (r.piece);
    SampleEditor editor (r.c);
    editor.setSize (900, 300);
    editor.load();
    const auto drawn = [&] { return kf::draw::Image::drawn (900, 300, 1.0f, [&] (kf::draw::Canvas& g) { editor.paint (g); }); };
    // How many rows of one column are the waveform's.
    const auto tall = [&] { const auto im = drawn(); int n = 0; for (int y = 50; y < 290; ++y) n += theme::contrast (theme::Colour (im.pixel (450, y)), theme::lane) > 2.0; return n; };
    const auto gain = [&] (double db) { r.change ([&] (Project& p) { p.clip (r.piece)->audio.gainDb = db; }); editor.load(); };
    const int plain = tall();
    const auto picture = drawn();
    gain (6.0206);
    const int twice = tall();
    gain (-6.0206);
    const int half = tall();
    gain (40.0);
    const int most = tall();
    std::printf ("    %d rows as it is, %d at +6 dB, %d at -6 dB, %d at +40 dB\n", plain, twice, half, most);
    CHECK (plain > 20);
    CHECK (std::abs (twice - 2 * plain) <= 4);
    CHECK (std::abs (half * 2 - plain) <= 4);
    CHECK (most < 260 && most > twice);      // no further than its box
    gain (0.0);
    CHECK_EQ (Rig::differ (drawn(), picture), 0);
    editor.spectral = true;
    editor.load();
    const auto spectrum = drawn();
    gain (24.0);
    CHECK (lighter (drawn(), spectrum) > 1000.0);
    gain (0.0);
    CHECK_EQ (Rig::differ (drawn(), spectrum), 0);
}

TEST ("clips (0212): each new track has a colour at random, however it's made, none grey and none used twice until all are; its clips wear it, and a copy keeps its own")
{
    RollRig r;
    CHECK (edit::newTrackColour() == nullptr);   // the tests' own songs stay as they were
    const struct Back { ~Back() { edit::newTrackColour() = nullptr; } } back;
    edit::newTrackColour() = Controller::randomTrackColour;
    const auto grey = theme::trackColours().front().getARGB();
    const auto offered = theme::trackColours().size() - 1;
    std::set<std::vector<std::uint32_t>> orders;
    for (int song = 0; song < 12; ++song)
    {
        r.c.newProject();
        std::vector<std::uint32_t> order { r.c.project.tracks.front().colour };
        for (size_t i = 1; i < offered; ++i)
        {
            Id made = 0;
            if (i % 2) made = r.c.addTrack (TrackKind::Track);
            else r.c.apply ("Test", [&] (Project& p) { made = edit::addTrack (p, TrackKind::Track, "Dropped"); });   // as a sample or a plug-in dropped does
            order.push_back (r.c.project.track (made)->colour);
        }
        CHECK_EQ ((int) std::count (order.begin(), order.end(), grey), 0);
        CHECK_EQ (std::set<std::uint32_t> (order.begin(), order.end()).size(), offered);
        orders.insert (order);
    }
    CHECK (orders.size() > 6);                   // at random: twelve songs aren't all alike
    // A clip has no colour of its own: it's drawn in its track's.
    const Id t = r.c.project.tracks.front().id;
    const Id clip = edit::addMidiClip (r.c.project, t, 0, PPQ * 4);
    CHECK_EQ (r.c.project.clip (clip)->colour, 0u);
}

TEST ("clips (0212): a song with tracks of each colour, playing, for a look at it (KALIBRE_TEST_PICTURES)")
{
    if (std::getenv ("KALIBRE_TEST_PICTURES") == nullptr) return;
    SoundRig r (8);
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("clips");
    const auto wav = folder.getChildFile ("Beat.wav");
    {
        kf::audio::Buffer<float> b (2, 48000 * 8);
        kf::Random dice (7);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / 48000.0, hit = std::fmod (t, 0.5), slow = std::fmod (t, 2.0);
            const float v = (float) (std::exp (-hit * 14.0) * 0.55 * std::sin (i * 0.02) + std::exp (-slow * 1.6) * 0.3 * (dice.nextFloat() * 2.0 - 1.0));
            for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, v);
        }
        wav.deleteFile();
        kf::audio::WriterOptions o;
        o.sampleRate = 48000; o.numChannels = 2; o.bitsPerSample = 24;
        if (auto w = kf::audio::Writer::wav (wav, o)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    }
    r.change ([&] (Project& p)
    {
        while (! p.tracks.empty()) p.tracks.pop_back();
        for (size_t i = 1; i < theme::trackColours().size(); ++i)
        {
            const Id t = edit::addTrack (p, TrackKind::Track, i % 2 ? "Drums" : "Keys");
            p.track (t)->colour = theme::trackColours()[i].getARGB();
            for (int part = 0; part < 2; ++part)
                if (i % 2)
                {
                    Clip a;
                    a.kind = Clip::Kind::Audio;
                    a.name = "Beat"; a.start = PPQ * 8 * part; a.length = PPQ * 8 - (part ? PPQ * 2 : 0);
                    a.audio.file = wav.getFullPathName().toStdString();
                    edit::addClip (p, t, a);
                }
                else
                {
                    const Id c = edit::addMidiClip (p, t, PPQ * 8 * part, PPQ * 8);
                    p.clip (c)->name = "Chords";
                    for (int k = 0; k < 16; ++k) { Note n; n.start = PPQ / 2 * k; n.length = PPQ / 2 - 20; n.pitch = 48 + (k * 5) % 24; edit::addNote (p, c, n); }
                }
        }
    });
    auto& a = r.arrange();
    a.timeline.pixelsPerTick = 55.0 / PPQ;
    r.told();
    r.go (400);
    r.pictureOf (a);
    r.go (600);
    r.at (2.9);
    for (size_t i : { 1, 2, 5 }) r.c.selectedClips.insert (r.c.project.tracks[i].clips().front().id);   // three chosen, seen through
    r.told();
    r.go (100);
    const int was = theme::currentPalette();
    for (int i : { 0, 4, 6 }) { theme::usePalette (i); Rig::keep (r.pictureOf (a, 2.0f), "song-" + String (i)); }
    theme::usePalette (was);
}

TEST ("clips (0212): sixteen track colours, no two alike; a clip's notes in the piano roll and its waveform in the sample editor wear its track's, clear of what's behind them in every theme")
{
    const auto& all = theme::trackColours();
    CHECK_EQ (all.size(), (size_t) 16);
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t j = 0; j < i; ++j)
            CHECK (std::abs (all[i].red() - all[j].red()) + std::abs (all[i].green() - all[j].green()) + std::abs (all[i].blue() - all[j].blue()) > 40);
    SoundRig r (2);
    SampleEditor editor (r.c);
    editor.setSize (900, 300);
    const int was = theme::currentPalette();
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        for (size_t k = 1; k < all.size(); ++k)
        {
            r.change ([&] (Project& p) { for (auto& t : p.tracks) t.colour = all[k].getARGB(); });
            r.c.selectClip (r.piece);
            editor.load();
            const auto wave = kf::draw::Image::drawn (900, 300, 1.0f, [&] (kf::draw::Canvas& g) { editor.paint (g); });
            if (k == 1 || k == 11) Rig::keep (wave, "wave-" + String (i) + "-" + String ((int) k));
            const theme::Colour on (wave.pixel (450, 150 + 22));
            CHECK (theme::contrast (on, theme::lane) >= 3.0);
            float apart = std::abs (on.getHue() - theme::trackColour (all[k]).getHue());
            apart = std::min (apart, 1.0f - apart);
            CHECK (apart < 0.03f);
            if (i > 0) continue;
            r.c.selectClip (r.clip);
            r.go (300);
            const auto roll = r.pictureOf (r.roll());
            int worn = 0;
            for (int y = 0; y < roll.getHeight(); ++y)
                for (int x = roll.getWidth() / 4; x < roll.getWidth(); ++x)
                {
                    const theme::Colour c (roll.pixel (x, y));
                    float h = std::abs (c.getHue() - theme::trackColour (all[k]).getHue());
                    worn += std::min (h, 1.0f - h) < 0.03f && c.getSaturation() > 0.2f && brightness (roll.pixel (x, y)) > 90.0;
                }
            CHECK (worn > 200);
            if (k == 1 || k == 11) Rig::keep (roll, "roll-" + String ((int) k));
        }
        r.change ([&] (Project& p) { p.clip (r.piece)->colour = all[6].getARGB(); });   // a clip with a colour of its own, as in the arrangement
        r.c.selectClip (r.piece);
        editor.load();
        const theme::Colour on (kf::draw::Image::drawn (900, 300, 1.0f, [&] (kf::draw::Canvas& g) { editor.paint (g); }).pixel (450, 150 + 22));
        CHECK (std::min (std::abs (on.getHue() - theme::trackColour (all[6]).getHue()), 1.0f - std::abs (on.getHue() - theme::trackColour (all[6]).getHue())) < 0.03f);
        r.change ([&] (Project& p) { p.clip (r.piece)->colour = 0; });
    }
    theme::usePalette (was);
}

TEST ("clips (0212): notes, drum hits and steps in the lower zone are shaded a little, lighter at the top, in every theme, and a note's name is 7:1 on them")
{
    RollRig r;
    const int was = theme::currentPalette();
    // A picture once nothing in it moves any more: a busy machine is late with what's on its way (Build 950, CI's Mac).
    const auto still = [&] (kf::ui::View& v)
    {
        auto now = r.pictureOf (v);
        for (int tries = 0; tries < 30; ++tries)
        {
            r.go (100);
            const auto next = r.pictureOf (v);
            bool same = true;
            for (int y = 0; y < now.getHeight() && same; ++y) for (int x = 0; x < now.getWidth() && same; ++x) same = now.pixel (x, y) == next.pixel (x, y);
            if (same) break;
            now = next;
        }
        return now;
    };
    for (const auto& [name, kind, from] : { std::tuple { "roll", EditorKind::PianoRoll, NoteFrom::Roll }, { "drums", EditorKind::Drums, NoteFrom::Drums }, { "steps", EditorKind::Steps, NoteFrom::Steps } })
    {
        r.c.editor = kind;
        (*r.main)->showLowerZone();
        r.told();
        r.go (1000);
        kf::ui::View& v = kind == EditorKind::PianoRoll ? (kf::ui::View&) r.roll() : kind == EditorKind::Drums ? (kf::ui::View&) *testing::findIn<DrumGrid> (r.zone()) : (kf::ui::View&) *testing::findIn<StepSequencer> (r.zone());
        for (int i = 0; i < (int) theme::palettes().size(); ++i)
        {
            theme::usePalette (i);
            r.told();
            r.go (600);
            const auto without = still (v);
            r.change ([&, from = from] (Project& p) { Note n; n.start = r.c.grid * 6; n.length = r.c.grid * 2; n.pitch = from == NoteFrom::Roll ? 61 : 49; n.velocity = 127; n.from = from; edit::addNote (p, r.clip, n); });
            r.go (1000);
            const auto with = still (v);
            Rig::keep (r.pictureOf (v, 2.0f), String ("shaded-") + name + "-" + String (i));
            // Where it came, and a little in from its right edge: past its name and the bar that says its velocity.
            // The rows that changed the most, and those joined to them: not the roll's velocities, nor anything else that
            // moved (Linux' menu bar is in the window, and all of it lower down; Build 948).
            const auto changed = [&] (int y) { int n = 0; for (int x = 0; x < with.getWidth(); ++x) n += with.pixel (x, y) != without.pixel (x, y); return n; };
            int most = 0;
            for (int y = 0; y < with.getHeight(); ++y) if (changed (y) > changed (most)) most = y;
            int x0 = 1 << 20, y0 = most, x1 = -1, y1 = most;
            while (y0 > 0 && changed (y0 - 1) * 2 > changed (most)) --y0;
            while (y1 < with.getHeight() - 1 && changed (y1 + 1) * 2 > changed (most)) ++y1;
            for (int x = 0; x < with.getWidth(); ++x)
                if (with.pixel (x, (y0 + y1) / 2) != without.pixel (x, (y0 + y1) / 2)) { x0 = std::min (x0, x); x1 = std::max (x1, x); }
            CHECK (x1 > x0 + 8 && y1 > y0 + 6);
            const auto at = [&] (float down) { return with.pixel (x1 - 5, y0 + (int) std::lround ((float) (y1 - y0) * down)); };
            const double top = brightness (at (0.25f)), foot = brightness (at (0.8f));
            std::printf ("    %s, theme %d: %.1f near the top, %.1f near the foot\n", name, i, top, foot);
            CHECK (top > foot + 3.0);
            CHECK (top < foot + 60.0);
            for (float down : { 0.25f, 0.5f, 0.8f }) CHECK (theme::contrast (theme::Colour (at (down)), theme::marks()) >= 7.0);   // black, or white in a light theme (0215)
            r.c.undo();
            r.told();
        }
        theme::usePalette (was);
    }
}

TEST ("clips (0212): a small picture stretched wide, as a shading is, stays in its place, and reaches its edges")
{
    auto small = kf::draw::Picture::make (4, 64);
    for (auto& p : small->pixels) p = 0xffffffff;
    const auto im = kf::draw::Image::drawn (200, 60, 1.0f, [&] (kf::draw::Canvas& g)
    {
        g.setColour (kf::draw::Colour (0xff000000));
        g.fillAll();
        g.drawPicture (small, { 40.0f, 15.0f, 120.0f, 30.0f }, 1.0f);
    });
    int spilled = 0, least = 255;
    for (int y = 0; y < 60; ++y)
        for (int x = 0; x < 200; ++x)
        {
            const int v = (int) (im.pixel (x, y) & 255);
            if (x < 40 || x >= 160 || y < 15 || y >= 45) spilled += v != 0;
            else least = std::min (least, v);
        }
    std::printf ("    spilled past its place: %d pixels; the faintest in it %d of 255\n", spilled, least);
    CHECK_EQ (spilled, 0);
    CHECK (least >= 250);
}

TEST ("clips (0212): the sample editor's waveform is shaded a little from its top to its foot, and still seen (3:1) at its foot, in every theme and track colour")
{
    SoundRig r (2);
    r.change ([&] (Project& p) { p.clip (r.piece)->audio.gainDb = 9.0; });
    r.c.selectClip (r.piece);
    SampleEditor editor (r.c);
    editor.setSize (900, 300);
    const int was = theme::currentPalette();
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        double least = 100, most = 0;
        for (auto colour : theme::trackColours())
        {
            r.change ([&] (Project& p) { p.clip (r.piece)->colour = colour.getARGB(); });
            editor.load();
            const auto im = kf::draw::Image::drawn (900, 300, 1.0f, [&] (kf::draw::Canvas& g) { editor.paint (g); });
            int y0 = -1, y1 = -1;
            // The waveform alone in its column, past the line across its middle.
            for (int y = 60; y < 290; ++y) if (theme::contrast (theme::Colour (im.pixel (450, y)), theme::lane) > 2.0) { if (y0 < 0) y0 = y; y1 = y; }
            CHECK (y1 > y0 + 60);
            const theme::Colour top (im.pixel (450, y0 + 6)), foot (im.pixel (450, y1 - 6));
            most = std::max (most, theme::contrast (top, foot));
            least = std::min (least, theme::contrast (foot, theme::lane));
            CHECK (theme::contrast (top, foot) > 1.08);
        }
        std::printf ("    theme %d: the foot is at least %.1f:1 on the ground; top to foot up to %.2f:1\n", i, least, most);
        CHECK (least >= 3.0);
    }
    theme::usePalette (was);
}

//==============================================================================
// "Brighter and less like pastel colours", the sixteen the musician chose (23 December, 0215).
namespace
{
int spread (std::uint32_t c)
{
    const int r = (int) (c >> 16) & 255, g = (int) (c >> 8) & 255, b = (int) c & 255;
    return std::max ({ r, g, b }) - std::min ({ r, g, b });
}
float hueApart (theme::Colour a, theme::Colour b) { const float d = std::abs (a.getHue() - b.getHue()); return std::min (d, 1.0f - d); }
// How many of a picture's pixels are as good as this colour.
int wearing (const kf::draw::Image& im, theme::Colour c, int within = 14)
{
    int n = 0;
    for (int y = 0; y < im.getHeight(); ++y)
        for (int x = 0; x < im.getWidth(); ++x)
        {
            const theme::Colour p (im.pixel (x, y));
            n += std::abs (p.getRed() - c.getRed()) <= within && std::abs (p.getGreen() - c.getGreen()) <= within && std::abs (p.getBlue() - c.getBlue()) <= within;
        }
    return n;
}
} // namespace

TEST ("track colours (0215): the sixteen the musician chose, a lighter set in the dark themes and a deeper one in the light; no two alike; any other colour made light or deep enough")
{
    const std::uint32_t inDark[] { 0xffA9AFBA, 0xff4C9AFF, 0xff00CDB0, 0xff78DC14, 0xffFFBE00, 0xffFF7F1A, 0xffFF6694, 0xffDB66FF, 0xff8590FF, 0xff12C4FF, 0xff14C93C, 0xffBEDC00, 0xffFF5CC4, 0xffFF6652, 0xffA97FFF, 0xffCB8E62 };
    const std::uint32_t inLight[] { 0xff4E5562, 0xff0050C0, 0xff00605C, 0xff386000, 0xff7A4C00, 0xff983600, 0xffB00040, 0xff8A00AC, 0xff4030E0, 0xff005A86, 0xff00663A, 0xff5A5600, 0xffA80078, 0xffB00808, 0xff7000D0, 0xff6A4030 };
    const int was = theme::currentPalette();
    const auto& all = theme::trackColours();
    CHECK_EQ (all.size(), (size_t) 16);
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        const bool light = theme::palettes()[(size_t) i].light;
        std::set<std::uint32_t> seen;
        for (size_t k = 0; k < 16; ++k)
        {
            CHECK_EQ (all[k].getARGB(), inDark[k]);   // what a song keeps, whatever the theme
            const auto shown = theme::trackColour (all[k]).getARGB();
            CHECK_EQ (shown, light ? inLight[k] : inDark[k]);
            seen.insert (shown);
        }
        CHECK_EQ (seen.size(), (size_t) 16);
        // One from elsewhere, an import's say.
        for (std::uint32_t c : { 0xff123456u, 0xff000000u, 0xffffffffu, 0xff1F78FFu, 0xffFFF200u }) CHECK (theme::contrast (theme::trackColour (theme::Colour (c)), theme::marks()) >= 4.5);
    }
    theme::usePalette (was);
}

TEST ("track colours (0215): a note in the piano roll is its track's full colour, and so are hits in Drums, Steps and the Euclidean rings, in a dark theme and the light")
{
    RollRig r;
    const auto& all = theme::trackColours();
    const int was = theme::currentPalette();
    for (int i : { 0, 4 })
    {
    theme::usePalette (i);
    for (const auto& [name, kind, from] : { std::tuple { "roll", EditorKind::PianoRoll, NoteFrom::Roll }, { "drums", EditorKind::Drums, NoteFrom::Drums }, { "steps", EditorKind::Steps, NoteFrom::Steps }, { "euclid", EditorKind::Euclid, NoteFrom::Euclid } })
    {
        r.c.editor = kind;
        (*r.main)->showLowerZone();
        r.change ([&, from = from] (Project& p)
        {
            p.clip (r.clip)->midi.notes.clear();
            for (int n4 = 0; n4 < 4; ++n4) { Note n; n.start = r.c.grid * 4 * n4; n.length = from == NoteFrom::Roll ? PPQ : r.c.grid; n.pitch = from == NoteFrom::Roll ? 60 + n4 : 49; n.velocity = 127; n.from = from; edit::addNote (p, r.clip, n); }
        });
        kf::ui::View& v = kind == EditorKind::PianoRoll ? (kf::ui::View&) r.roll() : kind == EditorKind::Drums ? (kf::ui::View&) *testing::findIn<DrumGrid> (r.zone())
                        : kind == EditorKind::Steps ? (kf::ui::View&) *testing::findIn<StepSequencer> (r.zone()) : (kf::ui::View&) *testing::findIn<EuclidEditor> (r.zone());
        for (size_t k = 1; k < all.size(); ++k)
        {
            r.change ([&] (Project& p) { p.track (r.track)->colour = all[k].getARGB(); });
            r.go (1200);
            const auto im = r.pictureOf (v);
            const int n = wearing (im, theme::trackColour (all[k]));
            if (n <= 60) std::printf ("    theme %d, %s, colour %d: %d\n", i, name, (int) k + 1, n);
            CHECK (n > 60);
            if (k == 1 || k == 13 || k == 4) Rig::keep (r.pictureOf (v, 2.0f), String ("strong-") + String (i) + "-" + name + "-" + String ((int) k));
        }
    }
    }
    theme::usePalette (was);
}

TEST ("track colours (0215): notes' names are all black in a dark theme and all white in a light one, 7:1 on every colour at every velocity; a softer note is greyer, so it's still told from a loud one")
{
    const int was = theme::currentPalette();
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        CHECK_EQ (theme::marks().getARGB(), theme::palettes()[(size_t) i].light ? 0xffffffffu : 0xff000000u);
        for (auto kept : theme::trackColours())
        {
            const auto col = theme::trackColour (kept);
            CHECK (theme::noteBody (col).getARGB() == col.getARGB());
            for (float shade : { 0.55f, 0.65f, 0.75f, 0.9f, 1.0f })
            {
                const auto body = theme::noteBody (col, shade);
                CHECK (theme::contrast (theme::marks(), body) >= 7.0);
            }
            const auto soft = theme::noteBody (col, 0.55f);
            const int apart = std::abs (soft.getRed() - col.getRed()) + std::abs (soft.getGreen() - col.getGreen()) + std::abs (soft.getBlue() - col.getBlue());
            if (kept != theme::trackColours().front()) CHECK (apart >= 40);
        }
    }
    theme::usePalette (was);
}

TEST ("track colours (0215): a clip in the arrangement is its track's full colour, its notes and waveform all black in a dark theme and all white in a light one, 4.5:1 or more on it, muted too")
{
    const int was = theme::currentPalette();
    SoundRig r (6);
    auto& a = r.arrange();
    a.timeline.pixelsPerTick = 100.0 / PPQ;
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        double least = 100;
        for (size_t k = 0; k < theme::trackColours().size(); ++k)
        {
            const auto kept = theme::trackColours()[k], col = theme::trackColour (kept);
            CHECK (theme::clipBody (col, false).getARGB() == col.getARGB());
            // As it's seen, over the lane's ground.
            for (bool muted : { false, true })
                for (bool chosen : { false, true })
                    CHECK (theme::contrast (theme::marks(), theme::roll.interpolatedWith (theme::clipBody (col, muted), theme::clipOpacity (chosen))) >= 4.5);
            if (i != 0 && i != 4) continue;   // drawn in the first, dark, and the light one
            r.change ([&] (Project& p) { for (auto& t : p.tracks) t.colour = kept.getARGB(); });
            r.go (400);
            const auto im = r.pictureOf (a);
            const auto area = a.clipArea (r.piece);
            const int x = (int) a.xOfTick (PPQ * 5 + PPQ / 8);
            // The waveform across its middle, and the clip above it and below it.
            const theme::Colour wave (im.pixel (x, (int) (area.getY() + 16.0f + (area.getHeight() - 16.0f) * 0.5f)));
            CHECK_EQ (wave.getARGB(), theme::marks().getARGB());
            for (float y : { area.getY() + 20.0f, area.getBottom() - 4.0f }) least = std::min (least, theme::contrast (wave, theme::Colour (im.pixel (x, (int) y))));
            if (k == 1 || k == 4 || k == 13) Rig::keep (r.pictureOf (a, 2.0f), "marks-" + String (i) + "-" + String ((int) k));
        }
        if (i != 0 && i != 4) continue;
        std::printf ("    theme %d: waveforms at least %.1f:1 on their clips\n", i, least);
        CHECK (least >= 4.4);   // a whole pixel's colour, rounded
        // Muted and faded, for a look.
        r.change ([&] (Project& p) { for (auto& t : p.tracks) t.colour = theme::trackColours()[1].getARGB(); auto* clip = p.clip (r.piece); clip->audio.fadeIn = 1.0; clip->audio.fadeOut = 1.0; p.clip (r.clip)->muted = true; });
        r.go (400);
        Rig::keep (r.pictureOf (a, 2.0f), "marks-fades-" + String (i));
        r.c.undo();
    }
    theme::usePalette (was);
}

TEST ("track colours (0215): a song saved with the paler sixteen opens in the new ones, any other colour as it was, and isn't Edited for it")
{
    RollRig r;
    const std::uint32_t old[] { 0xffA9AFBA, 0xff6FA8DC, 0xff7FC8B6, 0xff9DCB7A, 0xffE3C26F, 0xffE89A6B, 0xffE07A86, 0xffB892D9, 0xff7387F2, 0xff45C4E0, 0xff55C96B, 0xffA9B545, 0xffF285C6, 0xffF0605A, 0xffA07DF0, 0xffB5835A };
    r.change ([&] (Project& p)
    {
        p.tracks.clear();
        for (auto colour : old) p.track (edit::addTrack (p, TrackKind::Track, "Track"))->colour = colour;
        p.track (edit::addTrack (p, TrackKind::Track, "From elsewhere"))->colour = 0xff123456;
        Clip clip;
        clip.name = "Own"; clip.length = PPQ * 4; clip.colour = old[13];
        edit::addClip (p, p.tracks.front().id, clip);
        p.sections.push_back ({ p.newId(), "Verse", 0, PPQ * 16, old[1] });
    });
    const auto saved = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Pastels.kalibre");
    saved.getParentDirectory().createDirectory();
    CHECK (r.c.saveAs (saved));
    CHECK (r.c.open (saved));
    const auto& p = r.c.project;
    for (size_t i = 0; i < 16; ++i) CHECK_EQ (p.tracks[i].colour, theme::trackColours()[i].getARGB());
    CHECK_EQ (p.tracks[16].colour, 0xff123456u);
    CHECK_EQ (p.tracks[0].clips().front().colour, theme::trackColours()[13].getARGB());
    CHECK_EQ (p.sections.front().colour, theme::trackColours()[1].getARGB());
    r.go (600);
    CHECK (! r.c.dirty);
}
