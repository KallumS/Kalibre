#include "Chords.h"

#include "Edit.h"
#include "NoteSelect.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <map>

namespace kal::chords
{

namespace
{
int letterPc (char ch)
{
    switch (std::toupper ((unsigned char) ch))
    {
        case 'C': return 0; case 'D': return 2; case 'E': return 4; case 'F': return 5;
        case 'G': return 7; case 'A': return 9; case 'B': return 11;
        default: return -1;
    }
}

// The flat and sharp signs, as ASCII.
std::string plain (const std::string& s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s.compare (i, 3, "\xe2\x99\xad") == 0) { out += 'b'; i += 2; }        // ♭
        else if (s.compare (i, 3, "\xe2\x99\xaf") == 0) { out += '#'; i += 2; }   // ♯
        else if (s.compare (i, 2, "\xc3\xb8") == 0) { out += "m7b5"; i += 1; }    // ø
        else if (s.compare (i, 2, "\xc2\xb0") == 0) { out += "dim"; i += 1; }     // °
        else if (s.compare (i, 3, "\xe2\x96\xb3") == 0) { out += "maj"; i += 2; } // △
        else if (s[i] != ' ') out += s[i];
    }
    return out;
}

// A note name at the start of `s`; its pitch class, and how much was read.
int readNote (const std::string& s, size_t& used)
{
    used = 0;
    if (s.empty()) return -1;
    int pc = letterPc (s[0]);
    if (pc < 0) return -1;
    used = 1;
    while (used < s.size() && (s[used] == '#' || s[used] == 'b'))
    {
        // "Bb" is B flat, but "Cb5" no chord: a b followed by a number is a flat fifth only after a quality.
        pc += s[used] == '#' ? 1 : -1;
        ++used;
    }
    return ((pc % 12) + 12) % 12;
}

bool startsWith (const std::string& s, size_t at, const char* what)
{
    const std::string w (what);
    return s.compare (at, w.size(), w) == 0;
}
} // namespace

Chord parse (const std::string& text)
{
    Chord c;
    auto s = plain (text);
    if (s.empty()) return c;
    // The bass after a slash.
    if (const auto slash = s.find ('/'); slash != std::string::npos)
    {
        size_t used = 0;
        const int bass = readNote (s.substr (slash + 1), used);
        if (bass < 0 || used != s.size() - slash - 1) return c;
        c.bass = bass;
        s = s.substr (0, slash);
    }
    size_t used = 0;
    const int root = readNote (s, used);
    if (root < 0) return {};
    std::string q = s.substr (used);
    std::set<int> iv { 0 };
    int third = 4, fifth = 7;
    bool hasThird = true;
    int seventh = -1;                 // 10 or 11
    std::set<int> extra;
    size_t i = 0;
    auto take = [&] (const char* w) { if (startsWith (q, i, w)) { i += std::string (w).size(); return true; } return false; };

    // The quality.
    if (take ("maj") || take ("Maj") || take ("MA") || take ("M") )
    {
        // "Cmaj" alone is major; "Cmaj7", "CM9" a major seventh and beyond.
        if (i < q.size() && std::isdigit ((unsigned char) q[i]))
        {
            const int n = std::atoi (q.c_str() + i);
            while (i < q.size() && std::isdigit ((unsigned char) q[i])) ++i;
            if (n == 7 || n == 9 || n == 11 || n == 13) seventh = 11;
            if (n >= 9) extra.insert (14);
            if (n >= 11) extra.insert (17);
            if (n >= 13) extra.insert (21);
        }
    }
    else if (take ("min") || take ("mi") || take ("-") || take ("m"))
    {
        third = 3;
        if (take ("maj") || take ("M") || take ("Δ")) seventh = 11;
    }
    else if (take ("dim")) { third = 3; fifth = 6; if (take ("7")) seventh = 9; }
    else if (take ("aug") || take ("+")) fifth = 8;
    // Numbers: 5 (power chord), 6, 7, 9, 11, 13.
    if (i < q.size() && std::isdigit ((unsigned char) q[i]))
    {
        const int n = std::atoi (q.c_str() + i);
        while (i < q.size() && std::isdigit ((unsigned char) q[i])) ++i;
        switch (n)
        {
            case 5: hasThird = false; break;
            case 6: extra.insert (9); break;
            case 7: if (seventh < 0) seventh = 10; break;
            case 9: if (seventh < 0) seventh = 10; extra.insert (14); break;
            case 11: if (seventh < 0) seventh = 10; extra.insert (14); extra.insert (17); break;
            case 13: if (seventh < 0) seventh = 10; extra.insert (14); extra.insert (21); break;
            default: return {};
        }
    }
    // Then alterations and additions, in any order.
    while (i < q.size())
    {
        if (take ("sus2")) { third = 2; continue; }
        if (take ("sus4") || take ("sus")) { third = 5; continue; }
        if (take ("add")) { const int n = std::atoi (q.c_str() + i); while (i < q.size() && std::isdigit ((unsigned char) q[i])) ++i;
                            if (n == 2 || n == 9) extra.insert (14); else if (n == 4 || n == 11) extra.insert (17); else if (n == 6 || n == 13) extra.insert (21); else return {}; continue; }
        if (q[i] == 'b' || q[i] == '#' || q[i] == '(' || q[i] == ')' || q[i] == ',')
        {
            if (q[i] == '(' || q[i] == ')' || q[i] == ',') { ++i; continue; }
            const int sign = q[i] == '#' ? 1 : -1;
            ++i;
            const int n = std::atoi (q.c_str() + i);
            if (i >= q.size() || ! std::isdigit ((unsigned char) q[i])) return {};
            while (i < q.size() && std::isdigit ((unsigned char) q[i])) ++i;
            if (n == 5) fifth = 7 + sign;
            else if (n == 9) extra.insert (14 + sign);
            else if (n == 11) extra.insert (17 + sign);
            else if (n == 13) extra.insert (21 + sign);
            else return {};
            if (seventh < 0 && n > 7) seventh = 10;
            continue;
        }
        if (take ("alt")) { if (seventh < 0) seventh = 10; extra.insert (13); extra.insert (15); fifth = 6; continue; }
        if (take ("no3")) { hasThird = false; continue; }
        return {};   // something that isn't a chord
    }
    if (hasThird) iv.insert (third);
    iv.insert (fifth);
    if (seventh >= 0) iv.insert (seventh);
    for (int e : extra) iv.insert (e);
    c.root = root;
    c.intervals.assign (iv.begin(), iv.end());
    return c;
}

