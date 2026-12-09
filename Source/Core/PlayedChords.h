/*
    PlayedChords - revoicing by playing (decision 0177): with Play Chords on,
    each chord played on a MIDI keyboard replaces a chord of the chosen clips
    or range, one after another.

    The stretches ("slots") a played chord replaces, in order: where each of
    the clips' MIDI chords starts (two pitches at least, a melody's single
    notes aren't chords); with no MIDI chords, the harmony lane's chords over
    the range (typed or heard); with neither, each bar.

    A chord played over a slot:
    - each MIDI chord starting in it is fitted to the played chord (each note
      to the nearest note of it, every tone covered where there are notes
      enough, the lowest played note's class at the bottom for an inversion);
    - each audio clip over it is cut at the slot's edges, and the piece in it
      transposed by how far the root moved from the chord that was there (the
      MIDI's, else the harmony lane's, else the key's): audio can follow the
      root; it can't change major to minor;
    - the played chord is written on the harmony lane over the slot.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <set>
#include <string>
#include <vector>

namespace kal::playchords
{

struct Slot
{
    Tick start = 0, end = 0;   // song ticks
    bool operator== (const Slot&) const = default;
};

std::vector<Slot> slots (const Project&, const std::set<Id>& clips, Tick from, Tick to);

// The slot holding `at` (or the first after it); -1 when none.
int slotAt (const std::vector<Slot>&, Tick at);

struct Result
{
    std::string name;          // the played chord's name ("C/E"), or empty
    int midiChords = 0;        // MIDI chords changed
    int audioPieces = 0;       // audio pieces transposed
    int semitones = 0;         // how far the audio moved
};

// `played`: the MIDI notes held, any order. Nothing for no notes; MIDI needs two
// pitch classes at least (audio follows a single note as a root).
Result apply (Project&, const std::set<Id>& clips, const Slot&, const std::vector<int>& played);

} // namespace kal::playchords
