#include "PlayedChords.h"

#include "Chords.h"
#include "Edit.h"
#include "Harmony.h"
#include "NoteSelect.h"
#include "ScaleModel.h"
#include "Toolbox.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace kal::playchords
{

namespace
{
// The played notes as a chord: by its name when it has one (an inversion keeps its
// bass), else the lowest note as the root and the rest above it.
chords::Chord chordOf (const std::vector<int>& played, const ScaleChoice& scale, std::string& name)
{
    name = harmony::chordName (played, scale);
    auto c = name.empty() ? chords::Chord {} : chords::parse (name);
    if (c.valid()) return c;
    name.clear();
    const int low = *std::min_element (played.begin(), played.end());
    c.root = ((low % 12) + 12) % 12;
    std::set<int> intervals;
    for (int n : played) intervals.insert ((((n % 12) - c.root) % 12 + 12) % 12);
    c.intervals.assign (intervals.begin(), intervals.end());
    return c;
}

int rootOfName (const std::string& name)
{
    const auto c = chords::parse (name);
    return c.valid() ? c.root : -1;
}

int keyRoot (const ScaleChoice& s)
{
    const auto& roots = scaleview::roots;
    return roots.empty() ? 0 : roots[(size_t) std::clamp (s.root, 0, (int) roots.size() - 1)].pitchClass();
}

// -6 to +5: the nearest way to move a root.
int nearest (int semitones) { int s = ((semitones % 12) + 12) % 12; return s > 5 ? s - 12 : s; }
} // namespace

std::vector<Slot> slots (const Project& p, const std::set<Id>& clips, Tick from, Tick to)
{
    std::vector<Slot> out;
    if (to <= from) return out;
    std::set<Tick> starts { from };
    // The clips' own harmony, beat by beat: a new stretch where it changes (a beat
    // with fewer than two notes carries the one before on).
    bool anyMidi = false;
    std::string last;
    for (int bar = p.tempo.barAt (from); p.tempo.barStart (bar) < to; ++bar)
    {
        const auto& m = p.tempo.meterAtBar (bar);
        const Tick start = p.tempo.barStart (bar), beat = m.beatTicks();
        for (Tick a = start; a < start + m.barTicks() && a < to; a += beat)
        {
            const Tick b = a + beat;
            if (b <= from) continue;
            std::vector<int> pitches;
            for (Id id : clips)
            {
                const auto* c = p.clip (id);
                if (! c || ! c->isMidi()) continue;
                const Tick base = c->start - c->offset;
                for (auto& n : c->midi.notes)
                {
                    const Tick s0 = base + n.start, s1 = s0 + n.length;
                    if (s0 >= c->end() || s1 <= c->start || s1 <= a || s0 >= b) continue;
                    pitches.push_back (n.pitch);
                    anyMidi = true;
                }
            }
            const auto name = pitches.size() >= 2 ? harmony::chordName (pitches, p.scale) : std::string();
            if (name.empty()) continue;
            if (! last.empty() && name != last) starts.insert (std::max (from, a));
            last = name;
        }
    }
    if (! anyMidi)
    {
        // No MIDI: the chords typed on the harmony lane, else those heard there.
        for (auto& region : p.chords)
            if (region.end > from && region.start < to) starts.insert (std::max (from, region.start));
        std::string heard;
        for (auto& span : harmony::chordsAlong (p, from, to))
        {
            if (span.name.empty() || span.name == heard) continue;
            heard = span.name;
            starts.insert (std::max (from, span.start));
        }
    }
    // A bar at most: a chord played a bar, where the harmony stays the same longer.
    for (int bar = p.tempo.barAt (from) + 1; p.tempo.barStart (bar) < to; ++bar) starts.insert (p.tempo.barStart (bar));
    std::vector<Tick> list (starts.begin(), starts.end());
    for (size_t i = 0; i < list.size(); ++i)
        out.push_back ({ list[i], i + 1 < list.size() ? list[i + 1] : to });
    return out;
}

int slotAt (const std::vector<Slot>& list, Tick at)
{
    for (size_t i = 0; i < list.size(); ++i) if (at < list[i].end) return (int) i;
    return -1;
}

Result apply (Project& p, const std::set<Id>& clips, const Slot& slot, const std::vector<int>& played)
{
    Result r;
    if (played.empty() || slot.end <= slot.start) return r;
    std::set<int> classes;
    for (int n : played) classes.insert (((n % 12) + 12) % 12);
    const auto chord = chordOf (played, p.scale, r.name);

    // What was there, for the audio: the MIDI's chord in the slot, else the harmony lane's, else the key.
    int before = -1;
    {
        std::vector<int> sounding;
        for (Id id : clips)
        {
            const auto* c = p.clip (id);
            if (! c || ! c->isMidi()) continue;
            const Tick base = c->start - c->offset;
            for (auto& g : noteselect::chords (c->midi))
            {
                const Tick at = base + c->midi.notes[g.front()].start;
                if (at < slot.start || at >= slot.end || g.size() < 2) continue;
                for (auto i : g) sounding.push_back (c->midi.notes[i].pitch);
                break;
            }
            if (! sounding.empty()) break;
        }
        if (sounding.size() >= 2) before = rootOfName (harmony::chordName (sounding, p.scale));
        if (before < 0)
            if (const auto* typed = chords::at (p, slot.start)) before = rootOfName (typed->name);
        if (before < 0)
            for (auto& span : harmony::chordsAlong (p, slot.start, slot.end))
                if ((before = rootOfName (span.name)) >= 0) break;
        if (before < 0) before = keyRoot (p.scale);
    }

    // MIDI: every note starting in the slot keeps its start, length and velocity; its
    // pitch takes the same part in the played chord as it had in the one there (root to
    // root, third to third, fifth to fifth, seventh to seventh), and a note that's no part
    // of it moves as the root moved. The notes keep their order, low to high, so a line
    // keeps its shape; an inversion played puts its bass on the lowest note.
    if (classes.size() >= 2)
    {
        struct Where { Id clip; Id note; };
        std::vector<Where> notes;
        std::vector<int> pitches;
        for (Id id : clips)
        {
            const auto* c = p.clip (id);
            if (! c || ! c->isMidi()) continue;
            const Tick base = c->start - c->offset;
            for (auto& n : c->midi.notes)
            {
                const Tick at = base + n.start;
                if (at < slot.start || at >= slot.end || at < c->start || at >= c->end()) continue;
                notes.push_back ({ id, n.id });
                pitches.push_back (n.pitch);
            }
        }
        if (! notes.empty())
        {
            // The chord there: the notes' own, else the harmony lane's.
            chords::Chord old;
            if (const auto name = harmony::chordName (pitches, p.scale); ! name.empty()) old = chords::parse (name);
            if (! old.valid()) if (const auto* typed = chords::at (p, slot.start)) old = chords::parse (typed->name);
            // Each chord's tones by their part: root, third (or a sus's 2nd or 4th), fifth, seventh (or sixth).
            auto parts = [] (const chords::Chord& c)
            {
                std::array<int, 4> out { -1, -1, -1, -1 };
                if (! c.valid()) return out;
                out[0] = c.root;
                auto has = [&] (int iv) { return std::find (c.intervals.begin(), c.intervals.end(), iv) != c.intervals.end(); };
                for (int iv : { 4, 3, 2, 5 }) if (has (iv)) { out[1] = (c.root + iv) % 12; break; }
                for (int iv : { 7, 6, 8 }) if (has (iv)) { out[2] = (c.root + iv) % 12; break; }
                for (int iv : { 10, 11, 9 }) if (has (iv)) { out[3] = (c.root + iv) % 12; break; }
                return out;
            };
            const auto from = parts (old), to = parts (chord);
            std::vector<int> toneClasses;
            for (int pc : to) if (pc >= 0) toneClasses.push_back (pc);
            const int shift = old.valid() ? nearest (chord.root - old.root) : 0;
            auto mapClass = [&] (int pc) -> int
            {
                for (int k = 0; k < 4; ++k)
                    if (from[(size_t) k] == pc)
                    {
                        if (to[(size_t) k] >= 0) return to[(size_t) k];
                        // A part the played chord hasn't (a seventh to a triad): its nearest tone.
                        int best = toneClasses.front(), d = 12;
                        for (int t : toneClasses) { const int dd = std::min ((pc - t + 12) % 12, (t - pc + 12) % 12); if (dd < d) { d = dd; best = t; } }
                        return best;
                    }
                if (old.valid()) return ((pc + shift) % 12 + 12) % 12;   // no part of it: moved as the root
                int best = toneClasses.front(), d = 12;                   // no chord known: the nearest tone
                for (int t : toneClasses) { const int dd = std::min ((pc - t + 12) % 12, (t - pc + 12) % 12); if (dd < d) { d = dd; best = t; } }
                return best;
            };
            // Each distinct pitch, low to high, to its new class nearest where it was, above the one below.
            std::set<int> distinct (pitches.begin(), pitches.end());
            std::map<int, int> newPitch;
            const int low = *std::min_element (played.begin(), played.end());
            const int playedBass = ((low % 12) + 12) % 12;
            int below = -1000;
            bool first = true;
            for (int pitch : distinct)
            {
                int pc = mapClass (((pitch % 12) + 12) % 12);
                if (first && playedBass != chord.root) pc = playedBass;   // an inversion's bass at the bottom
                first = false;
                int target = pitch + ((pc - pitch % 12) % 12 + 12) % 12;  // at or above
                if (target - pitch > 6) target -= 12;                     // or below, whichever is nearer
                while (target <= below) target += 12;
                newPitch[pitch] = std::clamp (target, 0, 127);
                below = target;
            }
            for (auto& w : notes)
                if (auto* c = p.clip (w.clip))
                    for (auto& n : c->midi.notes)
                        if (n.id == w.note) { n.pitch = newPitch[n.pitch]; ++r.midiNotes; }
            for (Id id : clips) if (auto* c = p.clip (id); c && c->isMidi()) edit::sortNotes (c->midi);
        }
    }

    // Audio: the piece over the slot transposed by how far the root moved.
    r.semitones = nearest (chord.root - before);
    std::vector<Id> audio;
    for (Id id : clips)
        if (const auto* c = p.clip (id); c && ! c->isMidi() && c->start < slot.end && c->end() > slot.start) audio.push_back (id);
    for (Id id : audio)
    {
        std::vector<Tick> cuts;
        {
            const auto* c = p.clip (id);
            if (slot.start > c->start) cuts.push_back (slot.start);
            if (slot.end < c->end()) cuts.push_back (slot.end);
        }
        // The clip and the pieces cut from it: the one inside the slot is transposed.
        auto pieces = tools::splitClipAt (p, id, cuts);
        pieces.push_back (id);
        for (Id piece : pieces)
        {
            auto* c = p.clip (piece);
            if (! c || c->isMidi() || c->start < slot.start || c->end() > slot.end) continue;
            c->audio.transpose = nearest ((int) std::lround (c->audio.transpose) + r.semitones);
            if (c->audio.warp == WarpMode::Off || c->audio.warp == WarpMode::Repitch) c->audio.warp = WarpMode::Spectral;
            ++r.audioPieces;
        }
    }

    // The played chord on the harmony lane, over the slot.
    if (! r.name.empty()) chords::type (p, slot.start, slot.end, r.name);
    return r;
}

//==============================================================================
namespace
{
// A chord's tones by their part: root, third (or a sus's second or fourth), fifth, seventh (or sixth).
std::array<int, 4> partsOf (const chords::Chord& c)
{
    std::array<int, 4> out { 0, -1, -1, -1 };
    const auto has = [&] (int iv) { return std::find (c.intervals.begin(), c.intervals.end(), iv) != c.intervals.end(); };
    for (int iv : { 4, 3, 2, 5 }) if (has (iv)) { out[1] = iv; break; }
    for (int iv : { 7, 6, 8 }) if (has (iv)) { out[2] = iv; break; }
    for (int iv : { 10, 11, 9 }) if (has (iv)) { out[3] = iv; break; }
    return out;
}
} // namespace

std::optional<std::array<int, 12>> movesBetween (const std::string& from, const std::string& to)
{
    const auto a = chords::parse (from), b = chords::parse (to);
    if (! a.valid() || ! b.valid()) return std::nullopt;
    const int shift = nearest (b.root - a.root);
    std::array<int, 12> by;
    by.fill (shift);
    const auto old = partsOf (a), now = partsOf (b);
    for (size_t k = 1; k < 4; ++k)
    {
        if (old[k] < 0) continue;
        int goes = now[k];
        if (goes < 0)
        {
            // A part the new chord hasn't: the nearest of its tones.
            goes = 0;
            int d = 12;
            for (int t : now) if (t >= 0) if (const int dd = std::abs (nearest (t - old[k])); dd < d) { d = dd; goes = t; }
        }
        by[(size_t) ((a.root + old[k]) % 12)] = shift + nearest (goes - old[k]);
    }
    return by;
}

Changed change (Project& p, const std::set<Id>& clips, const Slot& slot, const std::string& from, const std::string& to)
{
    Changed r;
    const auto by = movesBetween (from, to);
    if (! by || slot.end <= slot.start) return r;
    const auto a = chords::parse (from), b = chords::parse (to);
    const auto old = partsOf (a), now = partsOf (b);
    const auto pcOf = [] (int pitch) { return ((pitch % 12) + 12) % 12; };
    const int oldBass = a.bass >= 0 ? a.bass : a.root, newBass = b.bass >= 0 ? b.bass : b.root;
    // Played by hand, a chord's notes can come a little before its beat.
    constexpr Tick early = PPQ / 8;

    for (Id id : clips)
    {
        auto* c = p.clip (id);
        if (! c || c->muted || c->locked || c->start >= slot.end || c->end() <= slot.start) continue;
        std::vector<Id> pieces { id };
        // Audio, and what goes round and round, is cut at the edges: only this stretch of it changes.
        if (! c->isMidi() || c->loopLength > 0)
        {
            std::vector<Tick> cuts;
            if (slot.start > c->start) cuts.push_back (slot.start);
            if (slot.end < c->end()) cuts.push_back (slot.end);
            for (Id piece : tools::splitClipAt (p, id, cuts)) if (piece != id) pieces.push_back (piece);
        }
        for (Id piece : pieces)
        {
            c = p.clip (piece);
            if (! c) continue;
            if (! c->isMidi())
            {
                if (c->start < slot.start || c->end() > slot.end) continue;
                if (std::all_of (by->begin(), by->end(), [&] (int x) { return x == (*by)[0]; }))
                {
                    if ((*by)[0] == 0) continue;
                    c->audio.transpose += (*by)[0];
                    if (c->audio.warp == WarpMode::Off || c->audio.warp == WarpMode::Repitch) c->audio.warp = WarpMode::Spectral;
                    ++r.transposed;
                }
                else r.audio.push_back ({ piece, *by });
                continue;
            }
            const Tick base = c->start - c->offset, content = c->loopLength;
            if (content > 0 && (c->start < slot.start || c->end() > slot.end)) continue;
            const auto sounds = [&] (const Note& n)
            {
                if (n.channel == 9 || n.from == NoteFrom::Drums || n.from == NoteFrom::Euclid) return false;
                if (content > 0) return n.start < content;   // cut above, so all of it is in the stretch
                const Tick at = base + n.start;
                return at >= slot.start - early && at < slot.end - early && at < c->end() && at + n.length > c->start;
            };
            auto& notes = c->midi.notes;
            std::vector<size_t> mine;
            for (size_t i = 0; i < notes.size(); ++i) if (sounds (notes[i])) mine.push_back (i);
            std::vector<int> goes (notes.size());
            for (size_t i : mine)
            {
                goes[i] = notes[i].pitch + (*by)[(size_t) pcOf (notes[i].pitch)];
                if (oldBass == a.root && newBass == b.root) continue;
                // The bass: what's lowest while it sounds.
                const bool lowest = std::none_of (mine.begin(), mine.end(), [&] (size_t o)
                    { return notes[o].pitch < notes[i].pitch && notes[o].start < notes[i].end() && notes[o].end() > notes[i].start; });
                if (lowest && pcOf (notes[i].pitch) == oldBass) goes[i] = notes[i].pitch + nearest (newBass - oldBass);
            }
            // A seventh the old chord hadn't: a root doubled at the top becomes it, or it's added, wherever three or more are struck together.
            std::vector<Note> added;
            if (old[3] < 0 && now[3] >= 0)
                for (size_t k = 0; k < mine.size();)
                {
                    std::vector<size_t> together;
                    const Tick first = notes[mine[k]].start;
                    while (k < mine.size() && notes[mine[k]].start - first < PPQ / 16) together.push_back (mine[k++]);
                    if (together.size() < 3) continue;
                    std::sort (together.begin(), together.end(), [&] (size_t x, size_t y) { return goes[x] < goes[y]; });
                    const int seventh = (b.root + now[3]) % 12;
                    const auto roots = std::count_if (together.begin(), together.end(), [&] (size_t x) { return pcOf (goes[x]) == b.root; });
                    const size_t top = together.back();
                    if (roots > 1 && pcOf (goes[top]) == b.root) goes[top] += nearest (seventh - b.root);
                    else
                    {
                        Note n = notes[top];
                        n.pitch = goes[top] + ((seventh - pcOf (goes[top])) % 12 + 12) % 12;
                        n.id = p.newId();
                        if (n.pitch <= 127) added.push_back (n);
                    }
                }
            for (size_t i : mine) if (goes[i] != notes[i].pitch) { notes[i].pitch = std::clamp (goes[i], 0, 127); ++r.midiNotes; }
            r.midiNotes += (int) added.size();
            notes.insert (notes.end(), added.begin(), added.end());
            // Two that met on one pitch are one.
            edit::sortNotes (c->midi);
            for (size_t i = 0; i < notes.size(); ++i)
                for (size_t j = i + 1; j < notes.size() && notes[j].start == notes[i].start;)
                    if (notes[j].pitch == notes[i].pitch && notes[j].channel == notes[i].channel && sounds (notes[j])) { notes[i].length = std::max (notes[i].length, notes[j].length); notes.erase (notes.begin() + (std::ptrdiff_t) j); }
                    else ++j;
        }
    }
    chords::type (p, slot.start, slot.end, to);
    return r;
}

} // namespace kal::playchords
