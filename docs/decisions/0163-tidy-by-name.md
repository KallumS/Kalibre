# 0163. Tidy by Name

## Context

The orchestral DAW's Auto Target orders, folders and routes tracks to section buses
by their names.

## Decision

- **Track > Tidy by Name**: tracks named for an orchestral instrument (as
  0157 reads them) go in score order (woodwinds, brass, percussion,
  keyboards and harp, voices, strings; within each, as a score lists them;
  tracks of one instrument keep their order), each family in a folder of
  its own name at the top of the song, used if it's there. A folder sums
  its tracks and takes effects (0005): it's the section's bus. Tracks named
  for no instrument stay as they were. With several tracks chosen, only
  they. One undo step; nothing to do, no step.

## Consequences

Tested (`TestTrackPresets.cpp`). Separate return buses per section aren't
made: folders are Kalibre's buses.
