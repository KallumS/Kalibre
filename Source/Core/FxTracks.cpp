#include "FxTracks.h"

#include <algorithm>
#include <cmath>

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

std::vector<Id> chain (const Project& p)
{
    std::vector<Id> out;
    for (auto& t : p.tracks) if (t.isFx()) out.push_back (t.id);
    return out;
}

} // namespace kal::fxtracks
