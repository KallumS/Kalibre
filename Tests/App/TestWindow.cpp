#include "Check.h"
#include "WaitUntil.h"
#include "Messages.h"
#include "Base64.h"
#include "Files.h"
#include "GpuView.h"
#include "Json.h"
#include "Words.h"   // the tests' list of words, as JUCE's testing::Words was (an API move)
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Image.h"
#include "Uikf.h"

#include <memory>
#include <vector>
#include <typeinfo>
#include <string>
#include <map>
#include <set>
#include "Demo.h"
#include "MainHeld.h"   // the main view in a window of Kalibre's own (0199 layer 7, piece 8, step c)
#include "MainWindow.h"
#include "SettingsWindow.h"
#include "Version.h"
#include "Window.h"
#include <functional>
#include <vector>

using namespace kal;
using kf::String;

namespace
{
// The menu bar's names, as JUCE's MenuBarModel gave them (an API move, 0199 layer 7).
testing::Words barNames()
{
    testing::Words names;
    for (auto& n : kal::MainView::menuBarNames()) names.add (kf::String (n));
    return names;
}

// A menu's items' words, every item, as JUCE's MenuItemIterator went through them; and
// the submenu of the item with these words (nullptr if none).
testing::Words namesIn (const kf::ui::Menu& m)
{
    testing::Words s;
    for (auto& item : m.items()) s.add (kf::String (item.text));
    return s;
}
const kf::ui::Menu* subMenuOf (const kf::ui::Menu& m, const char* text)
{
    for (auto& item : m.items())
        if (item.text == kf::String (text) && item.sub != nullptr) return item.sub.get();
    return nullptr;
}

// Every house button under a view, shown, as the window lays them out: off its parent's
// right edge, or shorter than `tallest`, is said and fails.
void checkButtonsFit (kf::ui::View& parent, int width, int height, float scale, int least)
{
    for (auto* child : parent.children())
    {
        if (! child->isVisible()) continue;
        if (dynamic_cast<theme::HouseButton*> (child) != nullptr)
        {
            const auto b = child->bounds();
            if (b.right() > (float) parent.getWidth() + 1)
                std::printf ("  off the edge: %s in %s at %dx%d, %.0f%%\n", child->title().toRawUTF8(),
                             parent.title().toRawUTF8(), width, height, scale * 100);
            CHECK (b.right() <= (float) parent.getWidth() + 1);
            CHECK (b.h >= (float) least);
        }
        if (dynamic_cast<theme::Viewport*> (child) == nullptr) checkButtonsFit (*child, width, height, scale, least);
    }
}
} // namespace

namespace kal::testing { std::size_t mainThreadStack(); }   // StackSize.cpp

TEST ("window (0199 layer 7, piece 9): the test program has 8 MB of stack on every system, as the Mac and Linux give it: a test holding two engines and main views fits (Build 911's Windows ran out at 1 MB)")
{
    std::printf ("    a main view %zu bytes, an engine %zu, a controller %zu, plug-ins %zu\n",
                 sizeof (MainView), sizeof (Engine), sizeof (Controller), sizeof (PluginManager));
    CHECK (2 * (sizeof (MainView) + sizeof (Engine)) < 1024 * 1024);   // held twice, under what Windows gave
    CHECK (2 * (sizeof (MainView) + sizeof (Engine) + sizeof (Controller)) > 900 * 1024);   // but near it
    const std::size_t stack = testing::mainThreadStack();
    std::printf ("    this thread's stack %zu KB\n", stack / 1024);
    CHECK (stack >= 8000u * 1024);   // 8 MB, less the Mac's guard page (8176 KB)
}

TEST ("window: every word is 7:1 on what it sits on")
{
    CHECK (theme::contrast (theme::text, theme::ground) >= 7.0);
    CHECK (theme::contrast (theme::textSecondary, theme::ground) >= 7.0);
    CHECK (theme::contrast (theme::textSecondary, theme::sunken) >= 7.0);
    CHECK (theme::contrast (theme::textOnRaised, theme::raised) >= 7.0);
    CHECK (theme::contrast (theme::warnText, theme::ground) >= 7.0);
    CHECK (theme::contrast (theme::ink, theme::control) >= 7.0);
    CHECK (theme::contrast (theme::ink, theme::accent) >= 7.0);
    CHECK (theme::contrast (theme::ink, theme::controlHeld) >= 4.5);
    CHECK (theme::contrast (theme::text, theme::roll) >= 7.0);
    // Things to see and grab: 3:1.
    CHECK (theme::contrast (theme::edge, theme::ground) >= 3.0);
    CHECK (theme::contrast (theme::scrollGrab, theme::sunken) >= 3.0);
}

TEST ("window: every grey leans blue (R < G < B)")
{
    for (auto c : { theme::control, theme::ground, theme::ink, theme::roll, theme::sunken, theme::lane, theme::raised,
                    theme::rule, theme::edge, theme::text, theme::textSecondary, theme::controlHover, theme::controlHeld })
        CHECK (c.getRed() <= c.getGreen() && c.getGreen() <= c.getBlue() && c.getRed() < c.getBlue());
}

TEST ("themes: twenty, each with every word 7:1 on what it sits on, buttons' ink 7:1, edges 3:1; the first is the house colours, unchanged (0132)")
{
    const auto& all = theme::palettes();
    CHECK_EQ (all.size(), size_t (20));   // 0243, 0245
    // A song's settings, and the scripts' own lists, keep a theme by its place: new ones go at the end, and one
    // taken out has the last put in its place (0245).
    for (auto [at, name] : { std::pair { 4, "Silver Lagoon" }, { 7, "Ember Gold" }, { 10, "Plum Gold" }, { 11, "Pebble Lemon" }, { 19, "Linen Meadow" } }) CHECK_EQ (String (all[(size_t) at].name), String (name));
    CHECK_EQ (String (all[0].name), String ("Midnight Yellow"));
    CHECK (all[0].accent == theme::Colour (0xffFFF200) && all[0].ground == theme::Colour (0xff23272E) && all[0].text == theme::Colour (0xffDDE1E7));
    std::set<String> names;
    int light = 0;
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& p = all[(size_t) i];
        names.insert (p.name);
        light += p.light ? 1 : 0;
        const String n (p.name);
        auto ok = [&n] (bool b, const char* what) { if (! b) std::printf ("    %s: %s\n", n.toRawUTF8(), what); CHECK (b); };
        ok (theme::contrast (p.text, p.ground) >= 7.0, "text on ground");
        ok (theme::contrast (p.text, p.roll) >= 7.0, "text on roll");
        ok (theme::contrast (p.text, p.sunken) >= 7.0, "text on sunken");
        ok (theme::contrast (p.textSecondary, p.ground) >= 7.0, "secondary on ground");
        ok (theme::contrast (p.textSecondary, p.sunken) >= 7.0, "secondary on sunken");
        ok (theme::contrast (p.textOnRaised, p.raised) >= 7.0, "secondary on raised");
        ok (theme::contrast (p.warnText, p.ground) >= 7.0, "warning words");
        ok (theme::contrast (p.ink, p.control) >= 7.0, "ink on a button");
        ok (theme::contrast (p.ink, p.accent) >= 7.0, "ink on a button that's on");
        ok (theme::contrast (p.ink, p.armAudio) >= 7.0 && theme::contrast (p.ink, p.armMidi) >= 7.0, "ink on armed");
        ok (theme::contrast (p.ink, p.controlHeld) >= 4.5, "ink on a held button");
        ok (theme::contrast (p.edge, p.ground) >= 3.0, "edges");
        ok (theme::contrast (p.scrollGrab, p.sunken) >= 3.0, "scroll bars");
        // Never the warning words' hue for "on" (red never for words, 0023).
        ok (std::abs (p.accent.getHue() - p.warnText.getHue()) > 0.04f || p.warnText.getSaturation() < 0.2f, "accent and warning apart");
    }
    CHECK_EQ (names.size(), all.size());   // each named once
    CHECK (light >= 1);                    // a light one among them
    // No two looking alike (0243): grounds, buttons and accents told apart as the eye does (CIE Lab).
    const auto lab = [] (theme::Colour c)
    {
        const auto lin = [] (double v) { return v <= 0.04045 ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); };
        const auto f = [] (double v) { return v > 0.008856 ? std::cbrt (v) : 7.787 * v + 16.0 / 116.0; };
        const double r = lin (c.getFloatRed()), g = lin (c.getFloatGreen()), b = lin (c.getFloatBlue());
        const double x = f ((0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.9505), y = f (0.2126 * r + 0.7152 * g + 0.0722 * b), z = f ((0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.089);
        return std::array<double, 3> { 116 * y - 16, 500 * (x - y), 200 * (y - z) };
    };
    const auto apart = [&lab] (theme::Colour a, theme::Colour b)
    {
        const auto p = lab (a), q = lab (b);
        return std::sqrt ((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
    };
    double closest = 1000, grounds = 1000;
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t j = 0; j < i; ++j)
        {
            const double ground = apart (all[i].ground, all[j].ground), button = apart (all[i].control, all[j].control), on = apart (all[i].accent, all[j].accent);
            closest = std::min (closest, ground + button + on);
            grounds = std::min (grounds, ground);
            if (ground < 9 || ground + button + on < 60) std::printf ("    %s and %s: grounds %.0f apart, buttons %.0f, accents %.0f\n", all[i].name, all[j].name, ground, button, on);
            CHECK (ground >= 8.0);
            CHECK (ground + button + on >= 55.0);
        }
    std::printf ("    the closest two: %.0f apart in all; their grounds %.1f\n", closest, grounds);
}

TEST ("themes: the one chosen is kept by its name; one kept by its place before that is the same one, or the first if it's since gone (0243)")
{
    const auto& all = theme::palettes();
    for (int i = 0; i < (int) all.size(); ++i) CHECK_EQ (theme::paletteKept (all[(size_t) i].name, 0), i);
    for (int i = 0; i < 11; ++i) CHECK_EQ (theme::paletteKept ({}, i), i);
    for (int i : { 11, 12, 13, 14, 15, -1, 99 }) CHECK_EQ (theme::paletteKept ({}, i), 0);
    CHECK_EQ (theme::paletteKept ("Olive Orchid", 12), 0);
    CHECK_EQ (theme::paletteKept ("Porcelain", 4), 0);   // 0245
    for (auto& p : all) CHECK (String (p.name) != String ("Porcelain"));
}

TEST ("themes: names on a section, a clip or a note read at 7:1 in every theme, light ones too (0132)")
{
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        for (auto col : theme::trackColours())
            for (float depth : { 0.35f, 0.5f, 0.55f, 0.6f, 1.0f })
            {
                CHECK (theme::contrast (theme::text, theme::underWords (col, depth)) >= 7.0);
                CHECK (theme::contrast (theme::ink, theme::underWords (col, depth, theme::ink)) >= 7.0);
            }
    }
    theme::usePalette (0);
}

