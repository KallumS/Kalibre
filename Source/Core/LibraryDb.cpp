#include "LibraryDb.h"
#include "JsonText.h"

#include "ProjectFile.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace kal::librarydb
{

namespace
{
std::string lower (std::string s)
{
    for (auto& ch : s) ch = (char) std::tolower ((unsigned char) ch);
    return s;
}

std::vector<std::string> words (const std::string& s)
{
    std::vector<std::string> out;
    std::string w;
    for (char ch : lower (s))
    {
        if (std::isalnum ((unsigned char) ch)) w += ch;
        else if (! w.empty()) { out.push_back (w); w.clear(); }
    }
    if (! w.empty()) out.push_back (w);
    return out;
}

bool sameLibrary (const Entry& a, const Entry& b) { return lower (a.library) == lower (b.library) && lower (a.maker) == lower (b.maker); }

std::string number (double v)
{
    if (std::abs (v - std::round (v)) < 1e-9) return std::to_string ((long long) std::llround (v));
    auto s = std::to_string (v);
    while (! s.empty() && s.back() == '0') s.pop_back();
    if (! s.empty() && s.back() == '.') s.pop_back();
    return s;
}
} // namespace

std::string save (const Database& db)
{
    nlohmann::json j;
    j["kalibreLibraryDatabase"] = 1;
    auto list = nlohmann::json::array();
    for (auto& e : db.entries)
    {
        nlohmann::json x;
        x["library"] = e.library;
        if (! e.maker.empty()) x["maker"] = e.maker;
        if (e.map) x["articulationMap"] = nlohmann::json::parse (file::mapToJson (*e.map));
        if (e.delayMs) x["delayMs"] = *e.delayMs;
        if (e.rangeLow >= 0) { x["rangeLow"] = e.rangeLow; x["rangeHigh"] = e.rangeHigh; }
        if (! e.notes.empty()) x["notes"] = e.notes;
        list.push_back (x);
    }
    j["libraries"] = list;
    return jsonText (j, 1, '\t');
}

Database load (const std::string& text)
{
    Database db;
    try
    {
        const auto j = nlohmann::json::parse (text);
        if (! j.is_object() || ! j.contains ("libraries") || ! j.at ("libraries").is_array()) return db;
        for (auto& x : j.at ("libraries"))
        {
            Entry e;
            e.library = x.value ("library", std::string {});
            if (e.library.empty()) continue;
            e.maker = x.value ("maker", std::string {});
            if (x.contains ("articulationMap")) e.map = file::mapFromJson (x.at ("articulationMap").dump());
            if (x.contains ("delayMs") && x.at ("delayMs").is_number()) e.delayMs = x.at ("delayMs").get<double>();
            e.rangeLow = x.value ("rangeLow", -1);
            e.rangeHigh = x.value ("rangeHigh", -1);
            e.notes = x.value ("notes", std::string {});
            db.entries.push_back (e);
        }
    }
    catch (...) { db.entries.clear(); }
    return db;
}

const Entry* match (const Database& db, const PluginRef& plugin, const std::string& trackName)
{
    const auto have = words (plugin.name + " " + plugin.manufacturer + " " + trackName);
    const auto maker = lower (plugin.manufacturer);
    const Entry* best = nullptr;
    size_t bestWords = 0;
    for (auto& e : db.entries)
    {
        const auto want = words (e.library);
        if (want.empty()) continue;
        if (! e.maker.empty() && maker.find (lower (e.maker)) == std::string::npos) continue;
        const bool all = std::all_of (want.begin(), want.end(), [&] (const std::string& w) { return std::find (have.begin(), have.end(), w) != have.end(); });
        if (all && want.size() > bestWords) { best = &e; bestWords = want.size(); }
    }
    return best;
}

std::string apply (Project& p, Id trackId, const Entry& e)
{
    auto* t = p.track (trackId);
    if (! t) return {};
    std::vector<std::string> said;
    if (e.map)
    {
        Id id = 0;
        for (auto& m : p.articulationMaps) if (m.name == e.map->name) id = m.id;
        if (id == 0)
        {
            auto m = *e.map;
            m.id = p.newId();
            id = m.id;
            p.articulationMaps.push_back (m);
        }
        t = p.track (trackId);
        if (t->articulationMap != id) { t->articulationMap = id; said.push_back ("its articulation map, " + e.map->name); }
    }
    if (e.delayMs && t->delayMs != *e.delayMs)
    {
        t->delayMs = *e.delayMs;
        said.push_back ("a delay of " + number (*e.delayMs) + " ms");
    }
    if (e.rangeLow >= 0 && e.rangeHigh >= e.rangeLow && (t->rangeLow != e.rangeLow || t->rangeHigh != e.rangeHigh))
    {
        t->rangeLow = e.rangeLow;
        t->rangeHigh = e.rangeHigh;
        said.push_back ("its range");
    }
    if (said.empty()) return {};
    std::string out;
    for (size_t i = 0; i < said.size(); ++i)
        out += (i == 0 ? "" : i + 1 == said.size() ? " and " : ", ") + said[i];
    return out;
}

Entry remember (const Project& p, Id trackId, const std::string& library, const std::string& maker)
{
    Entry e;
    e.library = library;
    e.maker = maker;
    if (const auto* t = p.track (trackId))
    {
        if (const auto* m = p.articulationMap (t->articulationMap)) e.map = *m;
        if (t->delayMs != 0) e.delayMs = t->delayMs;
        e.rangeLow = t->rangeLow;
        e.rangeHigh = t->rangeHigh;
    }
    return e;
}

void put (Database& db, const Entry& e)
{
    for (auto& x : db.entries) if (sameLibrary (x, e)) { x = e; return; }
    db.entries.push_back (e);
}

int merge (Database& into, const Database& from)
{
    for (auto& e : from.entries) put (into, e);
    return (int) from.entries.size();
}

} // namespace kal::librarydb
