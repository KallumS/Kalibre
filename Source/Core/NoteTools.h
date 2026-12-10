/*
    NoteTools - small things done to notes and tracks, from ideas the orchestral DAW
    showed (docs/research/ORCHESTRAL-DAW.md, decision 0157).

    - Double at the Octave: a copy of each chosen note an octave up or down.
    - Remove Duplicate Notes: notes of one pitch starting together (within a
      1/128, as played in) are one note: the longest, at the loudest velocity.
    - Numbered names: "Horn" for four tracks is Horn 1 to Horn 4.
    - Chord tones: what each note is in the chord sounding when it starts
      (R, 3, b3, 5, b7, 9...), from the harmony lane's chord where one is
      typed there (0158), otherwise from everything sounding then.
    - Playable ranges: the lowest and highest notes an instrument plays, by
      the track's name (Flute, Violas, Bass Clarinet) or set on the track.
    - Who plays a note: the tracks with the same note (or the same note an
      octave or more away) sounding at the same time: who's doubling it.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace kal::notetools
{

// A track's notes as they play, in song ticks: looped clips unrolled, cut at the
// clips' edges. Muted clips and notes are left out. `clipId` gives each note's clip.
struct SongNote { Note note; Id clip = 0; };
std::vector<SongNote> songNotes (const Track&);

// Double at the Octave: a copy of each note `octaves` octaves away (1 up, -1 down),
// unless it would leave 0-127 or that note is already there. The copies' ids.
std::set<Id> doubleAtOctave (Project&, Id clip, const std::set<Id>& notes, int octaves);

// Remove Duplicate Notes in a clip (only among `notes`, or every note when empty):
// notes of the same pitch starting within `together` are one, the longest kept at
// the loudest velocity of them. How many were taken away.
int removeDuplicates (Project&, Id clip, const std::set<Id>& notes = {}, Tick together = PPQ / 32);

// "Horn" for 4: Horn 1, Horn 2, Horn 3, Horn 4; for 1 just "Horn". A name that
// ends in a number already counts on from it ("Violin 2" for 2: Violin 2, Violin 3).
std::vector<std::string> numberedNames (const std::string& base, int count);

// What a pitch is in a chord with this root: "R", "b9", "9", "b3", "3", "11", "#11",
// "b5", "5", "#5", "b13", "13", "6", "bb7", "b7", "7".
std::string chordTone (int pitch, int rootPc, const std::vector<int>& chordPitches);

// Each note of the clip and what it is in the chord sounding when it starts. A note
// in no chord (fewer than two pitch classes sounding) has none.
std::map<Id, std::string> chordTones (const Project&, Id clip);

// The chord (its pitches) sounding at a song tick: the harmony lane's typed chord
// there if there is one (0158), otherwise every pitched note sounding.
std::vector<int> chordAt (const Project&, Tick);

// The lowest and highest notes an instrument plays (MIDI numbers, middle C 60).
struct PlayRange
{
    int low = -1, high = -1;
    bool known() const { return low >= 0 && high >= low; }
    bool contains (int pitch) const { return ! known() || (pitch >= low && pitch <= high); }
    bool operator== (const PlayRange&) const = default;
};
// By the instrument's name, in English, plurals and the usual shorthands too
// ("Vlns", "Vc", "Tbn"): unknown when the name names no instrument.
PlayRange rangeFor (const std::string& name);
// The track's own range if one's set on it, otherwise its name's.
PlayRange rangeOf (const Track&);
// The instrument the name names ("Bass Clarinet"), or empty.
std::string instrumentIn (const std::string& name);

// The tracks (other than `except`) with a note of the same pitch class sounding at
// some moment of [from, to): `exact` when it's the very same pitch.
struct Doubler { Id track = 0; bool exact = false; bool operator== (const Doubler&) const = default; };
std::vector<Doubler> doublers (const Project&, int pitch, Tick from, Tick to, Id except = 0);

// Give To (0178): the chosen notes of a clip copied to each of these tracks at the same
// place in the song: into the track's clip there (lengthened to hold them), else a new
// clip from the first one's bar to the bar after the last ends. Not to the clip's own
// track, nor to anything that isn't an ordinary track. Articulations and runs are the
// clip's track's, so they aren't carried. `move`: taken out of the clip too. How many
// notes were given (each copy counted).
int giveTo (Project&, Id clip, const std::set<Id>& notes, const std::vector<Id>& tracks, bool move);

} // namespace kal::notetools
