#include "PlayedChords.h"

#include "Chords.h"
#include "Edit.h"
#include "Harmony.h"
#include "NoteSelect.h"
#include "ScaleModel.h"
#include "Toolbox.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace kal::playchords
{

namespace
{
// The starts of the clips' chords (two pitches at least) in [from, to), song ticks.
std::set<Tick> chordStarts (const Project& p, const std::set<Id>& clips, Tick from, Tick to)
{
    std::set<Tick> out;
    for (Id id : clips)
    {
        const auto* c = p.clip (id);
        if (! c || ! c->isMidi()) continue;
        const Tick base = c->start - c->offset;
        for (auto& g : noteselect::chords (c->midi))
        {
            std::set<int> pitches;
            for (auto i : g) pitches.insert (c->midi.notes[i].pitch);
            if (pitches.size() < 2) continue;
            const Tick at = base + c->midi.notes[g.front()].start;
            if (at >= from && at < to && at >= c->start && at < c->end()) out.insert (at);
        }
    }
    return out;
}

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
    std::vector<Tick> starts;
    for (auto t : chordStarts (p, clips, from, to)) starts.push_back (t);
    if (starts.empty())
        // The chords typed on the harmony lane over the range, one slot each.
        for (auto& region : p.chords)
            if (region.end > from && region.start < to) starts.push_back (std::max (from, region.start));
    if (starts.empty())
    {
        // The chords heard there, one slot each change.
        std::string last;
        for (auto& span : harmony::chordsAlong (p, from, to))
        {
            if (span.name.empty() || span.name == last) { if (span.name.empty()) last.clear(); continue; }
            last = span.name;
            starts.push_back (std::max (from, span.start));
        }
    }
    if (starts.empty())
        for (int bar = p.tempo.barAt (from); p.tempo.barStart (bar) < to; ++bar)
            starts.push_back (std::max (from, p.tempo.barStart (bar)));
    std::sort (starts.begin(), starts.end());
    starts.erase (std::unique (starts.begin(), starts.end()), starts.end());
    for (size_t i = 0; i < starts.size(); ++i)
        out.push_back ({ starts[i], i + 1 < starts.size() ? starts[i + 1] : to });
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

    // MIDI: each chord starting in the slot fitted to the played one.
    if (classes.size() >= 2)
    {
        chords::Chord fit = chord;
        const int low = *std::min_element (played.begin(), played.end());
        fit.bass = ((low % 12) + 12) % 12 != chord.root ? ((low % 12) + 12) % 12 : -1;   // an inversion: its bass at the bottom
        for (Id id : clips)
        {
            auto* c = p.clip (id);
            if (! c || ! c->isMidi()) continue;
            const Tick base = c->start - c->offset;
            std::vector<std::vector<Id>> groups;
            for (auto& g : noteselect::chords (c->midi))
            {
                const Tick at = base + c->midi.notes[g.front()].start;
                if (at < slot.start || at >= slot.end || at < c->start || at >= c->end()) continue;
                std::set<int> pitches;
                for (auto i : g) pitches.insert (c->midi.notes[i].pitch);
                if (pitches.size() < 2) continue;
                std::vector<Id> ids;
                for (auto i : g) ids.push_back (c->midi.notes[i].id);
                groups.push_back (ids);
            }
            for (auto& ids : groups)
            {
                std::vector<Note*> order;
                for (auto& n : c->midi.notes) if (std::find (ids.begin(), ids.end(), n.id) != ids.end()) order.push_back (&n);
                std::stable_sort (order.begin(), order.end(), [] (const Note* a, const Note* b) { return a->pitch < b->pitch; });
                std::vector<int> pitches;
                for (auto* n : order) pitches.push_back (n->pitch);
                const auto voiced = chords::fitTo (pitches, fit);
                if (voiced == pitches) { ++r.midiChords; continue; }
                std::set<Id> drop;
                for (size_t k = 0; k < order.size(); ++k)
                {
                    if (k < voiced.size()) order[k]->pitch = voiced[k];
                    else drop.insert (order[k]->id);
                }
                if (! drop.empty()) edit::removeNotes (p, id, drop);
                edit::sortNotes (c->midi);
                ++r.midiChords;
            }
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

} // namespace kal::playchords
