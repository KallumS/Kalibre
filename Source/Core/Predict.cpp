#include "Predict.h"
#include "Harmony.h"
#include "Ideas.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kal::predict
{

namespace
{
constexpr int mostBars = 4;   // as many as Good Idea's motif has

// Notes that start together: a note of a tune, or a chord.
struct Together
{
    Tick start = 0;
    std::vector<Note> notes;   // low to high
    int top() const { return notes.back().pitch; }
    Tick end() const
    {
        Tick e = 0;
        for (auto& n : notes) e = std::max (e, n.end());
        return e;
    }
};

std::vector<Together> grouped (std::vector<Note> notes)
{
    std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    std::vector<Together> out;
    for (auto& n : notes)
    {
        // Played in by hand, a chord's notes are a little apart.
        if (out.empty() || n.start - out.back().start > PPQ / 16) out.push_back ({ n.start, {} });
        out.back().notes.push_back (n);
    }
    for (auto& g : out) std::stable_sort (g.notes.begin(), g.notes.end(), [] (const Note& a, const Note& b) { return a.pitch < b.pitch; });
    return out;
}

// The song's key when the notes are in it, else the one they're in.
ScaleChoice keyOf (const ScaleChoice& song, const std::vector<Note>& notes)
{
    const auto in = std::count_if (notes.begin(), notes.end(), [&] (const Note& n) { return harmony::inScale (song, n.pitch); });
    if (in * 5 >= (std::ptrdiff_t) notes.size() * 4 || notes.size() < 3) return song;
    std::vector<harmony::TimedPitch> timed;
    for (auto& n : notes) timed.push_back ({ n.pitch, n.start, n.length });
    const auto keys = harmony::rankKeys (timed);
    if (keys.empty()) return song;
    auto key = song;
    key.root = keys.front().root;
    key.scale = keys.front().scale;
    return key;
}

// The scale as a ladder: pitches up and down it, by its own steps.
class Ladder
{
public:
    explicit Ladder (const ScaleChoice& key)
    {
        for (int p = 0; p < 128; ++p) if (harmony::inScale (key, p)) rungs.push_back (p);
    }
    int rungOf (int pitch) const
    {
        const auto it = std::lower_bound (rungs.begin(), rungs.end(), pitch);
        if (it == rungs.end()) return (int) rungs.size() - 1;
        const int i = (int) (it - rungs.begin());
        return i > 0 && pitch - rungs[(size_t) i - 1] < *it - pitch ? i - 1 : i;
    }
    int nearest (int pitch) const { return rungs[(size_t) rungOf (pitch)]; }
    // Moved by steps of the scale; a note outside it stays as far from the rung it's nearest.
    int moved (int pitch, int steps) const
    {
        const int i = rungOf (pitch), to = std::clamp (i + steps, 0, (int) rungs.size() - 1);
        return std::clamp (rungs[(size_t) to] + (pitch - rungs[(size_t) i]), 0, 127);
    }

private:
    std::vector<int> rungs;
};

int within (int pitch, int low, int high)
{
    while (pitch > high) pitch -= 12;
    while (pitch < low) pitch += 12;
    return std::clamp (pitch, 0, 127);
}

// A note as it was put in, for another place.
Note like (const Note& n, Tick start, Tick length, int pitch)
{
    Note out;
    out.start = start;
    out.length = length;
    out.pitch = pitch;
    out.velocity = n.velocity;
    out.channel = n.channel;
    out.articulation = n.articulation;
    return out;
}
} // namespace

std::vector<Note> rest (const Project& p, Id clipId, int seed)
{
    const Track* owner = nullptr;
    const auto* clip = p.clip (clipId, &owner);
    if (clip == nullptr || ! clip->isMidi()) return {};
    std::vector<Note> notes;
    for (auto& n : clip->midi.notes) if (! n.muted) notes.push_back (n);
    if (notes.empty()) return {};
    const bool drums = (owner != nullptr && harmony::isDrumTrack (*owner)) || std::all_of (notes.begin(), notes.end(), [] (const Note& n) { return n.channel == 9; });
    const auto groups = grouped (notes);

    // From where the last of them ends (a grid's sixteenth on from it at least), to the clip's end,
    // but no more than four bars.
    const auto& tempo = p.tempo;
    const Tick base = clip->start - clip->offset, grid = PPQ / 4;
    const Tick clipEnd = clip->loopLength > 0 ? clip->loopLength : clip->offset + clip->length;
    const Tick lastEnd = drums ? groups.back().start + grid : groups.back().end();
    const Tick from = std::max (groups.back().start + grid, (lastEnd + grid / 2) / grid * grid);
    const int bar = tempo.barAt (base + from);
    const Tick until = std::min (clipEnd, tempo.barStart (bar + mostBars) - base);
    if (until - from < grid) return {};
    const Tick barFrom = tempo.barStart (bar) - base;
    const auto& meter = tempo.meterAtBar (bar);
    const Tick barTicks = meter.barTicks();
    const int bars = std::clamp ((int) ((until - barFrom + barTicks - 1) / barTicks), 1, mostBars);

    // What was put in, as a pattern: from its first bar line (four bars at most), as long as the
    // shortest of a beat, two, a bar, two or four bars that holds it.
    const Tick patternFrom = std::max (tempo.barStart (tempo.barAt (base + groups.front().start)) - base, barFrom - mostBars * barTicks);
    std::vector<Together> pattern;
    for (auto& g : groups) if (g.start >= patternFrom) pattern.push_back (g);
    // A drum's own length says little: what's known of it goes to the end of its last beat.
    const Tick beat = meter.beatTicks();
    const Tick known = drums ? (from - patternFrom + beat - 1) / beat * beat : from - patternFrom;
    Tick patternLength = barTicks * mostBars;
    for (const Tick t : { barTicks * 2, barTicks, beat * 2, beat }) if (known <= t && (t >= barTicks || barTicks % t == 0)) patternLength = t;
    const bool hasRhythm = pattern.size() >= 2;

    std::vector<Note> out;
    const auto add = [&] (Note n)
    {
        if (n.start < from || n.start >= until) return;
        n.length = std::clamp<Tick> (n.length, 1, until - n.start);
        out.push_back (std::move (n));
    };
    // The pattern again and again from `from` on; past what's known of it, nothing.
    const auto again = [&] (auto&& each)
    {
        for (Tick at = patternFrom; at < until; at += patternLength)
            for (auto& g : pattern)
                if (const Tick t = at + g.start - patternFrom; t >= from && t < until) each (g, t, at);
    };
    const auto heard = [&] (Tick t) { return hasRhythm && ((t - patternFrom) % patternLength) < known; };

    int loud = 0;
    for (auto& n : notes) loud += n.velocity;
    loud /= (int) notes.size();
    seed = std::clamp (seed, 1, ideas::maxSeed);

    if (drums)
    {
        const auto groove = ideas::drums (bars, meter.numerator, meter.denominator, seed);
        const bool asBegun = hasRhythm && seed % 3 != 0;
        if (asBegun) again ([&] (const Together& g, Tick t, Tick) { for (auto& n : g.notes) add (like (n, t + (n.start - g.start), n.length, n.pitch)); });
        const auto drumIn = [&] (int pitch) { return std::any_of (notes.begin(), notes.end(), [pitch] (const Note& n) { return n.pitch == pitch; }); };
        for (auto& n : groove.notes)
        {
            const Tick t = barFrom + n.start;
            // The first idea is what's there, gone on with; the next has the groove's other drums as well.
            if (asBegun && heard (t) && (seed % 3 == 1 || drumIn (n.pitch))) continue;
            auto hit = like (notes.back(), t, n.length, n.pitch);
            hit.velocity = std::clamp (n.velocity * loud / 100, 1, 127);
            hit.articulation = -1;
            add (hit);
        }
    }
    else
    {
        const auto key = keyOf (p.scale, notes);
        const Ladder ladder (key);
        const auto idea = ideas::motif (key, bars, meter.numerator, meter.denominator, seed);
        const auto tune = grouped (idea.notes);
        int low = 127, high = 0;
        double middle = 0, tuneMiddle = 0;
        size_t most = 1;
        bool legato = true;
        for (size_t i = 0; i < groups.size(); ++i)
        {
            low = std::min (low, groups[i].top());
            high = std::max (high, groups[i].top());
            middle += groups[i].top();
            most = std::max (most, groups[i].notes.size());
            if (i + 1 < groups.size() && groups[i].end() > groups[i + 1].start + grid / 2) legato = false;
        }
        middle /= (double) groups.size();
        for (auto& g : tune) tuneMiddle += g.top();
        if (! tune.empty()) tuneMiddle /= (double) tune.size();
        const int octaves = (int) std::lround ((middle - tuneMiddle) / 12.0) * 12;
        // The tune's pitch at a moment, brought to where the notes are.
        const auto tuneAt = [&] (Tick t)
        {
            int pitch = groups.back().top();
            for (auto& g : tune) if (barFrom + g.start <= t) pitch = ladder.nearest (within (g.top() + octaves, low - 7, high + 7));
            return pitch;
        };
        const bool rhythm = hasRhythm && seed % 3 != 0;
        if (rhythm)
            again ([&] (const Together& g, Tick t, Tick at)
            {
                // The pattern moved along the scale to follow the tune, or, for one note at a time,
                // the pattern's rhythm with the tune's notes.
                const bool whole = most > 1 || seed % 3 == 1;
                const int steps = whole ? std::clamp (ladder.rungOf (tuneAt (std::max (at, barFrom))) - ladder.rungOf (pattern.front().top()), -4, 4)
                                        : ladder.rungOf (tuneAt (t)) - ladder.rungOf (g.top());
                for (auto& n : g.notes) add (like (n, t + (n.start - g.start), n.length, ladder.moved (n.pitch, steps)));
            });
        for (auto& g : tune)
        {
            const Tick t = barFrom + g.start;
            if (rhythm && heard (t)) continue;
            auto n = like (groups.back().notes.back(), t, g.notes.back().length, ladder.nearest (within (g.top() + octaves, low - 7, high + 7)));
            n.velocity = loud;
            add (n);
        }
        std::stable_sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
        // One at a time as it was put in: each lets go for the next. And a tune comes home at the end.
        if (most == 1 && legato)
            for (size_t i = 0; i + 1 < out.size(); ++i) out[i].length = std::max<Tick> (1, std::min (out[i].length, out[i + 1].start - out[i].start));
        if (most == 1 && out.size() > 2)
        {
            auto& last = out.back();
            for (int d = 0; d < 12; ++d)
            {
                if (harmony::isRoot (key, last.pitch - d)) { last.pitch = std::max (0, last.pitch - d); break; }
                if (harmony::isRoot (key, last.pitch + d)) { last.pitch = std::min (127, last.pitch + d); break; }
            }
        }
    }
    std::stable_sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    out.erase (std::unique (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start == b.start && a.pitch == b.pitch; }), out.end());
    return out;
}

} // namespace kal::predict