std::vector<int> pitchClasses (const Chord& c)
{
    std::vector<int> out;
    if (! c.valid()) return out;
    for (int i : c.intervals)
    {
        const int pc = (c.root + i) % 12;
        if (std::find (out.begin(), out.end(), pc) == out.end()) out.push_back (pc);
    }
    if (c.bass >= 0 && std::find (out.begin(), out.end(), c.bass) == out.end()) out.push_back (c.bass);
    return out;
}

std::vector<int> voice (const Chord& c, int around, int notes)
{
    std::vector<int> out;
    if (! c.valid()) return out;
    int base = around - ((around - c.root) % 12 + 12) % 12;   // the root at or below `around`
    if (c.bass >= 0 && c.bass != c.root) out.push_back (base - 12 + ((c.bass - c.root + 12) % 12));
    for (int i : c.intervals) out.push_back (base + i);
    if (notes > 0)
    {
        while ((int) out.size() > notes) out.pop_back();
        for (size_t k = 0; (int) out.size() < notes; ++k) out.push_back (out[k] + 12);
    }
    std::sort (out.begin(), out.end());
    return out;
}

std::vector<int> invertUp (std::vector<int> v)
{
    std::sort (v.begin(), v.end());
    if (v.size() < 2 || v.front() + 12 > 127) return v;
    v.front() += 12;
    while (std::count (v.begin(), v.end(), v.front()) > 1 && v.front() + 12 <= 127) v.front() += 12;
    std::sort (v.begin(), v.end());
    return v;
}

std::vector<int> invertDown (std::vector<int> v)
{
    std::sort (v.begin(), v.end());
    if (v.size() < 2 || v.back() - 12 < 0) return v;
    v.back() -= 12;
    while (std::count (v.begin(), v.end(), v.back()) > 1 && v.back() - 12 >= 0) v.back() -= 12;
    std::sort (v.begin(), v.end());
    return v;
}

std::vector<int> close (std::vector<int> v)
{
    std::sort (v.begin(), v.end());
    if (v.size() < 2) return v;
    const int bass = v.front();
    for (size_t i = 1; i < v.size(); ++i)
    {
        int x = bass + ((v[i] - bass) % 12 + 12) % 12;
        if (x == bass) x += 12;   // a doubled bass an octave up
        v[i] = x;
    }
    std::sort (v.begin(), v.end());
    return v;
}

std::vector<int> open (std::vector<int> v)
{
    std::sort (v.begin(), v.end());
    if (v.size() < 3) return v;
    if (v.size() == 3)
    {
        // Three notes: the middle one up an octave.
        if (v[1] + 12 <= 127) v[1] += 12;
    }
    else if (v[v.size() - 2] - 12 >= 0) v[v.size() - 2] -= 12;   // drop 2
    std::sort (v.begin(), v.end());
    return v;
}

