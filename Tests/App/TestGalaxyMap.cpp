// The browser's maps (0213): what's on one, moving about it, and what a click does.
#include "Check.h"
#include "Browser.h"
#include "Folders.h"
#include "GalaxyMap.h"
#include "Held.h"
#include "Motion.h"
#include "PatchMaps.h"
#include "PatchSources.h"
#include "PluginManager.h"
#include "PluginPictures.h"
#include "TheLook.h"
#include "Theme.h"

#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <set>

using namespace kal;
using kf::String;
using kf::File;

namespace
{
struct MapSystem : kf::ui::WindowSystem
{
    void redraw (kf::draw::Rect) override {}
};

// A map of made-up things: three galaxies, eight clusters in each, up to thirty in a cluster.
struct MapRig
{
    explicit MapRig (bool tall = false, int more = 1) : held (subject (tall, more), String())
    {
        kf::ui::setMotionClock ([this] { return now; });
        held.window.setSystem (&screen);
        held.setSize (1100, 740);
    }
    ~MapRig()
    {
        held.window.setSystem (nullptr);
        kf::ui::setMotionClock ({});
        kf::ui::setMotionOn (true);
    }
    GalaxyMap::Subject subject (bool tall, int more)
    {
        GalaxyMap::Subject s;
        s.title = "Map of Things"; s.one = "thing"; s.many = "things"; s.none = "Nothing here."; s.doubleClick = "to open it";
        s.tall = tall;
        s.pictureHigh = 60;
        s.things = [this, more]
        {
            std::vector<GalaxyMap::Thing> out;
            for (int g = 0; g < 3 && ! empty; ++g)
                for (int k = 0; k < 8; ++k)
                    for (int n = 0; n < (4 + (g * 7 + k * 5) % 27) * more; ++n)
                    {
                        const String at = String (g) + "." + String (k) + "." + String (n);
                        out.push_back ({ at.toStdString(), "Thing " + at, "under " + String (n), "Galaxy " + String (g), "Cluster " + String (k), n % 9 == 4 });
                    }
            return out;
        };
        s.choose = [this] (const std::string& k) { chose.push_back (k); };
        s.open = [this] (const std::string& k) { opened.push_back (k); };
        s.menu = [this] (const std::string& k) { menus.push_back (k); };
        return s;
    }
    GalaxyMap& map() { return held->map(); }
    void go (int ms) { for (int t = 0; t <= ms; t += 10) { held.window.eachFrame(); now += 10; } }
    kf::draw::Point inWindow (kf::draw::Point p) { const auto at = held.window.areaOf (map()); return { p.x + at.x, p.y + at.y }; }
    void click (kf::draw::Point p, bool right = false)
    {
        const kf::ui::Modifiers b { right ? kf::ui::Modifiers::rightButton : kf::ui::Modifiers::leftButton };
        p = inWindow (p);
        held.window.mouseMove (p, {}, now / 1000.0);
        held.window.mouseDown (p, b, now / 1000.0);
        held.window.mouseUp (p, b, now / 1000.0);
        go (40);
    }
    kf::draw::Point middle (const char* key) { return map().cellOf (key)->getCentre(); }
    void keep (const String& name)
    {
        if (const char* folder = std::getenv ("KALIBRE_TEST_PICTURES")) held.snapshot (2.0f).writePng (File (String (folder)).getChildFile (name + ".png"));
    }
    testing::TheLook look;
    MapSystem screen;
    double now = 1000;
    bool empty = false;
    std::vector<std::string> chose, opened, menus;
    testing::Held<GalaxyMapPanel> held;
};
} // namespace

TEST ("galaxy map (0213): it opens with everything in view, as stars, and every galaxy's name")
{
    MapRig r;
    auto& m = r.map();
    CHECK (m.size() > 300);
    CHECK (! m.namesShown());
    int outside = 0;
    for (auto& t : m.subject().things())
        if (! m.localBounds().contains (m.cellOf (t.key)->getCentre())) ++outside;
    CHECK_EQ (outside, 0);
    r.keep ("map-far");
    // Nothing: it says so, and nothing it's asked to do does harm.
    r.empty = true;
    m.refresh();
    CHECK_EQ (m.size(), 0);
    m.zoomBy (2.0f);
    m.nextFound();
    CHECK (! m.openChosen());
    r.click ({ 300, 300 });
    CHECK (m.keyPressed (kf::ui::Key (kf::ui::Key::right)));
    r.keep ("map-empty");
    CHECK (r.chose.empty());
}

