#include "Dynamics.h"

#include <algorithm>
#include <limits>

namespace kal::dynamics
{

std::string markFor (int value)
{
    static const char* marks[] { "pp", "p", "mp", "mf", "f", "ff" };
    const int band = std::clamp (value * 6 / 128, 0, 5);
    return marks[band];
}

Reading read (const std::vector<std::pair<Tick, int>>& line, int detail)
{
    Reading r;
    if (line.empty()) return r;
    detail = std::max (1, detail);
    // The turning points, with slack: a peak counts once the line has fallen `detail`
    // below it, a valley once it has risen `detail` above it. The start is the first.
    std::vector<std::pair<Tick, int>> turns { line.front() };
    int direction = 0;                     // 1 rising, -1 falling, 0 not yet known
    auto extreme = line.front();
    auto high = line.front(), low = line.front();
    for (size_t i = 1; i < line.size(); ++i)
    {
        const auto& pt = line[i];
        if (direction == 0)
        {
            if (pt.second > high.second) high = pt;
            if (pt.second < low.second) low = pt;
            if (high.second - turns.back().second >= detail) { direction = 1; extreme = high; }
            else if (turns.back().second - low.second >= detail) { direction = -1; extreme = low; }
            continue;
        }
        if (direction == 1)
        {
            if (pt.second > extreme.second) extreme = pt;
            else if (extreme.second - pt.second >= detail) { turns.push_back (extreme); direction = -1; extreme = pt; }
        }
        else
        {
            if (pt.second < extreme.second) extreme = pt;
            else if (pt.second - extreme.second >= detail) { turns.push_back (extreme); direction = 1; extreme = pt; }
        }
    }
    if (direction != 0) turns.push_back (extreme);

    for (auto& [tick, value] : turns)
    {
        const auto mark = markFor (value);
        if (! r.marks.empty() && r.marks.back().mark == mark) continue;
        if (! r.marks.empty())
        {
            const auto& last = r.marks.back();
            r.hairpins.push_back ({ last.tick, tick, value > last.value });
        }
        r.marks.push_back ({ tick, mark, value });
    }
    return r;
}

std::vector<std::pair<Tick, int>> lineOf (const Clip& c, int cc)
{
    std::vector<std::pair<Tick, int>> out;
    for (auto& e : c.midi.events)
        if (e.type == EventType::Controller && e.number == cc) out.emplace_back (e.tick, e.value);
    std::stable_sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.first < b.first; });
    return out;
}

std::vector<std::pair<Tick, int>> lineOf (const Track& t, int cc, int channel)
{
    std::vector<std::pair<Tick, int>> out;
    for (const auto& c : t.clips())
    {
        if (! c.isMidi() || c.muted) continue;
        const Tick content = c.loopLength > 0 ? c.loopLength : std::numeric_limits<Tick>::max() / 4;
        for (Tick base = c.start - c.offset; base < c.end(); base += content)
            for (auto& e : c.midi.events)
            {
                if (e.type != EventType::Controller || e.number != cc || (channel >= 0 && e.channel != channel)) continue;
                if (c.loopLength > 0 && e.tick >= c.loopLength) continue;
                const Tick at = base + e.tick;
                if (at < c.start || at >= c.end()) continue;
                out.emplace_back (at, e.value);
            }
    }
    std::stable_sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.first < b.first; });
    return out;
}

} // namespace kal::dynamics
