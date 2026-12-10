# 0167. Loading and freezing as needed

## Context

The orchestral DAW loads instruments only as they're needed and freezes tracks when
the computer is busy, so a 1,000-track template plays on a laptop.

## Decision

- **Track > Load Instruments Only When Needed**: a track with an instrument
  and no clips, not chosen, not armed, frozen, fed by another track (a Note
  Splitter's output), a sidechain source or another track's instrument
  outputs, waits with its plug-ins unloaded: the engine is synced with a
  copy of the song where they're off. Their settings are kept in the song
  first (`storeDeviceStates`); the song itself is unchanged and nothing is
  an undo step. Chosen, armed, or given a clip, it loads again.
- **Track > Freeze Tracks When the Computer Is Busy**: while playing, the
  load and each track's are watched; after a playback that went past three
  quarters, once it stops, the heaviest tracks not chosen or armed are
  frozen (0080) until it would be under two thirds. Choosing one unfreezes
  it. Freezing renders, so it waits for playback to stop.
- Both kept between songs.

## Consequences

Loading tested (`TestOrchestra.cpp`). The automatic freeze needs a busy
computer to show: to try on the Mac.