TEST ("galaxy map (0213): a click flies nearer, then chooses; a double-click opens only what its first click chose")
{
    MapRig r;
    auto& m = r.map();
    const float far = m.zoom();
    r.click (r.middle ("1.3.0"));   // its cluster, from this far
    r.go (400);
    CHECK (m.zoom() > far);
    // A second click straight after, as in a double-click, opens nothing: the first only flew.
    CHECK (r.opened.empty());
    for (int i = 0; i < 6 && ! m.namesShown(); ++i) { m.zoomBy (1.6f); r.go (400); }
    CHECK (m.namesShown());
    r.go (1000);
    r.chose.clear();
    m.look ("1.3.0");
    m.nextFound();   // brought to the middle
    r.go (400);
    m.look ({});
    r.chose.clear();
    r.go (1000);
    r.click (r.middle ("1.3.0"));
    CHECK (r.chose == (std::vector<std::string> { "1.3.0" }));
    CHECK (r.opened.empty());
    r.click (r.middle ("1.3.0"));   // within a double-click's time
    CHECK (r.opened == (std::vector<std::string> { "1.3.0" }));
    CHECK_EQ ((int) r.chose.size(), 1);   // chosen once: a sound isn't started twice
    r.go (1000);
    r.click (r.middle ("1.3.2"), true);
    CHECK (r.menus == (std::vector<std::string> { "1.3.2" }));
    CHECK (m.chosenKey() == "1.3.2");
    CHECK (m.spokenValue() == String ("Thing 1.3.2, under 2, in Cluster 3"));
    r.keep ("map-near");
}

TEST ("galaxy map (0213): dragged and scrolled it goes with the hand, zoomed the place under the pointer stays; and never lost past the edge")
{
    MapRig r;
    auto& m = r.map();
    m.zoomBy (4.0f);
    r.go (400);
    const auto was = r.middle ("0.0.0");
    const kf::ui::Modifiers left { kf::ui::Modifiers::leftButton };
    const auto from = r.inWindow ({ 500, 300 });
    r.held.window.mouseDown (from, left, 5.0);
    r.held.window.mouseDrag ({ from.x + 60, from.y - 25 }, left, 5.1);
    r.held.window.mouseUp ({ from.x + 60, from.y - 25 }, left, 5.2);
    const auto now = r.middle ("0.0.0");
    CHECK (std::abs (now.x - was.x - 60) < 0.6f && std::abs (now.y - was.y + 25) < 0.6f);
    CHECK (r.chose.empty());   // a drag chooses nothing
    kf::ui::Mouse at;
    at.position = now;
    m.mouseMagnify (at, 1.4f);
    const auto same = r.middle ("0.0.0");
    CHECK (std::abs (same.x - now.x) < 0.6f && std::abs (same.y - now.y) < 0.6f);
    kf::ui::Wheel w;
    w.deltaY = 1;
    const float before = m.zoom();
    m.mouseWheel (at, w);   // a wheel's notch
    CHECK (m.zoom() > before);
    w.smooth = true;        // a trackpad's swipe
    w.deltaY = 0.05f;
    const auto here = r.middle ("0.0.0");
    m.mouseWheel (at, w);
    CHECK (r.middle ("0.0.0").y > here.y && std::abs (r.middle ("0.0.0").x - here.x) < 0.6f);
    w.deltaX = w.deltaY = 30;
    for (int i = 0; i < 20; ++i) m.mouseWheel (at, w);
    int seen = 0;
    for (auto& t : m.subject().things()) seen += m.cellOf (t.key)->overlaps (m.localBounds());
    CHECK (seen > 0);
    m.fit();
    r.go (400);
    int all = 0;
    for (auto& t : m.subject().things()) all += m.cellOf (t.key)->overlaps (m.localBounds());
    std::printf ("    past the edge %d still in view; fitted, %d of %d\n", seen, all, m.size());
    CHECK_EQ (all, m.size());
    for (int i = 0; i < 40; ++i) m.mouseMagnify (at, 0.5f);
    CHECK (m.cellOf ("0.0.0")->w > 0.5f);   // never smaller than nothing
}

