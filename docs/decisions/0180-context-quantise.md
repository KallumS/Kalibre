# 0180. Context Quantise: each beat to the grid it was played to

## Context

Asked (10 December): another quantise, for MIDI and audio, that quantises to
a value but tells whether each part was played straight, in triplets or
dotted, so four on the floor followed by a triplet rhythm keeps both, rather
than everything going to one grid. Its name, the musician's: Context Quantize
(spelt Context Quantise here, as Quantise is everywhere in Kalibre).

## Decision

- **Beat by beat** (`contextq::targets`): the notes (or audio hits) are
  grouped by the beat they land in (a third of the value early counts as on
  time), and three grids tried, each counted from the bar's start: the
  value (straight), two thirds of it (triplets: 1/16 -> 1/16T, which holds
  1/8T and 1/4T too), and half of it (dotted, only when a note sits between
  the value's lines: a dotted eighth's 3/16 with 1/8 chosen).
- **Straight unless clearly not**: triplets or dots (whichever fits best)
  are chosen when their mean distance is under 0.6 of straight's and closer
  by a tenth of the value at least, so loose straight playing stays straight.
- **MIDI**: each note's start to its beat's grid, its length kept (as
  Quantise moves notes); the chosen notes, or all. **Audio**: the hits
  (Split at Transients' finder, 0130) as warp markers on their beats' grids,
  Granular warping when it was off (as Quantise Audio, 0022).
- **Where**: Edit > Context Quantise (⇧Q, in the Keys tab), a right-click on
  the piano roll's Quantise, and Context Quantise Audio on an audio clip's
  menu. One undo step; the message line says how many beats were straight,
  in triplets, dotted.

## Consequences

Tested (`Tests/TestContextQuantise.cpp`): loose four on the floor, a triplet
fill and sixteenths each kept (plain quantise breaks the triplet); dotted
eighths kept at 1/8 (they first went to triplets: whichever fits best now
decides); loose sixteenths stay sixteenths, no beat made triplets; a clip's
notes moved with their lengths kept; `TestOrchestra.cpp` through the
Controller, one undo step, the message, plain Quantise breaking what Context
Quantise kept. Renders 67 and 68.
