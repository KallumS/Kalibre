#include "Galaxy.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace kal::galaxy
{

void Cells::upTo (int count)
{
    if (count <= size()) return;
    // Every cell in a circle a little bigger than they need, the nearest first.
    const double far = std::sqrt ((double) count * w * h / std::numbers::pi) + w + h;
    struct Found { double d; int row, col; Point at; };
    std::vector<Found> all;
    const int rows = (int) std::ceil (far / h);
    for (int row = -rows; row <= rows; ++row)
    {
        const double shift = row % 2 != 0 ? 0.5 : 0.0;
        const int cols = (int) std::ceil (far / w) + 1;
        for (int col = -cols; col <= cols; ++col)
        {
            const double x = (col + shift) * w, y = (double) row * h, d = x * x + y * y;
            if (d <= far * far) all.push_back ({ d, row, col, { (float) x, (float) y } });
        }
    }
    std::sort (all.begin(), all.end(), [] (const Found& a, const Found& b)
    {
        if (a.d != b.d) return a.d < b.d;
        return a.row != b.row ? a.row < b.row : a.col < b.col;
    });
    places.clear();
    places.reserve ((size_t) count);
    for (int i = 0; i < count; ++i) places.push_back (all[(size_t) i].at);
}

float Cells::reach (int count) const
{
    if (count <= 0) return 0.0f;
    const auto& p = places[(size_t) count - 1];
    return std::hypot (p.x, p.y) + 0.5f * std::hypot (w, h);
}

namespace
{
struct Circle { double x = 0, y = 0, r = 0; };

// c put against both a and b.
void beside (const Circle& b, const Circle& a, Circle& c)
{
    const double dx = b.x - a.x, dy = b.y - a.y, d2 = dx * dx + dy * dy;
    if (d2 <= 0.0) { c.x = a.x + a.r + c.r; c.y = a.y; return; }
    const double a2 = (a.r + c.r) * (a.r + c.r), b2 = (b.r + c.r) * (b.r + c.r);
    if (a2 > b2)
    {
        const double x = (d2 + b2 - a2) / (2 * d2), y = std::sqrt (std::max (0.0, b2 / d2 - x * x));
        c.x = b.x - x * dx - y * dy;
        c.y = b.y - x * dy + y * dx;
    }
    else
    {
        const double x = (d2 + a2 - b2) / (2 * d2), y = std::sqrt (std::max (0.0, a2 / d2 - x * x));
        c.x = a.x + x * dx - y * dy;
        c.y = a.y + x * dy + y * dx;
    }
}

bool touching (const Circle& a, const Circle& b)
{
    const double r = a.r + b.r - 1.0e-6 * (a.r + b.r), dx = b.x - a.x, dy = b.y - a.y;
    return r * r > dx * dx + dy * dy;
}

// The circle that holds them, from the middle of their weight.
Disc around (const std::vector<Disc>& discs)
{
    double x = 0, y = 0, weight = 0;
    for (auto& d : discs)
    {
        const double a = (double) d.r * d.r;
        x += d.at.x * a;
        y += d.at.y * a;
        weight += a;
    }
    if (weight <= 0.0) return {};
    Disc out { { (float) (x / weight), (float) (y / weight) }, 0 };
    for (auto& d : discs) if (d.r > 0) out.r = std::max (out.r, std::hypot (d.at.x - out.at.x, d.at.y - out.at.y) + d.r);
    return out;
}
} // namespace

// The front chain (Wang and others, "Visualization of large hierarchical data by circle
// packing", 2006): the circles round the outside, each new one against the two nearest the middle.
std::vector<Point> pack (const std::vector<float>& radii)
{
    const int n = (int) radii.size();
    std::vector<int> order ((size_t) n);
    std::iota (order.begin(), order.end(), 0);
    std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return radii[(size_t) a] > radii[(size_t) b]; });
    std::vector<Circle> c ((size_t) n);
    for (int i = 0; i < n; ++i) c[(size_t) i].r = std::max (1.0e-3, (double) radii[(size_t) order[(size_t) i]]);
    if (n > 1)
    {
        c[0].x = -c[1].r;
        c[1].x = c[0].r;
    }
    if (n > 2)
    {
        beside (c[1], c[0], c[2]);
        std::vector<int> next ((size_t) n, 0), before ((size_t) n, 0);
        const auto join = [&] (int a, int b) { next[(size_t) a] = b; before[(size_t) b] = a; };
        join (0, 1); join (1, 2); join (2, 0);
        const auto fromMiddle = [&] (int i)
        {
            const auto& p = c[(size_t) i];
            const auto& q = c[(size_t) next[(size_t) i]];
            const double both = p.r + q.r, x = (p.x * q.r + q.x * p.r) / both, y = (p.y * q.r + q.y * p.r) / both;
            return x * x + y * y;
        };
        int a = 0, b = 1;
        for (int i = 3; i < n;)
        {
            beside (c[(size_t) a], c[(size_t) b], c[(size_t) i]);
            // In the way of one further along either way: those between are shut in, and it tries again there.
            int j = next[(size_t) b], k = before[(size_t) a];
            double sj = c[(size_t) b].r, sk = c[(size_t) a].r;
            bool again = false;
            do
            {
                if (sj <= sk)
                {
                    if (touching (c[(size_t) j], c[(size_t) i])) { b = j; again = true; break; }
                    sj += c[(size_t) j].r;
                    j = next[(size_t) j];
                }
                else
                {
                    if (touching (c[(size_t) k], c[(size_t) i])) { a = k; again = true; break; }
                    sk += c[(size_t) k].r;
                    k = before[(size_t) k];
                }
            } while (j != next[(size_t) k]);
            if (again) { join (a, b); continue; }
            join (a, i);
            join (i, b);
            // The next goes where the chain is nearest the middle.
            int best = a;
            double least = fromMiddle (a);
            for (int s = next[(size_t) a]; s != a; s = next[(size_t) s])
                if (const double d = fromMiddle (s); d < least) { least = d; best = s; }
            a = best;
            b = next[(size_t) a];
            ++i;
        }
    }
    std::vector<Point> out ((size_t) n);
    for (int i = 0; i < n; ++i) out[(size_t) order[(size_t) i]] = { (float) c[(size_t) i].x, (float) c[(size_t) i].y };
    return out;
}

