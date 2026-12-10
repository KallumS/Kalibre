// The browser's Plug-ins and Patches tabs ordered, grouped by developer, with favourites;
// and articulation maps imported from folders (decision 0185).
#include "Articulations.h"
#include "Browse.h"
#include "Check.h"
#include "Patches.h"

using namespace kal;
using namespace kal::browse;

namespace
{
std::vector<Entry> plugins()
{
    return {
        { "Pro-Q 3", "FabFilter", 2, "vst3:proq" },        // 0
        { "Kontakt 8", "Native Instruments", 1, "vst3:kontakt" },   // 1
        { "SINE Player", "Orchestral Tools", 1, "vst3:sine" },      // 2
        { "Pro-L 2", "fabfilter", 2, "vst3:prol" },        // 3: the maker written another way
        { "Arpeggiator", "", 0, "au:arp" },                  // 4: no maker
        { "Synth 10", "Kalibre", 1, "k:10" },               // 5
        { "Synth 9", "Kalibre", 1, "k:9" },                 // 6
    };
}
std::vector<int> every (const std::vector<Entry>& e)
{
    std::vector<int> all;
    for (int i = 0; i < (int) e.size(); ++i) all.push_back (i);
    return all;
}
std::vector<std::string> names (const std::vector<Entry>& e, const Group& g)
{
    std::vector<std::string> out;
    for (int i : g.items) out.push_back (e[(size_t) i].name);
    return out;
}
} // namespace

TEST ("browse: by type, A to Z within each, numbers by value; Z to A turns it round (0185)")
{
    const auto e = plugins();
    Settings s;
    auto g = arrange (e, every (e), s);
    CHECK_EQ (g.size(), size_t (3));
    CHECK_EQ (g[0].kind, 0);
    CHECK_EQ (g[1].kind, 1);
    CHECK (names (e, g[1]) == std::vector<std::string> ({ "Kontakt 8", "SINE Player", "Synth 9", "Synth 10" }));
    CHECK (names (e, g[2]) == std::vector<std::string> ({ "Pro-L 2", "Pro-Q 3" }));
    s.order = Order::ZToA;
    g = arrange (e, every (e), s);
    CHECK_EQ (g[1].kind, 1);   // the headings keep their places
    CHECK (names (e, g[1]) == std::vector<std::string> ({ "Synth 10", "Synth 9", "SINE Player", "Kontakt 8" }));
}

TEST ("browse: by developer, a heading for each maker, case ignored, A to Z, Other last (0185)")
{
    const auto e = plugins();
    Settings s;
    s.grouping = Grouping::ByDeveloper;
    auto g = arrange (e, every (e), s);
    CHECK_EQ (g.size(), size_t (5));
    CHECK_EQ (g[0].developer, std::string ("FabFilter"));
    CHECK (names (e, g[0]) == std::vector<std::string> ({ "Pro-L 2", "Pro-Q 3" }));
    CHECK_EQ (g[1].developer, std::string ("Kalibre"));
    CHECK_EQ (g[2].developer, std::string ("Native Instruments"));
    CHECK_EQ (g[3].developer, std::string ("Orchestral Tools"));
    CHECK_EQ (g[4].developer, std::string ("Other"));
    CHECK_EQ (g[4].kind, -1);
    s.order = Order::ZToA;
    g = arrange (e, every (e), s);
    CHECK_EQ (g[0].developer, std::string ("Orchestral Tools"));
    CHECK_EQ (g[3].developer, std::string ("FabFilter"));
    CHECK_EQ (g[4].developer, std::string ("Other"));   // still last
}

TEST ("browse: favourites only, and only what the search found (0185)")
{
    const auto e = plugins();
    Settings s;
    s.favourites = { "vst3:sine", "vst3:proq", "gone:plugin" };
    s.favouritesOnly = true;
    auto g = arrange (e, every (e), s);
    CHECK_EQ (g.size(), size_t (2));
    CHECK (names (e, g[0]) == std::vector<std::string> ({ "SINE Player" }));
    CHECK (names (e, g[1]) == std::vector<std::string> ({ "Pro-Q 3" }));
    g = arrange (e, { 0, 3 }, s);   // searched for "Pro"
    CHECK_EQ (g.size(), size_t (1));
    CHECK (names (e, g[0]) == std::vector<std::string> ({ "Pro-Q 3" }));
    s.favouritesOnly = false;
    CHECK (arrange (e, {}, s).empty());
}

TEST ("browse: shuffled, the same for the same seed, another for another; as listed keeps the players' order (0185)")
{
    std::vector<Entry> e;
    for (int i = 0; i < 40; ++i) e.push_back ({ "Patch " + std::to_string (i), "Dev", 0, "k" + std::to_string (i) });
    Settings s;
    s.shuffled = true;
    s.seed = 7;
    const auto a = arrange (e, every (e), s);
    const auto b = arrange (e, every (e), s);
    CHECK (a[0].items == b[0].items);
    s.seed = 8;
    const auto c = arrange (e, every (e), s);
    CHECK (a[0].items != c[0].items);
    CHECK_EQ (c[0].items.size(), size_t (40));
    s.shuffled = false;
    s.order = Order::Listed;
    CHECK (arrange (e, every (e), s)[0].items == every (e));
}