TEST ("galaxy map (0213): searched, what's found is counted and Return goes to each; the arrows go to what's beside")
{
    MapRig r;
    auto& m = r.map();
    r.held->look ("thing 2.5.");
    CHECK (m.found() > 1 && m.found() < m.size());
    std::set<std::string> visited;
    for (int i = 0; i < m.found(); ++i)
    {
        m.nextFound();
        r.go (400);
        CHECK (m.chosenKey().rfind ("2.5.", 0) == 0);
        CHECK (m.namesShown());
        CHECK (m.localBounds().contains (r.middle (m.chosenKey().c_str())));
        visited.insert (m.chosenKey());
    }
    CHECK_EQ ((int) visited.size(), m.found());   // every one of them, once
    r.keep ("map-found");
    r.held->look ("nothing has these words");
    CHECK_EQ (m.found(), 0);
    r.held->look ({});
    CHECK_EQ (m.found(), m.size());
    const auto start = r.middle (m.chosenKey().c_str());
    const auto first = m.chosenKey();
    CHECK (m.keyPressed (kf::ui::Key (kf::ui::Key::right)));
    r.go (400);
    CHECK (m.chosenKey() != first);
    CHECK (r.middle (m.chosenKey().c_str()).x > r.middle (first.c_str()).x);
    (void) start;
    const auto second = m.chosenKey();
    CHECK (m.keyPressed (kf::ui::Key (kf::ui::Key::up)));
    r.go (400);
    CHECK (r.middle (m.chosenKey().c_str()).y < r.middle (second.c_str()).y);
    r.opened.clear();
    CHECK (m.keyPressed (kf::ui::Key (kf::ui::Key::enter)));
    CHECK (r.opened == (std::vector<std::string> { m.chosenKey() }));
    // Command and a letter are the window's, and the app's.
    CHECK (! m.keyPressed (kf::ui::Key ('W', kf::ui::Modifiers (kf::ui::Modifiers::command))));
}

TEST ("galaxy map (0213): a flight is a fifth of a second, ends where it would with no movement, and asks for no more frames")
{
    if (kf::ui::systemReducesMotion()) return;
    MapRig r;
    auto& m = r.map();
    const float far = m.zoom();
    m.zoomBy (3.0f);
    CHECK (m.zoom() == far);
    r.go (90);
    const float half = m.zoom();
    CHECK (half > far && half < far * 3.0f);
    r.go (200);
    CHECK (std::abs (m.zoom() - far * 3.0f) < 0.001f);
    CHECK (! m.wantsFrames());
    kf::ui::setMotionOn (false);
    m.fit();
    CHECK (std::abs (m.zoom() - far) < 0.001f);   // there at once
    m.zoomBy (3.0f);
    CHECK (std::abs (m.zoom() - far * 3.0f) < 0.001f);
    CHECK (! m.wantsFrames());
}