TEST ("themes: the family's devices (their JSFX and Lua tools) follow the theme: their grounds and words take its own, a light theme makes them light with dark words, a colour keeps its hue, their yellow is the theme's accent")
{
    // The devices' own colours: Reverberator's ground and words, Legato Creator's green, Midular's yellow.
    const theme::Colour ground (0xff1C1F29), words (0xffE0EBFA), green (0xff73E69E), yellow (0xffFFF28C);
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        const bool light = theme::palettes()[(size_t) i].light;
        const auto g = theme::deviceColour (ground), w = theme::deviceColour (words);
        const auto gr = theme::deviceColour (green), y = theme::deviceColour (yellow);
        std::printf ("    %s\n", theme::palettes()[(size_t) i].name);
        CHECK (theme::contrast (w, g) >= 7.0);                                   // words read as Kalibre's do
        CHECK (theme::contrast (g, theme::sunken) < 1.35);                       // the ground is the theme's
        CHECK (light ? theme::luminance (g) > theme::luminance (w) : theme::luminance (g) < theme::luminance (w));
        CHECK (std::abs (gr.getHue() - green.getHue()) < 0.03f);                 // green stays green
        CHECK (theme::contrast (gr, g) >= 3.0);                                  // and shows on the ground
        const float dh = std::abs (y.getHue() - theme::accent.getHue());
        CHECK (std::min (dh, 1.0f - dh) < 0.04f);                                // yellow is the accent
        // A tool drawn with Kalibre's own first colours (Midi Catalogue's and Orchestration
        // Helper's buttons: grey, yellow when on, dark words on both; words in the grey too):
        // its accent the theme's own, and every pair of them still reading.
        const auto& house = theme::palettes().front();
        const auto fill = theme::deviceColour (house.control), on = theme::deviceColour (house.accent);
        const auto ink = theme::deviceColour (house.ink), page = theme::deviceColour (house.ground);
        const float onHue = std::abs (on.getHue() - theme::accent.getHue());
        CHECK (std::min (onHue, 1.0f - onHue) < 0.04f);
        CHECK (theme::contrast (ink, fill) >= 7.0);
        CHECK (theme::contrast (ink, on) >= 4.5);
        CHECK (theme::contrast (fill, page) >= 4.5);   // the grey as words on the tool's ground
    }
    theme::usePalette (0);
    // Midnight Yellow, Kalibre's first: as the devices drew them, within a shade.
    for (auto c : { ground, words, theme::Colour (0xff525C6E), theme::Colour (0xff9EA8BA), green })
    {
        const auto d = theme::deviceColour (c);
        CHECK (std::abs ((int) d.getRed() - (int) c.getRed()) <= 8);
        CHECK (std::abs ((int) d.getGreen() - (int) c.getGreen()) <= 8);
        CHECK (std::abs ((int) d.getBlue() - (int) c.getBlue()) <= 8);
    }
    CHECK (theme::deviceColour (ground.withAlpha (0.5f)).getAlpha() == ground.withAlpha (0.5f).getAlpha());
}

TEST ("themes: choosing one sets every colour and the window's look, and draws it again; kept for next time (0132)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1200, 800);
        // What the window and a menu are drawn on, as Kalibre's own look draws them.
        auto windowGround = [&w] { return kf::draw::Image::drawn (40, 40, 1.0f, [&w] (kf::draw::Canvas& g) { w->paint (g); }).pixel (20, 20); };
        auto menuGround = [&look] { return kf::draw::Image::drawn (40, 40, 1.0f, [&look] (kf::draw::Canvas& g) { look.drawMenuBackground (g, 40, 40); }).pixel (20, 20); };
        const auto light = [] { for (int i = 0; i < (int) theme::palettes().size(); ++i) if (theme::palettes()[(size_t) i].light) return i; return 0; }();
        w->setTheme (light);
        CHECK_EQ (theme::currentPalette(), light);
        CHECK (theme::ground == theme::palettes()[(size_t) light].ground);
        CHECK (theme::text == theme::palettes()[(size_t) light].text);
        CHECK_EQ (windowGround(), theme::ground.getARGB());
        CHECK_EQ (menuGround(), theme::raised.getARGB());
        CHECK (theme::luminance (theme::ground) > theme::luminance (theme::text));   // dark words on a light ground
        // The View menu leads to them all (0244).
        const auto view = w->menuFor (5);
        CHECK (subMenuOf (view, "Themes") == nullptr);
        int managers = 0;
        for (auto& item : view.items()) managers += item.text == String::fromUTF8 ("Theme Manager\xe2\x80\xa6");
        CHECK_EQ (managers, 1);
        w->setTheme (0);
        CHECK (theme::ground == theme::Colour (0xff23272E));
        CHECK_EQ (windowGround(), (uint32_t) 0xff23272E);
    }
}

TEST ("window: lays out at its smallest and at 200% text without anything off the edge")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = demo::song();
        c.refresh();
        testing::MainHeld w (c);
        for (float scale : { 1.0f, 2.0f })
            for (auto size : { std::pair { 900, 560 }, std::pair { 1440, 900 } })
            {
                w->setTextSize (scale);
                w.setSize (size.first, size.second);
                checkButtonsFit (*w, size.first, size.second, scale, 18);
            }
        w->setTextSize (1.0f);
    }
}

TEST ("window: tooltips are broken into lines of about 64 characters")
{
    const auto t = theme::wrapTip (String::repeatedString ("word ", 40));
    for (auto& line : kf::fromLines (t)) CHECK (line.length() <= 66);
}

TEST ("window: the menus are all there")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    testing::MainHeld w (c);
    const auto names = barNames();
    CHECK (names.contains ("File") && names.contains ("Edit") && names.contains ("Track") && names.contains ("Transport")
           && names.contains ("Automation") && names.contains ("View") && names.contains ("Scripts"));
    for (int i = 0; i < names.size(); ++i) CHECK (w->menuFor (i).getNumItems() > 0);
}

