/*
    PatchSources - every sampler player's patches, read from where each keeps
    its own list (decision 0183), and one put on a new track.

    - SINE Player: SINELibrary.db (Application Support/Orchestral Tools/SINE
      Player), its installed instruments (those with a microphone position
      that has files), by collection.
    - Kontakt: komplete.db3 (Application Support/Native Instruments/Kontakt 8,
      or 7), its .nki files, by library and bank; snapshots (.nksn) left out.
    - Engine Player: the .epi files in each "<Name> Library/instruments"
      folder on the drives and in the home folder (Engine keeps no list).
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

#include "Patches.h"
#include "Model.h"

#include <juce_core/juce_core.h>

namespace kal
{
class Controller;
}

namespace kal::patchsources
{

struct Found
{
    std::vector<patches::Patch> patches;   // sorted (patches::sort)
    juce::StringArray said;                // what was read, or why not, a line a player
};

// Reads every player's list. Slow (seconds): call it off the message thread.
Found scan();

// Where each list is; non-existent files when the player isn't installed.
juce::File sineDatabase();
juce::File kontaktDatabase();

// The patch on a new track after the chosen one, named after it. Says what happened.
void addOnNewTrack (Controller&, const patches::Patch&);

} // namespace kal::patchsources
