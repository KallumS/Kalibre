// The first panel with the new style and its movement (0207): the browser. The clock is the
// test's, so what's on its way is looked at halfway; and where it ends up is the same picture,
// to the pixel, as with no movement at all.
#include "Check.h"
#include "Browser.h"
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
    kf::draw::Image picture (float scale = 1.0f)
    {
        auto& b = browser();
        return kf::draw::Image::drawn (b.getWidth(), b.getHeight(), scale, [&] (kf::draw::Canvas& g)
        {
            const auto at = main->window.areaOf (b);
            kf::draw::Moved moved (g, at.x, at.y);
            main->window.paint (moved, at);
        });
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
    CHECK (r.browser().isLively() && ! (*r.main)->topBar().isLively());   // this panel alone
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
