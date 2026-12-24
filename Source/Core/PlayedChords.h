/*
    PlayedChords - revoicing by playing (decision 0177): with Play Chords on,
    each chord played on a MIDI keyboard replaces a chord of the chosen clips
    or range, one after another.

    The stretches ("slots") a played chord replaces, in order: the clips'
    harmony, beat by beat, a new stretch where it changes; with no MIDI, the
    harmony lane's chords (typed, then heard); and never longer than a bar.

    A chord played over a slot:
    - every MIDI note starting in it keeps its start, length and velocity
      (triplet staccatos stay triplet staccatos); its pitch takes the part it
      had in the chord there in the played one (root to root, third to
      third, fifth to fifth, seventh to seventh), a note no part of it moves
      as the root moved, and the notes keep their order low to high, so a
      line keeps its shape; an inversion played puts its bass lowest;
    - each audio clip over it is cut at the slot's edges, and the piece in it
      transposed by how far the root moved from the chord that was there (the
      MIDI's, else the harmony lane's, else the key's): audio can follow the
      root; it can't change major to minor;
    - the played chord is written on the harmony lane over the slot.

    A chord typed over the one there does the same from its name (decision 0233),
    and moves single notes inside a recording, so audio can go from major to minor.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <array>
#include <optional>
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
    int midiNotes = 0;         // MIDI notes in the slot taken (changed, or already right)
    int audioPieces = 0;       // audio pieces transposed
    int semitones = 0;         // how far the audio moved
};

// `played`: the MIDI notes held, any order. Nothing for no notes; MIDI needs two
// pitch classes at least (audio follows a single note as a root).
Result apply (Project&, const std::set<Id>& clips, const Slot&, const std::vector<int>& played);

//==============================================================================
// A chord typed over the one there, the notes under it following (decision 0233).

// How far each pitch class goes from one chord to another (0 C): a part of the old chord
// to the same part of the new one, anything else as the root goes. None when either isn't a chord.
std::optional<std::array<int, 12>> movesBetween (const std::string& from, const std::string& to);

struct Changed
{
    int midiNotes = 0;             // moved or added
    struct Piece { Id clip; std::array<int, 12> by; };
    std::vector<Piece> audio;      // pieces whose recordings have notes to move (NoteMoving), whoever asked does it
    int transposed = 0;            // pieces of audio that only had to be transposed
};
// The clips' part in [slot) changed from the chord `from` to `to`: MIDI's notes moved, a
// seventh added to a chord that gets one; audio cut at the slot's edges, and transposed when
// every note goes as far. `to` is written on the harmony lane.
Changed change (Project&, const std::set<Id>& clips, const Slot&, const std::string& from, const std::string& to);

} // namespace kal::playchords