std::vector<int> fitTo (std::vector<int> v, const Chord& c)
{
    const auto pcs = pitchClasses (c);
    if (pcs.empty() || v.empty()) return v;
    std::sort (v.begin(), v.end());
    auto nearestOf = [] (int pitch, int pc)
    {
        const int up = (pc - pitch % 12 + 12) % 12, down = (pitch % 12 - pc + 12) % 12;
        return down <= up ? pitch - down : pitch + up;   // a tie goes down
    };
    auto nearest = [&] (int pitch)
    {
        int best = pitch, dist = INT_MAX;
        for (int pc : pcs)
        {
            const int x = nearestOf (pitch, pc);
            if (std::abs (x - pitch) < dist) { dist = std::abs (x - pitch); best = x; }
        }
        return best;
    };
    std::vector<int> out;
    for (int p : v) out.push_back (std::clamp (nearest (p), 0, 127));
    // Every tone covered where there are notes enough: a note doubling another moves to
    // the nearest missing tone, the lowest kept.
    if (out.size() >= pcs.size())
    {
        for (int pass = 0; pass < (int) pcs.size(); ++pass)
        {
            std::map<int, int> counts;
            for (int p : out) counts[p % 12]++;
            int missing = -1;
            for (int pc : pcs) if (! counts.count (pc)) { missing = pc; break; }
            if (missing < 0) break;
            // The doubled note nearest the missing tone, never the lowest.
            int best = -1, dist = INT_MAX;
            for (size_t i = 1; i < out.size(); ++i)
                if (counts[out[i] % 12] > 1)
                {
                    const int x = nearestOf (out[i], missing);
                    if (std::abs (x - out[i]) < dist) { dist = std::abs (x - out[i]); best = (int) i; }
                }
            if (best < 0) break;
            out[(size_t) best] = nearestOf (out[(size_t) best], missing);
        }
    }
    std::sort (out.begin(), out.end());
    // A slash chord's bass goes to the bottom when it's there to move.
    const int wantBass = c.bass;
    if (wantBass >= 0 && out[0] % 12 != wantBass)
        for (size_t i = 1; i < out.size(); ++i)
            if (out[i] % 12 == wantBass && out[i] - 12 * ((out[i] - out[0]) / 12 + 1) >= 0)
            {
                int x = out[i];
                while (x > out[0]) x -= 12;
                if (x < 0) break;
                out[i] = x;
                break;
            }
    std::sort (out.begin(), out.end());
    out.erase (std::unique (out.begin(), out.end()), out.end());
    return out;
}

