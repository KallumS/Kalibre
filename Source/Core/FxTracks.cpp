#include "FxTracks.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace kal::fxtracks
{

std::vector<Span> spansOf (const Project& p, const Track& t)
{
    std::vector<Span> out;
    if (! t.isFx()) return out;
    for (auto& c : t.clips())
    {
        if (c.muted) continue;
        Span s;
        s.start = p.tempo.secondsAt (c.start);
        s.end = p.tempo.secondsAt (c.end());
        const double length = std::max (0.0, s.end - s.start);
        s.fadeIn = std::clamp (c.audio.fadeIn, 0.0, length);
        s.fadeOut = std::clamp (c.audio.fadeOut, 0.0, length);
        if (length > 0) out.push_back (s);
    }
    std::sort (out.begin(), out.end(), [] (const Span& a, const Span& b) { return a.start < b.start; });
    return out;
}

double amountAt (const std::vector<Span>& spans, double seconds)
{
    constexpr double quarter = 1.5707963267948966;
    double sum = 0;
    for (auto& s : spans)
    {
        if (s.start > seconds) break;   // in order: none later starts sooner
        if (seconds >= s.end) continue;
        // A clip without fades still eases in and out over 3 ms, so its edges don't click.
        const double edge = std::min (0.003, (s.end - s.start) * 0.5);
        const double in = std::max (s.fadeIn, edge), out = std::max (s.fadeOut, edge);
        double g = 1.0;
        if (in > 0 && seconds < s.start + in) g = std::sin (quarter * (seconds - s.start) / in);
        if (out > 0 && seconds > s.end - out) g = std::min (g, std::sin (quarter * (s.end - seconds) / out));
        sum += std::max (0.0, g);
        if (sum >= 1.0) return 1.0;
    }
    return sum;
}

namespace
{
Tick contentStart (const Clip& c) { return c.start - c.offset; }

AutomationLane& laneFor (Project& p, Track& t, const AutoTarget& target)
{
    for (auto& l : t.automation) if (l.target == target) return l;
    AutomationLane l;
    l.id = p.newId();
    l.target = target;
    t.automation.push_back (l);
    return t.automation.back();
}

void sortPoints (AutomationLane& l)
{
    std::stable_sort (l.points.begin(), l.points.end(), [] (const AutoPoint& a, const AutoPoint& b) { return a.tick < b.tick; });
}
} // namespace

void carryAutomation (const Project& before, Project& after)
{
    for (auto& t : after.tracks)
    {
        if (! t.isFx()) continue;
        std::map<Id, const Clip*> was;
        if (const auto* old = before.track (t.id); old && old->isFx())
            for (auto& c : old->clips()) was[c.id] = &c;
        auto& clips = t.clips();
        auto moved = [&] (const Clip& c)
        {
            const auto it = was.find (c.id);
            return it == was.end() || contentStart (*it->second) != contentStart (c);
        };
        auto covered = [&] (Tick tick)
        {
            for (auto& c : clips) if (tick >= c.start && tick < c.end()) return true;
            return false;
        };
        // Where a clip was and isn't now (moved or deleted): its points go, unless another clip is there.
        std::vector<std::pair<Tick, Tick>> left;
        for (auto& [id, c] : was)
        {
            const auto now = std::find_if (clips.begin(), clips.end(), [id = id] (const Clip& x) { return x.id == id; });
            if (now == clips.end() || contentStart (*now) != contentStart (*c)) left.push_back ({ c->start, c->end() });
        }
        for (auto& l : t.automation)
            l.points.erase (std::remove_if (l.points.begin(), l.points.end(), [&] (const AutoPoint& pt)
            {
                if (covered (pt.tick)) return false;
                for (auto& [a, b] : left) if (pt.tick >= a && pt.tick < b) return true;
                return false;
            }), l.points.end());
        // A clip moved or new puts its own points where it is now.
        for (auto& c : clips)
        {
            if (! moved (c) || c.automation.empty()) continue;
            const Tick base = contentStart (c);
            for (auto& own : c.automation)
            {
                auto& l = laneFor (after, t, own.target);
                l.points.erase (std::remove_if (l.points.begin(), l.points.end(),
                                                [&] (const AutoPoint& pt) { return pt.tick >= c.start && pt.tick < c.end(); }), l.points.end());
                for (auto pt : own.points)
                {
                    pt.tick += base;
                    if (pt.tick >= c.start && pt.tick < c.end()) l.points.push_back (pt);
                }
                sortPoints (l);
            }
        }
        // Every clip keeps the points inside it as its own.
        for (auto& c : clips)
        {
            c.automation.clear();
            const Tick base = contentStart (c);
            for (auto& l : t.automation)
            {
                AutomationLane own;
                own.target = l.target;
                for (auto pt : l.points)
                    if (pt.tick >= c.start && pt.tick < c.end()) { pt.tick -= base; own.points.push_back (pt); }
                if (! own.points.empty()) c.automation.push_back (own);
            }
        }
    }
}

std::vector<Id> chain (const Project& p)
{
    std::vector<Id> out;
    for (auto& t : p.tracks) if (t.isFx()) out.push_back (t.id);
    return out;
}

} // namespace kal::fxtracks
