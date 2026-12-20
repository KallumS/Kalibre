// kf::ui's screens (0199 layer 7, piece 6, step 11) held to JUCE's Desktop::getDisplays:
// this computer's screens, then made-up layouts of screens side by side at different
// densities laid out in points by JUCE's own Displays::updateToLogical, and the lookups.
// Since piece 8 the made-up layouts' answers of JUCE's are kept (Tests/App/References/
// screens/); this computer's own screens are compared with JUCE's only while JUCE is here,
// and after, Kalibre's answers with each other.
#include "Check.h"
#include "Chance.h"
#include "BuiltFor.h"
#include "References.h"
#include "Screens.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include <random>
#include <string>

namespace
{
namespace refs = kal::testing::references;

std::string describe (const kf::ui::Screen& s)
{
    char b[400];
    std::snprintf (b, sizeof b, "%s %.3f,%.3f %.3fx%.3f, usable %.3f,%.3f %.3fx%.3f, pixels %d,%d %dx%d, scale %.4f, dpi %.2f, safe %d %d %d %d",
                   s.main ? "main" : "other", s.area.x, s.area.y, s.area.w, s.area.h, s.userArea.x, s.userArea.y, s.userArea.w, s.userArea.h,
                   s.pixels.x, s.pixels.y, s.pixels.w, s.pixels.h, s.scale, s.dpi, s.safe.top, s.safe.left, s.safe.bottom, s.safe.right);
    return b;
}
std::string describe (const std::optional<kf::ui::Screen>& s) { return s ? describe (*s) : std::string ("(none)"); }

// A made-up screen in pixels: its whole area, its usable area, its scale.
struct Box { int x, y, w, h; };
struct Made { Box pixels, usable; double scale; };

#if KALIBRE_TESTS_ASK_JUCE
// JUCE's updateToLogical is private: reached the one way C++ allows, an explicit
// instantiation naming it (the tests only).
struct UpdateToLogical { using type = void (juce::Displays::*)(); };
template <typename Tag, typename Tag::type member>
struct Reach { friend typename Tag::type reached (Tag) { return member; } };
typename UpdateToLogical::type reached (UpdateToLogical);
template struct Reach<UpdateToLogical, &juce::Displays::updateToLogical>;

kf::ui::Screen fromJuce (const juce::Displays::Display& d)
{
    kf::ui::Screen s;
    s.area = { d.logicalBounds.getX(), d.logicalBounds.getY(), d.logicalBounds.getWidth(), d.logicalBounds.getHeight() };
    s.userArea = { d.userBounds.getX(), d.userBounds.getY(), d.userBounds.getWidth(), d.userBounds.getHeight() };
    s.pixels = { d.physicalBounds.getX(), d.physicalBounds.getY(), d.physicalBounds.getWidth(), d.physicalBounds.getHeight() };
    s.scale = d.scale;
    s.dpi = d.dpi;
    s.main = d.isMain;
    s.safe = { d.safeAreaInsets.getTop(), d.safeAreaInsets.getLeft(), d.safeAreaInsets.getBottom(), d.safeAreaInsets.getRight() };
    return s;
}


// Laid out by JUCE's own code: the real screens put back after.
std::vector<kf::ui::Screen> juceLaidOut (const std::vector<Made>& made)
{
    auto& displays = const_cast<juce::Displays&> (juce::Desktop::getInstance().getDisplays());
    const auto real = displays.displays;
    displays.displays.clear();
    for (auto& m : made)
    {
        juce::Displays::Display d {};
        d.physicalBounds = { m.pixels.x, m.pixels.y, m.pixels.w, m.pixels.h };
        d.logicalBounds = d.physicalBounds.toFloat();
        d.userBounds = juce::Rectangle<int> (m.usable.x, m.usable.y, m.usable.w, m.usable.h).toFloat();
        d.scale = m.scale;
        d.dpi = 96.0 * m.scale;
        d.isMain = displays.displays.isEmpty();
        displays.displays.add (d);
    }
    (displays.*reached (UpdateToLogical {})) ();
    std::vector<kf::ui::Screen> out;
    for (auto& d : displays.displays) out.push_back (fromJuce (d));
    displays.displays = real;
    return out;
}

#endif

std::vector<kf::ui::Screen> kalibresLaidOut (const std::vector<Made>& made)
{
    std::vector<kf::ui::Screen> in;
    for (auto& m : made)
    {
        kf::ui::Screen s;
        s.pixels = { m.pixels.x, m.pixels.y, m.pixels.w, m.pixels.h };
        s.area = { (float) m.pixels.x, (float) m.pixels.y, (float) m.pixels.w, (float) m.pixels.h };
        s.userArea = { (float) m.usable.x, (float) m.usable.y, (float) m.usable.w, (float) m.usable.h };
        s.scale = m.scale;
        s.dpi = 96.0 * m.scale;
        s.main = in.empty();
        in.push_back (s);
    }
    return kf::ui::inPoints (in);
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6, step 11): Kalibre's own screens are JUCE's Displays: each screen's area, usable area, pixels, scale, dots per inch, which is the main one and its notch; the pointer where JUCE says, Kalibre in front as JUCE says")
{
   #if KALIBRE_TESTS_ASK_JUCE
    const auto mine = kf::ui::screens();
    const auto& theirs = juce::Desktop::getInstance().getDisplays().displays;
    CHECK_EQ (mine.size(), (size_t) theirs.size());
    for (size_t i = 0; i < std::min (mine.size(), (size_t) theirs.size()); ++i)
    {
        const auto a = describe (mine[i]), b = describe (fromJuce (theirs.getReference ((int) i)));
        std::printf ("    screen %d: %s\n", (int) i, a.c_str());
        CHECK_EQ (a, b);
    }
    // The main one, and a screen for points and rectangles all over and around them.
    if (auto m = kf::ui::mainScreen(); m && theirs.size() > 0)
        CHECK_EQ (describe (*m), describe (fromJuce (*juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())));
    const auto all = juce::Desktop::getInstance().getDisplays().getTotalBounds (false);
    std::mt19937 random (902);
    kal::testing::Uniform<int> xs (all.getX() - 300, all.getRight() + 300), ys (all.getY() - 300, all.getBottom() + 300), sizes (1, 900);
    int apart = 0;
    for (int i = 0; i < 2000; ++i)
    {
        // Each draw a statement of its own: C++ leaves the order of a call's arguments, and of
        // + * |'s two sides, to the compiler, and Windows' and Linux's draw them the other
        // way round from the Mac's (Build 908).
        const auto px = (float) xs (random) + 0.5f;
        const juce::Point<float> p (px, (float) ys (random) + 0.25f);
        const auto a = kf::ui::screenAt ({ p.x, p.y });
        const auto* b = juce::Desktop::getInstance().getDisplays().getDisplayForPoint (p);
        if ((a.has_value() != (b != nullptr)) || (a && describe (*a) != describe (fromJuce (*b)))) ++apart;
        const int rx = xs (random), ry = ys (random), rw = sizes (random), rh = sizes (random);
        const juce::Rectangle<int> r (rx, ry, rw, rh);
        const auto c = kf::ui::screenFor ({ r.getX(), r.getY(), r.getWidth(), r.getHeight() });
        const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (r);
        if ((c.has_value() != (d != nullptr)) || (c && describe (*c) != describe (fromJuce (*d)))) ++apart;
    }
    std::printf ("    4000 points and rectangles, %d found on another screen than JUCE's\n", apart);
    CHECK_EQ (apart, 0);
    const auto pointer = kf::ui::pointerNow();
    const auto juces = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition();
    std::printf ("    the pointer at %.2f, %.2f (JUCE's %.2f, %.2f)\n", pointer.x, pointer.y, juces.x, juces.y);
    CHECK (std::abs (pointer.x - juces.x) < 0.01f && std::abs (pointer.y - juces.y) < 0.01f);
    CHECK_EQ (kf::ui::buttonsHeldNow(), juce::ComponentPeer::getCurrentModifiersRealtime().isAnyMouseButtonDown());
   #if ! KF_LINUX
    // On Linux JUCE's is whether one of its own windows had the keys last; Kalibre's its own windows'.
    CHECK_EQ (kf::ui::inFront(), juce::Process::isForegroundProcess());
   #endif
   #else
    // JUCE gone: Kalibre's answers with each other.
    const auto mine = kf::ui::screens();
    CHECK (! mine.empty());
    int mains = 0;
    for (auto& s : mine) mains += s.main ? 1 : 0;
    CHECK_EQ (mains, 1);
    if (auto m = kf::ui::mainScreen())
    {
        CHECK (m->main);
        CHECK_EQ (describe (kf::ui::screenAt ({ m->area.x + m->area.w / 2, m->area.y + m->area.h / 2 })), describe (*m));
    }
   #endif
}

namespace
{
using R = Box;
const std::vector<std::pair<const char*, std::vector<Made>>> layouts {
    { "one at 1.5", { { R { 0, 0, 2880, 1620 }, R { 0, 0, 2880, 1560 }, 1.5 } } },
    { "two at 1, side by side", { { R { 0, 0, 1920, 1080 }, R { 0, 40, 1920, 1040 }, 1.0 }, { R { 1920, 0, 1920, 1080 }, R { 1920, 0, 1920, 1080 }, 1.0 } } },
    { "1 and 1.5 beside it", { { R { 0, 0, 1920, 1080 }, R { 0, 0, 1920, 1040 }, 1.0 }, { R { 1920, 100, 2880, 1620 }, R { 1920, 100, 2880, 1580 }, 1.5 } } },
    { "2 on the left of 1", { { R { 0, 0, 1920, 1080 }, R { 0, 0, 1920, 1040 }, 1.0 }, { R { -3840, -500, 3840, 2160 }, R { -3840, -500, 3840, 2100 }, 2.0 } } },
    { "1.25 above 1", { { R { 0, 0, 2560, 1440 }, R { 0, 0, 2560, 1400 }, 1.0 }, { R { 300, -1350, 2400, 1350 }, R { 300, -1350, 2400, 1300 }, 1.25 } } },
    { "below, and one touching nothing", { { R { 0, 0, 1920, 1080 }, R { 0, 0, 1920, 1040 }, 1.5 }, { R { 0, 1080, 1920, 1080 }, R { 0, 1080, 1920, 1040 }, 1.0 },
                                            { R { 5000, 5000, 1280, 720 }, R { 5000, 5000, 1280, 700 }, 1.0 } } },
    { "three in an L, none at 0, 0", { { R { 100, 100, 1920, 1080 }, R { 100, 100, 1920, 1040 }, 1.0 }, { R { 2020, 100, 3840, 2160 }, R { 2020, 100, 3840, 2100 }, 2.0 },
                                        { R { 100, 1180, 1920, 1080 }, R { 100, 1180, 1920, 1080 }, 1.5 } } },
};

// Each side's layout and lookups.
struct KfScreens
{
    std::vector<kf::ui::Screen> laid;
    std::vector<kf::ui::Screen> layOut (const std::vector<Made>& made) { laid = kalibresLaidOut (made); return laid; }
    std::string at (float x, float y) { return describe (kf::ui::screenAt ({ x, y }, laid)); }
    std::string forRect (Box r) { return describe (kf::ui::screenFor ({ r.x, r.y, r.w, r.h }, laid)); }
    std::pair<float, float> points (float x, float y) { const auto e = kf::ui::pointsOf ({ x, y }, laid); return { e.x, e.y }; }
    void done() {}
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceScreens
{
    juce::Displays& displays = const_cast<juce::Displays&> (juce::Desktop::getInstance().getDisplays());
    juce::Array<juce::Displays::Display> real = displays.displays;
    std::vector<kf::ui::Screen> layOut (const std::vector<Made>& made)
    {
        const auto theirs = juceLaidOut (made);
        // Found as JUCE's finds them, with JUCE's own laid out so.
        displays.displays.clear();
        for (auto& t : theirs)
        {
            juce::Displays::Display d {};
            d.logicalBounds = { t.area.x, t.area.y, t.area.w, t.area.h };
            d.userBounds = { t.userArea.x, t.userArea.y, t.userArea.w, t.userArea.h };
            d.physicalBounds = { t.pixels.x, t.pixels.y, t.pixels.w, t.pixels.h };
            d.scale = t.scale;
            d.dpi = t.dpi;
            d.isMain = t.main;
            displays.displays.add (d);
        }
        return theirs;
    }
    std::string at (float x, float y)
    {
        const auto* b = displays.getDisplayForPoint (juce::Point<float> (x, y));
        return b != nullptr ? describe (fromJuce (*b)) : std::string ("(none)");
    }
    std::string forRect (Box r)
    {
        const auto* d = displays.getDisplayForRect ({ r.x, r.y, r.w, r.h });
        return d != nullptr ? describe (fromJuce (*d)) : std::string ("(none)");
    }
    std::pair<float, float> points (float x, float y) { const auto f = displays.physicalToLogical (juce::Point<float> (x, y)); return { f.x, f.y }; }
    void done() { displays.displays = real; }
};
#endif

struct Layouts { std::vector<std::string> lines; std::vector<std::pair<float, float>> points; };

// Each layout: its screens in points, a line; then 1000 points and rectangles found, a line
// each layout; and each point in pixels to points, kept as numbers (held within a thousandth).
template <typename X>
Layouts laidOut()
{
    X side;
    Layouts out;
    std::mt19937 random (903);
    for (auto& [name, made] : layouts)
    {
        std::string line = name;
        for (auto& sc : side.layOut (made)) line += "|" + describe (sc);
        out.lines.push_back (line);
        kal::testing::Uniform<int> xs (-5000, 8000), ys (-3000, 6500), sizes (1, 2000);
        std::string found;
        for (int i = 0; i < 1000; ++i)
        {
            const float px = (float) xs (random) + 0.5f, py = (float) ys (random) + 0.5f;
            found += side.at (px, py) + "|";
            const int rx = xs (random), ry = ys (random), rw = sizes (random), rh = sizes (random);
            found += side.forRect ({ rx, ry, rw, rh }) + "|";
            out.points.push_back (side.points (px, py));
        }
        out.lines.push_back (found);
    }
    side.done();
    return out;
}

std::string asText (const std::vector<std::pair<float, float>>& points)
{
    std::string s;
    char b[64];
    for (auto& [x, y] : points) { std::snprintf (b, sizeof b, "%.6f %.6f\n", (double) x, (double) y); s += b; }
    return s;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6, step 11): screens side by side at different densities are laid out in points as JUCE's Displays lay them out, and found for a point, a rectangle and a pixel as JUCE's find them")
{
   #if KALIBRE_TESTS_ASK_JUCE
    {
        const auto juces = laidOut<JuceScreens>();
        refs::keepLines ("screens/layouts.txt", juces.lines);
        refs::keepText ("screens/points.txt", kf::String (asText (juces.points)));
    }
   #endif
    const auto ours = laidOut<KfScreens>();
    int differ = refs::differingLines ("screens/layouts.txt", ours.lines);
    const auto kept = kf::fromLines (refs::kept ("screens/points.txt"));
    int pointsApart = 0;
    for (size_t i = 0; i < ours.points.size(); ++i)
    {
        float x = 0, y = 0;
        if (i >= kept.size() || std::sscanf (kept[i].toRawUTF8(), "%f %f", &x, &y) != 2
            || std::abs (ours.points[i].first - x) > 1.0e-3f || std::abs (ours.points[i].second - y) > 1.0e-3f)
            ++pointsApart;
    }
    std::printf ("  %d layouts and their lookups apart, %d of %d pixels to points apart\n", differ, pointsApart, (int) ours.points.size());
    CHECK_EQ (differ, 0);
    CHECK_EQ (pointsApart, 0);
}
