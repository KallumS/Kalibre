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

// A name read back ("C3", "f#5", "Bb-1", "E♭4"): its pitch, or -1 when it isn't one
// or is off the keyboard. Middle C is C3, as on screen.
inline int parse (std::string s)
{
    std::string t;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s.compare (i, 3, "\xe2\x99\xad") == 0) { t += 'b'; i += 2; }
        else if (s.compare (i, 3, "\xe2\x99\xaf") == 0) { t += '#'; i += 2; }
        else if (s[i] != ' ') t += s[i];
    }
    if (t.empty()) return -1;
    static const int letters[] { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
    const char l = (char) (t[0] >= 'a' && t[0] <= 'z' ? t[0] - 32 : t[0]);
    if (l < 'A' || l > 'G') return -1;
    int pc = letters[l - 'A'];
    size_t i = 1;
    while (i < t.size() && (t[i] == '#' || t[i] == 'b')) { pc += t[i] == '#' ? 1 : -1; ++i; }
    if (i >= t.size()) return -1;
    bool negative = false;
    if (t[i] == '-') { negative = true; ++i; }
    if (i >= t.size() || t[i] < '0' || t[i] > '9') return -1;
    int octave = 0;
    while (i < t.size() && t[i] >= '0' && t[i] <= '9') octave = octave * 10 + (t[i++] - '0');
    if (i != t.size()) return -1;
    if (negative) octave = -octave;
    const int pitch = (octave - middleCOctave + 5) * 12 + pc;
    return pitch >= 0 && pitch <= 127 ? pitch : -1;
}

} // namespace kal::notes