TEST ("window: a key can be given to another command, the menus say so, and a workspace brings a layout back")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = demo::song();
        c.refresh();
        testing::MainHeld window (c);
        c.keys.file = kf::File();   // not kept
        // M mutes; give it to the mixer instead, and Mute loses it.
        c.keys.set ("mixer", kf::ui::Key ('m'));
        CHECK (! c.keys.keyFor ("mute").isValid());
        c.zoneTab = ZoneTab::Devices;
        CHECK (window->keyPressed (kf::ui::Key ('m')));
        CHECK (c.zoneTab == ZoneTab::Mixer);
        CHECK_EQ (c.keys.textFor ("mixer"), kf::String ("M"));
        c.keys.resetAll();
        CHECK (c.keys.keyFor ("mute") == kf::ui::Key ('m'));

        // A workspace: the meters at 200 points high, then something else, then back.
        c.zoneTab = ZoneTab::Meters;
        window->lowerHeight = 200;
        CHECK (window->saveWorkspace ("Test Space"));
        c.zoneTab = ZoneTab::Editor;
        window->lowerHeight = 400;
        CHECK (window->loadWorkspace (window->workspacesFolder().getChildFile ("Test Space.json")));
        CHECK (c.zoneTab == ZoneTab::Meters);
        CHECK_EQ (window->lowerHeight, 200);
        window->workspacesFolder().getChildFile ("Test Space.json").deleteFile();
    }
}

namespace
{
kf::draw::Point centreOf (const kf::draw::IntRect& r)
{
    const auto c = r.getCentre();
    return { (float) c.x, (float) c.y };
}

kf::ui::Mouse mouseAt (kf::draw::Point p, kf::draw::Point down, bool dragged, int clicks = 1)
{
    kf::ui::Mouse m;
    m.position = m.screenPosition = p;
    m.downPosition = down;
    m.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton);
    m.movedSinceDown = dragged;
    m.clicks = clicks;
    m.time = m.downTime = kf::time::msCounterHiRes() / 1000.0;
    return m;
}

void click (kf::ui::View& v, kf::draw::Point at)
{
    v.mouseDown (mouseAt (at, at, false));
    v.mouseUp (mouseAt (at, at, false));
}

void dragBy (kf::ui::View& v, kf::draw::Point from, int dx)
{
    v.mouseDown (mouseAt (from, from, false));
    for (int i = 1; i <= 8; ++i) v.mouseDrag (mouseAt ({ from.x + (float) (dx * i / 8), from.y }, from, true));
    v.mouseUp (mouseAt ({ from.x + (float) dx, from.y }, from, true));
}
} // namespace

TEST ("browser: dragged narrower than its smallest it shuts, leaving a bar at the left; dragging the bar, or a click, opens it again (0094)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        w->browserWidth = 320;
        w->showBrowser (Browser::Tab::Plugins);
        auto handle = w->browserHandle();
        CHECK (! handle.isEmpty());
        // Narrower: it stops at its smallest.
        dragBy (*w, centreOf (handle), -100);
        CHECK (w->browserShown);
        CHECK_EQ (w->browserBounds().getWidth(), theme::px (240));
        // Past that, it shuts: a thin bar at the window's left edge is left.
        handle = w->browserHandle();
        dragBy (*w, centreOf (handle), -200);
        CHECK (! w->browserShown);
        handle = w->browserHandle();
        CHECK_EQ (handle.getX(), 0);
        CHECK (handle.getWidth() > 0 && handle.getWidth() <= theme::px (8));
        CHECK (handle.getHeight() > 300);
        // Dragging the bar opens it, as wide as the drag.
        dragBy (*w, centreOf (handle), 330);
        CHECK (w->browserShown);
        CHECK (std::abs (w->browserBounds().getWidth() - 330) <= theme::px (8));
        // Shut with the key, then a click on the bar opens it as wide as it was.
        w->hideBrowser();
        CHECK (! w->browserShown);
        handle = w->browserHandle();
        click (*w, centreOf (handle));
        CHECK (w->browserShown);
        CHECK (std::abs (w->browserBounds().getWidth() - 330) <= theme::px (8));
        w->hideBrowser();   // as it was: the window saves it for the next one
        w->browserWidth = 320;
    }
}

namespace
{
void dragUpBy (kf::ui::View& v, kf::draw::Point from, int dy)
{
    v.mouseDown (mouseAt (from, from, false));
    for (int i = 1; i <= 8; ++i) v.mouseDrag (mouseAt ({ from.x, from.y + (float) (-dy * i / 8) }, from, true));
    v.mouseUp (mouseAt ({ from.x, from.y + (float) -dy }, from, true));
}
} // namespace

TEST ("lower zone: dragged lower than its smallest it shuts, leaving a bar at the bottom; dragging the bar, a click, or asking for a tab opens it")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        w->lowerHeight = 320;
        w->showLowerZone();
        auto handle = w->lowerHandle();
        CHECK (! handle.isEmpty());
        // Lower: it stops at its smallest.
        dragUpBy (*w, centreOf (handle), -250);
        CHECK (w->lowerShown);
        CHECK_EQ (w->lowerBounds().getHeight(), theme::px (120));
        // Past that, it shuts: a thin bar along the bottom is left, and the tracks take the room.
        handle = w->lowerHandle();
        dragUpBy (*w, centreOf (handle), -100);
        CHECK (! w->lowerShown);
        handle = w->lowerHandle();
        CHECK_EQ (handle.getBottom(), w->transportBounds().getY());   // just above the transport (0095)
        CHECK (handle.getHeight() > 0 && handle.getHeight() <= theme::px (8));
        CHECK (handle.getWidth() > 600);
        // Dragging the bar up opens it, as tall as the drag.
        dragUpBy (*w, centreOf (handle), 300);
        CHECK (w->lowerShown);
        CHECK (std::abs (w->lowerBounds().getHeight() - 300) <= theme::px (8));
        // Shut again; a click on the bar opens it as tall as it was.
        w->hideLowerZone();
        handle = w->lowerHandle();
        click (*w, centreOf (handle));
        CHECK (w->lowerShown);
        CHECK (std::abs (w->lowerBounds().getHeight() - 300) <= theme::px (8));
        // Shut, a tab asked for (the Mixer's key) opens it on that tab.
        w->hideLowerZone();
        w->keyPressed (kf::ui::Key ('x'));
        CHECK (w->lowerShown);
        CHECK (c.zoneTab == ZoneTab::Mixer);
        w->lowerHeight = 320;
    }
}

TEST ("lower zone and browser: a double-click on their dots opens them at their first size, shut or not (0095)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        auto doubleClick = [&w] (kf::draw::Point p) { w->mouseDoubleClick (mouseAt (p, p, false, 2)); };
        // Shut, from the bar along the bottom.
        w->lowerHeight = 200;
        w->hideLowerZone();
        doubleClick (centreOf (w->lowerHandle()));
        CHECK (w->lowerShown);
        CHECK_EQ (w->lowerBounds().getHeight(), MainView::defaultLowerHeight);
        // Open but tall: back to its first height.
        w->lowerHeight = 520;
        w->resized();
        doubleClick (centreOf (w->lowerHandle()));
        CHECK_EQ (w->lowerBounds().getHeight(), MainView::defaultLowerHeight);
        // The browser, shut, from its bar at the left.
        w->browserWidth = 500;
        w->hideBrowser();
        doubleClick (centreOf (w->browserHandle()));
        CHECK (w->browserShown);
        CHECK_EQ (w->browserBounds().getWidth(), MainView::defaultBrowserWidth);
        w->hideBrowser();   // as it was: the window saves it for the next one
    }
}

TEST ("transport: Go to End goes to where the last clip ends; Stop stops and goes back to the start; Go to Start, Go to End, Stop, Play, Record in that order (0107)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id a = edit::addTrack (c.project, TrackKind::Track, "A");
        const Id b = edit::addTrack (c.project, TrackKind::Track, "B");
        edit::addMidiClip (c.project, a, 0, PPQ * 4);
        edit::addMidiClip (c.project, b, PPQ * 10, PPQ * 6);
        c.refresh();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        auto& t = w->transportBar();
        CHECK (t.start.getRight() < t.end.getX());
        CHECK (t.end.getRight() < t.stopButton.getX());
        CHECK (t.stopButton.getRight() < t.playButton.getX());
        CHECK (t.playButton.getRight() < t.recordButton.getX());

        t.end.triggerClick();
        kf::messages::runDispatchLoopUntil (20);
        kal::testing::waitUntil ([&] { return c.cursor == PPQ * 16; });
        CHECK_EQ (c.cursor, PPQ * 16);

        c.locate (PPQ * 2);
        c.play();
        CHECK (engine.isPlaying());
        t.update();
        CHECK (t.playButton.getToggleState());   // lit while playing, still ▶
        t.stopButton.triggerClick();
        kf::messages::runDispatchLoopUntil (20);
        CHECK (! engine.isPlaying());
        CHECK_EQ (c.cursor, (Tick) 0);
        // Stopped already: back to the start too.
        c.locate (PPQ * 3);
        c.stopAndGoToStart();
        CHECK_EQ (c.cursor, (Tick) 0);
        // The keys: End and Home.
        CHECK (c.keys.textFor ("end").isNotEmpty());
        CHECK (c.keys.textFor ("stopStart").isNotEmpty());
    }
}

