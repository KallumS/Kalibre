# 0182. Sampler players: SINE's map from its own state, and loading an .nki into Kontakt (a test)

## Context

Asked (10 December): sampler players' patches in Kalibre's browser, as
the orchestral DAW lists SINE and Kontakt (`docs/research/ORCHESTRAL-DAW.md`). With the
musician's Mac attached, what each keeps was looked at, read only
(`docs/sessions/2026-12-10.md`):

- **SINE Player** lists every instrument it has, with its articulations, in
  one database, and its saved state is plain JSON: each instrument loaded
  (by SINE id and title), and its articulations in order, each with the key
  that switches to it. The orchestral DAW writes a SINE state for every instrument
  itself (889 in 26 seconds) and makes the track's articulations from SINE's
  list.
- **Kontakt** lists every library and .nki in its own database
  (`komplete.db3`). Its state is Native Instruments' compressed container,
  not the .nki. The orchestral DAW's log shows how it loads an .nki: Kontakt's window
  opened hidden, the file dropped on it, the state watched until it changes,
  then kept, so the next load is the state alone.

The plan was SINE's articulations first, then a test of loading an .nki for
the musician to try, comparing the orchestral DAW's drop with handing Kontakt the file
as its state ("wrap"), the musician's choice.

## Decision

- **A SINE track's articulation map is made from SINE's state**
  (`Source/Core/Players.cpp`): every articulation in SINE's order, named as
  SINE names it, with its keyswitch (the instrument's shift included); with
  several instruments in one SINE, each one's on its channel, its title
  before each name. The map is named after the instruments, ending
  " (SINE)" ("Celli (SINE)"), which is how Kalibre tells a map SINE made from
  one the musician chose.
- **When**: as SINE is added to a track, and while SINE's window is open,
  looked at every two seconds (and as soon as SINE says its state changed),
  so a change of instrument in SINE gives the track the new map. One undo
  step ("SINE Articulations"), said in the message line. A map the musician
  chose is never replaced; tracks with the same instrument share one map.
- **Kontakt, a test**: Track > Library Settings > **Load an .nki by Dropping
  It…**, **…by Wrapping It…**, **…Both Ways, to Compare…** for a track whose
  instrument is Kontakt (`Source/App/KontaktLoad.cpp`). Dropping does what
  the orchestral DAW does: Kontakt's window off the screen (or the open one), the file
  handed to its view as a Finder drop would be (`KontaktDropMac.mm`), the
  state watched until it moves and settles (30 seconds at most), then kept
  in Application Support/Kalibre/Kontakt States by the file and its date, so
  the same .nki loads at once next time. Wrapping hands Kontakt the file's
  bytes as its state. Compare tries Wrap, puts Kontakt back, then Drop. The
  message line says what each did, with the state's size before and after.
  A load is one undo step. Only the Mac drops; Windows and Linux have Wrap
  and the kept states.

## Consequences

SINE tracks get their articulations with nothing to import, checked against
the musician's own song (22 articulations each for Violins I and Celli) and
all 889 SINE states the orchestral DAW made on the Mac. Kontakt's two ways are for the
musician to try: what they find decides how the browser loads Kontakt
patches (the next step, with SINE's and Kontakt's lists read from their own
databases). Wrapping is not expected to work, as Kontakt's state is a
different container from the .nki; it's cheap to try. Tested: JUCE's base64
and VST3 wrapper both ways, SINE's instruments and map, a track's map
following its state and the musician's own kept (`TestPlayers`).
