# 0179. Articulations by note length

## Context

Asked (10 December): a button in the piano roll's bar that switches
articulations by note length, as long as the track has an articulation map
(the orchestral DAW's automatic articulations, idea 16 in `docs/research/ORCHESTRAL-DAW.md`).
The musician tied it to maps linked to each sampler patch (to come); it
works with any track's map now.

## Decision

- **By Length**, a toggle in the piano roll's bar (and the notation's), shown
  when the focused track has an articulation map; kept with the track
  (`Track::articulateByLength`), one undo step. Clicked on a map it can't use
  (fewer than two lengths among its articulations), it says why.
- **Picked as the notes play** (`bylength::picks`, used by
  `playback::compile`): a note with no articulation of its own gets one by
  how long it sounds in seconds (tempo counts): up to 0.15 s very short, up to
  0.35 s short, up to 0.7 s middling, longer long; a note that runs into the
  next (a later note starting before it ends, or within 30 ms) is legato,
  unless it's one of a chord's (another note starts with it): legato is for
  a line, a chord's notes play sustain. Nothing is written into the notes.
- **The map's articulations by name** (`bylength::kindOf`, whole words):
  staccatissimo/spiccato, staccato/short, tenuto/détaché/marcato/portato,
  sustain/long/arco/ord, legato/slur; never pizzicato, tremolo, trills,
  harmonics, col legno or effects. The first of each kind is used; a length
  the map has nothing for takes the nearest it has.
- **A note's own articulation always wins.** The articulation lane draws the
  picks outlined, a note's own filled.
- Not taken from the orchestral DAW: per-articulation length ranges set by hand,
  spiccato only for repeated notes, the sustain pedal counting, and
  Generate Articulations (writing the picks into the notes).

## Consequences

Tested (`Tests/TestByLength.cpp`): names sorted into lengths (pizzicato,
tremolo, col legno and trills not); picks by length and the nearest when
missing; a track's compiled MIDI sending the picked keyswitches (spiccato,
legato, sustain) and a note's own (marcato), off sending only its own;
chords running into chords playing sustain, not legato (it failed first).
Render 66.
