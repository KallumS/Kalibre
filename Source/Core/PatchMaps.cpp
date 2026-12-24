#include "PatchMaps.h"
#include "JsonText.h"
#include "ByLength.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <set>

namespace kal::patchmaps
{

namespace
{
// Words that say nothing about which instrument or library: makers' and players' words, and
// what Art Conductor and the libraries add to names.
const std::set<std::string>& noise()
{
    static const std::set<std::string> words {
        "the", "by", "and", "of", "for", "with", "kontakt", "sine", "snapshot", "snapshots", "factory", "preset",
        "presets", "library", "audio", "sampling", "version", "legacy", "vst", "play", "player", "nki", "ksonly",
        "a", "b", "c", "d", "e", "f", "g", "h", "j", "k" };
    return words;
}

std::string same (std::string w)
{
    static const std::map<std::string, std::string> alike {
        { "i", "1" }, { "ii", "2" }, { "iii", "3" }, { "iv", "4" }, { "v", "5" },
        { "celli", "cello" }, { "cellos", "cello" }, { "violoncello", "cello" }, { "vc", "cello" },
        { "basses", "bass" }, { "contrabass", "bass" }, { "contrabasses", "bass" }, { "cb", "bass" },
        { "vln", "violin" }, { "vla", "viola" }, { "vn", "violin" }, { "hn", "horn" }, { "tpt", "trumpet" },
        { "tbn", "trombone" }, { "fl", "flute" }, { "ob", "oboe" }, { "cl", "clarinet" }, { "bsn", "bassoon" },
        { "leg", "legato" }, { "stacc", "staccato" }, { "sus", "sustain" }, { "ens", "ensemble" } };
    if (auto it = alike.find (w); it != alike.end()) return it->second;
    // A plural as its singular: violins, horns, flutes (not "bass", "brass", "chorus").
    if (w.size() > 3 && w.back() == 's' && w[w.size() - 2] != 's' && w[w.size() - 2] != 'u') w.pop_back();
    return w;
}

std::set<std::string> wordSet (const std::string& text)
{
    const auto list = wordsOf (text);
    return { list.begin(), list.end() };
}

// Art Conductor's two kinds of each map, by the last word of its name: "... A" or "... A ~".
int kindBonus (const std::string& name)
{
    std::string n = name;
    while (! n.empty() && (n.back() == '~' || n.back() == ' ')) n.pop_back();
    if (n.size() >= 2 && n[n.size() - 2] == ' ')
    {
        if (n.back() == 'A') return 1;
        if (n.back() == 'D') return -1;
    }
    return 0;
}
} // namespace

std::vector<std::string> wordsOf (const std::string& text)
{
    std::vector<std::string> out;
    std::string w;
    auto flush = [&]
    {
        if (w.empty()) return;
        // "i" is a numeral when it's a word of its own; the other single letters say nothing.
        const auto s = (w == "i") ? std::string ("1") : same (w);
        if (! noise().count (s) && std::find (out.begin(), out.end(), s) == out.end()) out.push_back (s);
        w.clear();
    };
    for (unsigned char ch : text)
    {
        if (std::isalnum (ch)) w += (char) std::tolower (ch);
        else flush();
    }
    flush();
    return out;
}

std::string keyOf (const patches::Patch& p)
{
    switch (p.player)
    {
        case patches::Player::Sine: return "sine:" + p.sineId;
        case patches::Player::Kontakt: return "kontakt:" + p.file;
        case patches::Player::Engine: return "engine:" + p.file;
        case patches::Player::Uvi: return "uvi:" + p.file;
    }
    return p.file;
}

Index index (std::vector<MapFile> maps)
{
    Index ix;
    ix.maps = std::move (maps);
    ix.names.reserve (ix.maps.size());
    for (int i = 0; i < (int) ix.maps.size(); ++i)
    {
        const auto& m = ix.maps[(size_t) i];
        ix.names.push_back (wordsOf (m.name));
        for (auto& w : ix.names.back()) ix.byWord[w].push_back (i);
        if (! ix.folderWords.count (m.folders)) ix.folderWords[m.folders] = wordsOf (m.folders);
    }
    return ix;
}

std::vector<int> guesses (const patches::Patch& p, const Index& ix, int count, bool* sure)
{
    if (sure) *sure = false;
    // The library's words that name it, and its numbers ("Albion V": albion, then 5), which only
    // tell its volumes apart: a library named by a number alone isn't one to match.
    std::set<std::string> library, numbers;
    for (auto& w : wordSet (p.library))
        (std::all_of (w.begin(), w.end(), [] (char ch) { return std::isdigit ((unsigned char) ch); }) ? numbers : library).insert (w);
    auto name = wordSet (p.name);
    for (auto& w : wordSet (p.group)) name.insert (w);
    if (name.empty() || library.empty()) return {};

    // How many of the patch's words each map's name shares, for the maps sharing any.
    std::map<int, int> shared;
    for (auto& w : name)
        if (auto it = ix.byWord.find (w); it != ix.byWord.end())
            for (int i : it->second) ++shared[i];

    struct Scored { int index; double score; int shared; double libraryFound; };
    std::vector<Scored> scored;
    for (auto [i, n] : shared)
    {
        const auto& m = ix.maps[(size_t) i];
        const auto& mw = ix.names[(size_t) i];
        const auto& fw = ix.folderWords.at (m.folders);
        int found = 0;
        for (auto& w : library)
            found += (int) (std::find (fw.begin(), fw.end(), w) != fw.end() || std::find (mw.begin(), mw.end(), w) != mw.end());
        const double libraryFound = (double) found / (double) library.size();
        if (libraryFound < 0.5) continue;   // another library's map is seldom right: none offered
        int volume = 0;
        for (auto& w : numbers) volume += (int) (std::find (fw.begin(), fw.end(), w) != fw.end());
        // The library first (a map from another library is seldom right), then the name.
        const double extra = mw.size() > (size_t) n ? (double) (mw.size() - (size_t) n) : 0.0;
        const double score = libraryFound * 10.0 + volume * 3.0 + n * 2.0 - 0.3 * extra + 0.5 * kindBonus (m.name);
        scored.push_back ({ i, score, n, libraryFound });
    }
    std::stable_sort (scored.begin(), scored.end(), [] (const Scored& a, const Scored& b) { return a.score > b.score; });
    std::vector<int> out;
    for (int i = 0; i < (int) scored.size() && i < count; ++i) out.push_back (scored[(size_t) i].index);
    if (sure && ! scored.empty())
    {
        const auto& best = scored.front();
        // Clearly ahead, or the next is the same map's other kind (its "D" beside its "A").
        bool ahead = scored.size() == 1 || best.score - scored[1].score >= 1.0;
        if (! ahead)
        {
            auto stem = [&] (int i)
            {
                auto n = ix.maps[(size_t) i].name;
                while (! n.empty() && (n.back() == '~' || n.back() == ' ')) n.pop_back();
                return n.size() > 2 ? n.substr (0, n.size() - 2) : n;
            };
            ahead = stem (best.index) == stem (scored[1].index) && (scored.size() == 2 || best.score - scored[2].score >= 1.0);
        }
        *sure = best.libraryFound >= 0.99 && best.shared * 2 >= (int) name.size() && ahead;
    }
    return out;
}

std::string save (const Links& l)
{
    nlohmann::ordered_json j;
    j["kalibrePatchMaps"] = 1;
    j["folders"] = l.folders;
    j["maps"] = l.maps;
    return jsonText (j, 1, '\t');
}

Links load (const std::string& text)
{
    Links l;
    try
    {
        const auto j = nlohmann::json::parse (text);
        if (! j.is_object() || ! j.contains ("kalibrePatchMaps")) return {};
        if (j.contains ("folders") && j["folders"].is_array())
            for (auto& f : j["folders"]) if (f.is_string()) l.folders.push_back (f.get<std::string>());
        if (j.contains ("maps") && j["maps"].is_object())
            for (auto& [k, v] : j["maps"].items()) if (v.is_string()) l.maps[k] = v.get<std::string>();
    }
    catch (...) { return {}; }
    return l;
}

namespace
{
constexpr int keptVersion = 1;   // raised when what's kept changes: an older list is then read again

std::string text (const nlohmann::json& j, const char* key)
{
    return j.contains (key) && j[key].is_string() ? j[key].get<std::string>() : std::string();
}

std::vector<std::string> strings (const nlohmann::json& j, const char* key)
{
    std::vector<std::string> out;
    if (j.contains (key) && j[key].is_array())
        for (auto& v : j[key]) if (v.is_string()) out.push_back (v.get<std::string>());
    return out;
}
} // namespace

std::string saveKept (const Kept& k)
{
    nlohmann::ordered_json j;
    j["kalibrePatches"] = keptVersion;
    j["mapFolders"] = k.mapFolders;
    j["said"] = k.said;
    auto& ps = j["patches"] = nlohmann::ordered_json::array();
    for (auto& p : k.patches)
    {
        nlohmann::ordered_json o;
        o["player"] = (int) p.player;
        o["name"] = p.name;
        if (! p.library.empty()) o["library"] = p.library;
        if (! p.group.empty()) o["group"] = p.group;
        if (! p.file.empty()) o["file"] = p.file;
        if (! p.sineId.empty()) o["sineId"] = p.sineId;
        if (! p.developer.empty()) o["developer"] = p.developer;
        ps.push_back (std::move (o));
    }
    auto& ms = j["maps"] = nlohmann::ordered_json::array();
    for (auto& m : k.maps) ms.push_back (nlohmann::ordered_json::array ({ m.path, m.name, m.folders }));
    return jsonText (j);
}

std::optional<Kept> loadKept (const std::string& s)
{
    try
    {
        const auto j = nlohmann::json::parse (s);
        if (! j.is_object() || ! j.contains ("kalibrePatches") || j["kalibrePatches"] != keptVersion) return std::nullopt;
        if (! j.contains ("patches") || ! j["patches"].is_array()) return std::nullopt;
        Kept k;
        k.mapFolders = strings (j, "mapFolders");
        k.said = strings (j, "said");
        for (auto& o : j["patches"])
        {
            if (! o.is_object() || ! o.contains ("player") || ! o["player"].is_number_integer()) continue;
            const int player = o["player"].get<int>();
            if (player < 0 || player >= patches::players) continue;
            patches::Patch p;
            p.player = (patches::Player) player;
            p.name = text (o, "name");
            p.library = text (o, "library");
            p.group = text (o, "group");
            p.file = text (o, "file");
            p.sineId = text (o, "sineId");
            p.developer = text (o, "developer");
            k.patches.push_back (std::move (p));
        }
        if (j.contains ("maps") && j["maps"].is_array())
            for (auto& m : j["maps"])
                if (m.is_array() && m.size() == 3 && m[0].is_string() && m[1].is_string() && m[2].is_string())
                    k.maps.push_back ({ m[0].get<std::string>(), m[1].get<std::string>(), m[2].get<std::string>() });
        return k;
    }
    catch (...) { return std::nullopt; }
}

std::string putOn (Project& p, Id trackId, const ArticulationMap& map)
{
    auto* t = p.track (trackId);
    if (! t || map.articulations.empty()) return {};
    Id id = 0;
    for (auto& m : p.articulationMaps)
        if (m.name == map.name && m.articulations == map.articulations) id = m.id;
    if (id == 0)
    {
        auto m = map;
        m.id = p.newId();
        id = m.id;
        p.articulationMaps.push_back (m);
    }
    t = p.track (trackId);
    std::string said;
    if (t->articulationMap != id)
    {
        t->articulationMap = id;
        said = "the articulation map " + map.name;
    }
    if (bylength::usable (&map) && ! t->articulateByLength)
    {
        t->articulateByLength = true;
        said += std::string (said.empty() ? "" : ", ") + "By Length on";
    }
    return said;
}

} // namespace kal::patchmaps