TEST ("transport: Go to Start, Play, Record, Loop, Punch, Click and Count-in sit in the middle along the bottom, under the lower zone (0095)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        w->lowerHeight = 320;
        w->showLowerZone();
        const auto bar = w->transportBounds();
        CHECK_EQ (bar.getBottom(), w.getHeight());
        CHECK_EQ (bar.getX(), 0);
        CHECK_EQ (bar.getWidth(), w.getWidth());
        CHECK (w->lowerBounds().getBottom() <= bar.getY());
        auto& t = w->transportBar();
        // Centred: as much room either side.
        const int left = t.start.getX(), right = t.getWidth() - t.countIn.getRight();
        CHECK (std::abs (left - right) <= 2);
        for (auto* b : { &t.start, &t.end, &t.stopButton, &t.playButton, &t.recordButton, &t.loop, &t.punch, &t.click, &t.countIn })
            CHECK (b->isVisible());
        // They do what they did at the top.
        CHECK (! c.project.metronome.on);
        t.click.triggerClick();
        kal::testing::waitUntil ([&] { return c.project.metronome.on; });
        CHECK (c.project.metronome.on);
        // Hidden from the bars' right-click menu, it leaves the row, still centred.
        c.hiddenInTopBar = { "Punch", "Count-in" };
        t.update();
        CHECK (! t.punch.isVisible() && ! t.countIn.isVisible());
        CHECK (std::abs (t.start.getX() - (t.getWidth() - t.click.getRight())) <= 2);
        c.hiddenInTopBar.clear();
        // Shut, the lower zone's bar sits just above it.
        w->hideLowerZone();
        CHECK_EQ (w->lowerHandle().getBottom(), bar.getY());
        w->lowerHeight = 320;
        w->showLowerZone();
    }
}

TEST ("export: Export the Mix asks first, with Record the Tail and Export the Second Pass, as last chosen (0097)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        w->exportAudio (false);
        auto* asked = uikf::askedOnScreen();
        CHECK (asked != nullptr);
        if (asked)
        {
            CHECK_EQ (kf::String (asked->question().title), String ("Export the Mix"));
            CHECK (asked->tick ("Record the Tail") != nullptr);
            CHECK (asked->tick ("Export the Second Pass") != nullptr);
            asked->answer (0);   // Cancel: nothing exported, nothing asked after
        }
        // The question is let go of on the message loop: a busy machine (the Mac on CI) takes longer.
        auto asking = [] { return uikf::askedOnScreen() != nullptr; };
        for (int i = 0; i < 100 && asking(); ++i) kf::messages::runDispatchLoopUntil (20);
        CHECK (! asking());
    }
}

TEST ("export: File > Export... is one item; its window holds every export, each opening as before (0181)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        // The File menu has Export... and no other export of its own.
        const auto bar = barNames();
        const auto items = namesIn (w->menuFor (bar.indexOf ("File")));
        CHECK (items.contains (kf::String (ui::u8 ("Export\xe2\x80\xa6"))));
        int exports = 0;
        for (auto& i : items) if (i.startsWith ("Export")) ++exports;
        CHECK_EQ (exports, 1);
        CHECK (! items.contains ("Clean Up MusicXML's Timing"));
        CHECK (items.contains (kf::String (ui::u8 ("Import\xe2\x80\xa6"))));   // the imports have a window of their own too (0189)

        auto asked = [] { return uikf::askedOnScreen(); };
        w->exportChoices();
        auto* x = asked();
        CHECK (x != nullptr);
        if (x == nullptr) return;
        CHECK_EQ (kf::String (x->question().title), String ("Export"));
        testing::Words buttons;
        kf::ui::TickBox* clean = nullptr;
        kf::ui::Button* mix = nullptr;
        std::function<void (kf::ui::View&)> walk = [&] (kf::ui::View& v)
        {
            if (auto* t = dynamic_cast<kf::ui::TickBox*> (&v)) { if (t->getButtonText() == "Clean Up MusicXML's Timing") clean = t; }
            else if (auto* own = dynamic_cast<kf::ui::Button*> (&v))
            {
                buttons.add (kf::String (own->getButtonText()));
                if (kf::String (own->getButtonText()) == ui::u8 ("The Mix\xe2\x80\xa6")) mix = own;
            }
            for (auto* ch : v.children()) walk (*ch);
        };
        walk (*x);
        for (auto* want : { "The Mix\xe2\x80\xa6", "For Streaming (-14 LUFS)\xe2\x80\xa6", "For Apple Music (-16 LUFS)\xe2\x80\xa6",
                            "For Broadcast (-23 LUFS)\xe2\x80\xa6", "Every Track\xe2\x80\xa6", "MIDI\xe2\x80\xa6", "MusicXML\xe2\x80\xa6",
                            "A DAWproject\xe2\x80\xa6", "Final Cut XML\xe2\x80\xa6", "Several at Once\xe2\x80\xa6", "The Export Queue\xe2\x80\xa6" })
            CHECK (buttons.contains (kf::String (ui::u8 (want))));
        CHECK (buttons.contains (kf::String (ui::u8 ("A DAWproject for Cubase\xe2\x80\xa6"))));   // which has one of its own (0227)
        CHECK (buttons.contains ("Cancel"));
        // The MusicXML tick is here now, and still the setting.
        CHECK (clean != nullptr);
        if (clean)
        {
            CHECK_EQ (clean->getToggleState(), c.cleanMusicXml);
            clean->setToggleState (! c.cleanMusicXml, true);
            CHECK_EQ (clean->getToggleState(), c.cleanMusicXml);
        }
        // Choosing The Mix... closes it and asks what Export the Mix asked before.
        CHECK (mix != nullptr);
        if (mix) mix->triggerClick();
        for (int i = 0; i < 100; ++i)
        {
            kf::messages::runDispatchLoopUntil (20);
            if (auto* a = asked(); a && kf::String (a->question().title) == "Export the Mix") break;
        }
        auto* next = asked();
        CHECK (next != nullptr);
        if (next)
        {
            CHECK_EQ (kf::String (next->question().title), String ("Export the Mix"));
            next->answer (0);
        }
        for (int i = 0; i < 100 && asked(); ++i) kf::messages::runDispatchLoopUntil (20);
        CHECK (asked() == nullptr);
    }
}

TEST ("import: File > Import... is one item; its window holds every import, DAWproject Tracks' Turned Off tick beside it, kept (0189)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        const auto bar = barNames();
        const auto items = namesIn (w->menuFor (bar.indexOf ("File")));
        CHECK (items.contains (kf::String (ui::u8 ("Import\xe2\x80\xa6"))));
        int imports = 0;
        for (auto& i : items) if (i.startsWith ("Import") || i.startsWith ("Open a DAWproject")) ++imports;
        CHECK_EQ (imports, 1);
        CHECK (items.contains ("Remove the Video"));   // not an import: it stays

        auto asked = [] { return uikf::askedOnScreen(); };
        w->importChoices();
        auto* x = asked();
        CHECK (x != nullptr);
        if (x == nullptr) return;
        CHECK_EQ (kf::String (x->question().title), String ("Import"));
        testing::Words buttons;
        kf::ui::TickBox* off = nullptr;
        kf::ui::Button* tracks = nullptr;
        std::function<void (kf::ui::View&)> walk = [&] (kf::ui::View& v)
        {
            if (auto* t = dynamic_cast<kf::ui::TickBox*> (&v)) { if (t->getButtonText() == "Bring Them In Turned Off") off = t; }
            else if (auto* own = dynamic_cast<kf::ui::Button*> (&v))
            {
                buttons.add (kf::String (own->getButtonText()));
                if (kf::String (own->getButtonText()) == ui::u8 ("DAWproject Tracks\xe2\x80\xa6")) tracks = own;
            }
            for (auto* ch : v.children()) walk (*ch);
        };
        walk (*x);
        for (auto* want : { "Audio or MIDI\xe2\x80\xa6", "MusicXML\xe2\x80\xa6", "A DAWproject as a New Song\xe2\x80\xa6",
                            "Final Cut XML\xe2\x80\xa6", "DAWproject Tracks\xe2\x80\xa6", "Video\xe2\x80\xa6", "Cancel" })
            CHECK (buttons.contains (kf::String (ui::u8 (want))));
        // The tick, beside DAWproject Tracks..., is the setting, kept between runs; on at first.
        CHECK (off != nullptr && tracks != nullptr);
        if (off && tracks)
        {
            CHECK_EQ (off->getToggleState(), c.importTurnedOff);
            CHECK_EQ (off->bounds().y, tracks->bounds().y);
            CHECK (off->bounds().x > tracks->bounds().x + tracks->bounds().w);
            const bool was = c.importTurnedOff;
            off->setToggleState (! was, true);
            CHECK_EQ (c.importTurnedOff, ! was);
            off->setToggleState (was, true);
        }
        x->answer (0);
        for (int i = 0; i < 100 && asked(); ++i) kf::messages::runDispatchLoopUntil (20);
        CHECK (asked() == nullptr);
    }
}

