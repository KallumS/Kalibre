#include "ContextQuantise.h"

#include "AudioTools.h"
#include "Edit.h"
#include "TempoMap.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace kal::contextq
{

namespace
{
// The nearest line of a grid `g` counted from the bar's start.
Tick snap (const TempoMap& tempo, Tick t, Tick g)
{
    if (g <= 0) return t;
    const Tick bar = tempo.barStart (tempo.barAt (std::max<Tick> (0, t)));
    return bar + (Tick) std::llround ((double) (t - bar) / (double) g) * g;
}

void count (Counts& c, Feel f) { (f == Feel::Triplet ? c.triplet : f == Feel::Dotted ? c.dotted : c.straight)++; }
} // namespace

std::vector<Tick> targets (const TempoMap& tempo, const std::vector<Tick>& onsets, Tick value, std::vector<Beat>* beats)
{
    std::vector<Tick> out (onsets);
    if (value <= 0 || onsets.empty()) return out;
    const Tick triplet = value * 2 % 3 == 0 ? value * 2 / 3 : 0;
    const Tick dotted = value % 2 == 0 && value / 2 >= PPQ / 16 ? value / 2 : 0;
    // The beat each onset belongs to: where it lands, a third of the value early counting as on time.
    std::map<Tick, std::vector<size_t>> byBeat;
    for (size_t i = 0; i < onsets.size(); ++i)
    {
        const Tick at = std::max<Tick> (0, onsets[i] + value / 3);
        const int bar = tempo.barAt (at);
        const Tick barStart = tempo.barStart (bar);
        const Tick beat = std::max<Tick> (1, tempo.meterAtBar (bar).beatTicks());
        byBeat[barStart + (at - barStart) / beat * beat].push_back (i);
    }
    for (auto& [start, members] : byBeat)
    {
        auto meanError = [&] (Tick g)
        {
            double sum = 0;
            for (auto i : members) sum += std::abs ((double) (snap (tempo, onsets[i], g) - onsets[i]));
            return sum / (double) members.size();
        };
        const double straight = meanError (value);
        auto better = [&] (double err) { return err < straight * 0.6 && straight - err > (double) value * 0.1; };
        // Triplets or dots, whichever fits best, if clearly better than straight. Dots only
        // where a note sits between the value's lines: not loose playing tightened.
        const double tripletError = triplet > 0 ? meanError (triplet) : 1.0e18;
        bool between = false;
        if (dotted > 0) for (auto i : members) between |= snap (tempo, onsets[i], dotted) != snap (tempo, onsets[i], value);
        const double dottedError = dotted > 0 && between ? meanError (dotted) : 1.0e18;
        Feel feel = Feel::Straight;
        if (tripletError <= dottedError && better (tripletError)) feel = Feel::Triplet;
        else if (dottedError < tripletError && better (dottedError)) feel = Feel::Dotted;
        const Tick g = feel == Feel::Triplet ? triplet : feel == Feel::Dotted ? dotted : value;
        for (auto i : members) out[i] = std::max<Tick> (0, snap (tempo, onsets[i], g));
        if (beats)
        {
            const int bar = tempo.barAt (start);
            beats->push_back ({ start, start + tempo.meterAtBar (bar).beatTicks(), feel });
        }
    }
    return out;
}

Counts quantiseNotes (Project& p, Id clipId, const std::set<Id>& ids, Tick value)
{
    Counts counts;
    auto* c = p.clip (clipId);
    if (! c || ! c->isMidi()) return counts;
    const Tick base = c->start - c->offset;
    std::vector<Tick> onsets;
    std::vector<Note*> notes;
    for (auto& n : c->midi.notes)
    {
        if (! ids.empty() && ! ids.count (n.id)) continue;
        onsets.push_back (base + n.start);
        notes.push_back (&n);
    }
    std::vector<Beat> beats;
    const auto to = targets (p.tempo, onsets, value, &beats);
    for (size_t i = 0; i < notes.size(); ++i) notes[i]->start = std::max<Tick> (0, to[i] - base);
    edit::sortNotes (c->midi);
    for (auto& b : beats) count (counts, b.feel);
    return counts;
}

std::vector<WarpMarker> markers (const AudioData& a, const std::vector<double>& hits, const TempoMap& tempo,
                                 Tick contentStart, Tick contentLength, Tick value, Counts* counts)
{
    auto sourceAt = [&] (Tick t)
    {
        const double s = audiotools::sourceSecondsAt (a, t);
        if (s >= 0) return s;
        return a.sourceStart + tempo.secondsAt (contentStart + t) - tempo.secondsAt (contentStart);
    };
    auto sorted = hits;
    std::sort (sorted.begin(), sorted.end());
    const WarpMarker first { sourceAt (0), 0 }, last { sourceAt (contentLength), contentLength };
    std::vector<double> inside;
    std::vector<Tick> onsets;
    for (double s : sorted)
    {
        if (s <= first.sourceSeconds || s >= last.sourceSeconds) continue;
        inside.push_back (s);
        onsets.push_back (contentStart + audiotools::tickForSource (a, s, tempo, contentStart));
    }
    std::vector<Beat> beats;
    const auto to = targets (tempo, onsets, value, &beats);
    std::vector<WarpMarker> out { first };
    const Tick minApart = std::max<Tick> (1, value / 4);
    for (size_t i = 0; i < inside.size(); ++i)
    {
        const Tick t = to[i] - contentStart;
        if (t - out.back().tick < minApart || last.tick - t < minApart) continue;
        out.push_back ({ inside[i], t });
    }
    out.push_back (last);
    if (counts) for (auto& b : beats) count (*counts, b.feel);
    return out;
}

} // namespace kal::contextq
