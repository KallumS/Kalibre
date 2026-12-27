# 0236. Track headers as wide as wanted

## Context

The musician, testing 1.0.0 (26 December): the track headers couldn't be made
wider, so long track names were cut off ("Nucleus - 02 16Vlns + 10Vls 8va -
Spiccato"). Their width was 220 points at 100% text and nothing changed it.

## Decision

- **Drag the headers' right edge** (`HeaderEdge`, `Arrange.cpp`): from 150
  points to 800, at 100% text; the width grows and shrinks with View > Text Size.
  It's drawn while the pointer's on it.
- **Double-click the edge** for the standard width.
- **The music keeps a third of the window**, however wide they were made.
- The edge is the headers' own last 4 points, clear of their buttons, so a
  clip that starts at bar 1 keeps its own edge to drag.
- **Kept with the other editing choices** (`Editing.json`), for every song: it's
  the window's, not the song's, so it makes no undo step.

## Consequences

Tested (`TestTrackHelpers.cpp`): dragged wider and narrower, the lanes moving
with it; its limits; a narrower window; double-clicked; read back.
