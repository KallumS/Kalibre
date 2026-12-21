// kf::graph: see Graph.h and docs/framework/graph.md (decision 0193).
#include "Graph.h"

#include <algorithm>

namespace kf::graph
{

Shape shapeOf (const std::vector<int>& latency, const std::vector<Connection>& connections,
               const std::vector<int>& heard, bool onlyHeard)
{
    Shape s;
    const size_t count = latency.size();
    s.feeds.assign (count, {});
    s.fedBy.assign (count, {});
    for (const auto& c : connections)
    {
        if (c.from < 0 || c.to < 0 || (size_t) c.from >= count || (size_t) c.to >= count || c.from == c.to) continue;
        s.feeds[(size_t) c.from].push_back (c.to);
        s.fedBy[(size_t) c.to].push_back (c.from);
    }
    for (auto* lists : { &s.feeds, &s.fedBy })
        for (auto& l : *lists)
        {
            std::sort (l.begin(), l.end());
            l.erase (std::unique (l.begin(), l.end()), l.end());
        }

    // Rendering, what can't reach the output can't be heard: it isn't played.
    s.kept.assign (count, true);
    if (onlyHeard)
    {
        std::fill (s.kept.begin(), s.kept.end(), false);
        std::vector<int> stack;
        for (int h : heard)
            if (h >= 0 && (size_t) h < count && ! s.kept[(size_t) h]) { s.kept[(size_t) h] = true; stack.push_back (h); }
        while (! stack.empty())
        {
            const int i = stack.back();
            stack.pop_back();
            for (int f : s.fedBy[(size_t) i]) if (! s.kept[(size_t) f]) { s.kept[(size_t) f] = true; stack.push_back (f); }
        }
        for (size_t i = 0; i < count; ++i)
            if (! s.kept[i])
            {
                for (int n : s.feeds[i]) { auto& l = s.fedBy[(size_t) n]; l.erase (std::remove (l.begin(), l.end(), (int) i), l.end()); }
                for (int p : s.fedBy[i]) { auto& l = s.feeds[(size_t) p]; l.erase (std::remove (l.begin(), l.end(), (int) i), l.end()); }
                s.feeds[i].clear();
                s.fedBy[i].clear();
            }
    }

    // An order: those fed by nothing first, by number, then each as soon as all that feed it are in.
    std::vector<int> waiting (count);
    for (size_t i = 0; i < count; ++i) waiting[i] = (int) s.fedBy[i].size();
    for (size_t i = 0; i < count; ++i) if (waiting[i] == 0 && s.kept[i]) s.order.push_back ((int) i);
    for (size_t k = 0; k < s.order.size(); ++k)
        for (int n : s.feeds[(size_t) s.order[k]])
            if (--waiting[(size_t) n] == 0) s.order.push_back (n);
    if (s.order.size() != (size_t) std::count (s.kept.begin(), s.kept.end(), true))
    {
        s = Shape();
        s.loop = true;
        return s;
    }

    // How late each node's output is, as JUCE's graph counts it.
    s.inLatency.assign (count, 0);
    s.outLatency.assign (count, 0);
    for (int i : s.order)
    {
        int m = 0;
        for (int f : s.fedBy[(size_t) i]) m = std::max (m, s.outLatency[(size_t) f]);
        s.inLatency[(size_t) i] = m;
        s.outLatency[(size_t) i] = m + latency[(size_t) i];
    }
    return s;
}

} // namespace kf::graph
