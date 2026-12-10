/*
    ContextQuantise - quantising that keeps each beat's feel (decision 0180).

    Plain Quantise moves every note to one grid, so a triplet fill quantised
    to sixteenths stops being triplets. Context Quantise takes the same value
    (the grid, 1/16 say) and decides beat by beat which grid the notes there
    were played to:

    - straight: the value itself;
    - triplet: two thirds of it (1/16 -> 1/16T), three in the space of two;
    - dotted: half of it (1/8 -> 1/16), only where notes sit between the
      value's lines (a dotted eighth's 3/16), not to tighten loose playing.

    Straight is kept unless triplets or dots (whichever fits best) fit clearly
    better: on average
    less than 0.6 of straight's distance, and closer by a tenth of the value at
    least. Each note then goes to the nearest line of its beat's grid, from
    the bar's start. Four on the floor stays on the beat; a triplet fill stays
    triplets.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <set>
#include <vector>

namespace kal::contextq
{

enum class Feel { Straight, Triplet, Dotted };

struct Beat
{
    Tick start = 0, end = 0;
    Feel feel = Feel::Straight;
};

// Where each onset (song ticks) goes, in the same order. `beats`: the beats that
// had onsets, with the feel chosen for each.
std::vector<Tick> targets (const TempoMap&, const std::vector<Tick>& onsets, Tick value, std::vector<Beat>* beats = nullptr);

struct Counts { int straight = 0, triplet = 0, dotted = 0; };

// A MIDI clip's notes (`notes`, or every one when empty) moved to where they go,
// their lengths kept. How many beats of each feel.
Counts quantiseNotes (Project&, Id clip, const std::set<Id>& notes, Tick value);

// An audio clip's hits (seconds in its file) as warp markers on where they go, as
// audiotools::quantiseMarkers places them on one grid.
std::vector<WarpMarker> markers (const AudioData&, const std::vector<double>& hitSeconds, const TempoMap&,
                                 Tick contentStart, Tick contentLength, Tick value, Counts* = nullptr);

} // namespace kal::contextq
