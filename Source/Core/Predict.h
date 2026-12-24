/*
    Predict - how the notes put into a clip so far might go on (decision 0224).

    The rest of a clip after its last note, up to four bars of it, made from
    two things: the notes that are there (their rhythm, lengths, chords,
    loudness and register) and an idea from Good Idea's engine (Ideas.h) in the
    song's key, or in the key the notes are in when they aren't in the song's.
    Drums go on as they began, or as one of Good Idea's grooves. A number
    chooses: the same notes and number always give the same answer, the next
    number another.

    The idea engine is Lua: call from one thread, as Ideas.h says.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <vector>

namespace kal::predict
{

// The notes that might come next, in the clip's own ticks, in order; no ids. None for a clip
// with no notes, or with no room after them.
std::vector<Note> rest (const Project&, Id clip, int seed);

} // namespace kal::predict