TEST ("lower zone: the clip launcher is gone; a workspace saved showing it opens on Devices (0098)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        // No Launcher tab, and G does nothing to the zone.
        CHECK (testing::findIn<theme::HouseButton> (*w, [] (theme::HouseButton& b) { return b.getButtonText() == "Launcher"; }) == nullptr);
        c.zoneTab = ZoneTab::Mixer;
        w->keyPressed (kf::ui::Key ('g'));
        CHECK (c.zoneTab == ZoneTab::Mixer);
        // A workspace from before, saved with the launcher (3) showing.
        const auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-old-workspace.json");
        kf::json::Value o = kf::json::Value::object();
        o["zoneTab"] = 3;
        f.replaceWithText (kf::json::toString (o));
        c.zoneTab = ZoneTab::Mixer;
        CHECK (w->loadWorkspace (f));
        CHECK (c.zoneTab == ZoneTab::Devices);
        o["zoneTab"] = 4;   // the meters, as numbered before
        f.replaceWithText (kf::json::toString (o));
        CHECK (w->loadWorkspace (f));
        CHECK (c.zoneTab == ZoneTab::Meters);
        f.deleteFile();
    }
}

TEST ("window: a shortcut works with nothing focused, as after a dialog closes (found in the UAT: ⇧⌘E did nothing until a click)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    edit::addTrack (c.project, TrackKind::Track, "Track 1");
    c.refresh();
    MainWindow window (c, false);
    if (auto* own = window.ownWindow())
    {
        if (auto* f = own->focused()) f->giveAwayKeyboardFocus();
        CHECK (own->focused() == nullptr);
    }
    // M mutes the chosen track: handled though nothing has the focus.
    CHECK (window.keyPressed (kf::ui::Key ('m')));
    window.setVisible (false);
}

TEST ("window: the keys are under Help and the studio in the File menu, each a window of its own, not tabs of the browser (the musician's choice)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        w->showBrowser (Browser::Tab::Plugins);
        // The browser has Plug-ins, Presets, Sounds and Audio; no Keys, no Studio.
        std::function<void (kf::ui::View&, testing::Words&)> buttons = [&] (kf::ui::View& v, testing::Words& found)
        {
            if (auto* b = dynamic_cast<theme::HouseButton*> (&v)) found.add (kf::String (b->getButtonText()));
            for (auto* ch : v.children()) buttons (*ch, found);
        };
        testing::Words inBrowser;
        buttons (w->browserPanel(), inBrowser);
        CHECK (inBrowser.contains ("Plug-ins") && inBrowser.contains ("Presets") && inBrowser.contains ("Sounds") && inBrowser.contains ("Audio"));
        CHECK (! inBrowser.contains ("Keys"));
        CHECK (! inBrowser.contains ("Studio"));
        // The menus: File > Studio > Sync and Control Surfaces..., AI Agents...; Help > Keys...
        const auto bar = barNames();
        const auto file = w->menuFor (bar.indexOf ("File"));
        const auto* studio = subMenuOf (file, "Studio");
        CHECK (studio != nullptr);
        if (studio)
        {
            const auto items = namesIn (*studio);
            CHECK (items.contains (kf::String (ui::u8 ("Sync and Control Surfaces\xe2\x80\xa6"))));
            CHECK (items.contains (kf::String (ui::u8 ("AI Agents\xe2\x80\xa6"))));
        }
        CHECK (namesIn (w->menuFor (bar.indexOf ("Help"))).contains (kf::String (ui::u8 ("Keys\xe2\x80\xa6"))));
        // Not in the Kalibre menu as well: one place each.
        const auto app = namesIn (w->appMenu());
        CHECK (! app.contains (kf::String (ui::u8 ("AI Agents\xe2\x80\xa6"))));
        CHECK (! app.contains (kf::String (ui::u8 ("Sync and Control Surfaces\xe2\x80\xa6"))));
        // Each opens a window of its own.
        auto& keys = w->showKeys();
        CHECK (keys.isVisible());
        CHECK (keys.getName() == "Keys");
        auto& st = w->showStudio();
        CHECK (st.isVisible());
        CHECK (st.getName() == "Studio");
        keys.setVisible (false);
        st.setVisible (false);
        // A workspace saved showing the old Keys tab (5) or Studio tab (3) opens on Plug-ins.
        CHECK (Browser::tabFromNumber (5) == Browser::Tab::Plugins);
        CHECK (Browser::tabFromNumber (3) == Browser::Tab::Plugins);
        CHECK (Browser::tabFromNumber (1) == Browser::Tab::Files);
        CHECK (Browser::tabFromNumber (4) == Browser::Tab::Presets);
    }
}

TEST ("questions: shown near the top, under the top bar, across the middle (the musician's choice: a plug-in covered Save lower down)")
{
    const kf::draw::IntRect host (0, 0, 1440, 900), top (0, 0, 1440, 80), q (0, 0, 400, 200);
    const auto r = ui::questionBounds (host, top, q);
    CHECK_EQ (r.getY(), 92);
    CHECK_EQ (r.getCentreX(), 720);
    CHECK_EQ (r.getWidth(), 400);
    // Too tall for the room under the bar: kept inside the window.
    const auto tall = ui::questionBounds ({ 0, 0, 800, 300 }, top, q);
    CHECK (tall.getBottom() <= 300);
    CHECK (tall.getY() >= 0);
}

TEST ("browser: plug-ins under MIDI Effects, Instruments and Audio Effects; right-click Add to a New Track is one undo step (0125)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        auto describe = [] (const String& name, bool instrument)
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
            d.uniqueId = name.hashCode();
            return d;
        };
        plugins.known().addType (describe ("Zeta Verb", false));
        plugins.known().addType (describe ("Alpha Synth", true));
        plugins.known().addType (describe ("Beta Comp", false));
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        w->showBrowser (Browser::Tab::Plugins);
        Browser* browser = &w->browserPanel();
        CHECK (browser != nullptr);
        if (! browser) return;
        auto* model = browser->pluginList().getListBoxModel();
        testing::Words rows;
        for (int i = 0; i < model->getNumRows(); ++i) rows.add (String::fromUTF8 (model->getNameForRow (i).toRawUTF8()));
        // Instruments before Audio Effects, each A to Z under its heading.
        // Instruments (Kalibre's own among them) before Audio Effects, each A to Z under its heading.
        const int inst = rows.indexOf ("Instruments"), fx = rows.indexOf ("Audio Effects");
        CHECK (inst >= 0 && fx > inst);
        CHECK (rows.indexOf ("Alpha Synth") == inst + 1);
        CHECK (rows.indexOf ("Beta Comp") == fx + 1 && rows.indexOf ("Zeta Verb") == fx + 2);
        CHECK (! rows.contains ("MIDI Effects"));   // none of those here: no heading
        // A heading can't be dragged; a plug-in can.
        kf::ui::RowSet heading, plugin;
        heading.addRange (inst, inst + 1);
        plugin.addRange (inst + 1, inst + 2);
        CHECK (model->getDragSourceDescription (heading).isEmpty());
        CHECK (model->getDragSourceDescription (plugin).startsWith ("plugin:"));

        // Add to a New Track: a track named for it, with it on, one undo step.
        const auto tracks = c.project.tracks.size();
        const auto steps = c.history.size();
        const Id t = c.addPluginOnNewTrack (describe ("Beta Comp", false));
        CHECK (t != 0);
        CHECK_EQ (c.project.tracks.size(), tracks + 1);
        CHECK_EQ (c.history.size(), steps + 1);
        if (auto* track = c.project.track (t))
        {
            CHECK_EQ (track->name, std::string ("Beta Comp"));
            CHECK_EQ (track->devices.size(), size_t (1));
        }
        CHECK_EQ (c.focusTrack, t);
    }
}

#include "BuiltinInstruments.h"
#include "DeviceInstance.h"

