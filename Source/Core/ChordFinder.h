/*
    ChordFinder - the chords and the key of a song, from how much of each note
    is in each of its beats (decision 0232). Whether that comes from MIDI's
    notes or a recording (NoteHearing) makes no difference here.

    The whole song is cut into stretches at once, a chord to each, in the way
    that explains best what's heard: a chord's own notes are likely, others a
    little, its root likely in the bass; a change costs something, least on the
    bar. So a passing note doesn't make a chord, and a broken one is one chord.

    No JUCE in here.
*/

#pragma once
#include <array>
#include <vector>

namespace kal::harmony
{

// How much of each pitch class sounds in a beat, in beats: all of it, and the lowest part's.
struct BeatHeard { std::array<double, 12> notes {}, low {}; int beatInBar = 0, beatsInBar = 4; bool silent() const; };
struct FoundChord { int from = 0, to = 0, root = 0, quality = 0; bool operator== (const FoundChord&) const = default; };   // `from` and `to` in beats; `quality` in `qualities()`
struct Quality { const char* name; std::vector<int> notes; double rarity; };
const std::vector<Quality>& qualities();
enum class FromWhat { Notes, Sound };
std::vector<FoundChord> findChords (const std::vector<BeatHeard>&, FromWhat = FromWhat::Notes);

// The keys that fit best, best first.
struct KeyFound { int tonic = 0; bool minor = false; double score = 0; };
std::vector<KeyFound> findKeys (const std::vector<BeatHeard>&, const std::vector<FoundChord>&);
}
