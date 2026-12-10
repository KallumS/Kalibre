/*
    Patches - every sampler player's patches in one list, and the state that
    puts one into its player without opening it (decision 0183).

    Where each player keeps its list (docs/sessions/2026-12-10.md):
    - SINE Player: its own database, SINELibrary.db (by SINE id).
    - Kontakt: its own database, komplete.db3 (the .nki files).
    - Engine Player: the .epi files in each library's "instruments" folder.
    The app reads those (PatchSources); this is what's done with what's read.

    A state to load:
    - SINE: a VST2-style preset ("VstW", an FXB bank) holding JSON that names
      the instrument by its SINE id. SINE fills in the rest from its own files.
    - Engine: the same shape around Engine's "eaep" block, which holds the
      .epi's own "inst" block and the patch's path; the rest (the player's own
      settings) is taken from another Engine state when there is one.
    - Kontakt: by the drop (KontaktLoad, 0182); nothing written here.

    No JUCE in here.
*/

#pragma once

#include <string>
#include <vector>

namespace kal::patches
{

enum class Player { Sine, Kontakt, Engine };
const char* playerName (Player);   // "SINE Player", "Kontakt", "Engine Player"

struct Patch
{
    Player player = Player::Sine;
    std::string name;      // "Violins I", "a - GUT - Main Techniques", "Anvil"
    std::string library;   // "Berlin Symphonic Strings", "Albion Solstice", "Dark Era 2"
    std::string group;     // where in the library: "The Solstice Orchestra > The Gut Circle", "Percussion"
    std::string file;      // the .nki or .epi; empty for SINE
    std::string sineId;    // SINE's id ("744"); empty for the others
    bool operator== (const Patch&) const = default;
};

// Whether every word of `search` is in the patch's name, library, group or player, case ignored.
bool matches (const Patch&, const std::string& search);

// In the order shown: by player, then library and group; within a group, as they came.
void sort (std::vector<Patch>&);

//==============================================================================
// The VST2-style preset SINE and Engine keep as their VST3 state: "VstW", then an FXB bank
// ("CcnK", "FBCh") whose chunk is the player's own. The chunk, or empty when it isn't one.
std::string fxbChunk (const std::string& component);
// The other way: `chunk` in that shape, the player known by its four-letter id.
std::string fxbAround (const std::string& chunk, const std::string& fxId, unsigned fxVersion, unsigned programs);

// SINE's state for one instrument, by its SINE id and title: the plug-in's own part (wrap it
// with players::wrapVst3Component for the song).
std::string sineState (const std::string& sineId, const std::string& title);

// Engine's state for the .epi `epi` (its bytes), at `path` ("engine.audio.dark.era.2/instruments/
// Percussion/Anvil.epi"); the player's own settings from `from` (another Engine state, the
// plug-in's own part) when given. Empty when `epi` isn't an Engine instrument.
std::string engineState (const std::string& epi, const std::string& path, const std::string& from = {});
// The library an .epi belongs to, as Engine names it ("engine.audio.dark.era.2"), from its bytes.
std::string engineLibraryId (const std::string& epi);
// The patch an Engine state holds, by its path as above; empty when none or not Engine's.
std::string enginePatchPath (const std::string& component);

} // namespace kal::patches