TEST ("galaxy map (0215): panned, the stars trail the hand each by its own depth, swing a little past their places when it stops, and are at rest within a second")
{
    if (kf::ui::systemReducesMotion()) return;
    MapRig r;
    auto& m = r.map();
    m.zoomBy (1.6f);
    r.go (400);
    CHECK (! m.wantsFrames());
    const kf::ui::Modifiers left { kf::ui::Modifiers::leftButton };
    const auto keys = m.subject().things();
    std::vector<kf::draw::Point> was;
    for (auto& t : keys) was.push_back (*m.starOf (t.key));
    const auto from = r.inWindow ({ 500, 300 });
    const auto place = r.middle ("0.0.0");
    r.held.window.mouseDown (from, left, 5.0);
    r.held.window.mouseDrag ({ from.x + 50, from.y }, left, 5.1);
    CHECK (std::abs (r.middle ("0.0.0").x - place.x - 50) < 0.6f);   // the map's with the hand
    float least = 1000, most = -1000;
    for (size_t i = 0; i < keys.size(); ++i) { const float by = m.starOf (keys[i].key)->x - was[i].x; least = std::min (least, by); most = std::max (most, by); }
    std::printf ("    50 points by hand: the stars %.1f to %.1f\n", least, most);
    CHECK (least > 20 && most < 50.6f && most - least > 10);
    r.keep ("map-trailing");
    r.held.window.mouseUp ({ from.x + 50, from.y }, left, 5.2);
    CHECK (m.wantsFrames());
    // On to its place, a little past it, and back.
    float past = 0;
    for (int t = 0; t < 1000; t += 10)
    {
        r.go (0);
        for (size_t i = 0; i < keys.size(); ++i) past = std::max (past, m.starOf (keys[i].key)->x - was[i].x - 50);
    }
    std::printf ("    past their places by up to %.1f\n", past);
    CHECK (past > 0.8f && past < 6.0f);
    CHECK (! m.wantsFrames());
    int off = 0;
    for (size_t i = 0; i < keys.size(); ++i) { const auto p = *m.starOf (keys[i].key); off += std::abs (p.x - was[i].x - 50) > 0.6f || std::abs (p.y - was[i].y) > 0.6f; }
    CHECK_EQ (off, 0);
    // No movement asked for: there at once, and no frames wanted.
    kf::ui::setMotionOn (false);
    r.held.window.mouseDown (from, left, 9.0);
    r.held.window.mouseDrag ({ from.x - 50, from.y }, left, 9.1);
    CHECK (! m.wantsFrames());
    for (size_t i = 0; i < keys.size(); ++i) off += std::abs (m.starOf (keys[i].key)->x - was[i].x) > 0.6f;
    CHECK_EQ (off, 0);
    r.held.window.mouseUp ({ from.x - 50, from.y }, left, 9.2);
}

TEST ("galaxy map (0215): a click while the stars are still swinging is on the one that's seen there, from far off and near")
{
    if (kf::ui::systemReducesMotion()) return;
    for (float nearer : { 2.2f, 8.0f })
    {
        MapRig r;
        auto& m = r.map();
        m.look ("thing 0.0.0");
        m.nextFound();   // brought to the middle
        r.go (400);
        m.look ({});
        m.fit();
        r.go (400);
        m.nextFound();
        r.go (400);
        if (nearer < 4.0f) { m.zoomBy (0.36f); r.go (400); }
        const auto key = m.chosenKey();
        CHECK_EQ (m.namesShown(), nearer > 4.0f);
        r.chose.clear();
        kf::ui::Mouse at;
        kf::ui::Wheel w;
        w.smooth = true;
        w.deltaX = 0.08f;
        for (int i = 0; i < 6; ++i) { m.mouseWheel (at, w); r.go (0); }
        CHECK (m.trailing());
        const auto star = nearer < 4.0f ? *m.starOf (key) : r.middle (key.c_str());
        CHECK (m.localBounds().contains (star));
        r.click (star);
        CHECK (r.chose == (std::vector<std::string> { key }));
    }
}

TEST ("galaxy map (0213): what's in it changed, it stays where it's looked at; asked again with nothing new, nothing moves")
{
    MapRig r;
    auto& m = r.map();
    m.zoomBy (4.0f);
    r.go (400);
    const float zoom = m.zoom();
    const auto was = r.middle ("1.1.0");
    m.refresh();
    CHECK (m.zoom() == zoom && r.middle ("1.1.0").x == was.x);
    // Its window made bigger: the same place in its middle.
    r.held.setSize (1300, 900);
    CHECK (m.zoom() == zoom);
}

