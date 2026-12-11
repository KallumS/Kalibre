// A patch's articulation map (decision 0184): guessed from names, linked, put on its track.
#include "Check.h"
#include "Edit.h"
#include "PatchMaps.h"

using namespace kal;
using namespace kal::patchmaps;
using patches::Patch;
using patches::Player;

namespace
{
// Art Conductor's maps as they're filed on the musician's Mac.
Index macMaps()
{
    return index ({
        { "/m/OTSYS Violin 1 A.expressionmap", "OTSYS Violin 1 A", "Orchestral Tools/Berlin Symphonic Strings" },
        { "/m/OTSYS Violin 1 D.expressionmap", "OTSYS Violin 1 D", "Orchestral Tools/Berlin Symphonic Strings" },
        { "/m/OTSYS Violin 2 A.expressionmap", "OTSYS Violin 2 A", "Orchestral Tools/Berlin Symphonic Strings" },
        { "/m/OTSYS Cellos A.expressionmap", "OTSYS Cellos A", "Orchestral Tools/Berlin Symphonic Strings" },
        { "/m/CSSS15 Violins 1 A.expressionmap", "CSSS15 Violins 1 A", "Cinematic Studio Series/Cinematic Studio Strings 1.5" },
        { "/m/SFA7 a - GUT - Main Techniques A ~.expressionmap", "SFA7 a - GUT - Main Techniques A ~", "Spitfire Audio/Albion 7 Solstice/g - Gut Circle Acoustic" },
        { "/m/SFA7 b - GUT - Motors A ~.expressionmap", "SFA7 b - GUT - Motors A ~", "Spitfire Audio/Albion 7 Solstice/g - Gut Circle Acoustic" },
    });
}

std::string nameOf (const Index& ix, const std::vector<int>& g, size_t i = 0) { return i < g.size() ? ix.maps[(size_t) g[i]].name : std::string(); }

Articulation art (const char* name, int key)
{
    Articulation a;
    a.name = name;
    a.keyswitch = key;
    return a;
}
} // namespace

TEST ("patch maps: words made alike, so a patch's name and its map's meet")
{
    CHECK (wordsOf ("Violins I") == std::vector<std::string> ({ "violin", "1" }));
    const auto map = wordsOf ("OTSYS Violin 1 A");   // the code word and the letter count for nothing
    CHECK (std::find (map.begin(), map.end(), "violin") != map.end() && std::find (map.begin(), map.end(), "1") != map.end());
    CHECK_EQ (map.size(), size_t (3));
    CHECK (wordsOf ("Celli") == wordsOf ("Cellos"));
    CHECK (wordsOf ("a - GUT - Main Techniques") == std::vector<std::string> ({ "gut", "main", "technique" }));
    CHECK (wordsOf ("Brass") == std::vector<std::string> ({ "brass" }));   // not "bras"
    CHECK (wordsOf ("Kontakt Factory Library").empty());
}

TEST ("patch maps: the guess is the patch's own library's map, its A before its D")
{
    const auto ix = macMaps();
    bool sure = false;
    const Patch violins { Player::Sine, "Violins I", "Berlin Symphonic Strings", "", "", "744" };
    auto g = guesses (violins, ix, 3, &sure);
    CHECK_EQ (nameOf (ix, g), std::string ("OTSYS Violin 1 A"));
    CHECK_EQ (nameOf (ix, g, 1), std::string ("OTSYS Violin 1 D"));
    CHECK (sure);
    // Not another library's violins.
    for (int i : g) CHECK (ix.maps[(size_t) i].folders.find ("Cinematic") == std::string::npos);

    const Patch celli { Player::Sine, "Celli", "Berlin Symphonic Strings", "", "", "747" };
    CHECK_EQ (nameOf (ix, guesses (celli, ix, 1)), std::string ("OTSYS Cellos A"));

    const Patch gut { Player::Kontakt, "a - GUT - Main Techniques", "Albion Solstice", "The Solstice Orchestra > The Gut Circle", "/x.nki", "" };
    g = guesses (gut, ix, 3, &sure);
    CHECK_EQ (nameOf (ix, g), std::string ("SFA7 a - GUT - Main Techniques A ~"));

    // A library none of the maps are for: nothing offered.
    const Patch other { Player::Kontakt, "Violins", "Kontakt Factory Library 2", "", "/y.nki", "" };
    CHECK (guesses (other, ix, 3, &sure).empty());
    CHECK (! sure);
}

