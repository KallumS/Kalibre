/*
    NoteNames - what a note is called on screen (decision 0146).

    Middle C (MIDI note 60) is C3, as the musician's keyboard names it, and as
    Ableton Live, FL Studio, Cubase and most keyboards do. So note 0 is C-2 and
    127 is G8. Every name Kalibre shows comes from here (and JUCE's
    getMidiNoteName is given middleCOctave), so they can't disagree again
    (0109). Files keep their own way: MusicXML writes scientific octaves
    (middle C is octave 4) because that's what the format says.

    No JUCE in here.
*/

#pragma once

#include <string>

namespace kal::notes
{

inline constexpr int middleCOctave = 3;

// The octave number shown for a pitch: 60 is middleCOctave.
inline int octaveOf (int pitch)
{
    const int down = pitch >= 0 ? pitch / 12 : (pitch - 11) / 12;
    return down - 5 + middleCOctave;
}

// "C3", "F#5": sharps, as a keyboard's keys are named.
inline std::string name (int pitch)
{
    static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return std::string (names[((pitch % 12) + 12) % 12]) + std::to_string (octaveOf (pitch));
}

} // namespace kal::notes
