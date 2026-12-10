# 0170. Keep Loaded, and what stays put

## Context

The musician's answers to the orchestral DAW UAT's questions (0169): the export
queue's buttons should stay put; the piano roll should scroll to notes
moved or added out of view; the track header's right-click menu should not
gain the new track items (Library Settings, Playable Range…, Carry On stay
in the Track menu). And a new ask: a button on each track's header to stop
loading as needed unloading that track (0167).

## Decision

- **Keep Loaded**: an **L** on the track's header, lit (the accent) when
  on, beside M, S and R. A track kept loaded is never unloaded or frozen
  for you, by **Load Instruments Only When Needed** or **Freeze Tracks When
  the Computer Is Busy**. Saved with the song (`Track::keepLoaded`); a
  click is one undo step ("Keep Loaded"). It shows only while one of the
  two is on, and only on tracks it could act on
  (`Controller::mayUnload`): an instrument track with nothing to play for
  loading, a track with clips and plug-ins for freezing, or a track kept
  loaded, so it can be let go. Everywhere would have squeezed short
  names to "…" in nested folders (seen in the render).
- **The export queue's window is one size**: its list is a fixed box that
  scrolls (eight lines; a long name ends in "…"), under a sentence that
  doesn't change, and its four buttons are always there, **Take the Last
  One Out** and **Export Everything…** dimmed with nothing queued.
  `orchestra::exportQueueWindow` builds it, for the test and the render.
- **The piano roll follows changed notes**: when notes in the clip shown
  are moved (start or pitch) or added, by a key, a command, Undo, an agent
  or a recording, and some are out of view, it scrolls the least it can to
  show their starts and rows. Changes that move nothing (velocity, length)
  and notes added where they're seen leave it where it is. Not while the
  mouse is down in it: a drag shows its own notes and scrolls at the edge.
- **The header's right-click menu stays as it is.**

## Consequences

Tested (`TestOrchestra.cpp`): the queue's window and buttons the same
with nothing, one and fifteen long exports; the piano roll scrolled to a
note moved four bars on and up, and to one added low, and not for a
velocity change or a note added in view; Keep Loaded's button, undo, the
song file, and both kinds of unloading. Renders 61 and 62.
