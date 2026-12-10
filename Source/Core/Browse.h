/*
    Browse - how the browser's Plug-ins and Patches tabs order their lists
    (decision 0185), as the Sounds tab orders its sounds: A to Z, Z to A or
    shuffled, under headings by type (or by player) or by developer, with
    favourites marked with a star and "★ Only" to show just those.

    The lists' entries are given as names, developers, kinds and keys (a
    plug-in's identifier, a patch's key); what's returned is the headings,
    each with its entries in order. What's chosen is kept in one file for
    both tabs ("Browser.json", beside the plug-in list).

    No JUCE in here.
*/

#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace kal::browse
{

// Listed: as the players list them (SINE's own order of its instruments), the Patches tab's first.
enum class Order { AToZ = 0, ZToA = 1, Listed = 2 };
enum class Grouping { ByType = 0, ByDeveloper = 1 };

struct Settings
{
    Order order = Order::AToZ;
    Grouping grouping = Grouping::ByType;
    bool shuffled = false;
    std::uint32_t seed = 1;
    bool favouritesOnly = false;
    std::set<std::string> favourites;   // entries' keys
    std::set<std::string> shut;         // developers' headings folded away
    bool operator== (const Settings&) const = default;
};

struct Lists
{
    Settings plugins, patches { Order::Listed };
    bool operator== (const Lists&) const = default;
};

std::string save (const Lists&);
Lists load (const std::string& text);   // the defaults when it isn't one

struct Entry
{
    std::string name;        // shown, and ordered by unless `sortKey` is given
    std::string developer;   // empty: under "Other"
    int kind = 0;            // its heading when by type: a plug-in's role, a patch's player
    std::string key;         // what's kept as a favourite
    std::string sortKey;     // ordered by this instead of the name (a patch: its library, then name)
};

struct Group
{
    int kind = -1;            // by type: the kind; by developer: -1
    std::string developer;    // by developer: its name ("Other" for none)
    std::vector<int> items;   // indexes into the entries, in order
};

// The headings and what's under them: only `which` (the entries a search found), only
// favourites when asked. By type, the kinds in their own order (0, 1, 2...); by developer,
// A to Z (Z to A when the order is), "Other" last. Within each, the entries in the order
// chosen; shuffled, the same each time for the same seed.
std::vector<Group> arrange (const std::vector<Entry>&, const std::vector<int>& which, const Settings&);

// "Other" for no developer.
std::string developerName (const std::string&);

// Case ignored, numbers by value ("Violins 2" before "Violins 10").
bool before (const std::string& a, const std::string& b);

} // namespace kal::browse
