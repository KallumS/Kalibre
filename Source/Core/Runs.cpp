#include "Runs.h"

#include "Edit.h"
#include "Harmony.h"
#include "NoteTools.h"
#include "ScaleModel.h"

#include <algorithm>
#include <cmath>

namespace kal::runs
{

namespace
{
int rootPc (const ScaleChoice& s)
{
    for (int pc = 0; pc < 12; ++pc) if (harmony::isRoot (s, pc + 60)) return pc;
    return 0;
}

bool minorKey (const ScaleChoice& s)
{
    const int r = rootPc (s);
    return harmony::inScale (s, 60 + (r + 3) % 12) && ! harmony::inScale (s, 60 + (r + 4) % 12);
}

// The pitch classes a scale allows at a song tick.
std::set<int> allowedAt (const Project& p, RunScale scale, int from, Tick songTick)
{
    std::set<int> out;
    switch (scale)
    {
        case RunScale::Chromatic:
        case RunScale::Glissando:
            for (int i = 0; i < 12; ++i) out.insert (i);
            break;
        case RunScale::WholeTone:
            for (int i = 0; i < 12; i += 2) out.insert ((from + i) % 12);
            break;
        case RunScale::Pentatonic:
        {
            const int r = rootPc (p.scale);
            const bool minor = minorKey (p.scale);
            for (int i : minor ? std::vector<int> { 0, 3, 5, 7, 10 } : std::vector<int> { 0, 2, 4, 7, 9 }) out.insert ((r + i) % 12);
            break;
        }
        case RunScale::Song:
            for (int i = 0; i < 12; ++i) if (harmony::inScale (p.scale, 60 + i)) out.insert (i);
            break;
        case RunScale::Harmony:
        case RunScale::Arpeggio:
        {
            std::set<int> chord;
            for (int x : notetools::chordAt (p, songTick)) chord.insert (((x % 12) + 12) % 12);
            if (chord.size() < 2)
            {
                // No chord there: the song's scale.
                for (int i = 0; i < 12; ++i) if (harmony::inScale (p.scale, 60 + i)) out.insert (i);
                break;
            }
            if (scale == RunScale::Arpeggio) { out = chord; break; }
            // The song's scale with the chord's notes in, and what clashes with them (a
            // semitone from one) out.
            out = chord;
            for (int i = 0; i < 12; ++i)
            {
                if (! harmony::inScale (p.scale, 60 + i) || chord.count (i)) continue;
                if (chord.count ((i + 1) % 12) || chord.count ((i + 11) % 12)) continue;
                out.insert (i);
            }
            break;
        }
    }
    if (out.empty()) for (int i = 0; i < 12; ++i) out.insert (i);
    return out;
}

// The pitches a set allows from `a` to `b` (inclusive), in the run's direction.
std::vector<int> pitchesBetween (const std::set<int>& allowed, int a, int b)
{
    std::vector<int> out;
    const int step = b >= a ? 1 : -1;
    for (int x = a; ; x += step)
    {
        if (x >= 0 && x <= 127 && allowed.count (x % 12)) out.push_back (x);
        if (x == b) break;
    }
    return out;
}
} // namespace

std::vector<Note> notesFor (const Project& p, const Clip& c, const Run& r)
{
    std::vector<Note> out;
    const int from = std::clamp (r.from, 0, 127), to = std::clamp (r.to, 0, 127);
    const Tick songBase = c.start - c.offset;
    // How many notes: the scale's notes between the ends, as the start's harmony has them.
    auto first = pitchesBetween (allowedAt (p, r.scale, from, songBase + r.start), from, to);
    // The ends are played even when they aren't in the scale.
    if (first.empty() || first.front() != from) first.insert (first.begin(), from);
    if (first.back() != to && from != to) first.push_back (to);
    const size_t count = std::max<size_t> (2, first.size());
    const double space = (double) r.length / (double) count;
    int last = -1;
    const int direction = to >= from ? 1 : -1;
    for (size_t k = 0; k < count; ++k)
    {
        Note n;
        n.start = r.start + (Tick) std::llround (space * (double) k);
        const Tick next = r.start + (Tick) std::llround (space * (double) (k + 1));
        n.length = std::max<Tick> (1, next - n.start);
        if (r.scale == RunScale::Glissando) n.length = std::max<Tick> (1, (Tick) std::llround (space * 1.5));   // each into the next
        n.channel = r.channel;
        n.run = r.id;
        const double place = count == 1 ? 0.0 : (double) k / (double) (count - 1);
        n.velocity = std::clamp ((int) std::lround (r.velocityFrom + (r.velocityTo - r.velocityFrom) * place), 1, 127);
        int pitch = first[std::min (k, first.size() - 1)];
        if (r.scale == RunScale::Harmony || r.scale == RunScale::Arpeggio)
        {
            // Each note in the harmony where it falls: the nearest allowed there to its
            // place on the line, always moving on from the note before.
            const auto allowed = allowedAt (p, r.scale, from, songBase + n.start);
            const int target = (int) std::lround (from + (to - from) * place);
            int best = -1;
            for (int d = 0; d <= 12 && best < 0; ++d)
                for (int x : { target + d * direction, target - d * direction })
                    if (x >= 0 && x <= 127 && allowed.count (x % 12) && (last < 0 || (x - last) * direction > 0)) { best = x; break; }
            if (k == 0) best = from;
            if (k + 1 == count) best = to;
            pitch = best >= 0 ? best : std::clamp (last + direction, 0, 127);
        }
        n.pitch = pitch;
        last = pitch;
        out.push_back (n);
    }
    return out;
}

const Run* find (const Clip& c, Id run)
{
    for (auto& r : c.midi.runs) if (r.id == run) return &r;
    return nullptr;
}

Id add (Project& p, Id clipId, Run r)
{
    auto* c = p.clip (clipId);
    if (! c || ! c->isMidi()) return 0;
    r.id = p.newId();
    c->midi.runs.push_back (r);
    for (auto n : notesFor (p, *c, r)) edit::addNote (p, clipId, n);
    return r.id;
}

void change (Project& p, Id clipId, const Run& r)
{
    auto* c = p.clip (clipId);
    if (! c || ! find (*c, r.id)) return;
    for (auto& x : c->midi.runs) if (x.id == r.id) x = r;
    auto& ns = c->midi.notes;
    ns.erase (std::remove_if (ns.begin(), ns.end(), [&] (const Note& n) { return n.run == r.id; }), ns.end());
    for (auto n : notesFor (p, *c, r)) edit::addNote (p, clipId, n);
}

void toNotes (Project& p, Id clipId, Id run)
{
    auto* c = p.clip (clipId);
    if (! c) return;
    auto& rs = c->midi.runs;
    rs.erase (std::remove_if (rs.begin(), rs.end(), [run] (const Run& r) { return r.id == run; }), rs.end());
    for (auto& n : c->midi.notes) if (n.run == run) n.run = 0;
}

void remove (Project& p, Id clipId, Id run)
{
    auto* c = p.clip (clipId);
    if (! c) return;
    auto& ns = c->midi.notes;
    ns.erase (std::remove_if (ns.begin(), ns.end(), [run] (const Note& n) { return n.run == run; }), ns.end());
    toNotes (p, clipId, run);
}

std::optional<Run> fromNotes (const Project& p, const Clip& c, const std::set<Id>& ids)
{
    std::vector<Note> ns;
    for (auto& n : c.midi.notes) if (ids.count (n.id)) ns.push_back (n);
    if (ns.size() < 3) return std::nullopt;
    std::stable_sort (ns.begin(), ns.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    Run r;
    r.start = ns.front().start;
    r.length = std::max<Tick> (1, ns.back().end() - r.start);
    r.from = ns.front().pitch;
    r.to = ns.back().pitch;
    r.velocityFrom = ns.front().velocity;
    r.velocityTo = ns.back().velocity;
    r.channel = ns.front().channel;
    // The scale they fit: every step a semitone, every step a tone, all in the song's
    // scale, all in its pentatonic; otherwise the song's.
    bool semis = true, tones = true;
    for (size_t i = 1; i < ns.size(); ++i)
    {
        const int d = std::abs (ns[i].pitch - ns[i - 1].pitch);
        semis = semis && d == 1;
        tones = tones && d == 2;
    }
    auto allIn = [&] (RunScale s)
    {
        const auto allowed = allowedAt (p, s, r.from, 0);
        for (auto& n : ns) if (! allowed.count (n.pitch % 12)) return false;
        return true;
    };
    r.scale = semis ? RunScale::Chromatic : tones ? RunScale::WholeTone
            : allIn (RunScale::Pentatonic) && ! allIn (RunScale::Song) ? RunScale::Pentatonic
            : RunScale::Song;
    return r;
}

std::string name (RunScale s)
{
    switch (s)
    {
        case RunScale::Song:       return "The Song's Scale";
        case RunScale::Harmony:    return "The Song's Scale, Following the Chords";
        case RunScale::Arpeggio:   return "The Chords' Notes (Arpeggio)";
        case RunScale::Chromatic:  return "Chromatic";
        case RunScale::WholeTone:  return "Whole Tone";
        case RunScale::Pentatonic: return "Pentatonic";
        case RunScale::Glissando:  return "Glissando";
    }
    return {};
}

} // namespace kal::runs