TEST ("galaxy map (0213): fifty thousand things are drawn no slower than a few thousand, and as many stars at each frame")
{
    MapRig small (true), big (true, 130);
    std::printf ("    %d things, and %d\n", small.map().size(), big.map().size());
    CHECK (big.map().size() > 40000);
    const auto calls = [] (MapRig& r)
    {
        size_t n = 0;
        (void) kf::draw::Image::drawn (r.map().getWidth(), r.map().getHeight(), 1.0f, [&] (kf::draw::Canvas& g) { kf::draw::Counted counted (g); r.map().paint (counted); n = counted.calls; });
        return n;
    };
    const auto far = calls (big);
    big.map().zoomBy (6.0f);
    big.go (400);
    const auto nearer = calls (big);
    std::printf ("    %d calls from far off, %d nearer, %d for the few\n", (int) far, (int) nearer, (int) calls (small));
    CHECK (far < 16000 && nearer < 16000);
}

TEST ("galaxy map (0213): in every theme its words are 7:1 on what's behind them, and its stars 4.5:1")
{
    const auto was = theme::currentPalette();
    for (int p = 0; p < (int) theme::palettes().size(); ++p)
    {
        theme::usePalette (p);
        for (auto words : { theme::text, theme::textSecondary }) CHECK (theme::contrast (words, theme::roll) >= 7.0);
        CHECK (theme::contrast (theme::text, theme::raised) >= 7.0);
        for (auto c : theme::trackColours()) CHECK (theme::contrast (theme::clearOf (c, theme::roll), theme::roll) >= 4.45);
        MapRig r;
        r.map().zoomBy (3.0f);
        r.go (400);
        r.keep ("map-theme-" + String (p));
    }
    theme::usePalette (was);
}

namespace
{
struct BrowserRig
{
    static File fresh (const char* name)
    {
        const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile (name);
        f.deleteRecursively();
        f.createDirectory();
        return f;
    }
    BrowserRig() : plugins (fresh ("KalibreMapTests")), engine (plugins), c (engine)
    {
        c.project = Project();
        c.focusTrack = 0;
        for (const char* n : { "Alpha Synth", "Beta Synth", "Zeta Verb", "Eta Delay" }) plugins.known().addType (type (n, n[0] < 'C'));
        patchmaps::Kept kept;
        for (const char* n : { "Violins I", "Violins II", "Cellos" }) kept.patches.push_back ({ patches::Player::Sine, n, "Berlin Symphonic Strings", "", "", n, "Orchestral Tools" });
        kept.patches.push_back ({ patches::Player::Kontakt, "Soft Piano", "Felt", "Pianos", "/nowhere/Soft Piano.nki", "", "Somebody" });
        kept.said = { "SINE Player: 3 instruments." };
        patchsources::keptFile (c).replaceWithText (String::fromUTF8 (patchmaps::saveKept (kept).c_str()));
        browser = std::make_unique<testing::Held<Browser>> (c);
        (*browser)->library().useStore (fresh ("KalibreMapStore"));
        browser->setSize (330, 700);
    }
    static kf::plugins::Description type (const char* name, bool instrument)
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
        return d;
    }
    Browser& b() { return **browser; }
    testing::TheLook look;
    PluginManager plugins;
    Engine engine;
    Controller c;
    std::unique_ptr<testing::Held<Browser>> browser;
};
} // namespace

TEST ("galaxy map (0213): the Map button's in Plug-ins, Presets, Patches and Sounds, not Audio, and each opens its own map")
{
    BrowserRig r;
    int placed = 0;
    r.b().onNewWindow = [&] (SettingsWindow&) { ++placed; };
    const std::pair<Browser::Tab, int> tabs[] { { Browser::Tab::Plugins, 4 }, { Browser::Tab::Presets, 0 }, { Browser::Tab::Patches, 4 }, { Browser::Tab::Files, 0 } };
    for (auto [tab, many] : tabs)
    {
        r.b().showTab (tab);
        auto* button = r.b().findAs<theme::HouseButton> ("map");
        CHECK (button != nullptr);
        if (button == nullptr) continue;
        CHECK (r.b().mapOf (tab) == nullptr);
        button->onClick();
        auto* w = r.b().mapOf (tab);
        CHECK (w != nullptr && w->isVisible());
        if (w == nullptr) continue;
        CHECK_EQ (w->map().size(), many);
        w->setVisible (false);
        button->onClick();
        CHECK (r.b().mapOf (tab) == w && w->isVisible());   // the same one again
        w->setVisible (false);
    }
    CHECK_EQ (placed, 4);
    r.b().showTab (Browser::Tab::Audio);
    CHECK (r.b().find ("map") == nullptr);
    r.b().closeMaps();
    CHECK (r.b().mapOf (Browser::Tab::Plugins) == nullptr);
}

