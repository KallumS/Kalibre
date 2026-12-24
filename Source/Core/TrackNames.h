/*
    TrackNames - a name of two words for a new track (decision 0222).

    For a track added with no name of its own while Track > Random Names for
    New Tracks is on: "Velvet Harbour", "Quiet Comet". Never one the song has
    already.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <string>

namespace kal::tracknames
{

// The same number gives the same name, in a song that hasn't it yet.
std::string twoWords (const Project&, unsigned int seed);

} // namespace kal::tracknames
