/*
    Dynamics - a CC1 (mod wheel) line read as written dynamics: pp to ff at its
    peaks and valleys, a hairpin where it rises or falls between them
    (decision 0159). Most orchestral libraries play their dynamics from CC1,
    so the line already says how loud each phrase is; this says it as a score
    would. The CC lane can be drawn this way, and MusicXML carries them.

    The line is read with some slack (a change smaller than `detail` isn't a
    peak or a valley), so a hand's wobble on the wheel isn't written down. A
    marking is written only where the level reaches a different one; a hairpin
    only between two different markings.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <string>
#include <utility>
#include <vector>

namespace kal::dynamics
{

struct Marking { Tick tick = 0; std::string mark; int value = 0; bool operator== (const Marking&) const = default; };
struct Hairpin { Tick start = 0, end = 0; bool crescendo = true; bool operator== (const Hairpin&) const = default; };
struct Reading
{
    std::vector<Marking> marks;
    std::vector<Hairpin> hairpins;
};

// "pp", "p", "mp", "mf", "f", "ff" for a CC value (0-127): six equal bands, the
// quietest below 22.
std::string markFor (int value);

// The marks and hairpins of a line: (tick, value) points, sorted by tick.
// `detail`: the smallest rise or fall (in CC steps) that counts as a swell.
Reading read (const std::vector<std::pair<Tick, int>>& line, int detail = 12);

// A track's controller `cc` on channel `channel` (-1 any) as it plays, in song ticks
// (looped clips unrolled, muted clips left out), sorted.
std::vector<std::pair<Tick, int>> lineOf (const Track&, int cc = 1, int channel = -1);
// A clip's own, in its ticks.
std::vector<std::pair<Tick, int>> lineOf (const Clip&, int cc = 1);

} // namespace kal::dynamics
