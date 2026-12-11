/*
    PatchMaps - a patch's articulation map, linked once and put on every
    track it goes onto (decision 0184).

    The maps are the musician's own Cubase expression maps (Art Conductor's,
    30,720 on the Mac, filed maker / library / ... / map), found in the
    folders chosen. A patch and a map are linked by the musician: Kalibre
    guesses from their names, which seldom agree word for word ("Violins I"
    is "OTSYS Violin 1 A", "a - GUT - Main Techniques" is "SFA7 a - GUT - Main
    Techniques A"), so a guess is only offered, never taken unasked.

    A guess: the maps whose folders hold the patch's library's words, then
    those sharing the most words with the patch's name and group, words made
    alike first (plurals, "I" as "1", "Celli" as "cello"). Art Conductor's
    "A" maps (Attribute: each note its own articulation, as By Length plays
    them) before its "D" maps (Direction).

    The links and the folders are kept in one JSON file (Kalibre's folder,
    Patch Maps.json), for every song. The patches and maps found are kept too
    (Patches.json, 0187), so they're there at once, as the plug-ins are, and
    read again only when asked.

    No JUCE in here.
*/

#pragma once

#include "Model.h"
#include "Patches.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kal::patchmaps
{

// A map file found in a maps folder.
struct MapFile
{
    std::string path;     // the .expressionmap
    std::string name;     // its file's name without ".expressionmap"
    std::string folders;  // the folders it's in, under the maps folder: "Spitfire Audio/Albion 7 Solstice"
    bool operator== (const MapFile&) const = default;
};

// What's kept: the folders to look in, and each patch's map by the patch's key.
struct Links
{
    std::vector<std::string> folders;
    std::map<std::string, std::string> maps;   // patch key -> the map file's path
    bool operator== (const Links&) const = default;
};

std::string save (const Links&);
Links load (const std::string& text);   // empty when it isn't one

// What was found, kept between runs (0187): the patches, the maps' files, what was said, and the
// maps folders they were read from.
struct Kept
{
    std::vector<patches::Patch> patches;
    std::vector<MapFile> maps;
    std::vector<std::string> said;
    std::vector<std::string> mapFolders;
    bool operator== (const Kept&) const = default;
};
std::string saveKept (const Kept&);
std::optional<Kept> loadKept (const std::string& text);   // nothing when it isn't one, or is another Kalibre's kind

// A patch's key, the same whatever else changes: SINE by its id, the others by their file.
std::string keyOf (const patches::Patch&);

// The patch's library and name as the words compared ("violins i" -> violin, 1).
std::vector<std::string> wordsOf (const std::string& text);

// The maps with their words worked out once, and which maps have each word (30,720 maps: a
// guess looks only at those sharing a word with the patch).
struct Index
{
    std::vector<MapFile> maps;
    std::vector<std::vector<std::string>> names;     // each map's name's words
    std::map<std::string, std::vector<std::string>> folderWords;
    std::map<std::string, std::vector<int>> byWord;  // a word -> the maps with it in their names
};
Index index (std::vector<MapFile>);

// The best maps for a patch, best first, at most `count` (indices into the index's maps): maps
// whose folders (or name) hold half its library's words at least, sharing a word of its name. `sure` is set when the first is clearly the one: its
// library's words all found in its folders, most of the patch's words in its name, and no
// other library's map as near.
std::vector<int> guesses (const patches::Patch&, const Index&, int count, bool* sure = nullptr);

// The map put on a track: the song's own of the same name if it's the same, else added; By
// Length switched on when the map has lengths to pick from. Says what changed, in words.
std::string putOn (Project&, Id track, const ArticulationMap&);

} // namespace kal::patchmaps