TEST ("browse: a patch ordered by its library, then its name (its sort key) (0185)")
{
    std::vector<Entry> e {
        { "Violins I", "Orchestral Tools", 0, "s:1", "Berlin Symphonic Strings\x01Violins I" },
        { "Basses", "Orchestral Tools", 0, "s:2", "Berlin Symphonic Strings\x01" "Basses" },
        { "Anvil", "Orchestral Tools", 0, "s:3", "Ark\x01" "Anvil" },
    };
    Settings s;
    const auto g = arrange (e, every (e), s);
    CHECK (names (e, g[0]) == std::vector<std::string> ({ "Anvil", "Basses", "Violins I" }));
}

TEST ("browse: what's chosen kept and read back; the Patches tab starts as the players list them (0185)")
{
    Lists l;
    CHECK (l.patches.order == Order::Listed);
    CHECK (l.plugins.order == Order::AToZ);
    l.plugins.favourites = { "vst3:sine" };
    l.plugins.grouping = Grouping::ByDeveloper;
    l.plugins.shut = { "FabFilter" };
    l.patches.shuffled = true;
    l.patches.seed = 99;
    l.patches.favouritesOnly = true;
    CHECK (load (save (l)) == l);
    CHECK (load ("not json") == Lists());
    CHECK (load ("{\"other\": 1}") == Lists());
}

TEST ("articulation maps: merged into the library by folder and name, the same name in two folders kept apart (0185)")
{
    std::vector<ArticulationMap> library;
    ArticulationMap a { 0, "Violins", { { "Legato" } }, "" };
    ArticulationMap b { 0, "Violins", { { "Spiccato" } }, "Art Conductor/Spitfire/Albion ONE" };
    ArticulationMap c { 3, "Violins", { { "Pizzicato" } }, "Art Conductor/Orchestral Tools/Berlin Strings" };
    CHECK_EQ (articulations::merge (library, { a, b, c }), 3);
    CHECK_EQ (library.size(), size_t (3));
    CHECK_EQ (library[0].folder, std::string());   // no folder first, then by folder
    CHECK_EQ (library[1].folder, std::string ("Art Conductor/Orchestral Tools/Berlin Strings"));
    CHECK_EQ (library[1].id, Id (0));
    // Read again: replaced, not doubled.
    b.articulations = { { "Spiccato" }, { "Staccato" } };
    CHECK_EQ (articulations::merge (library, { b }), 0);
    CHECK_EQ (library.size(), size_t (3));
    CHECK_EQ (library[2].articulations.size(), size_t (2));
    // Kept in the library's file with its folder.
    const auto back = articulations::loadLibrary (articulations::saveLibrary (library));
    CHECK (back == library);
    CHECK (articulations::isMapFile ("Albion ONE.expressionmap"));
    CHECK (articulations::isMapFile ("Set.PLIST"));
    CHECK (articulations::isMapFile ("x.reabank"));
    CHECK (! articulations::isMapFile ("Readme.txt"));
    CHECK (! articulations::isMapFile (".plist"));
    CHECK_EQ (articulations::folderWords ("A/B"), std::string ("A \xe2\x80\xba B"));
}

TEST ("patches: who made each, from the player, or the folder at the top of a drive its library is in (0185)")
{
    using patches::Patch;
    using patches::Player;
    Patch sine; sine.player = Player::Sine;
    CHECK_EQ (patches::developerOf (sine), std::string ("Orchestral Tools"));
    Patch k; k.player = Player::Kontakt; k.file = "/Volumes/Music/Spitfire/Albion Solstice/Instruments/a.nki";
    CHECK_EQ (patches::developerOf (k), std::string ("Spitfire"));
    k.developer = "Spitfire Audio";   // the player's own word wins
    CHECK_EQ (patches::developerOf (k), std::string ("Spitfire Audio"));
    CHECK_EQ (patches::developerFromPath ("/Volumes/Samples/Kontakt Libraries/Albion/a.nki"), std::string());
    CHECK_EQ (patches::developerFromPath ("/Volumes/Samples/Native Instruments/Scarbee/a.nki"), std::string ("Native Instruments"));
    CHECK_EQ (patches::developerFromPath ("/Volumes/Samples/Spitfire Audio/Albion/a.nki"), std::string ("Spitfire Audio"));
    CHECK_EQ (patches::developerFromPath ("/Users/me/Music/Spitfire/Albion/a.nki"), std::string());   // the home folder: no
    CHECK_EQ (patches::developerFromPath ("D:\\Spitfire\\Albion\\a.nki"), std::string ("Spitfire"));
    CHECK_EQ (patches::developerFromPath ("C:\\Spitfire\\Albion\\a.nki"), std::string());
    CHECK_EQ (patches::developerFromPath ("/Volumes/Music/a.nki"), std::string());
    Patch e; e.player = Player::Engine; e.file = "/Users/me/Engine/Dark Era Library/instruments/Anvil.epi";
    CHECK_EQ (patches::developerOf (e), std::string ("Best Service"));
    e.file = "/Volumes/Music/ET/Dark Era 2 Library/instruments/Anvil.epi";
    CHECK_EQ (patches::developerOf (e), std::string ("ET"));
    Patch u; u.player = Player::Uvi;
    CHECK_EQ (patches::developerOf (u), std::string ("UVI"));
    Patch none; none.player = Player::Kontakt; none.file = "/Users/me/a.nki";
    CHECK_EQ (patches::developerOf (none), std::string());
}