TEST ("galaxy map (0213): in the plug-ins' map a double-click adds the plug-in, as in the list; a new one, and ★ Only, are seen there")
{
    BrowserRig r;
    r.b().showMap (Browser::Tab::Plugins);
    auto& m = r.b().mapOf (Browser::Tab::Plugins)->map();
    const auto alpha = BrowserRig::type ("Alpha Synth", true), added = BrowserRig::type ("New Arrival", false);
    m.look ("alpha");
    CHECK_EQ (m.found(), 1);
    m.nextFound();
    CHECK (m.chosenKey() == alpha.createIdentifierString().toStdString());
    const auto before = r.c.project.tracks.size();
    CHECK (m.openChosen());
    for (int i = 0; i < 200 && r.c.project.tracks.size() == before; ++i) kf::messages::runDispatchLoopUntil (10);
    CHECK_EQ (r.c.project.tracks.size(), before + 1);   // no track chosen: one of its own
    CHECK (r.c.project.tracks.size() > before && r.c.project.tracks.back().devices.size() == 1 && r.c.project.tracks.back().devices[0].plugin.name == "Alpha Synth");
    r.plugins.known().addType (added);
    for (int i = 0; i < 100 && m.size() == 4; ++i) kf::messages::runDispatchLoopUntil (10);
    CHECK_EQ (m.size(), 5);
    r.b().pluginOrder().favourites.insert (alpha.createIdentifierString().toStdString());
    r.b().pluginOrder().favouritesOnly = true;
    r.b().orderChanged();
    for (int i = 0; i < 100 && m.size() == 5; ++i) kf::messages::runDispatchLoopUntil (10);
    CHECK_EQ (m.size(), 1);
}

TEST ("galaxy map (0213): an edit to the song has only the presets' map asked again, not thousands of patches or plug-ins")
{
    BrowserRig r;
    r.b().showMap (Browser::Tab::Plugins);
    r.b().showMap (Browser::Tab::Presets);
    auto& plugins = r.b().mapOf (Browser::Tab::Plugins)->map();
    auto& presets = r.b().mapOf (Browser::Tab::Presets)->map();
    const auto settle = [] { for (int i = 0; i < 40; ++i) kf::messages::runDispatchLoopUntil (10); };
    settle();
    const int before = plugins.timesAsked(), presetsBefore = presets.timesAsked();
    r.c.sendChangeMessage();
    settle();
    CHECK_EQ (plugins.timesAsked(), before);
    CHECK_EQ (presets.timesAsked(), presetsBefore + 1);
}

TEST ("galaxy map (0213): the plug-ins' map has their pictures, read a few at a time and let go when it's shut")
{
    const auto folder = BrowserRig::fresh ("KalibreMapPictures");
    pictures::setFolder (folder);
    {
        BrowserRig r;
        kf::draw::Image red (300, 140, false);
        for (int y = 0; y < 140; ++y) for (int x = 0; x < 300; ++x) red.setPixel (x, y, 0xffc81e28u);
        CHECK (pictures::keep (red, BrowserRig::type ("Alpha Synth", true)));
        r.b().showMap (Browser::Tab::Plugins);
        auto* w = r.b().mapOf (Browser::Tab::Plugins);
        w->map().look ("alpha");
        w->map().nextFound();
        w->map().settle();
        const auto reds = [&]
        {
            const auto im = w->snapshot (1.0f);
            int n = 0;
            for (int y = 0; y < im.getHeight(); ++y) for (int x = 0; x < im.getWidth(); ++x)
            {
                const theme::Colour c (im.pixel (x, y));
                n += c.getRed() > 150 && c.getGreen() < 70 && c.getBlue() < 80;
            }
            return n;
        };
        std::printf ("    %d of its pixels drawn\n", reds());
        CHECK (reds() > 1000);
        if (const char* f = std::getenv ("KALIBRE_TEST_PICTURES")) w->snapshot (2.0f).writePng (File (String (f)).getChildFile ("map-plugins.png"));
        w->setVisible (false);
        w->setVisible (true);
        CHECK (reds() > 1000);   // read again
        // Taken again while the map's open: the new one's shown, not the one read before.
        kf::draw::Image green (300, 140, false);
        for (int y = 0; y < 140; ++y) for (int x = 0; x < 300; ++x) green.setPixel (x, y, 0xff1ec828u);
        CHECK (pictures::keep (green, BrowserRig::type ("Alpha Synth", true)));
        for (int i = 0; i < 40; ++i) kf::messages::runDispatchLoopUntil (10);
        CHECK_EQ (reds(), 0);
    }
    pictures::setFolder ({});
}

