/*
    Patches - every sampler player's patches in one list, and the state that
    puts one into its player without opening it (decision 0183).

    Where each player keeps its list (docs/sessions/2026-12-10.md):
    - SINE Player: its own database, SINELibrary.db (by SINE id).
    - Kontakt: its own database, komplete.db3 (the .nki files).
    - Engine Player: the .epi files in each library's "instruments" folder,
      the libraries from its own list, contents.json (0187).
    - UVI (Falcon): the soundbanks (.ufs) in UVI Portal's install folder. A
      soundbank's contents are encrypted, so its presets aren't listed.
    The app reads those (PatchSources); this is what's done with what's read.

    A state to load:
    - SINE: a VST2-style preset ("VstW", an FXB bank) holding JSON that names
      the instrument by its SINE id. SINE fills in the rest from its own files.
    - Engine: the same shape around Engine's "eaep" block, which holds the
      .epi's own "inst" block and the patch's path; the rest (the player's own
      settings) is taken from another Engine state when there is one.
    - Kontakt: by the drop (KontaktLoad, 0182); nothing written here.
    - UVI: Falcon's state ("UVI4", then XML, compressed with zlib, in the same
      preset shape) with a part whose program is the soundbank's own preset of
      its name ("$BeatBox Anthology 2.ufs/Presets/BeatBox Anthology 2.uvip"),
      the soundbank as the one it needs, and Falcon's browser opened at its
      presets. The compressing is the app's (JUCE's zlib).

    No JUCE in here.
*/

#pragma once

#include <map>
#include <string>
#include <vector>

namespace kal::patches
{

enum class Player { Sine, Kontakt, Engine, Uvi };
constexpr int players = 4;
const char* playerName (Player);   // "SINE Player", "Kontakt", "Engine Player", "UVI"

struct Patch
{
    Player player = Player::Sine;
    std::string name;      // "Violins I", "a - GUT - Main Techniques", "Anvil"
    std::string library;   // "Berlin Symphonic Strings", "Albion Solstice", "Dark Era 2"
    std::string group;     // where in the library: "The Solstice Orchestra > The Gut Circle", "Percussion"
    std::string file;      // the .nki, .epi or .ufs; empty for SINE
    std::string sineId;    // SINE's id ("744"); empty for the others
    std::string developer; // who made it: "Orchestral Tools", "Spitfire Audio"; empty when unknown (0185)
    bool operator== (const Patch&) const = default;
};

// Whether every word of `search` is in the patch's name, library, group or player, case ignored.
bool matches (const Patch&, const std::string& search);

// A player's instruments by name, for a track named after its own (0240, and SINE's 0241): letters
// and numbers compared, case, spaces and punctuation ignored.
class InstrumentNames
{
public:
    InstrumentNames (std::vector<Patch>, Player);
    // Those of that name, each file (SINE's: each id) once. More than one: only the one in a library named as one of
    // `folders` (those the track is in, the nearest first), if there's just one there; else all of
    // them, for the musician to choose from.
    std::vector<Patch> named (const std::string& track, const std::vector<std::string>& folders) const;

private:
    std::map<std::string, std::vector<Patch>> byName;
};

// Who made a patch when its player doesn't say (0185): SINE's are Orchestral Tools', UVI's UVI's;
// otherwise the folder its library is in at the top of a drive other than the system's
// ("/Volumes/Music/Spitfire/Albion ONE/..." is Spitfire's) unless that folder's name is a
// word for a place for libraries ("Kontakt Libraries", "Samples"); then Engine's are Best
// Service's, and the rest unknown (empty).
std::string developerOf (const Patch&);
std::string developerFromPath (const std::string& path);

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
// Engine's libraries' folders, from its own list (contents.json, in Engine Player's settings
// folder: each "product" with its "location"), the turned-off ones left out (0187). Empty
// when it isn't one.
std::vector<std::string> engineLibraries (const std::string& contentsJson);
// The library an .epi belongs to, as Engine names it ("engine.audio.dark.era.2"), from its bytes.
std::string engineLibraryId (const std::string& epi);
// The patch an Engine state holds, by its path as above; empty when none or not Engine's.
std::string enginePatchPath (const std::string& component);

//==============================================================================
// UVI: a soundbank's name from its file ("BeatBox Anthology 2"), its preset of that name, and the
// XML of Falcon's state holding it (the soundbank at `file`).
std::string uviPresetPath (const std::string& soundbank);   // "$BeatBox Anthology 2.ufs/Presets/BeatBox Anthology 2.uvip"
std::string uviXml (const std::string& soundbank, const std::string& file);
// Falcon's state (its own part) around that XML, given compressed by zlib; and back: the
// compressed XML and its size, empty when it isn't a UVI state.
std::string uviState (const std::string& xml, const std::string& zlibbed);
std::string uviCompressed (const std::string& component, unsigned& size);
// Whether a soundbank holds instruments (not Falcon's own resources or tag list).
bool uviPlayable (const std::string& fileName);

} // namespace kal::patches