TEST ("patch maps: the links kept, by a key that doesn't change")
{
    CHECK_EQ (keyOf ({ Player::Sine, "Violins I", "Berlin Symphonic Strings", "", "", "744" }), std::string ("sine:744"));
    CHECK_EQ (keyOf ({ Player::Kontakt, "x", "y", "", "/a/b.nki", "" }), std::string ("kontakt:/a/b.nki"));
    Links l;
    l.folders = { "/Users/me/Downloads/Art Conductor Cubase" };
    l.maps["sine:744"] = "/m/OTSYS Violin 1 A.expressionmap";
    CHECK (load (save (l)) == l);
    CHECK (load ("{\"something\": 1}") == Links());
    CHECK (load ("not json") == Links());
}

TEST ("patch maps: the patches and maps found are kept between runs, as the plug-ins are (0187)")
{
    Kept k;
    k.patches = {
        { Player::Sine, "Violins I", "Berlin Symphonic Strings", "", "", "744", "Orchestral Tools" },
        { Player::Kontakt, "a - GUT - Main Techniques", "Albion Solstice", "The Solstice Orchestra \xe2\x80\xba The Gut Circle", "/Volumes/Music/Spitfire/a.nki", "", "Spitfire Audio" },
        { Player::Engine, "Anvil", "Dark Era 2", "Percussion", "/Volumes/Music/ET/Dark Era 2 Library/instruments/Percussion/Anvil.epi", "", "" },
        { Player::Uvi, "BeatBox Anthology 2", "UVI", "", "/Volumes/Music/UVI/BeatBox Anthology 2.ufs", "", "UVI" },
    };
    k.maps = macMaps().maps;
    k.mapFolders = { "/Users/me/Downloads/Art Conductor Cubase" };
    k.said = { "SINE Player: 1 instruments.", "Kontakt: 1 instruments (.nki)." };
    const auto back = loadKept (saveKept (k));
    CHECK (back.has_value());
    if (back) CHECK (*back == k);

    // Not one, or one from a Kalibre that kept something else: read again instead.
    CHECK (! loadKept ("not json").has_value());
    CHECK (! loadKept ("{\"kalibrePatches\": 99, \"patches\": []}").has_value());
    CHECK (! loadKept ("{\"something\": 1}").has_value());
}

TEST ("patch maps: the map put on the track, By Length on, the song's own map used again")
{
    Project p;
    const auto a = edit::addTrack (p, TrackKind::Track, "Violins I");
    const auto b = edit::addTrack (p, TrackKind::Track, "Violins I 2");
    ArticulationMap m;
    m.name = "OTSYS Violin 1 Attribute";
    m.articulations = { art ("Long", 24), art ("Spiccato", 25), art ("Legato", 26) };
    CHECK (! putOn (p, a, m).empty());
    CHECK_EQ (p.articulationMaps.size(), size_t (1));
    CHECK_EQ (p.track (a)->articulationMap, p.articulationMaps[0].id);
    CHECK (p.track (a)->articulateByLength);
    putOn (p, b, m);
    CHECK_EQ (p.articulationMaps.size(), size_t (1));   // the same map, once
    CHECK_EQ (p.track (b)->articulationMap, p.articulationMaps[0].id);
    CHECK (putOn (p, a, m).empty());                     // nothing to change

    // A map with no lengths to pick (effects): put on, By Length left off.
    const auto c = edit::addTrack (p, TrackKind::Track, "FX");
    ArticulationMap fx;
    fx.name = "Effects";
    fx.articulations = { art ("Glissando", 30), art ("Rip", 31) };
    putOn (p, c, fx);
    CHECK (! p.track (c)->articulateByLength);
    CHECK_EQ (p.articulationMaps.size(), size_t (2));
}