TEST ("browser: a preset's Load on a New Track puts its plug-in on a new track with the preset loaded, one undo step (0125)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    c.refresh();
    Id dev = 0;
    c.apply ("Add", [&] (Project& p) { dev = edit::addDevice (p, t, synthRef(), DeviceRole::Instrument); });
    // A preset: the synth's state with its cutoff turned down.
    DeviceInstance synth (std::make_unique<KalibreSynth>());   // as the engine holds it (stage 6)
    if (auto* prm = dynamic_cast<kf::audio::RangedParameter*> (synth.getParameters()[0])) prm->setValueNotifyingHost (0.1f);
    const auto bytes = synth.getStateInformation();
    const auto state = kf::base64::blockToText (bytes.data(), bytes.size());
    kf::json::Value o = kf::json::Value::object();
    o["state"] = state.toStdString();
    const auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("Kalibre Test Dark.kpreset");
    f.replaceWithText (kf::json::toString (o));
    const auto tracks = c.project.tracks.size();
    const auto steps = c.history.size();
    const Id nt = c.presetOnNewTrack (dev, f);
    CHECK (nt != 0);
    CHECK_EQ (c.project.tracks.size(), tracks + 1);
    CHECK_EQ (c.history.size(), steps + 1);
    if (auto* track = c.project.track (nt))
    {
        CHECK_EQ (track->devices.size(), size_t (1));
        if (! track->devices.empty())
        {
            CHECK (track->devices[0].plugin == synthRef());
            CHECK_EQ (track->devices[0].state, state.toStdString());
        }
    }
    f.deleteFile();
}

TEST ("window: Space plays even when a button holds the keyboard focus, as one does after clicking in a plug-in's own view on the Mac; only a button reached with Tab takes it (the musician's report: Space switched to Devices)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        edit::addTrack (c.project, TrackKind::Track, "Drums");
        c.refresh();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        c.zoneTab = ZoneTab::Editor;
        c.viewChanged();
        kf::messages::runDispatchLoopUntil (50);
        // The lower zone's Devices tab, given the focus as the window gives it back (not by Tab).
        theme::HouseButton* devices = nullptr;
        std::function<void (kf::ui::View&)> find = [&] (kf::ui::View& v)
        {
            if (auto* b = dynamic_cast<theme::HouseButton*> (&v); b && b->getButtonText() == "Devices") devices = b;
            for (auto* ch : v.children()) find (*ch);
        };
        find (*w);
        CHECK (devices != nullptr);
        if (devices)
        {
            devices->setFocusCause (kf::ui::View::Focus::asked);
            devices->grabKeyboardFocus();
            CHECK (devices->hasKeyboardFocus());
            w.window.key (kf::ui::Key (kf::ui::Key::space, {}, ' '));
            CHECK (c.engine.isPlaying());               // Space played
            CHECK (c.zoneTab == ZoneTab::Editor);       // and didn't press Devices
            c.stop();
            // Reached with Tab, the button is the keyboard's: Space presses it.
            devices->setFocusCause (kf::ui::View::Focus::tab);
            devices->focusGained();
            w.window.key (kf::ui::Key (kf::ui::Key::space, {}, ' '));
            // The click is posted: a loaded Mac runner can take a while to deliver it.
            for (int i = 0; i < 40 && c.zoneTab != ZoneTab::Devices; ++i)
                kf::messages::runDispatchLoopUntil (25);
            CHECK (c.zoneTab == ZoneTab::Devices);
            CHECK (! c.engine.isPlaying());
        }
    }
}

TEST ("window: View > Text Size offers 50%, 75%, 90%, 100%, 110%, 125%, 150% and 200%; each is used, laid out with nothing off the edge; Bigger and Smaller step through them (the musician's ask)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = demo::song();
        c.refresh();
        testing::MainHeld w (c);
        // The View menu's Text Size lists them in order.
        const auto names = barNames();
        testing::Words sizes;
        for (int i = 0; i < names.size(); ++i)
            if (names[i] == "View")
            {
                const auto view = w->menuFor (i);
                if (const auto* sub = subMenuOf (view, "Text Size")) sizes = namesIn (*sub);
            }
        CHECK_EQ (sizes.joinIntoString (" "), String ("50% 75% 90% 100% 110% 125% 150% 200%"));

        for (float scale : { 0.5f, 0.75f, 0.9f, 1.1f })
            for (auto size : { std::pair { 900, 560 }, std::pair { 1440, 900 } })
            {
                w->setTextSize (scale);
                CHECK (std::abs (theme::scale() - scale) < 0.001f);
                w.setSize (size.first, size.second);
                checkButtonsFit (*w, size.first, size.second, scale, kf::roundToInt (18 * scale));
            }
        // Bigger and Smaller (Command-= and Command--) go to the next size along.
        auto press = [&c] (const String& id) { for (auto& k : c.keys.all()) if (k.id == id && k.run) k.run(); };
        w->setTextSize (1.0f);
        press ("bigger");
        CHECK (std::abs (theme::scale() - 1.1f) < 0.001f);
        press ("smaller");
        press ("smaller");
        CHECK (std::abs (theme::scale() - 0.9f) < 0.001f);
        w->setTextSize (0.5f);
        press ("smaller");
        CHECK (std::abs (theme::scale() - 0.5f) < 0.001f);   // the smallest stays
        w->setTextSize (1.0f);
    }
}

TEST ("window: Kalibre has a version of three numbers (0234), its build told beside it; About Kalibre, first in the Kalibre menu, says both")
{
    CHECK (updates::isVersion (KALIBRE_VERSION));
    CHECK (! updates::newer ("1.0.0", KALIBRE_VERSION));   // the numbering of 24 December 2026 starts at 1.0.0
    // Where a copy has to be told from every other (crash reports, a song's activity log): the build too, as
    // 1.0.0 to 1.9.0 were used once before, in November 2026.
    CHECK_EQ (String (KALIBRE_VERSION_AND_BUILD), String (KALIBRE_VERSION) + " (Build " + String (KALIBRE_BUILD) + ")");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    testing::MainHeld w (c);
   #if ! KF_MAC
    const auto app = w->menuFor (7);   // Windows and Linux keep it in Help (0139)
   #else
    const auto app = w->appMenu();
   #endif
    const auto items = namesIn (app);
    CHECK (! items.isEmpty());
    if (! items.isEmpty()) CHECK_EQ (items[0], String ("About Kalibre"));
    CHECK (MainView::aboutText().startsWith ("Version " + String (KALIBRE_VERSION) + " ("));
    if (KALIBRE_BUILD != 0) CHECK (MainView::aboutText().contains ("Build " + String (KALIBRE_BUILD)));
}

TEST ("stage 6 (0199, layer 7): About Kalibre says Kalibre's licence, and its Licences... button finds every library's licence beside the program")
{
    // Kalibre is under the GPL v3 (0201), as all the family's devices are: the program says so, and where its
    // source is; and every library's licence goes with it. Nothing in it is under the AGPLv3 any more.
    const auto about = MainView::aboutText();
    CHECK (about.contains ("GNU General Public License, version 3"));
    CHECK (! about.contains ("Affero"));
    CHECK (about.contains ("github.com/KallumS/Kalibre"));
    const auto q = MainView::aboutQuestion();
    bool licences = false;
    for (auto& b : q.buttons()) if (b.text == kf::String ("Licences") + ui::u8 ("\xe2\x80\xa6") && b.result == 2) licences = true;
    CHECK (licences);
    const auto file = MainView::licencesFile();
    std::printf ("    the licences at %s\n", file.getFullPathName().toRawUTF8());
    CHECK (file.existsAsFile());
    // Windows' build writes it with Windows' line ends (CR LF), as its Notepad has them: a line is a line either way.
    const auto text = file.loadFileAsString().replace ("\r\n", "\n");
    for (auto* name : { "FLAC", "libogg", "libvorbis", "libopus", "opusfile", "zlib", "VST 3 SDK", "CLAP", "minimp3", "shine",
                        "Signalsmith Stretch", "Ableton Link", "ysfx", "Dear ImGui", "Lua", "JSON for Modern C++", "Bravura",
                        "GNU GENERAL PUBLIC LICENSE" })
        if (! text.contains (name)) { std::printf ("    missing: %s\n", name); CHECK (false); }
    CHECK (text.contains ("\nKalibre, the GNU General Public License, version 3\n"));
    CHECK (! text.contains ("GNU AFFERO GENERAL PUBLIC LICENSE"));   // the AGPLv3's own text (the GPL v3's names it, in its section 13)
    CHECK (! text.contains ("GNU Affero General Public License, version 3"));
   #if ! KF_WINDOWS
    CHECK (text.contains ("lilv"));
   #endif
}

