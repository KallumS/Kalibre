#include "ByLength.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <set>
#include <vector>

namespace kal::bylength
{

namespace
{
std::string lower (std::string s) { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }

// Whole words of a name, lower case: "Vln Stacc." -> vln, stacc.
std::vector<std::string> wordsOf (const std::string& name)
{
    std::vector<std::string> out;
    std::string w;
    for (char ch : lower (name))
    {
        if (std::isalnum ((unsigned char) ch) || (unsigned char) ch >= 0x80) w += ch;
        else if (! w.empty()) { out.push_back (w); w.clear(); }
    }
    if (! w.empty()) out.push_back (w);
    return out;
}

bool startsWith (const std::string& w, const char* prefix) { return w.rfind (prefix, 0) == 0; }
} // namespace

Kind kindOf (const std::string& name)
{
    const auto words = wordsOf (name);
    auto any = [&] (std::initializer_list<const char*> prefixes)
    {
        for (auto& w : words) for (auto* p : prefixes) if (startsWith (w, p)) return true;
        return false;
    };
    const auto whole = lower (name);
    // Never by length: plucked, trembling, ornaments, effects.
    if (any ({ "pizz", "trem", "trill", "harm", "flag", "fx", "sfx", "snap", "bartok", "flutter", "rip", "fall", "gliss", "glis", "port." })
        || whole.find ("col legno") != std::string::npos || whole.find ("sul pont") != std::string::npos)
        return Kind::None;
    if (any ({ "legato", "leg", "slur" })) return Kind::Legato;
    if (any ({ "staccatissimo", "spiccato", "spic", "spicc", "spiccatissimo" })) return Kind::VeryShort;
    if (any ({ "stacc", "stac", "short", "shorts" })) return Kind::Short;
    if (any ({ "tenuto", "ten", "detache", "détaché", "marcato", "marc", "portato", "medium", "mid" })) return Kind::Middle;
    if (any ({ "sustain", "sus", "long", "longs", "arco", "sostenuto", "normal", "ord" })) return Kind::Long;
    return Kind::None;
}

int pick (const ArticulationMap& map, double seconds, bool legato)
{
    // The first articulation of each kind the map has.
    std::map<Kind, int> first;
    for (size_t i = 0; i < map.articulations.size(); ++i)
    {
        const auto k = kindOf (map.articulations[i].name);
        if (k != Kind::None && ! first.count (k)) first[k] = (int) i;
    }
    if (first.empty()) return -1;
    const Kind want = legato ? Kind::Legato
                    : seconds <= 0.15 ? Kind::VeryShort
                    : seconds <= 0.35 ? Kind::Short
                    : seconds <= 0.7 ? Kind::Middle : Kind::Long;
    // The nearest the map has, in order.
    static const std::map<Kind, std::vector<Kind>> nearest {
        { Kind::VeryShort, { Kind::VeryShort, Kind::Short, Kind::Middle, Kind::Long, Kind::Legato } },
        { Kind::Short,     { Kind::Short, Kind::VeryShort, Kind::Middle, Kind::Long, Kind::Legato } },
        { Kind::Middle,    { Kind::Middle, Kind::Short, Kind::Long, Kind::VeryShort, Kind::Legato } },
        { Kind::Long,      { Kind::Long, Kind::Middle, Kind::Legato, Kind::Short, Kind::VeryShort } },
        { Kind::Legato,    { Kind::Legato, Kind::Long, Kind::Middle, Kind::Short, Kind::VeryShort } },
    };
    for (auto k : nearest.at (want))
        if (auto it = first.find (k); it != first.end()) return it->second;
    return -1;
}

bool usable (const ArticulationMap* map)
{
    if (! map) return false;
    std::set<Kind> kinds;
    for (auto& a : map->articulations) if (const auto k = kindOf (a.name); k != Kind::None) kinds.insert (k);
    return kinds.size() >= 2;
}

std::map<Id, int> picks (const Project& p, const Track& t, const Clip& c)
{
    std::map<Id, int> out;
    if (! t.articulateByLength || ! c.isMidi()) return out;
    const auto* map = p.articulationMap (t.articulationMap);
    if (! usable (map)) return out;
    const Tick base = c.start - c.offset;
    const auto& notes = c.midi.notes;   // sorted by start
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        if (n.articulation >= 0) continue;   // its own wins
        const double on = p.tempo.secondsAt (base + n.start), off = p.tempo.secondsAt (base + n.start + n.length);
        // Running into the next: a later note starts before this one ends, or within 30 ms of
        // it. Not for a chord's notes (another note starting with it): legato is for a line.
        // The notes are in order of their starts: only the neighbours can start with it.
        bool chord = false;
        for (size_t j = i; j-- > 0 && ! chord;)
        {
            const double s = p.tempo.secondsAt (base + notes[j].start);
            if (on - s > 0.02) break;
            chord = true;
        }
        for (size_t j = i + 1; j < notes.size() && ! chord; ++j)
        {
            const double s = p.tempo.secondsAt (base + notes[j].start);
            if (s - on > 0.02) break;
            chord = true;
        }
        bool legato = false;
        for (size_t j = i + 1; j < notes.size() && ! chord; ++j)
        {
            const auto& m = notes[j];
            if (m.start <= n.start) continue;   // a chord's other notes
            const double next = p.tempo.secondsAt (base + m.start);
            if (next > off + 0.03) break;
            legato = next > on + 0.02;
            if (legato) break;
        }
        const int k = pick (*map, off - on, legato);
        if (k >= 0) out[n.id] = k;
    }
    return out;
}

} // namespace kal::bylength
