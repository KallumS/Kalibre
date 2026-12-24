/*
    NoteMoving - some notes of a recording moved up or down and the rest left
    as they are (decision 0233): a chord's third a semitone down makes it minor.

    Each moment's sound is shared out between the notes heard in it
    (NoteHearing), by where their harmonics are. What belongs to a note that
    moves is taken out, and put back as far up or down as each harmonic has to
    go; everything else, drums and noise with it, is never touched.

    No JUCE in here. Slow: not for the audio thread.
*/

#pragma once

#include <array>

namespace kal::harmony
{

// `by`: semitones for each pitch class as it sounds in the recording (0 C), 0 to leave it.
void moveNotes (float* const* channels, int numChannels, int samples, double rate, const std::array<int, 12>& by);

} // namespace kal::harmony
