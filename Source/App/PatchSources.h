/*
    PatchSources - every sampler player's patches, read from where each keeps
    its own list (decision 0183), and one put on a new track.

    - SINE Player: SINELibrary.db (Application Support/Orchestral Tools/SINE
      Player), its installed instruments (those with a microphone position
      that has files), by collection.
    - Kontakt: komplete.db3 (Application Support/Native Instruments/Kontakt 8,
      or 7), its .nki files, by library and bank; snapshots (.nksn) left out.
    - Engine Player: the .epi files in each library's "instruments" folder,
      the libraries from Engine's own list, contents.json (0187).
    - UVI: the soundbanks (.ufs) in UVI Portal's install folder, put into
      Falcon with the soundbank's preset of its own name, or Falcon's browser
      opened at its presets when there's none.

    Both databases are opened read only, as they are (SQLite's "immutable"),
    never written. Untried on Windows (the same places under AppData); Linux
    has none of these players.

    A patch on a new track: the player added with the patch's state already in
    it, one undo step, then checked a few seconds later by reading the
    player's state back (SINE: the instrument and its articulations, which
    make the track's map, 0182; Engine: the patch's path). Kontakt is loaded
    by the drop (KontaktLoad, 0182), at once when it's been loaded before.
*/

#pragma once

#include "PatchMaps.h"
#include "Files.h"
#include "Text.h"
#include "Patches.h"
#include "Model.h"


#include <memory>
#include <optional>

namespace kal
{
class Controller;
}

namespace kal::patchsources
{

struct Found
{
    std::vector<patches::Patch> patches;   // sorted (patches::sort)
    std::vector<kf::String> said;          // what was read, or why not, a line a player
    patchmaps::Index maps;                 // the expression maps in the maps folders (0184)
    kf::String mapsFolderFound;            // a folder of maps found when none was chosen (Art Conductor's)
};

// Reads every player's list, and the maps in `mapFolders` (when none, an Art Conductor folder
// in Downloads, Documents or Music is looked for). Slow (seconds): call it off the message thread.
Found scan (const std::vector<std::string>& mapFolders);

// What was found, kept between runs (0187): Patches.json, beside the plug-in list, shown at once
// as the plug-ins are, and read again only when asked (Look Again) or when it was read from other
// maps folders. Nothing when there's none to use.
kf::File keptFile (const Controller&);
std::optional<Found> loadKept (const Controller&, const std::vector<std::string>& mapFolders);
void keep (const Controller&, const Found&, const std::vector<std::string>& mapFolders);

// Kontakt's or SINE's instruments alone (0240, 0241): from what's kept, else read from its own list.
std::shared_ptr<const patches::InstrumentNames> instruments (const Controller&, patches::Player);

// SINE Players holding nothing, each to be given the instrument its track is named after (0241):
// their settings, ready to give them, and the names of those left empty.
struct SineByName
{
    std::vector<std::pair<Id, std::string>> states;   // device -> its settings, as the song keeps them
    std::vector<kf::String> several, notFound;
    std::vector<kf::String> away;                     // libraries whose samples aren't on this computer
    void give (Project&) const;                       // the settings, put in the song
    kf::String said() const;                          // in words, for the message line; empty when there were none
};
// Whether a SINE instrument's samples are there, by its id, as SINE's own list says where: SINE lists
// ones it can't find too, and opens them hollow (0241). A test puts its own in.
extern std::function<bool (const std::string& sineId)> sineSamplesThere;
// Whether it's a SINE Player with no instrument in the song.
bool isEmptySine (const Device&);
// For those of `devices` that are empty SINE Players, by their tracks' names in `project`.
SineByName sineByName (const Controller&, const Project&, const std::vector<Id>& devices);

// The links between patches and maps, and the maps folders (0184): Patch Maps.json, beside the
// plug-in list.
kf::File linksFile (const Controller&);
patchmaps::Links loadLinks (const Controller&);
void saveLinks (const Controller&, const patchmaps::Links&);

// A map file read (a Cubase expression map, or Logic's or Reaticulate's); nothing when it can't be.
std::optional<ArticulationMap> readMap (const kf::File&);

// Where each list is; non-existent files when the player isn't installed.
kf::File sineDatabase();
kf::File kontaktDatabase();
kf::File engineList();   // Engine Player's contents.json

// The patch on a new track after the chosen one, named after it, with its linked map (and By
// Length) when it has one. Says what happened.
void addOnNewTrack (Controller&, const patches::Patch&);

} // namespace kal::patchsources
