#include "TrackPresets.h"

#include "Edit.h"
#include "NoteTools.h"

#include <algorithm>
#include <map>
#include <set>

namespace kal::presets
{

namespace
{
bool contains (const std::vector<Id>& v, Id id) { return std::find (v.begin(), v.end(), id) != v.end(); }

// The tracks to keep, as a setup: no music, nothing recording, nothing frozen.
Track asSetup (Track t)
{
    TrackVersion v;
    v.name = t.version().name;
    t.versions = { v };
    t.activeVersion = 0;
    t.automation.clear();
    t.armed = false;
    t.solo = false;
    t.frozen = false;
    t.frozenFile.clear();
    return t;
}

// Where a track's block (it and everything inside it) ends.
size_t blockEnd (const Project& p, size_t i)
{
    const Id id = p.tracks[i].id;
    size_t j = i + 1;
    while (j < p.tracks.size() && p.isInside (p.tracks[j].id, id)) ++j;
    return j;
}
} // namespace

std::vector<Track> extract (const Project& p, const std::vector<Id>& ids)
{
    std::vector<Track> out;
    std::vector<Id> taken;
    for (auto& t : p.tracks)
    {
        bool in = contains (ids, t.id);
        for (Id id : ids) in = in || p.isInside (t.id, id);
        if (! in || t.isCue()) continue;
        out.push_back (asSetup (t));
        taken.push_back (t.id);
    }
    // The returns they send to, after them.
    for (size_t i = 0; i < out.size(); ++i)
    {
        const auto sends = out[i].sends;   // a copy: adding to `out` moves it
        for (auto& s : sends)
            if (! contains (taken, s.target))
                if (const auto* r = p.track (s.target); r && r->kind == TrackKind::Return)
                {
                    out.push_back (asSetup (*r));
                    taken.push_back (r->id);
                }
    }
    // What points outside the preset points nowhere.
    for (auto& t : out)
    {
        if (! contains (taken, t.parent)) t.parent = 0;
        if (! contains (taken, t.output)) t.output = 0;
        t.sends.erase (std::remove_if (t.sends.begin(), t.sends.end(), [&] (const Send& s) { return ! contains (taken, s.target); }), t.sends.end());
        for (auto& d : t.devices)
        {
            if (! contains (taken, d.sidechainFrom)) d.sidechainFrom = 0;
            for (auto& m : d.midiTo) if (! contains (taken, m)) m = 0;
        }
    }
    return out;
}

std::vector<ArticulationMap> mapsUsed (const Project& p, const std::vector<Track>& tracks)
{
    std::vector<ArticulationMap> out;
    for (auto& t : tracks)
        if (const auto* m = p.articulationMap (t.articulationMap))
            if (std::none_of (out.begin(), out.end(), [&] (const ArticulationMap& x) { return x.id == m->id; })) out.push_back (*m);
    return out;
}

std::vector<Id> insert (Project& p, std::vector<Track> preset, const std::vector<ArticulationMap>& maps, Id after, Id parent, bool reuseReturns,
                        bool mergeFolders, int* merged)
{
    std::vector<Id> made;
    if (preset.empty()) return made;
    // The maps: the song's of the same name, or brought in.
    std::map<Id, Id> mapIds;
    for (auto m : maps)
    {
        const auto same = std::find_if (p.articulationMaps.begin(), p.articulationMaps.end(), [&] (const ArticulationMap& x) { return x.name == m.name; });
        if (same != p.articulationMaps.end()) { mapIds[m.id] = same->id; continue; }
        const Id old = m.id;
        m.id = p.newId();
        mapIds[old] = m.id;
        p.articulationMaps.push_back (m);
    }
    // Returns already in the song, by name, are used.
    std::map<Id, Id> ids;
    std::vector<Track> adding, returns;
    for (auto& t : preset)
    {
        if (t.kind == TrackKind::Master || t.kind == TrackKind::Cue) continue;
        if (t.kind == TrackKind::Return && reuseReturns)
        {
            const auto same = std::find_if (p.tracks.begin(), p.tracks.end(), [&] (const Track& x) { return x.kind == TrackKind::Return && x.name == t.name; });
            if (same != p.tracks.end()) { ids[t.id] = same->id; continue; }
        }
        const Id old = t.id;
        edit::renumberTrack (p, t);
        ids[old] = t.id;
        (t.kind == TrackKind::Return && t.parent == 0 ? returns : adding).push_back (t);
    }
    // Folders named as the song's own where they'd go: their tracks join those (0174).
    std::set<Id> joined;   // the song's folders taking imported tracks
    if (merged) *merged = 0;
    if (mergeFolders)
    {
        auto lower = [] (std::string s) { for (auto& ch : s) ch = (char) std::tolower ((unsigned char) ch); return s; };
        std::map<Id, Id> oldOf;   // new id -> the preset's
        for (auto& [old, now] : ids) oldOf[now] = old;
        std::vector<Track> kept;
        for (auto& t : adding)
        {
            if (t.isFolder())
            {
                // Where it would go: under a folder it merged into, its own new parent, or `parent`.
                const Id oldParent = t.parent;
                const Id into = oldParent != 0 && ids.count (oldParent) ? ids[oldParent] : parent;
                const auto same = std::find_if (p.tracks.begin(), p.tracks.end(), [&] (const Track& x)
                                                { return x.isFolder() && x.parent == into && lower (x.name) == lower (t.name); });
                if (same != p.tracks.end() && (into == parent || joined.count (into)))
                {
                    ids[oldOf[t.id]] = same->id;
                    joined.insert (same->id);
                    if (merged) ++*merged;
                    continue;
                }
            }
            kept.push_back (t);
        }
        adding = std::move (kept);
    }
    auto follow = [&] (Id id) { return ids.count (id) ? ids[id] : Id (0); };
    for (auto* list : { &adding, &returns })
        for (auto& t : *list)
        {
            const bool top = ! ids.count (t.parent) || t.parent == 0;
            t.parent = top ? (t.kind == TrackKind::Return ? 0 : parent) : follow (t.parent);
            t.output = follow (t.output);
            for (auto& s : t.sends) s.target = follow (s.target);
            t.sends.erase (std::remove_if (t.sends.begin(), t.sends.end(), [] (const Send& s) { return s.target == 0; }), t.sends.end());
            for (auto& d : t.devices) { d.sidechainFrom = follow (d.sidechainFrom); for (auto& m : d.midiTo) m = follow (m); }
            for (auto& v : t.versions) for (auto& d : v.devices) { d.sidechainFrom = follow (d.sidechainFrom); for (auto& m : d.midiTo) m = follow (m); }
            t.articulationMap = mapIds.count (t.articulationMap) ? mapIds[t.articulationMap] : 0;
        }
    // Tracks whose folder is one of the song's go at the end of it, in order.
    // So do the new folders among them, and what's in those, each at the end of its folder.
    std::vector<Track> rest;
    std::set<Id> placed;   // in the song already, inside one of its folders
    for (auto& t : adding)
    {
        if (joined.count (t.parent) || placed.count (t.parent))
        {
            const int f = p.indexOf (t.parent);
            p.tracks.insert (p.tracks.begin() + (std::ptrdiff_t) blockEnd (p, (size_t) f), t);
            made.push_back (t.id);
            placed.insert (t.id);
        }
        else rest.push_back (t);
    }
    adding = std::move (rest);
    // In place: after `after`'s block, or at the end of `parent`'s, or of the song.
    size_t at = p.tracks.size();
    if (after != 0 && p.indexOf (after) >= 0) at = blockEnd (p, (size_t) p.indexOf (after));
    else if (parent != 0 && p.indexOf (parent) >= 0) at = blockEnd (p, (size_t) p.indexOf (parent));
    p.tracks.insert (p.tracks.begin() + (std::ptrdiff_t) at, adding.begin(), adding.end());
    p.tracks.insert (p.tracks.end(), returns.begin(), returns.end());
    for (auto& t : adding) made.push_back (t.id);
    for (auto& t : returns) made.push_back (t.id);
    return made;
}

//==============================================================================
namespace
{
// Every instrument notetools knows, as a score lists them, with its family.
const std::pair<const char*, Family> scoreList[] {
    { "piccolo", Family::Woodwinds }, { "flute", Family::Woodwinds }, { "alto flute", Family::Woodwinds }, { "bass flute", Family::Woodwinds },
    { "oboe", Family::Woodwinds }, { "oboe d'amore", Family::Woodwinds }, { "english horn", Family::Woodwinds }, { "cor anglais", Family::Woodwinds },
    { "clarinet", Family::Woodwinds }, { "alto clarinet", Family::Woodwinds }, { "bass clarinet", Family::Woodwinds }, { "contrabass clarinet", Family::Woodwinds },
    { "bassoon", Family::Woodwinds }, { "contrabassoon", Family::Woodwinds }, { "contra bassoon", Family::Woodwinds },
    { "soprano sax", Family::Woodwinds }, { "alto sax", Family::Woodwinds }, { "tenor sax", Family::Woodwinds }, { "baritone sax", Family::Woodwinds },
    { "french horn", Family::Brass }, { "horn", Family::Brass }, { "wagner tuba", Family::Brass },
    { "piccolo trumpet", Family::Brass }, { "trumpet", Family::Brass }, { "cornet", Family::Brass }, { "flugelhorn", Family::Brass }, { "bass trumpet", Family::Brass },
    { "trombone", Family::Brass }, { "bass trombone", Family::Brass }, { "contrabass trombone", Family::Brass },
    { "euphonium", Family::Brass }, { "cimbasso", Family::Brass }, { "tuba", Family::Brass },
    { "timpani", Family::Percussion }, { "glockenspiel", Family::Percussion }, { "xylophone", Family::Percussion }, { "crotales", Family::Percussion },
    { "tubular bells", Family::Percussion }, { "vibraphone", Family::Percussion }, { "marimba", Family::Percussion },
    { "harp", Family::Keyboards }, { "celesta", Family::Keyboards }, { "celeste", Family::Keyboards }, { "piano", Family::Keyboards },
    { "harpsichord", Family::Keyboards }, { "organ", Family::Keyboards },
    { "soprano", Family::Voices }, { "mezzo", Family::Voices }, { "alto", Family::Voices }, { "contralto", Family::Voices },
    { "tenor", Family::Voices }, { "baritone", Family::Voices }, { "bass voice", Family::Voices }, { "choir", Family::Voices },
    { "violin", Family::Strings }, { "viola", Family::Strings }, { "violoncello", Family::Strings }, { "cello", Family::Strings },
    { "double bass", Family::Strings }, { "contrabass", Family::Strings }, { "string bass", Family::Strings }, { "basses", Family::Strings },
};
} // namespace

const char* familyName (Family f)
{
    switch (f)
    {
        case Family::Woodwinds:  return "Woodwinds";
        case Family::Brass:      return "Brass";
        case Family::Percussion: return "Percussion";
        case Family::Keyboards:  return "Keyboards & Harp";
        case Family::Voices:     return "Voices";
        case Family::Strings:    return "Strings";
        case Family::None:       return "";
    }
    return "";
}

int scoreOrder (const std::string& name)
{
    const auto found = notetools::instrumentIn (name);
    if (found.empty()) return -1;
    int i = 0;
    for (auto& [n, f] : scoreList) { if (found == n) return i; ++i; }
    return -1;
}

Family familyOf (const std::string& name)
{
    const int i = scoreOrder (name);
    return i < 0 ? Family::None : scoreList[i].second;
}

int tidy (Project& p, const std::vector<Id>& chosen)
{
    // Where each was, to count what moved.
    std::map<Id, std::pair<int, Id>> was;
    for (auto& t : p.tracks) was[t.id] = { p.indexOf (t.id), t.parent };
    std::map<Family, std::vector<std::pair<int, Id>>> members;   // (score order, song order) per family
    int songOrder = 0;
    for (auto& t : p.tracks)
    {
        ++songOrder;
        if (t.isFolder() || ! t.holdsClips() || (! chosen.empty() && ! contains (chosen, t.id))) continue;
        const auto f = familyOf (t.name);
        if (f == Family::None) continue;
        members[f].push_back ({ scoreOrder (t.name) * 10000 + songOrder, t.id });
    }
    if (members.empty()) return 0;
    std::vector<Id> folders;
    for (auto f : { Family::Woodwinds, Family::Brass, Family::Percussion, Family::Keyboards, Family::Voices, Family::Strings })
    {
        auto it = members.find (f);
        if (it == members.end()) continue;
        auto& list = it->second;
        std::sort (list.begin(), list.end());
        Id folder = 0;
        for (auto& t : p.tracks)
            if (t.isFolder() && t.parent == 0 && t.name == familyName (f)) { folder = t.id; break; }
        if (folder == 0) folder = edit::addTrack (p, TrackKind::Folder, familyName (f));
        for (auto& [order, id] : list) edit::moveTrack (p, id, 0, folder);
        folders.push_back (folder);
    }
    // The families' folders first, in score order.
    for (auto it = folders.rbegin(); it != folders.rend(); ++it)
    {
        Id first = 0;
        for (auto& t : p.tracks) if (t.parent == 0) { first = t.id; break; }
        if (first != *it) edit::moveTrack (p, *it, first, 0);
    }
    // The instruments' tracks that moved (others shift along, but stay as they were).
    int moved = 0;
    for (auto& [f, list] : members)
        for (auto& [order, id] : list)
            if (was[id].first != p.indexOf (id) || was[id].second != p.track (id)->parent) ++moved;
    return moved;
}

} // namespace kal::presets