std::vector<int> leadFrom (const std::vector<int>& previous, std::vector<int> next)
{
    std::sort (next.begin(), next.end());
    if (previous.empty() || next.empty()) return next;
    auto prev = previous;
    std::sort (prev.begin(), prev.end());
    // Where each voice of the next chord comes from: the voice in the same place of
    // the chord before (the same voice when they have as many).
    std::vector<int> targets;
    for (size_t i = 0; i < next.size(); ++i)
    {
        const double place = next.size() == 1 ? 0.0 : (double) i / (double) (next.size() - 1);
        targets.push_back (prev[(size_t) std::lround (place * (double) (prev.size() - 1))]);
    }
    // Each target gets one of the next chord's notes (its pitch class, in the octave
    // nearest the target): of every way to share them out, the one that moves least.
    auto nearestTo = [] (int target, int pc)
    {
        int x = target + (pc - target % 12 + 12) % 12;   // at or above the target
        if (x - target > 6) x -= 12;
        return std::clamp (x, 0, 127);
    };
    std::vector<int> classes;
    for (int x : next) classes.push_back (x % 12);
    std::vector<size_t> order (classes.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::vector<int> best;
    int bestCost = INT_MAX;
    int tries = 0;
    do
    {
        std::vector<int> voiced;
        int cost = 0;
        for (size_t i = 0; i < targets.size(); ++i)
        {
            const int x = nearestTo (targets[i], classes[order[i]]);
            cost += std::abs (x - targets[i]);
            voiced.push_back (x);
        }
        if (cost < bestCost) { bestCost = cost; best = voiced; }
    }
    while (std::next_permutation (order.begin(), order.end()) && ++tries < 5040);
    std::sort (best.begin(), best.end());
    // Two voices on one note: the upper goes up an octave.
    for (size_t i = 1; i < best.size(); ++i)
        while (best[i] <= best[i - 1] && best[i] + 12 <= 127) best[i] += 12;
    std::sort (best.begin(), best.end());
    return best;
}

//==============================================================================
const ChordRegion* at (const Project& p, Tick t)
{
    for (auto& r : p.chords)
        if (t >= r.start && t < r.end) return &r;
    return nullptr;
}

Id type (Project& p, Tick start, Tick end, const std::string& name)
{
    if (end <= start) return 0;
    // What was there is cut away: trimmed, split or removed.
    std::vector<ChordRegion> kept;
    for (auto r : p.chords)
    {
        if (r.end <= start || r.start >= end) { kept.push_back (r); continue; }
        if (r.start < start)
        {
            auto left = r;
            left.end = start;
            kept.push_back (left);
        }
        if (r.end > end)
        {
            auto right = r;
            right.start = end;
            if (r.start < start) right.id = p.newId();
            kept.push_back (right);
        }
    }
    Id made = 0;
    std::string trimmed = name;
    while (! trimmed.empty() && std::isspace ((unsigned char) trimmed.back())) trimmed.pop_back();
    while (! trimmed.empty() && std::isspace ((unsigned char) trimmed.front())) trimmed.erase (trimmed.begin());
    if (! trimmed.empty() && trimmed != "auto")
    {
        made = p.newId();
        kept.push_back ({ made, start, end, trimmed });
    }
    std::sort (kept.begin(), kept.end(), [] (const ChordRegion& a, const ChordRegion& b) { return a.start < b.start; });
    p.chords = kept;
    return made;
}

void moveChange (Project& p, Id before, Tick t)
{
    for (size_t i = 0; i + 1 < p.chords.size(); ++i)
        if (p.chords[i].id == before)
        {
            auto& a = p.chords[i];
            auto& b = p.chords[i + 1];
            if (a.end != b.start) return;   // not touching: no line to move
            const Tick minimum = PPQ / 4;
            t = std::clamp (t, a.start + minimum, b.end - minimum);
            a.end = b.start = t;
            return;
        }
}

void remove (Project& p, Id region)
{
    p.chords.erase (std::remove_if (p.chords.begin(), p.chords.end(), [region] (const ChordRegion& r) { return r.id == region; }), p.chords.end());
}

int revoice (Project& p, const std::set<Id>& clips, Tick from, Tick to, Revoice how)
{
    // Each chord by its notes' ids: removing or sorting notes moves them about.
    struct Group { Tick at; Id clip; std::vector<Id> notes; };
    std::vector<Group> groups;
    for (Id id : clips)
    {
        auto* c = p.clip (id);
        if (! c || ! c->isMidi()) continue;
        const Tick base = c->start - c->offset;
        for (auto& g : noteselect::chords (c->midi))
        {
            const Tick at = base + c->midi.notes[g.front()].start;
            if (at < from || at >= to) continue;
            // A note on its own isn't a chord: a melody's notes stay where they are (the UAT).
            std::set<int> pitchesHere;
            for (auto i : g) pitchesHere.insert (c->midi.notes[i].pitch);
            if (pitchesHere.size() < 2) continue;
            Group group { at, id, {} };
            for (auto i : g) group.notes.push_back (c->midi.notes[i].id);
            groups.push_back (group);
        }
    }
    std::stable_sort (groups.begin(), groups.end(), [] (const Group& a, const Group& b) { return a.at < b.at; });
    int changed = 0;
    std::vector<int> previous;
    for (auto& g : groups)
    {
        auto* c = p.clip (g.clip);
        auto noteOf = [c] (Id id) -> Note* { for (auto& n : c->midi.notes) if (n.id == id) return &n; return nullptr; };
        // The notes low to high.
        std::vector<Note*> order;
        for (Id id : g.notes) if (auto* n = noteOf (id)) order.push_back (n);
        std::stable_sort (order.begin(), order.end(), [] (const Note* a, const Note* b) { return a->pitch < b->pitch; });
        std::vector<int> pitches;
        for (auto* n : order) pitches.push_back (n->pitch);
        std::vector<int> voiced;
        switch (how)
        {
            case Revoice::InvertUp:   voiced = invertUp (pitches); break;
            case Revoice::InvertDown: voiced = invertDown (pitches); break;
            case Revoice::Open:       voiced = open (pitches); break;
            case Revoice::Close:      voiced = close (pitches); break;
            case Revoice::FitToChord:
            {
                const auto* r = at (p, g.at);
                const auto chord = r ? parse (r->name) : Chord {};
                voiced = chord.valid() ? fitTo (pitches, chord) : pitches;
                break;
            }
            case Revoice::VoiceLeading: voiced = previous.empty() ? pitches : leadFrom (previous, pitches); break;
        }
        previous = voiced;
        if (voiced == pitches) continue;
        // Fewer notes after (two met on one): the ones left over go.
        std::set<Id> drop;
        for (size_t k = 0; k < order.size(); ++k)
        {
            if (k < voiced.size()) order[k]->pitch = voiced[k];
            else drop.insert (order[k]->id);
        }
        if (! drop.empty()) edit::removeNotes (p, g.clip, drop);
        edit::sortNotes (c->midi);
        ++changed;
    }
    return changed;
}

} // namespace kal::chords
