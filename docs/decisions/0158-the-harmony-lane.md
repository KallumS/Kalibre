# 0158. The harmony lane: chords typed, notes revoiced

## Context

The orchestral DAW's harmony track shows the chords it hears and takes chords typed
over them, and revoices the notes under its regions. Kalibre's chord lane
(0071) showed only what it heard, in the clips asked for.

## Decision

- The chord lane holds chords typed over it (`Project::chords`, regions in
  song ticks, never overlapping). **Double-click** a chord (or an empty bar)
  to type one: Cm7, F#dim, Bbsus4, G7b9, C/E, ♭ and ♯ as well. A typed chord
  is outlined; Kalibre's analysis never replaces it; typing nothing (or
  "auto") gives the stretch back to what's heard. A chord typed inside
  another cuts it. Right-click: Type a Chord Here…, Type the Chord Kalibre
  Hears, Give It Back to What Kalibre Hears, and the revoicing.
- The line between two typed chords **drags** (on the arrangement's grid;
  a 1/16 each at least). One undo step.
- **Revoice the Notes Under It** (or in the loop range): the chosen clips',
  or every pitched clip's, chords (notes starting together) there:
  **Invert Up** (the lowest up an octave), **Invert Down**, **Open the
  Voicing** (drop 2; three notes, the middle up), **Close the Voicing**
  (packed above the bass), **Fit to the Typed Chord** (each note to the
  nearest of its tones, every tone covered where there are notes enough, a
  slash chord's bass at the bottom), **Smooth the Voice Leading** (each
  chord after the first voiced, its own pitch classes kept, as near as can
  be to the one before: of every way to give its notes to the voices, the
  one that moves least). One undo step each.
- `Core/Chords.*`: the parser, voicings, the lane's edits; the chord tones
  of 0157 and the runs of 0161 read the typed chords.

## Consequences

Tested (`TestChords.cpp`). The chord lane still starts with what Kalibre
hears only in clips with Detect Chords on; typed chords show whatever.