TEST ("galaxy map (0213): its galaxies are in the theme's own colours, between its ground's hue and its accent's, told apart, and an open map takes a new theme's at once")
{
    const auto was = theme::currentPalette();
    const auto apart = [] (float a, float b) { const float d = std::abs (a - b); return std::min (d, 1.0f - d); };
    std::set<std::uint32_t> firsts;
    for (int p = 0; p < (int) theme::palettes().size(); ++p)
    {
        theme::usePalette (p);
        std::set<std::uint32_t> seen;
        for (int i = 0; i < 12; ++i)
        {
            const auto c = theme::galaxyColour (i);
            seen.insert (c.getARGB());
            CHECK (theme::contrast (c, theme::roll) >= 4.45);
            CHECK (c.getSaturation() > 0.3f);
            // No further from the two hues than they are from each other, or a little way where they're one.
            const float ground = theme::roll.getHue(), accent = theme::accent.getHue(), between = std::max (0.30f, apart (ground, accent));
            CHECK (apart (c.getHue(), accent) <= between + 0.03f);
            CHECK (c.getARGB() != theme::accent.getARGB());   // the accent's the one that's chosen
        }
        CHECK (seen.size() >= 11);
        firsts.insert (theme::galaxyColour (0).getARGB());
    }
    CHECK (firsts.size() >= theme::palettes().size() - 1);
    // An open one, as the Theme Manager tells the browser.
    theme::usePalette (0);
    BrowserRig r;
    r.b().onNewWindow = [] (SettingsWindow&) {};
    r.b().showTab (Browser::Tab::Plugins);
    r.b().findAs<theme::HouseButton> ("map")->onClick();
    auto* w = r.b().mapOf (Browser::Tab::Plugins);
    CHECK (w != nullptr);
    if (w == nullptr) return;
    kf::messages::runDispatchLoopUntil (300);
    const auto picture = [&] { auto& m = w->map(); return kf::draw::Image::drawn (m.getWidth(), m.getHeight(), 1.0f, [&] (kf::draw::Canvas& g) { m.paint (g); }); };
    // Pixels nearer one theme's galaxies than grey: how many are of the hue given.
    const auto ofHue = [&] (const kf::draw::Image& im, float hue)
    {
        int n = 0;
        for (int y = 0; y < im.getHeight(); ++y) for (int x = 0; x < im.getWidth(); ++x) { const theme::Colour c (im.pixel (x, y)); n += c.getSaturation() > 0.3f && c.getBrightness() > 0.25f && apart (c.getHue(), hue) < 0.04f; }
        return n;
    };
    for (int p : { 1, 5, 6 })
    {
        theme::usePalette (p);
        r.b().themeChanged();
        kf::messages::runDispatchLoopUntil (100);
        const auto im = picture();
        const int n = ofHue (im, theme::galaxyColour (1).getHue());   // not the first's: the ground has that hue
        std::printf ("    theme %d: %d pixels in its second galaxy's colour\n", p, n);
        CHECK (n > 500);
    }
    r.b().closeMaps();
    theme::usePalette (was);
}
