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
