# 0146. Middle C is C3

## Context

29 November: the musician plays C3 on their MIDI keyboard, and Kalibre and
its devices showed C4. Nothing was transposed: the keyboard sends note 60,
and Kalibre named 60 "C4" (scientific pitch, chosen in 0109 so every view
agreed). Their keyboard, like Ableton Live, FL Studio, Cubase and most
keyboards' own labels, calls 60 C3.

## Decision

- **60 is C3**, everywhere Kalibre names a note: the piano roll's keys and
  notes, the info line, the pattern editors, the chord name, the Sounds tab's
  notes, the Sampler's Root and keys, the tuner, Kalibre Drums' and Drum
  Pads' note menus, articulation keyswitches. So note 0 is C-2 and 127 G8.
- **One place names them** (`Core/NoteNames.h`, `notes::name`,
  `notes::octaveOf`, `notes::middleCOctave`); JUCE's `getMidiNoteName` is
  given `middleCOctave`. 0109's point stands: they can't disagree.
- **Files keep their own way.** MusicXML writes scientific octaves (middle C
  is octave 4) because the format says so, and notation's staff positions
  are worked out that way inside; no name on screen comes from them.
- The family's JSFX and ReaScripts (Instrument Creator's **Play C4**, Good
  Idea, …) are carried unchanged and name notes their own way; so do other
  makers' plug-ins.

## Consequences

Tested in the core (failing first): 60 is C3, 0 C-2, 127 G8, 69 A3, from
every naming function; the older tests that wanted C4 now want C3 (the
musician's call, not Kalibre made to pass). Amends 0109, 0094 and 0128.
