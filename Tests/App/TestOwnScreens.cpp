// kf::ui's screens (0199 layer 7, piece 6, step 11) held to JUCE's Desktop::getDisplays:
// this computer's screens, then made-up layouts of screens side by side at different
// densities laid out in points by JUCE's own Displays::updateToLogical, and the lookups.
#include "Check.h"
#include "BuiltFor.h"
#include "Screens.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <random>
#include <string>

namespace
{
// JUCE's updateToLogical is private: reached the one way C++ allows, an explicit
// instantiation naming it (the tests only).
struct UpdateToLogical { using type = void (juce::Displays::*)(); };
template <typename Tag, typename Tag::type member>
struct Reach { friend typename Tag::type reached (Tag) { return member; } };
typename UpdateToLogical::type reached (UpdateToLogical);
template struct Reach<UpdateToLogical, &juce::Displays::updateToLogical>;

std::string describe (const kf::ui::Screen& s)
{
    char b[400];
    std::snprintf (b, sizeof b, "%s %.3f,%.3f %.3fx%.3f, usable %.3f,%.3f %.3fx%.3f, pixels %d,%d %dx%d, scale %.4f, dpi %.2f, safe %d %d %d %d",
                   s.main ? "main" : "other", s.area.x, s.area.y, s.area.w, s.area.h, s.userArea.x, s.userArea.y, s.userArea.w, s.userArea.h,
                   s.pixels.x, s.pixels.y, s.pixels.w, s.pixels.h, s.scale, s.dpi, s.safe.top, s.safe.left, s.safe.bottom, s.safe.right);
    return b;
}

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

// A made-up screen in pixels: its whole area, its usable area, its scale.
struct Made { juce::Rectangle<int> pixels, usable; double scale; };

// Laid out by JUCE's own code: the real screens put back after.
std::vector<kf::ui::Screen> juceLaidOut (const std::vector<Made>& made)
{
    auto& displays = const_cast<juce::Displays&> (juce::Desktop::getInstance().getDisplays());
    const auto real = displays.displays;
    displays.displays.clear();
    for (auto& m : made)
    {
        juce::Displays::Display d {};
        d.physicalBounds = m.pixels;
        d.logicalBounds = m.pixels.toFloat();
        d.userBounds = m.usable.toFloat();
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

std::vector<kf::ui::Screen> kalibresLaidOut (const std::vector<Made>& made)
{
    std::vector<kf::ui::Screen> in;
    for (auto& m : made)
    {
        kf::ui::Screen s;
        s.pixels = { m.pixels.getX(), m.pixels.getY(), m.pixels.getWidth(), m.pixels.getHeight() };
        s.area = { (float) m.pixels.getX(), (float) m.pixels.getY(), (float) m.pixels.getWidth(), (float) m.pixels.getHeight() };
        s.userArea = { (float) m.usable.getX(), (float) m.usable.getY(), (float) m.usable.getWidth(), (float) m.usable.getHeight() };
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
    std::uniform_int_distribution<int> xs (all.getX() - 300, all.getRight() + 300), ys (all.getY() - 300, all.getBottom() + 300), sizes (1, 900);
    int apart = 0;
    for (int i = 0; i < 2000; ++i)
    {
        const juce::Point<float> p ((float) xs (random) + 0.5f, (float) ys (random) + 0.25f);
        const auto a = kf::ui::screenAt ({ p.x, p.y });
        const auto* b = juce::Desktop::getInstance().getDisplays().getDisplayForPoint (p);
        if ((a.has_value() != (b != nullptr)) || (a && describe (*a) != describe (fromJuce (*b)))) ++apart;
        const juce::Rectangle<int> r (xs (random), ys (random), sizes (random), sizes (random));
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
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): screens side by side at different densities are laid out in points as JUCE's Displays lay them out, and found for a point, a rectangle and a pixel as JUCE's find them")
{
    using R = juce::Rectangle<int>;
    const std::vector<std::pair<const char*, std::vector<Made>>> layouts {
        { "one at 1.5", { { R (0, 0, 2880, 1620), R (0, 0, 2880, 1560), 1.5 } } },
        { "two at 1, side by side", { { R (0, 0, 1920, 1080), R (0, 40, 1920, 1040), 1.0 }, { R (1920, 0, 1920, 1080), R (1920, 0, 1920, 1080), 1.0 } } },
        { "1 and 1.5 beside it", { { R (0, 0, 1920, 1080), R (0, 0, 1920, 1040), 1.0 }, { R (1920, 100, 2880, 1620), R (1920, 100, 2880, 1580), 1.5 } } },
        { "2 on the left of 1", { { R (0, 0, 1920, 1080), R (0, 0, 1920, 1040), 1.0 }, { R (-3840, -500, 3840, 2160), R (-3840, -500, 3840, 2100), 2.0 } } },
        { "1.25 above 1", { { R (0, 0, 2560, 1440), R (0, 0, 2560, 1400), 1.0 }, { R (300, -1350, 2400, 1350), R (300, -1350, 2400, 1300), 1.25 } } },
        { "below, and one touching nothing", { { R (0, 0, 1920, 1080), R (0, 0, 1920, 1040), 1.5 }, { R (0, 1080, 1920, 1080), R (0, 1080, 1920, 1040), 1.0 },
                                                { R (5000, 5000, 1280, 720), R (5000, 5000, 1280, 700), 1.0 } } },
        { "three in an L, none at 0, 0", { { R (100, 100, 1920, 1080), R (100, 100, 1920, 1040), 1.0 }, { R (2020, 100, 3840, 2160), R (2020, 100, 3840, 2100), 2.0 },
                                            { R (100, 1180, 1920, 1080), R (100, 1180, 1920, 1080), 1.5 } } },
    };
    int differ = 0;
    std::mt19937 random (903);
    for (auto& [name, made] : layouts)
    {
        const auto theirs = juceLaidOut (made), mine = kalibresLaidOut (made);
        CHECK_EQ (mine.size(), theirs.size());
        std::printf ("    %s:\n", name);
        for (size_t i = 0; i < std::min (mine.size(), theirs.size()); ++i)
        {
            const auto a = describe (mine[i]), b = describe (theirs[i]);
            std::printf ("      %s\n", a.c_str());
            if (a != b) { ++differ; std::printf ("      JUCE's: %s\n", b.c_str()); }
        }
        // Found as JUCE's finds them, with JUCE's own laid out as Kalibre's are.
        auto& displays = const_cast<juce::Displays&> (juce::Desktop::getInstance().getDisplays());
        const auto real = displays.displays;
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
        std::uniform_int_distribution<int> xs (-5000, 8000), ys (-3000, 6500), sizes (1, 2000);
        for (int i = 0; i < 1000; ++i)
        {
            const juce::Point<float> p ((float) xs (random) + 0.5f, (float) ys (random) + 0.5f);
            const auto a = kf::ui::screenAt ({ p.x, p.y }, mine);
            const auto* b = displays.getDisplayForPoint (p);
            if (a.has_value() != (b != nullptr) || (a && describe (*a) != describe (fromJuce (*b)))) ++differ;
            const R r (xs (random), ys (random), sizes (random), sizes (random));
            const auto c = kf::ui::screenFor ({ r.getX(), r.getY(), r.getWidth(), r.getHeight() }, mine);
            const auto* d = displays.getDisplayForRect (r);
            if (c.has_value() != (d != nullptr) || (c && describe (*c) != describe (fromJuce (*d)))) ++differ;
            const auto e = kf::ui::pointsOf ({ p.x, p.y }, mine);
            const auto f = displays.physicalToLogical (p);
            if (std::abs (e.x - f.x) > 1.0e-3f || std::abs (e.y - f.y) > 1.0e-3f) ++differ;
        }
        displays.displays = real;
    }
    std::printf ("  %d differences\n", differ);
    CHECK_EQ (differ, 0);
}
