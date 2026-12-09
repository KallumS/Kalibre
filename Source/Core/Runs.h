/*
    Runs - fast scale runs, arpeggios and glissandi as one thing each (decision 0161).

    A run goes from one note to another over a stretch of time, through a
    scale: the song's, the song's fitted to the chord sounding at each note,
    the chord's own notes (an arpeggio), chromatic, whole tone, pentatonic, or
    every key squeezed in (a glissando). Its notes are evenly spaced, each
    as long as the space (a glissando's run into each other), their velocity
    going from where it starts to where it ends.

    The notes are ordinary notes, marked as the run's, so changing the run
    (its scale, its ends, how loud) makes them again; Make Ordinary Notes lets
    them go. Turn Into a Run reads chosen notes as one: from the first to the
    last, in the scale they fit.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace kal::runs
{

// The notes a run makes in a clip (ticks the clip's own), the run's id on each, no ids
// of their own yet. `p` and `clip` give the song's scale and, for the harmony's scales,
// the chord at each note's place in the song.
std::vector<Note> notesFor (const Project&, const Clip&, const Run&);

// A run added to a clip, its notes with it. Its id.
Id add (Project&, Id clip, Run);
// A run changed: its notes made again.
void change (Project&, Id clip, const Run&);
// The run let go of: its notes stay, ordinary notes now.
void toNotes (Project&, Id clip, Id run);
// The run and its notes taken away.
void remove (Project&, Id clip, Id run);
const Run* find (const Clip&, Id run);

// The chosen notes read as one run: from the first note's start and pitch to the last
// note's end and pitch, in the scale they fit (chromatic, whole tone, the song's,
// pentatonic; else the song's). Nothing for fewer than three notes.
std::optional<Run> fromNotes (const Project&, const Clip&, const std::set<Id>& notes);

// What each scale is called on screen.
std::string name (RunScale);
inline constexpr RunScale allScales[] { RunScale::Song, RunScale::Harmony, RunScale::Arpeggio, RunScale::Chromatic,
                                        RunScale::WholeTone, RunScale::Pentatonic, RunScale::Glissando };

} // namespace kal::runs
