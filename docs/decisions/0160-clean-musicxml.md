# 0160. MusicXML written clean

## Context

MusicXML squared every note to the nearest 1/32, so played-in triplets came
out as 1/32s (0057). The orchestral DAW runs a quantise pass for notation.

## Decision

- Beat by beat (quarter notes, in bars of quarters), the moments that start
  or end there are measured against straight sixteenths and eighth-note
  triplets; a beat is read as triplets when the triplet grid is much nearer
  (under 0.6 of the straight error) and something falls on a third of the
  beat. Notes move to their beat's grid; the song isn't changed.
- Triplet beats are written as eighth- and quarter-note triplets
  (`<time-modification>` 3:2, brackets in the first voice); divisions are
  24 a quarter now, so both grids are whole numbers.
- **File > Clean Up MusicXML's Timing** (on): off writes as before. Kept
  between songs.

## Consequences

Tested: played-off triplets and sixteenths come back on their grids, and
every bar's voices add up (`TestDynamics.cpp`). Sixteenth-note triplets and
quarter-note triplets across two beats are still squared.
