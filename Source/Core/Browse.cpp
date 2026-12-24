#include "Browse.h"
#include "JsonText.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <map>

namespace kal::browse
{

namespace
{
nlohmann::ordered_json toJson (const Settings& s)
{
    nlohmann::ordered_json j;
    j["order"] = (int) s.order;
    j["grouping"] = (int) s.grouping;
    j["shuffled"] = s.shuffled;
    j["seed"] = s.seed;
    j["favouritesOnly"] = s.favouritesOnly;
    j["favourites"] = s.favourites;
    j["shut"] = s.shut;
    return j;
}

Settings fromJson (const nlohmann::json& j, Settings s)
{
    if (! j.is_object()) return s;
    if (auto o = j.value ("order", (int) s.order); o >= 0 && o <= 2) s.order = (Order) o;
    if (auto g = j.value ("grouping", (int) s.grouping); g >= 0 && g <= 1) s.grouping = (Grouping) g;
    s.shuffled = j.value ("shuffled", s.shuffled);
    s.seed = j.value ("seed", s.seed);
    s.favouritesOnly = j.value ("favouritesOnly", s.favouritesOnly);
    auto strings = [&j] (const char* name, std::set<std::string>& out)
    {
        if (j.contains (name) && j[name].is_array())
            for (auto& v : j[name]) if (v.is_string()) out.insert (v.get<std::string>());
    };
    strings ("favourites", s.favourites);
    strings ("shut", s.shut);
    return s;
}

// The same for the same seed and key, and different keys spread about.
std::uint64_t mix (std::uint32_t seed, const std::string& key)
{
    std::uint64_t h = 1469598103934665603ull ^ seed;
    for (unsigned char ch : key) { h ^= ch; h *= 1099511628211ull; }
    h ^= h >> 33; h *= 0xff51afd7ed558ccdull; h ^= h >> 33;
    return h;
}

int lower (unsigned char ch) { return std::tolower (ch); }
} // namespace

std::string save (const Lists& l)
{
    nlohmann::ordered_json j;
    j["kalibreBrowser"] = 1;
    j["plugins"] = toJson (l.plugins);
    j["patches"] = toJson (l.patches);
    return jsonText (j, 1, '\t');
}

Lists load (const std::string& text)
{
    Lists l;
    try
    {
        const auto j = nlohmann::json::parse (text);
        if (! j.is_object() || ! j.contains ("kalibreBrowser")) return l;
        if (j.contains ("plugins")) l.plugins = fromJson (j["plugins"], l.plugins);
        if (j.contains ("patches")) l.patches = fromJson (j["patches"], l.patches);
    }
    catch (...) { return {}; }
    return l;
}

std::string developerName (const std::string& d) { return d.empty() ? std::string ("Other") : d; }

bool before (const std::string& a, const std::string& b)
{
    size_t i = 0, k = 0;
    while (i < a.size() && k < b.size())
    {
        const auto ca = (unsigned char) a[i], cb = (unsigned char) b[k];
        if (std::isdigit (ca) && std::isdigit (cb))
        {
            // Numbers by value: leading zeros skipped, then the longer is larger.
            size_t ie = i, ke = k;
            while (ie < a.size() && std::isdigit ((unsigned char) a[ie])) ++ie;
            while (ke < b.size() && std::isdigit ((unsigned char) b[ke])) ++ke;
            auto na = a.substr (i, ie - i), nb = b.substr (k, ke - k);
            na.erase (0, std::min (na.find_first_not_of ('0'), na.size()));
            nb.erase (0, std::min (nb.find_first_not_of ('0'), nb.size()));
            if (na.size() != nb.size()) return na.size() < nb.size();
            if (na != nb) return na < nb;
            i = ie; k = ke;
            continue;
        }
        if (lower (ca) != lower (cb)) return lower (ca) < lower (cb);
        ++i; ++k;
    }
    return a.size() - i < b.size() - k;
}

std::vector<Group> arrange (const std::vector<Entry>& entries, const std::vector<int>& which, const Settings& s)
{
    std::vector<int> shown;
    for (int i : which)
        if (i >= 0 && i < (int) entries.size() && (! s.favouritesOnly || s.favourites.count (entries[(size_t) i].key)))
            shown.push_back (i);

    // Within a heading.
    auto order = [&] (std::vector<int>& items)
    {
        auto keyOf = [&] (int i) -> const std::string& { const auto& e = entries[(size_t) i]; return e.sortKey.empty() ? e.name : e.sortKey; };
        if (s.shuffled)
        {
            std::stable_sort (items.begin(), items.end(), [&] (int a, int b)
            {
                const auto& ea = entries[(size_t) a];
                const auto& eb = entries[(size_t) b];
                return mix (s.seed, ea.key + ea.name) < mix (s.seed, eb.key + eb.name);
            });
            return;
        }
        if (s.order == Order::Listed) return;   // as they came
        std::stable_sort (items.begin(), items.end(), [&] (int a, int b)
        {
            return s.order == Order::ZToA ? before (keyOf (b), keyOf (a)) : before (keyOf (a), keyOf (b));
        });
    };

    std::vector<Group> groups;
    if (s.grouping == Grouping::ByType)
    {
        std::map<int, std::vector<int>> by;
        for (int i : shown) by[entries[(size_t) i].kind].push_back (i);
        for (auto& [kind, items] : by)
        {
            Group g;
            g.kind = kind;
            g.items = std::move (items);
            order (g.items);
            groups.push_back (std::move (g));
        }
        return groups;
    }

    // By developer: a heading for each, named as the first of its entries names it, case ignored.
    std::map<std::string, size_t> index;
    for (int i : shown)
    {
        const auto& d = entries[(size_t) i].developer;
        std::string k (d);
        std::transform (k.begin(), k.end(), k.begin(), [] (unsigned char ch) { return (char) std::tolower (ch); });
        auto it = index.find (k);
        if (it == index.end())
        {
            it = index.emplace (k, groups.size()).first;
            Group g;
            g.developer = d;
            groups.push_back (std::move (g));
        }
        groups[it->second].items.push_back (i);
    }
    for (auto& g : groups) order (g.items);
    const bool reverse = s.order == Order::ZToA && ! s.shuffled;
    std::stable_sort (groups.begin(), groups.end(), [reverse] (const Group& a, const Group& b)
    {
        if (a.developer.empty() != b.developer.empty()) return b.developer.empty();   // "Other" last
        return reverse ? before (b.developer, a.developer) : before (a.developer, b.developer);
    });
    for (auto& g : groups) g.developer = developerName (g.developer);
    return groups;
}

} // namespace kal::browse