Layout lay (const std::vector<Cluster>& given, int galaxies, Cells& cells, float between)
{
    Layout out;
    out.clusters.resize (given.size());
    out.galaxies.resize ((size_t) galaxies);
    int most = 0;
    std::vector<std::vector<int>> in ((size_t) galaxies);
    for (int i = 0; i < (int) given.size(); ++i)
    {
        most = std::max (most, given[(size_t) i].count);
        if (given[(size_t) i].count > 0) in[(size_t) given[(size_t) i].galaxy].push_back (i);
    }
    cells.upTo (most);
    const auto place = [] (std::vector<Disc>& all, const std::vector<int>& which, float apart)
    {
        std::vector<float> radii;
        for (int i : which) radii.push_back (all[(size_t) i].r + apart * 0.5f);
        const auto at = pack (radii);
        std::vector<Disc> placed;
        for (size_t i = 0; i < which.size(); ++i)
        {
            all[(size_t) which[i]].at = at[i];
            placed.push_back (all[(size_t) which[i]]);
        }
        const auto whole = around (placed);
        for (int i : which) all[(size_t) i].at = { all[(size_t) i].at.x - whole.at.x, all[(size_t) i].at.y - whole.at.y };
        return whole.r;
    };
    std::vector<int> some;
    for (int g = 0; g < galaxies; ++g)
    {
        if (in[(size_t) g].empty()) continue;
        for (int i : in[(size_t) g]) out.clusters[(size_t) i].r = cells.reach (given[(size_t) i].count);
        out.galaxies[(size_t) g].r = place (out.clusters, in[(size_t) g], between);
        some.push_back (g);
    }
    out.all.r = place (out.galaxies, some, between * 4);
    for (int g : some)
        for (int i : in[(size_t) g])
        {
            auto& p = out.clusters[(size_t) i].at;
            const auto& of = out.galaxies[(size_t) g].at;
            p = { p.x + of.x, p.y + of.y };
        }
    return out;
}

} // namespace kal::galaxy