TEST ("window (0197, layer 2): the main window's frame is Kalibre's own view, and everything in it; the menu bar on Windows and Linux too (0199 layer 7, piece 6, step 2)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = demo::song();
        c.refresh();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        MainView& view = *w;
        CHECK (kf::ui::Window::holding (view) == &w.window);
        CHECK_EQ (view.getWidth(), 1440);
        // Its parts are its own children: the top bar, the transport, the arrangement, the lower zone, the browser.
        for (kf::ui::View* part : { (kf::ui::View*) &view.topBar(), (kf::ui::View*) &view.transportBar(), (kf::ui::View*) &view.browserPanel() })
            CHECK (part->parent() == &view);
        CHECK_EQ (view.title(), kf::String ("Kalibre"));
        // Every view under it is Kalibre's own, carried by no JUCE component; JUCE's menu
        // bar is gone (0199 layer 7, piece 6, step 2), Kalibre's own drawn in its place.
        int elsewhere = 0;
        std::function<void (kf::ui::View&)> walk = [&] (kf::ui::View& v)
        {
            for (auto* child : v.children())
            {
                if (kf::ui::Window::holding (*child) != &w.window) ++elsewhere;
                walk (*child);
            }
        };
        walk (view);
        CHECK_EQ (elsewhere, 0);
       #if KF_MAC
        CHECK (view.menuBarView() == nullptr);   // the Mac's own, at the top of the screen
       #else
        CHECK (view.menuBarView() != nullptr && view.menuBarView()->parent() == &view);
       #endif
        // Its handles still work as the musician's: a click on the shut browser's bar opens it.
        view.hideBrowser();
        CHECK (! view.browserShown);
        const auto handle = view.browserHandle().getCentre();
        kf::ui::Mouse m;
        m.position = { (float) handle.x, (float) handle.y };
        m.downPosition = m.position;
        view.mouseDown (m);
        view.mouseUp (m);
        CHECK (view.browserShown);
        // And its keys are Kalibre's: B shows or hides the browser.
        CHECK (view.keyPressed (kf::ui::Key ('B', kf::ui::Modifiers { kf::ui::Modifiers::command }, 'b')));
        CHECK (! view.browserShown);
    }
}

TEST ("window (UAT 21 December): Kalibre's main window opens in Kalibre's own look, whatever made it: the theme's buttons, knobs, lists and words, not the framework's plain ones")
{
    // Builds 905 to 933: the app's start stopped making the look (JUCE's was switched on there), and
    // every test and picture makes its own, so only the real app showed the plain controls: words cut
    // to dots, black names, white lists, knobs without a pointer. Here the window is opened as the
    // app opens it, with none made for it.
    struct NoLook
    {
        NoLook() { kf::ui::setLook (nullptr); kf::draw::setMeasurer (nullptr); }
        ~NoLook() { kf::ui::setLook (look); kf::draw::setMeasurer (&measurer); }
        kf::ui::Look* look = kf::ui::look();
        kf::draw::Measurer& measurer = kf::draw::measurer();
    };
    // All of it drawn in software. A heavy view (the arrangement) goes to the graphics card when
    // that's measured the quicker, so on a busy computer one picture was the card's and the next
    // wasn't: the same to look at, but 156,795 points a shade apart.
    struct NoCard
    {
        NoCard() { kf::gpu::ViewDrawing::remakeWith ([] { return std::unique_ptr<kf::gpu::Renderer>(); }); }
        ~NoCard() { kf::gpu::ViewDrawing::remakeWith (nullptr); }   // the usual way again
    } noCard;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = demo::song();
    c.refresh();
    if (! c.project.tracks.empty()) c.selectedTracks = { c.project.tracks.front().id };
    auto drawn = [&]
    {
        MainWindow window (c, false);
        window.view().setSize (1440, 860);
        kf::messages::runDispatchLoopUntil (100);
        CHECK (dynamic_cast<theme::LookAndFeel*> (kf::ui::look()) != nullptr);
        return kf::draw::Image::drawn (1440, 860, 1.0f, [&] (kf::draw::Canvas& g) { window.ownWindow()->paint (g, window.view().localBounds()); });
    };
    std::map<std::string, int> parts;   // what's drawn where they differ, and how many points of it
    // Drawn as the app opens it between two with the look made already: where those two differ from
    // each other (Build 934, Windows only: 33,561 points), it isn't the look that differs.
    const auto withTheLook = [&]
    {
        theme::LookAndFeel look;
        auto i = drawn();
        CHECK (kf::ui::look() == &look);   // one made already is left in place
        return i;
    };
    NoLook none;
    const auto before = withTheLook();
    kf::draw::setMeasurer (nullptr);
    CHECK (kf::ui::look() == nullptr);
    const auto asTheAppOpensIt = drawn();
    CHECK (kf::ui::look() == nullptr);   // the window's own went with it
    const auto after = withTheLook();
    int apart = 0, unsteady = 0;
    std::vector<kf::draw::Point> where;
    for (int y = 0; y < 860; ++y)
        for (int x = 0; x < 1440; ++x)
        {
            const bool steady = before.pixel (x, y) == after.pixel (x, y);
            const bool same = asTheAppOpensIt.pixel (x, y) == after.pixel (x, y);
            if (! steady) ++unsteady;
            if (steady && ! same) ++apart;
            if (! steady || ! same) where.push_back ({ (float) x, (float) y });
        }
    std::printf ("  %d of %d points apart; %d more not the same twice with the look made\n", apart, 1440 * 860, unsteady);
    if (! where.empty())
    {
        theme::LookAndFeel look;
        MainWindow window (c, false);
        window.view().setSize (1440, 860);
        for (auto& at : where)
            if (auto* v = window.ownWindow()->viewAt (at)) ++parts[typeid (*v).name()];
        for (auto& [name, n] : parts) std::printf ("    %d of them in %s\n", n, name.c_str());
        std::printf ("    from %.0f,%.0f to %.0f,%.0f in reading order\n", where.front().x, where.front().y, where.back().x, where.back().y);
        if (auto* to = std::getenv ("KALIBRE_OWN_PICTURES"); to != nullptr && *to)
        {
            const kf::File folder { kf::String (to) };
            before.writePng (folder.getChildFile ("window-look-before.png"));
            asTheAppOpensIt.writePng (folder.getChildFile ("window-look-as-the-app-opens-it.png"));
            after.writePng (folder.getChildFile ("window-look-after.png"));
        }
    }
    CHECK (unsteady < 1440 * 860 / 10);   // most of it is held to
    CHECK_EQ (apart, 0);
}

TEST ("window (0197, layer 7): the main window is Kalibre's own: its view straight in it, the song's name its title, a key with nothing focused Kalibre's, a question asked over it under the top bar while it waits")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Track 1");
        c.refresh();
        c.selectedTracks = { t };
        MainWindow window (c, false);
        auto* own = window.ownWindow();
        if (own == nullptr) { CHECK (false); window.setVisible (false); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
        MainView& view = window.view();
        CHECK (kf::ui::Window::holding (view) == own);
        CHECK (kf::ui::Window::holding (view.browserPanel()) == own);
        CHECK (window.isVisible());
        kf::messages::runDispatchLoopUntil (100);
        CHECK (view.getWidth() >= 900);
        CHECK (view.getHeight() >= 560);
        // Its title: the song's name, and Edited once it's changed.
        c.dirty = true;
        c.sendSynchronousChangeMessage();
        CHECK_EQ (window.getName(), String ("Untitled") + ui::u8 (" \xe2\x80\x94 Edited"));
        // A key with nothing focused: Kalibre's (M mutes the chosen track).
        CHECK (own->focused() == nullptr);
        const bool wasMuted = c.project.track (t)->mute;
        CHECK (window.keyPressed (kf::ui::Key ('m')));
        CHECK (c.project.track (t)->mute != wasMuted);

        // A question: a small window over it, under the top bar, across the middle.
        kf::ui::Question q ("Rename the Track", {});
        q.addText ("name", "Track 1").addButton ("OK", 1, kf::ui::Question::Key::returnKey).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        int result = -1;
        uikf::ask (q, [&] (int r, const kf::ui::Question&) { result = r; });
        auto* asked = uikf::askedOnScreen();
        CHECK (asked != nullptr);
        const auto area = own->screenAreaOf (view), top = own->screenAreaOf (view.topBar());
        // Its window: Kalibre's own (0199 layer 5).
        std::optional<kf::draw::Rect> askedArea;
        if (auto* w = kf::ui::Window::modal(); w != nullptr && asked != nullptr) askedArea = w->screenAreaOf (*asked);
        CHECK (askedArea.has_value());
        if (askedArea)
        {
            // Whole points, as JUCE's screen bounds were.
            const auto b = askedArea->toNearestInt();
            const auto a = area.toNearestInt(), t = top.toNearestInt();
            std::printf ("    the question at %d, %d (%d by %d); the window's view at %d, %d (%d by %d), its top bar's bottom %d\n",
                         b.getX(), b.getY(), b.getWidth(), b.getHeight(), a.getX(), a.getY(), a.getWidth(), a.getHeight(), t.getBottom());   // (Build 910's Linux Debug: over the top bar)
            CHECK (a.contains (b));
            CHECK (b.getY() >= t.getBottom());
            CHECK (std::abs (b.getCentreX() - a.getCentreX()) <= 1);
        }
        // The window waits: a click on it while the question's asked does nothing there.
        const auto mutedNow = c.project.track (t)->mute;
        CHECK (window.keyPressed (kf::ui::Key ('m')));   // the question's, not the window's
        CHECK_EQ (c.project.track (t)->mute, mutedNow);
        if (asked != nullptr) asked->answer (0);
        for (int i = 0; i < 100 && result < 0; ++i) kf::messages::runDispatchLoopUntil (20);
        CHECK_EQ (result, 0);
        CHECK (uikf::askedOnScreen() == nullptr);
        window.setVisible (false);
    }
}

