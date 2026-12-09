/*
    TrackPresets - tracks kept to use again, and tracks tidied by their names.

    A track preset (decision 0162) is one or more tracks as they're set up:
    instruments and effects with their settings, sends and the returns they
    go to, routing, volume, pan, modulators, articulation map, delay, range.
    A folder brings everything in it. No clips or automation: a preset is a
    setup, not music. Loading one adds its tracks with new ids throughout.

    Tidy by Name (decision 0163): tracks named for an orchestral instrument
    are put in score order (woodwinds, brass, percussion, keyboards and harp,
    voices, strings; within each, the instruments as a score lists them)
    and each family into a folder of its own, the folder summing them: its
    section bus (folders are buses, 0005). A folder of the family's name
    that's there already is used. Tracks named for no instrument stay where
    they are.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <string>
#include <vector>

namespace kal::presets
{

// The tracks to save for these (in song order): each one, everything inside a folder,
// and the returns they send to; their clips, takes and automation left out.
std::vector<Track> extract (const Project&, const std::vector<Id>& tracks);
// The maps those tracks use, from the song.
std::vector<ArticulationMap> mapsUsed (const Project&, const std::vector<Track>&);

// The preset's tracks added after `after` (0: at the end), inside `parent`; returns
// that were in it and are in the song already (by name) are used instead of added.
// The articulation maps come too, unless the song has one of the same name. The new
// tracks' ids, the first first.
// `reuseReturns` false: every return comes in as a new one (an imported song's, 0174).
// `mergeFolders`: a folder named as one already in the song where it would go (any
// case), its tracks go into that one, at its end, and the same for the folders inside
// it; `merged` counts them. Imported songs fill one Strings folder, not one each (0174).
std::vector<Id> insert (Project&, std::vector<Track> preset, const std::vector<ArticulationMap>& maps, Id after = 0, Id parent = 0,
                        bool reuseReturns = true, bool mergeFolders = false, int* merged = nullptr);

//==============================================================================
// Tidy by Name (0163).
enum class Family { Woodwinds, Brass, Percussion, Keyboards, Voices, Strings, None };
const char* familyName (Family);   // "Woodwinds", "Brass", ... "Keyboards & Harp"
Family familyOf (const std::string& trackName);
// The family a folder's name stands for (Strings, Brass, Woodwinds, Keyboards & Harp,
// Choir...), as familyOf reads a track's name (0176).
Family familyOfFolder (const Project&, Id folder);
// Every track outside any folder whose name is of the folder's family, moved into
// it, after what's in it, in score order (those with no place in a score last).
// Their ids; nothing when the folder's name is no family (0176).
std::vector<Id> gather (Project&, Id folder);
// Where the instrument comes in a score (lower first); -1 for none.
int scoreOrder (const std::string& trackName);
// The tracks (every one when empty) put in score order, into a folder for each family.
// How many tracks moved.
int tidy (Project&, const std::vector<Id>& tracks = {});

} // namespace kal::presets
