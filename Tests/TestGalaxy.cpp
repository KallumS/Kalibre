// Where everything goes on the browser's map (0213).

#include "Check.h"
#include "Galaxy.h"

#include <algorithm>
#include <cmath>

using namespace kal::galaxy;

namespace
{
float apart (Point a, Point b) { return std::hypot (a.x - b.x, a.y - b.y); }
}

TEST ("galaxy: cells go from the middle outward, none over another, and a few are always the first of many")
{
    Cells cells (100, 40);
    cells.upTo (300);
    CHECK_EQ (cells.size(), 300);
    CHECK (cells.at (0).x == 0 && cells.at (0).y == 0);
    int over = 0;
    for (int a = 0; a < 300; ++a)
        for (int b = a + 1; b < 300; ++b)
            if (std::abs (cells.at (a).x - cells.at (b).x) < 99.9f && std::abs (cells.at (a).y - cells.at (b).y) < 39.9f) ++over;
    CHECK_EQ (over, 0);
    int outside = 0;
    for (int n = 0; n < 300; ++n)
        if (std::abs (cells.at (n).x) + 50 > cells.reach (300) || apart (cells.at (n), {}) > cells.reach (n + 1)) ++outside;
    CHECK_EQ (outside, 0);
    // Roughly round, not a long strip: the area it holds is most of the circle's.
    CHECK (300 * 100 * 40 > 0.6f * 3.14f * cells.reach (300) * cells.reach (300));
    Cells few (100, 40);
    few.upTo (7);
    int moved = 0;
    for (int n = 0; n < 7; ++n) if (apart (few.at (n), cells.at (n)) > 0.01f) ++moved;
    CHECK_EQ (moved, 0);
}

TEST ("galaxy: circles packed together never overlap, and stay close")
{
    std::vector<float> radii;
    unsigned seed = 7;
    for (int i = 0; i < 400; ++i) { seed = seed * 1103515245u + 12345u; radii.push_back (4.0f + (float) ((seed >> 16) % 1000) * 0.06f); }
    const auto at = pack (radii);
    CHECK_EQ ((int) at.size(), 400);
    int over = 0;
    float out = 0, area = 0;
    for (size_t a = 0; a < at.size(); ++a)
    {
        out = std::max (out, apart (at[a], {}) + radii[a]);
        area += radii[a] * radii[a];
        for (size_t b = a + 1; b < at.size(); ++b)
            if (apart (at[a], at[b]) < (radii[a] + radii[b]) * 0.999f) ++over;
    }
    CHECK_EQ (over, 0);
    CHECK (area > 0.5f * out * out);   // more than half of the circle round them all is filled
    CHECK (pack ({}).empty());
    CHECK_EQ ((int) pack ({ 5.0f }).size(), 1);
    const auto two = pack ({ 5.0f, 3.0f });
    CHECK (std::abs (apart (two[0], two[1]) - 8.0f) < 0.01f);
}

TEST ("galaxy: clusters keep to their galaxies, everything's in the whole, and it lands the same each time")
{
    std::vector<Cluster> given;
    for (int i = 0; i < 60; ++i) given.push_back ({ i % 4, (i * 7) % 23 });   // some with nothing in them
    given.push_back ({ 5, 1 });                                              // and a galaxy (4) with none
    Cells cells (190, 60);
    const auto l = lay (given, 6, cells, 80);
    CHECK_EQ ((int) l.clusters.size(), 61);
    CHECK_EQ ((int) l.galaxies.size(), 6);
    CHECK (l.galaxies[4].r == 0);
    int wrong = 0;
    for (size_t a = 0; a < given.size(); ++a)
    {
        const auto& d = l.clusters[a];
        if (given[a].count == 0) { if (d.r != 0) ++wrong; continue; }
        const auto& home = l.galaxies[(size_t) given[a].galaxy];
        if (apart (d.at, home.at) + d.r > home.r * 1.001f || apart (d.at, l.all.at) + d.r > l.all.r * 1.001f) ++wrong;
        for (size_t b = a + 1; b < given.size(); ++b)
            if (given[b].count > 0 && apart (d.at, l.clusters[b].at) < d.r + l.clusters[b].r) ++wrong;
    }
    for (size_t a = 0; a < 6; ++a)
        for (size_t b = a + 1; b < 6; ++b)
            if (l.galaxies[a].r > 0 && l.galaxies[b].r > 0 && apart (l.galaxies[a].at, l.galaxies[b].at) < l.galaxies[a].r + l.galaxies[b].r) ++wrong;
    CHECK_EQ (wrong, 0);
    Cells again (190, 60);
    const auto same = lay (given, 6, again, 80);
    int moved = 0;
    for (size_t a = 0; a < given.size(); ++a) if (apart (same.clusters[a].at, l.clusters[a].at) > 0.0f) ++moved;
    CHECK_EQ (moved, 0);
    Cells none (10, 10);
    CHECK (lay ({}, 0, none, 1).all.r == 0);
}
