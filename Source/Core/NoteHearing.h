/*
    NoteHearing - how much of each note is in a recording, ten times a second
    (decision 0232), for ChordFinder to read chords and a key from.

    The spectrum is laid along the keyboard, in the recording's own tuning;
    what's spread evenly (drums, breath) is taken off; then it's explained as
    notes sounding together, each with its harmonics, so a note's fifth and
    third harmonics aren't taken for notes of a chord.

    No JUCE in here. Slow for the audio thread or the window: call it from a
    thread of its own; `stop` is asked now and then.
*/

#pragma once
#include <array>
#include <functional>
#include <vector>

namespace kal::harmony
{

// How strongly each pitch class sounds, all of it and the bass's, a tenth of a second or so at a time.
struct HeardFrame { std::array<float, 12> notes {}, low {}; };
struct HeardSound { double hop = 0.1; std::vector<HeardFrame> frames; double tuning = 0; };   // seconds a frame; semitones from A 440
HeardSound hearNotes (const float* mono, int samples, double rate, const std::function<bool()>& stop = {});

// Each note by itself: how strongly it sounds in each frame, from MIDI note 28 up.
struct HeardNotes { double hop = 0.1; double tuning = 0; std::vector<std::vector<float>> frames; static constexpr int lowest = 28, count = 73; };
HeardNotes hearEachNote (const float* mono, int samples, double rate, const std::function<bool()>& stop = {});
}
