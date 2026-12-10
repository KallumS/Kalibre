/*
    Chords - chords typed by name, and voicing notes (decision 0158).

    The harmony lane (the chord lane, made editable) holds chords typed over
    what Kalibre hears: "Cm7", "F#dim", "Bbsus4", "G7b9", "C/E". A typed chord
    is never replaced by the analysis; an empty name hands it back.

    Voicing the notes under chords, the orchestral DAW's Voicing card in Kalibre's way:
    - Invert Up (the lowest note up an octave), Invert Down (the highest down);
    - Open (drop 2: the second from the top down an octave), Close (every note
      packed into the octave above the bass);
    - Fit to the Chord: each note to the nearest note of the typed chord, every
      tone of it played where there are notes enough;
    - Smooth Voice Leading: each chord after the first voiced as near as it can
      be to the one before, its own notes kept (only their octaves move).

    A chord here is the notes that start together (noteselect::chords), two
    pitches at least: a melody's single notes are left as they are.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <set>
#include <string>
#include <vector>

namespace kal::chords
{

struct Chord
{
    int root = -1;                 // pitch class, 0 C
    int bass = -1;                 // a slash chord's bass, or -1
    std::vector<int> intervals;    // above the root, the root (0) first
    bool valid() const { return root >= 0 && ! intervals.empty(); }
};

// "C", "Cm", "Cmin7", "C7", "Cmaj7", "CM7", "C6", "Cm6", "Cdim", "Cdim7", "Cm7b5",
// "Cø", "Caug", "C+", "Csus2", "Csus4", "C9", "Cmaj9", "Cm9", "C11", "C13", "C7b9",
// "C7#9", "C7#11", "Cadd9", "C5", "C/E"; sharps and flats as # b ♯ ♭. Invalid when it
// isn't a chord.
Chord parse (const std::string&);

// Its pitch classes, the root's first.
std::vector<int> pitchClasses (const Chord&);

// The chord voiced close in root position from the root nearest below `around`;
// `notes` of them (0: one of each tone; more doubles from the bottom up).
std::vector<int> voice (const Chord&, int around, int notes);

// A voicing changed (sorted low to high in, and out).
std::vector<int> invertUp (std::vector<int>);
std::vector<int> invertDown (std::vector<int>);
std::vector<int> open (std::vector<int>);
std::vector<int> close (std::vector<int>);
// Each pitch to the nearest note of the chord, every tone covered where it can be.
std::vector<int> fitTo (std::vector<int>, const Chord&);
// `next`'s pitch classes voiced as near as can be to `previous`.
std::vector<int> leadFrom (const std::vector<int>& previous, std::vector<int> next);

//==============================================================================
// The harmony lane's chords.

// A chord typed over [start, end): what was typed there before is cut away. An empty
// name clears it. Returns the region's id (0 when cleared). Regions stay sorted.
Id type (Project&, Tick start, Tick end, const std::string& name);
// The line between a region and the next moved to `at` (a 1/16 each at least).
void moveChange (Project&, Id regionBefore, Tick at);
void remove (Project&, Id region);
// The region at a tick, or nullptr.
const ChordRegion* at (const Project&, Tick);

enum class Revoice { InvertUp, InvertDown, Open, Close, FitToChord, VoiceLeading };
// The chords of the clips' notes starting in [from, to) changed: one at a time, or in
// order for Voice Leading; Fit to the Chord reads the typed chord at each. How many
// chords were changed.
int revoice (Project&, const std::set<Id>& clips, Tick from, Tick to, Revoice);

} // namespace kal::chords
