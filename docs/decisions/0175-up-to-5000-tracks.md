# 0175. Up to 5000 tracks

## Context

Asked (9 December): raise the most tracks a song can have from 1000 (0088)
to 5000. A limit is only worth raising if a song that size still works, so
a song of 5000 tracks was measured (a Release build, on the cloud machine):
before the changes below, every edit rebuilt or searched across every track
several times over.

## Decision

- `edit::maxTracks` is 5000; the refusal and its message are as 0088 has
  them ("Unable to add more than 5000 tracks"), from whatever tries to make
  the 5001st. The agents' and scripts' messages take the number from it.
- **Only what's in sight is worked on:**
  - The arrangement makes and updates headers only for rows on screen (the
    others are hidden, not updated), finds them by track directly, and works
    out what's inside a shut folder in one pass. It draws only the rows on
    screen, and a folder's lane reads only the tracks that follow it (they
    always do, `edit::moveTrack`).
  - The mixer keeps its strips by track, making strips only for new tracks
    (or one whose sends changed); only the strips in sight are updated when
    the song changes and metered on each tick; one scrolled into sight
    catches up first.
- **No searching inside loops over every track**: the engine's sync finds
  tracks, outputs, folders and places through its own lookup by id
  (`TrackLookup`), not `Project::track` (a search); the long texts it and
  the mixer build to notice a change have their room made first (a
  `juce::String` copies itself on each append).

Measured with 5000 tracks: laying out the arrangement went from about
750 ms to 11 ms (Debug), 5 ms in Release, and drawing it to about 35 ms.
An edit (Release) took about 80 ms, 190 ms with the mixer open, before the
engine's lookup and the room made for the texts; after, 30 to 60 ms, about
150 ms with the mixer open. Opening the song takes about 2.5 s, once. The
mixer's meters cost nothing for strips out of sight.

- **No thread a track until it records**: each track's player (its
  `TrackSource`) started a thread for writing recordings as it was made;
  5000 of them sat idle, and closing the song stopped them one by one,
  which took over three minutes on Windows (CI's first run of the 5000-track
  test hung there). The thread starts with the track's first recording.

## Consequences

Tested: the limit (`TestTrackKinds.cpp`, 5000 now, the 5001st refused from
a command, the Note Splitter and a script); no recording thread until a
track records (it failed first); the mixer's strips kept when a
track is added, and one out of sight catching up when scrolled to
(`TestUatFound.cpp`). Every other arrangement and mixer test passes as it
was, and the renders look as before. Still proportional to the number of
tracks on each edit: the undo step's copy of the song, and the engine
handing each track what it plays.