#include "DeviceRack.h"
#include "BuiltinInstruments.h"

TEST ("window (0197, layer 7): in Kalibre's own main window a plug-in dragged with the mouse from the browser's list onto the rack is added to the track (Kalibre's own drag, no JUCE)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        const auto synth = DeviceInstance (std::make_unique<KalibreSynth>()).getPluginDescription();
        plugins.known().addType (synth);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
        c.focusTrack = t;
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        MainWindow window (c, false);
        auto* own = window.ownWindow();
        if (own == nullptr) { CHECK (false); window.setVisible (false); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
        MainView& view = window.view();
        view.showLowerZone();
        view.showBrowser (Browser::Tab::Plugins);
        kf::messages::runDispatchLoopUntil (200);
        // The synth's row in the browser's list, and the rack.
        auto& list = view.browserPanel().pluginList();
        kf::ui::View* row = nullptr;
        if (auto* model = list.getListBoxModel())
            for (int i = 0; i < model->getNumRows() && row == nullptr; ++i)
                if (model->getNameForRow (i).contains ("Kalibre Synth")) row = list.listRowView (i);
        CHECK (row != nullptr);
        std::function<DeviceRack* (kf::ui::View&)> findRack = [&] (kf::ui::View& v) -> DeviceRack*
        {
            if (auto* r = dynamic_cast<DeviceRack*> (&v)) return r;
            for (auto* k : v.children()) if (auto* r = findRack (*k)) return r;
            return nullptr;
        };
        auto* rack = findRack (view);
        CHECK (rack != nullptr);
        if (row == nullptr || rack == nullptr) { window.setVisible (false); return; }
        const auto from = own->areaOf (*row), to = own->areaOf (*rack);
        const kf::draw::Point a { from.x + from.w / 2, from.y + from.h / 2 }, b { to.x + to.w / 2, to.y + to.h / 2 };
        const kf::ui::Modifiers held (kf::ui::Modifiers::leftButton);
        own->mouseDown (a, held, 10.0);
        for (int i = 1; i <= 10; ++i)
            own->mouseDrag ({ a.x + (b.x - a.x) * (float) i / 10, a.y + (b.y - a.y) * (float) i / 10 }, held, 10.0 + 0.05 * i);
        CHECK (own->isDragging());
        CHECK (own->dragTarget() == rack);
        own->mouseUp (b, {}, 11.0);
        CHECK_EQ (c.project.track (t)->devices.size(), (size_t) 1);
        window.setVisible (false);
    }
}

#include "DrumMachine.h"
#include "Arrange.h"

TEST ("stage 6 (0199, layer 7, piece 6, step 10): in Kalibre's own main window the Drum Machine's Drag to Timeline, dragged onto the arrangement, carries its pattern there as a clip (Kalibre's own drag, not JUCE's)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums");
        edit::addDevice (c.project, t, drumsRef(), DeviceRole::Instrument);
        c.focusTrack = t;
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        MainWindow window (c, false);
        auto* own = window.ownWindow();
        if (own == nullptr) { CHECK (false); window.setVisible (false); return; }
        MainView& view = window.view();
        // The browser closed: on a screen as narrow as CI's (a 984-wide window) the
        // drum machine's row of buttons runs out of room beside it, and Drag to Timeline
        // is laid out 0 wide (Build 904; the test corrected, being new).
        view.hideBrowser();
        view.showLowerZone();
        kf::messages::runDispatchLoopUntil (300);
        std::function<kf::ui::View* (kf::ui::View&, const std::function<bool (kf::ui::View&)>&)> find =
            [&] (kf::ui::View& v, const std::function<bool (kf::ui::View&)>& is) -> kf::ui::View*
        {
            if (is (v)) return &v;
            for (auto* k : v.children()) if (auto* f = find (*k, is)) return f;
            return nullptr;
        };
        auto* button = find (view, [] (kf::ui::View& v)
        {
            auto* b = dynamic_cast<kf::ui::Button*> (&v);
            return b != nullptr && b->getButtonText() == kf::String ("Drag to Timeline") && v.isShowing();
        });
        auto* arrange = find (view, [] (kf::ui::View& v) { return dynamic_cast<Arrange*> (&v) != nullptr; });
        CHECK (button != nullptr);
        CHECK (arrange != nullptr);
        if (button == nullptr || arrange == nullptr) { window.setVisible (false); return; }
        CHECK (button->getWidth() > 0);   // room for it
        const auto from = own->areaOf (*button), to = own->areaOf (*arrange);
        const kf::draw::Point a { from.x + from.w / 2, from.y + from.h / 2 }, b { to.x + to.w / 2, to.y + to.h - 10 };
        const kf::ui::Modifiers held (kf::ui::Modifiers::leftButton);
        own->mouseDown (a, held, 10.0);
        for (int i = 1; i <= 10; ++i)
            own->mouseDrag ({ a.x + (b.x - a.x) * (float) i / 10, a.y + (b.y - a.y) * (float) i / 10 }, held, 10.0 + 0.05 * i);
        CHECK (own->isDragging());
        CHECK (own->dragTarget() == arrange);
        own->mouseUp (b, {}, 11.0);
        kf::messages::runDispatchLoopUntil (100);
        CHECK_EQ (c.project.track (t)->clips().size(), (size_t) 1);
        window.setVisible (false);
    }
}

TEST ("window (UAT 16 December): in Kalibre's own main window the browser's Audio tab shows the device chooser under the tabs, where the browser puts it, not over them (the musician's report: its rows drawn over the browser's buttons)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        edit::addTrack (c.project, TrackKind::Track, "Track 1");
        c.refresh();
        MainWindow window (c, false);
        auto* own = window.ownWindow();
        if (own == nullptr) { CHECK (false); window.setVisible (false); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
        auto& browser = window.view().browserPanel();
        // The browser shown, as the musician had it: hidden at first unless an earlier test left it shown.
        window.view().showBrowser (Browser::Tab::Audio);
        kf::messages::runDispatchLoopUntil (100);
        browser.showTab (Browser::Tab::Audio);
        kf::messages::runDispatchLoopUntil (200);
        // Shown again later, as the musician did: placed where the browser says each time.
        browser.showTab (Browser::Tab::Plugins);
        kf::messages::runDispatchLoopUntil (100);
        browser.showTab (Browser::Tab::Audio);
        kf::messages::runDispatchLoopUntil (200);
        // Kalibre's own chooser since 0199 layer 7, piece 5b (JUCE's was a foreign view in it).
        auto* chooser = browser.audioSetup();
        CHECK (chooser != nullptr);
        if (chooser != nullptr)
        {
            // Placed as the window lays out, which a busy Mac takes longer to get to.
            for (int i = 0; i < 40 && own->areaOf (*chooser).y < own->areaOf (browser).y + 60; ++i)
                kf::messages::runDispatchLoopUntil (50);
            const auto where = own->areaOf (*chooser), panel = own->areaOf (browser);
            CHECK (chooser->isVisible());
            CHECK (chooser->isShowing());
            CHECK (where.y >= panel.y + 60);   // under the two rows of tabs and Use Every Core
            CHECK (where.y + where.h <= panel.y + panel.h + 1);
        }
        window.setVisible (false);
    }
}
