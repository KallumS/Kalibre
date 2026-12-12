// kf::graph (decision 0193, layer 1 of stage 2): the graph's shape in Kalibre's own code.
#include "Check.h"
#include "Graph.h"

#include <random>

using namespace kf::graph;

TEST ("graph: each node after all that feed it; the delays line two paths up at the node they meet")
{
    // 0 a source, 1 a plug-in 300 samples late, 2 one that isn't, 3 where they meet, 4 the output.
    const std::vector<int> latency { 0, 300, 0, 0, 0 };
    const std::vector<Connection> c { { 0, 1 }, { 0, 2 }, { 1, 3 }, { 2, 3 }, { 3, 4 } };
    const auto s = shapeOf (latency, c, { 4 }, false);
    CHECK (! s.loop);
    CHECK (s.order == std::vector<int> ({ 0, 1, 2, 3, 4 }));
    CHECK_EQ (s.delayOn ({ 2, 3 }), 300);   // the quick path waits for the slow one
    CHECK_EQ (s.delayOn ({ 1, 3 }), 0);
    CHECK_EQ (s.inLatency[4], 300);          // what the output hears is 300 late: told to the transport
}

TEST ("graph: several connections between the same two nodes count once; one to itself, or to no node, is passed over")
{
    const std::vector<int> latency { 0, 64 };
    const auto s = shapeOf (latency, { { 0, 1 }, { 0, 1 }, { 1, 1 }, { 0, 7 }, { -1, 0 } }, { 1 }, false);
    CHECK (s.fedBy[1] == std::vector<int> ({ 0 }));
    CHECK (s.feeds[0] == std::vector<int> ({ 1 }));
    CHECK (s.feeds[1].empty());
    CHECK_EQ (s.outLatency[1], 64);
}

TEST ("graph: rendering, what can't be heard isn't played; playing, everything is")
{
    // 0 → 1 → 3 (heard); 2 feeds nothing heard.
    const std::vector<int> latency { 0, 0, 0, 0 };
    const std::vector<Connection> c { { 0, 1 }, { 1, 3 }, { 0, 2 } };
    const auto render = shapeOf (latency, c, { 3 }, true);
    CHECK (render.kept == std::vector<bool> ({ true, true, false, true }));
    CHECK (render.order == std::vector<int> ({ 0, 1, 3 }));
    CHECK (render.feeds[0] == std::vector<int> ({ 1 }));
    const auto play = shapeOf (latency, c, { 3 }, false);
    CHECK_EQ (play.order.size(), size_t (4));
}

TEST ("graph: a loop is found, and there's no order to play")
{
    const auto s = shapeOf ({ 0, 0, 0 }, { { 0, 1 }, { 1, 2 }, { 2, 1 } }, { 2 }, false);
    CHECK (s.loop);
    CHECK (s.order.empty());
}

TEST ("graph: in a thousand graphs made by chance, every path meeting at a node lines up, no delay below zero")
{
    std::mt19937 random (193);
    int checked = 0;
    for (int g = 0; g < 1000; ++g)
    {
        const int n = 2 + (int) (random() % 60);
        std::vector<int> latency ((size_t) n);
        for (auto& l : latency) l = (random() % 3 == 0) ? (int) (random() % 2048) : 0;
        std::vector<Connection> c;
        for (int k = 0; k < n * 2; ++k)
        {
            const int a = (int) (random() % (unsigned) n), b = (int) (random() % (unsigned) n);
            if (a < b) c.push_back ({ a, b });   // from lower to higher: never a loop
        }
        const auto s = shapeOf (latency, c, { n - 1 }, g % 2 == 1);
        CHECK (! s.loop);
        std::vector<int> at ((size_t) n, -1);
        for (size_t k = 0; k < s.order.size(); ++k) at[(size_t) s.order[k]] = (int) k;
        for (int to = 0; to < n; ++to)
            for (int from : s.fedBy[(size_t) to])
            {
                CHECK (at[(size_t) from] < at[(size_t) to]);   // played after what feeds it
                const int d = s.delayOn ({ from, to });
                CHECK (d >= 0);
                CHECK_EQ (s.outLatency[(size_t) from] + d, s.inLatency[(size_t) to]);
                ++checked;
            }
    }
    CHECK (checked > 1000);
}
