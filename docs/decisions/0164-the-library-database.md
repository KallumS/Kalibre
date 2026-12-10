# 0164. The library database

## Context

The orchestral DAW keeps community-maintained settings for sample libraries: their
articulation maps and their negative track delays, applied when an
instrument loads.

## Decision

- `Core/LibraryDb.*`: entries naming a library as its tracks or plug-in
  name it ("CSS", "BBCSO Horns"), a maker if wanted, and what a track
  playing it gets: its articulation map, its delay, its range, a note.
  One JSON file, Library Settings.json, beside the plug-in list.
- When an instrument is added (or a built-in one), the entry that matches
  best (every word of it in the plug-in's name, maker or the track's name;
  the most words) is applied, and the message line says what changed: a
  map copied into the song (or the song's of that name), the delay, the
  range. Not applied again when nothing would change.
- **Track > Library Settings**: Apply Its Library's Settings; Remember This
  Library's Settings… (the track as it's set up); Bring In Shared
  Settings… (merged, the newer replacing the same library's); Share the
  Settings….
- Nothing is in it to begin with: delays measured on the musician's own
  libraries (Fix Note Timings, 0085), not made up.

## Consequences

Tested (`TestTrackPresets.cpp`, `TestOrchestra.cpp`).
