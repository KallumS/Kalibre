// kf::events (decision 0193, layer 5 of stage 2): room for a block's MIDI, worked out before it plays.
#include "Check.h"
#include "Events.h"

#include <algorithm>
#include <random>
#include <vector>

using namespace kf::events;

TEST ("events: the busiest stretch of a list counts every message in it, ends included where they belong")
{
    const std::vector<double> t { 0.0, 0.5, 1.0, 1.0, 1.0, 1.01, 3.0 };
    CHECK_EQ (densest (t.data(), t.size(), 0.02), (std::size_t) 4);   // the three at 1.0 and the one at 1.01
    CHECK_EQ (densest (t.data(), t.size(), 0.005), (std::size_t) 3);  // 1.01 is past a stretch from 1.0
    CHECK_EQ (densest (t.data(), t.size(), 10.0), t.size());
    CHECK_EQ (densest (t.data(), 0, 1.0), (std::size_t) 0);
}

TEST ("events: the busiest stretch, against counting every stretch from every message, in random lists")
{
    std::mt19937 rng (5);
    for (int round = 0; round < 300; ++round)
    {
        std::vector<double> t ((size_t) (rng() % 200));
        for (auto& x : t) x = (double) (rng() % 1000) / 100.0;
        std::sort (t.begin(), t.end());
        const double w = 0.01 + (double) (rng() % 100) / 100.0;
        std::size_t most = 0;
        for (size_t i = 0; i < t.size(); ++i)
        {
            std::size_t n = 0;
            for (size_t j = i; j < t.size() && t[j] < t[i] + w; ++j) ++n;
            most = std::max (most, n);
        }
        CHECK_EQ (densest (t.data(), t.size(), w), most);
    }
}

TEST ("events: room for a block's MIDI is a power of two, never below the least asked, always enough for what's counted")
{
    CHECK_EQ (room (0), (std::size_t) 8192);
    CHECK_EQ (room (10), (std::size_t) 8192);
    for (std::size_t n : { 900u, 1000u, 2000u, 4096u, 100000u })
    {
        const auto r = room (n);
        CHECK (r >= n * bytesPerMessage (3));
        CHECK ((r & (r - 1)) == 0);
        CHECK (r < 2 * n * bytesPerMessage (3) + 1);
    }
    CHECK_EQ (room (5, 3, 1024), (std::size_t) 1024);
}
