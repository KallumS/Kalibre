/*
    ByLength - articulations picked by how long notes sound (decision 0179),
    the orchestral DAW's automatic articulations in Kalibre's way.

    A track with an articulation map can play its notes' articulations by
    length (Track::articulateByLength, the piano roll's By Length button):
    each note without an articulation of its own gets one as it plays, by
    how long it sounds in seconds (so tempo counts) and whether it runs into
    the next note:

        very short (up to 0.15 s)   staccatissimo, spiccato
        short (up to 0.35 s)        staccato
        middling (up to 0.7 s)      tenuto, detache, marcato, portato
        long                        sustain, long, arco
        running into the next       legato (a line's notes: not a chord's)

    The map's articulations are sorted into those by their names
    ("Spiccato", "Stacc", "Sus", "Leg"...); pizzicato, tremolo, trills,
    harmonics and effects are never picked. A length the map has nothing
    for takes the nearest it has. A note's own articulation always wins.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <map>
#include <string>

namespace kal::bylength
{

enum class Kind { VeryShort, Short, Middle, Long, Legato, None };

// What an articulation's name says it is, by length.
Kind kindOf (const std::string& name);

// The articulation (an index into the map) for a note this long, running into the
// next or not; -1 when the map has nothing to pick.
int pick (const ArticulationMap&, double seconds, bool legato);

// Whether a map has two lengths at least to pick from: By Length is offered then.
bool usable (const ArticulationMap*);

// The picks for a clip's notes with no articulation of their own, by note id.
std::map<Id, int> picks (const Project&, const Track&, const Clip&);

} // namespace kal::bylength
