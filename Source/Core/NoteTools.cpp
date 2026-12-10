#include "NoteTools.h"

#include "Chords.h"
#include "Edit.h"
#include "Harmony.h"
#include "NoteSelect.h"

#include <algorithm>
#include <cctype>
#include <limits>

namespace kal::notetools
{

std::vector<SongNote> songNotes (const Track& t)
{
    std::vector<SongNote> out;
    for (const auto& c : t.clips())
    {
        if (! c.isMidi() || c.muted) continue;
        const Tick content = c.loopLength > 0 ? c.loopLength : std::numeric_limits<Tick>::max() / 4;
        for (Tick base = c.start - c.offset; base < c.end(); base += content)
            for (const auto& n : c.midi.notes)
            {
                if (n.muted || (c.loopLength > 0 && n.start >= c.loopLength)) continue;
                Tick a = base + n.start, b = a + n.length;
                if (a < c.start || a >= c.end()) continue;
                b = std::min (b, c.end());
                if (c.loopLength > 0) b = std::min (b, base + c.loopLength);
                if (b <= a) continue;
                SongNote s { n, c.id };
                s.note.start = a;
                s.note.length = b - a;
                out.push_back (s);
            }
    }
    std::stable_sort (out.begin(), out.end(), [] (const SongNote& a, const SongNote& b) { return a.note.start < b.note.start; });
    return out;
}

std::set<Id> doubleAtOctave (Project& p, Id clipId, const std::set<Id>& notes, int octaves)
{
    std::set<Id> made;
    auto* c = p.clip (clipId);
    if (! c || ! c->isMidi() || octaves == 0) return made;
    std::vector<Note> copies;
    for (auto& n : c->midi.notes)
    {
        if (! notes.count (n.id)) continue;
        const int pitch = n.pitch + 12 * octaves;
        if (pitch < 0 || pitch > 127) continue;
        const bool there = std::any_of (c->midi.notes.begin(), c->midi.notes.end(), [&] (const Note& o)
        {
            return o.pitch == pitch && std::abs (o.start - n.start) <= PPQ / 32;
        });
        if (there) continue;
        Note x = n;
        x.pitch = pitch;
        copies.push_back (x);
    }
    for (auto& x : copies) made.insert (edit::addNote (p, clipId, x));
    return made;
}

int removeDuplicates (Project& p, Id clipId, const std::set<Id>& among, Tick together)
{
    auto* c = p.clip (clipId);
    if (! c || ! c->isMidi()) return 0;
    auto& ns = c->midi.notes;
    std::set<Id> gone;
    for (size_t i = 0; i < ns.size(); ++i)
    {
        if (gone.count (ns[i].id) || (! among.empty() && ! among.count (ns[i].id))) continue;
        for (size_t j = i + 1; j < ns.size(); ++j)
        {
            if (ns[j].start - ns[i].start > together) break;   // sorted by start
            if (gone.count (ns[j].id) || ns[j].pitch != ns[i].pitch || (! among.empty() && ! among.count (ns[j].id))) continue;
            // One note: the longest, as loud as the loudest.
            ns[i].length = std::max (ns[i].length, ns[j].end() - ns[i].start);
            ns[i].velocity = std::max (ns[i].velocity, ns[j].velocity);
            gone.insert (ns[j].id);
        }
    }
    if (gone.empty()) return 0;
    ns.erase (std::remove_if (ns.begin(), ns.end(), [&] (const Note& n) { return gone.count (n.id) > 0; }), ns.end());
    return (int) gone.size();
}

std::vector<std::string> numberedNames (const std::string& base, int count)
{
    std::vector<std::string> out;
    if (count <= 0) return out;
    std::string stem = base;
    while (! stem.empty() && std::isspace ((unsigned char) stem.back())) stem.pop_back();
    if (count == 1) { out.push_back (stem); return out; }
    // Counting on from a number it ends with.
    int first = 1;
    size_t digits = stem.size();
    while (digits > 0 && std::isdigit ((unsigned char) stem[digits - 1])) --digits;
    if (digits < stem.size() && digits > 0 && stem[digits - 1] == ' ')
    {
        first = std::stoi (stem.substr (digits));
        stem = stem.substr (0, digits - 1);
    }
    for (int i = 0; i < count; ++i) out.push_back (stem + " " + std::to_string (first + i));
    return out;
}

std::string chordTone (int pitch, int root, const std::vector<int>& chord)
{
    std::set<int> pcs;
    for (int x : chord) pcs.insert (((x % 12) + 12) % 12);
    auto has = [&] (int interval) { return pcs.count ((root + interval) % 12) > 0; };
    const int i = (((pitch % 12) + 12) % 12 - root + 12) % 12;
    const bool major3 = has (4), minor3 = has (3), fifth = has (7), seventh = has (10) || has (11);
    switch (i)
    {
        case 0:  return "R";
        case 1:  return "b9";
        case 2:  return "9";
        case 3:  return major3 ? "#9" : "b3";
        case 4:  return "3";
        case 5:  return "11";
        case 6:  return fifth ? "#11" : "b5";
        case 7:  return "5";
        case 8:  return fifth ? "b13" : "#5";
        case 9:  return minor3 && has (6) && ! seventh ? "bb7" : seventh ? "13" : "6";
        case 10: return "b7";
        case 11: return "7";
    }
    return {};
}

std::vector<int> chordAt (const Project& p, Tick t)
{
    for (auto& r : p.chords)
        if (t >= r.start && t < r.end)
        {
            const auto c = chords::parse (r.name);
            if (c.valid()) return chords::voice (c, 60, 0);
        }
    return harmony::soundingAt (p, t);
}

std::map<Id, std::string> chordTones (const Project& p, Id clipId)
{
    std::map<Id, std::string> out;
    const Track* owner = nullptr;
    const auto* c = p.clip (clipId, &owner);
    if (! c || ! c->isMidi() || ! owner || harmony::isDrumTrack (*owner)) return out;
    const Tick base = c->start - c->offset;
    for (auto& n : c->midi.notes)
    {
        const Tick at = base + n.start;
        // What sounds when it starts, itself included; a typed chord says it outright.
        auto chord = chordAt (p, at);
        int root = -1;
        for (auto& r : p.chords)
            if (at >= r.start && at < r.end)
                if (const auto parsed = chords::parse (r.name); parsed.valid()) root = parsed.root;
        if (root < 0)
        {
            chord.push_back (n.pitch);
            root = noteselect::rootOf (chord);
        }
        if (root < 0) continue;
        out[n.id] = chordTone (n.pitch, root, chord);
    }
    return out;
}

//==============================================================================
namespace
{
struct Known { const char* name; int low, high; };

// Sounding ranges, as the orchestration books give them (middle C is 60).
// Longer names first, so "Bass Clarinet" isn't taken for a clarinet.
const Known instruments[] {
    { "contrabass clarinet", 22, 65 }, { "bass clarinet", 34, 77 }, { "alto clarinet", 43, 84 },
    { "contrabassoon", 22, 53 }, { "contra bassoon", 22, 53 }, { "bassoon", 34, 75 },
    { "piccolo trumpet", 61, 88 }, { "bass trumpet", 40, 69 }, { "trumpet", 54, 82 }, { "cornet", 52, 82 }, { "flugelhorn", 52, 79 },
    { "bass trombone", 34, 67 }, { "contrabass trombone", 28, 62 }, { "trombone", 40, 72 },
    { "english horn", 52, 84 }, { "cor anglais", 52, 84 }, { "wagner tuba", 34, 74 }, { "french horn", 34, 77 }, { "horn", 34, 77 },
    { "cimbasso", 28, 63 }, { "euphonium", 34, 70 }, { "tuba", 26, 65 },
    { "alto flute", 55, 91 }, { "bass flute", 48, 84 }, { "piccolo", 74, 108 }, { "flute", 60, 96 },
    { "oboe d'amore", 56, 84 }, { "oboe", 58, 91 }, { "clarinet", 50, 94 },
    { "soprano sax", 56, 87 }, { "alto sax", 49, 80 }, { "tenor sax", 44, 75 }, { "baritone sax", 36, 68 },
    { "double bass", 28, 67 }, { "contrabass", 28, 67 }, { "string bass", 28, 67 }, { "basses", 28, 67 },
    { "violoncello", 36, 81 }, { "cello", 36, 81 }, { "viola", 48, 91 }, { "violin", 55, 103 },
    { "bass guitar", 28, 67 }, { "electric bass", 28, 67 }, { "guitar", 40, 88 }, { "mandolin", 55, 88 }, { "banjo", 48, 84 },
    { "harp", 23, 103 }, { "celesta", 60, 108 }, { "celeste", 60, 108 }, { "glockenspiel", 79, 108 }, { "xylophone", 65, 108 },
    { "marimba", 45, 96 }, { "vibraphone", 53, 89 }, { "tubular bells", 60, 77 }, { "crotales", 84, 108 },
    { "timpani", 40, 57 }, { "harpsichord", 29, 89 }, { "organ", 24, 96 }, { "piano", 21, 108 },
    { "soprano", 60, 84 }, { "mezzo", 57, 81 }, { "alto", 53, 77 }, { "contralto", 53, 77 }, { "tenor", 48, 72 },
    { "baritone", 43, 67 }, { "bass voice", 40, 64 }, { "choir", 40, 84 },
};

// Shorthands, as whole words.
const std::pair<const char*, const char*> shorthands[] {
    { "vln", "violin" }, { "vlns", "violin" }, { "vn", "violin" }, { "vl", "violin" }, { "vla", "viola" }, { "vlas", "viola" },
    { "vc", "cello" }, { "vcs", "cello" }, { "vcl", "cello" }, { "celli", "cello" }, { "cb", "contrabass" }, { "kb", "contrabass" }, { "db", "double bass" },
    { "fl", "flute" }, { "picc", "piccolo" }, { "ob", "oboe" }, { "eh", "english horn" }, { "cl", "clarinet" }, { "bcl", "bass clarinet" },
    { "bsn", "bassoon" }, { "fg", "bassoon" }, { "cbsn", "contrabassoon" }, { "hn", "horn" }, { "hns", "horn" }, { "cor", "horn" },
    { "tpt", "trumpet" }, { "tpts", "trumpet" }, { "tp", "trumpet" }, { "tbn", "trombone" }, { "tbns", "trombone" }, { "btbn", "bass trombone" },
    { "tba", "tuba" }, { "timp", "timpani" }, { "glock", "glockenspiel" }, { "xylo", "xylophone" }, { "vib", "vibraphone" }, { "vibes", "vibraphone" },
};

std::string lower (std::string s)
{
    for (auto& ch : s) ch = (char) std::tolower ((unsigned char) ch);
    return s;
}

std::vector<std::string> words (const std::string& s)
{
    std::vector<std::string> out;
    std::string w;
    for (char ch : s)
    {
        if (std::isalnum ((unsigned char) ch) || ch == '\'') w += ch;
        else if (! w.empty()) { out.push_back (w); w.clear(); }
    }
    if (! w.empty()) out.push_back (w);
    return out;
}

// Whether `name` holds `what` as whole words (a plural "s" or "es" allowed on the last).
bool holds (const std::vector<std::string>& name, const std::string& what)
{
    const auto want = words (what);
    if (want.empty() || want.size() > name.size()) return false;
    for (size_t i = 0; i + want.size() <= name.size(); ++i)
    {
        bool ok = true;
        for (size_t k = 0; k < want.size() && ok; ++k)
        {
            const auto& w = name[i + k];
            const auto& x = want[k];
            const bool last = k + 1 == want.size();
            ok = w == x || (last && (w == x + "s" || w == x + "es" || (x.size() > 1 && x.back() == 'o' && w == x.substr (0, x.size() - 1) + "i")));
        }
        if (ok) return true;
    }
    return false;
}
} // namespace

std::string instrumentIn (const std::string& name)
{
    auto w = words (lower (name));
    for (auto& word : w)
        for (auto& [s, full] : shorthands)
            if (word == s) word = full;
    // A shorthand can expand to two words ("bass clarinet"): read them again as words.
    std::string joined;
    for (auto& word : w) joined += word + " ";
    w = words (joined);
    for (auto& k : instruments)
        if (holds (w, k.name)) return k.name;
    return {};
}

PlayRange rangeFor (const std::string& name)
{
    const auto found = instrumentIn (name);
    for (auto& k : instruments)
        if (found == k.name) return { k.low, k.high };
    return {};
}

PlayRange rangeOf (const Track& t)
{
    if (t.rangeLow >= 0 && t.rangeHigh >= t.rangeLow) return { t.rangeLow, t.rangeHigh };
    return rangeFor (t.name);
}

std::vector<Doubler> doublers (const Project& p, int pitch, Tick from, Tick to, Id except)
{
    std::vector<Doubler> out;
    if (to <= from) to = from + 1;
    for (auto& t : p.tracks)
    {
        if (t.id == except || ! t.holdsClips() || harmony::isDrumTrack (t)) continue;
        bool any = false, exact = false;
        for (auto& s : songNotes (t))
        {
            if (s.note.start >= to) break;
            if (s.note.end() <= from || (s.note.pitch - pitch) % 12 != 0) continue;
            any = true;
            exact = exact || s.note.pitch == pitch;
        }
        if (any) out.push_back ({ t.id, exact });
    }
    return out;
}

int giveTo (Project& p, Id clipId, const std::set<Id>& noteIds, const std::vector<Id>& tracks, bool move)
{
    const Track* owner = nullptr;
    const auto* source = p.clip (clipId, &owner);
    if (! source || ! source->isMidi() || ! owner || noteIds.empty()) return 0;
    const Id ownerId = owner->id;
    // The notes as they are in the song.
    const Tick base = source->start - source->offset;
    std::vector<Note> notes;
    for (auto& n : source->midi.notes)
        if (noteIds.count (n.id))
        {
            Note x = n;
            x.start += base;                      // song ticks for now
            x.articulation = 0;                   // the source track's map's
            x.run = 0;                            // the source clip's
            notes.push_back (x);
        }
    if (notes.empty()) return 0;
    Tick first = std::numeric_limits<Tick>::max(), last = 0;
    for (auto& n : notes) { first = std::min (first, n.start); last = std::max (last, n.start + n.length); }
    int given = 0;
    for (Id trackId : tracks)
    {
        const auto* t = p.track (trackId);
        if (! t || trackId == ownerId || t->kind != TrackKind::Track) continue;
        // The track's clip holding each note's start (not a looped one), or one made for those left.
        auto holding = [&] (Tick at) -> Id
        {
            for (auto& c : p.track (trackId)->clips())
                if (c.isMidi() && c.loopLength == 0 && at >= c.start && at < c.end()) return c.id;
            return 0;
        };
        Id made = 0;
        for (auto n : notes)
        {
            Id into = holding (n.start);
            if (into == 0)
            {
                if (made == 0)
                {
                    const Tick from = p.tempo.barStart (p.tempo.barAt (first));
                    const Tick to = p.tempo.barStart (p.tempo.barAt (std::max (first, last - 1)) + 1);
                    made = edit::addMidiClip (p, trackId, from, std::max<Tick> (PPQ, to - from));
                }
                into = made;
            }
            auto* c = p.clip (into);
            if (! c) continue;
            // Lengthened to hold the note when it runs past the clip's end.
            if (n.start + n.length > c->end()) c->length = n.start + n.length - c->start;
            n.start -= c->start - c->offset;
            n.id = 0;
            if (edit::addNote (p, into, n) != 0) ++given;
        }
    }
    if (move && given > 0) edit::removeNotes (p, clipId, noteIds);
    return given;
}

} // namespace kal::notetools
