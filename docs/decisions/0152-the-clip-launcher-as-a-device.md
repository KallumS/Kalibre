# 0152. The Clip Launcher, a track of its own

## Context

2 December: the musician asked for a clip launcher device. Not a place to
make whole songs, as in Bitwig or Ableton, but somewhere to drag in clips
or samples (MIDI rendered to audio) that play in time with the song when
it's played, with buttons on the column headers, row headers and clips to
choose which. Very simple. The old launcher (0037), taken out at the
musician's asking (0098), drove the tracks themselves: a column a track, a
row a scene, each slot playing instead of the track's arrangement.

## Decision

- **A kind of track** (`TrackKind::Launcher`), as the Summing and Cue tracks
  are: **Track > Add Clip Launcher Track**. Its instrument is the Clip
  Launcher device, made with the track and fixed (`edit::isFixed`): it
  can't be removed, and only audio effects can be added, after it. The
  track holds clips like any other, isn't armed (no R button; nothing to
  record into it), and is saved as `launcher`. (First made as a device
  under Add > Kalibre; the musician asked for a track of its own instead,
  on the same day.) It holds its own clips and makes its own sound; the
  other tracks and their arrangements are untouched. From the old launcher
  only the grid's shape is kept; its code (slots on tracks, scenes,
  launching from the next bar) stays out.
- **A grid** of eight columns by eight rows, always (the musician asked
  for 8 × 8 once it was four by four with buttons to add more: the Add
  buttons and Remove went with that), each slot a sound file, its length in the song's beats, on or
  off, and a volume (`Core/ClipLauncher`).
- **What plays**: every clip that's on, while the song plays, over and over,
  **locked to the song's beats from bar 1** (`launcher::placeIn`): at
  quarter note q a clip of b beats is (q mod b) / b of its way through.
  A clip switched on mid-song comes in where it would have been, at once,
  not at the next bar: nothing to wait for. The loop range and jumps keep
  it in step, as the song's position does. Stopped, silent.
- **Buttons**: a clip's own turns it on or off; a column's number and a
  row's letter turn all their clips on, or all off when they all are (lit
  when all are on, outlined when some are); Option-click (Alt+click) a
  number or letter plays that line only. Every change is one undo step.
- **Clips in**: a sound file from the Sounds tab, the Finder, or the slot's
  Choose a Sound…; a clip dragged down out of the arrangement. A MIDI clip
  is rendered through its track's plug-ins as it's heard
  (`Controller::renderTrackAudio`, no tail: exactly the clip's length, so
  it loops); an audio clip as it plays, fades and warp, without plug-ins
  (`Engine::renderClips`, its normalising undone by the slot's volume).
  The clip stays in the arrangement.
- **Length**: a sample's from its tempo (its name's, else its hits' when
  they make a steady loop), else the song's at the cursor, a whole number
  of beats; a rendered clip's, its own. Played **stretched like tape** to
  that length at the song's tempo: in time at any tempo, its pitch moving
  with it. A rendered clip, made at the song's tempo, plays as it was.
  Warping (0022) is left for later.
- **Dragging a clip out of the arrangement**: past the arrangement's
  bottom, a clip's move becomes a drag of its own (`clip:<id>`) and the
  clip stays. The press had opened the clip in the editor on its own track,
  so the lower zone goes back to what it showed before the press: the
  launcher it's dragged to is there. (Found driving the real app: without
  it the rack had gone by the time the drag reached it.)
- The audio thread gets the grid whole through `Swap`; clips fade over
  5 ms on and off; summed at 64 bits (0081). The window repaints 20 times a
  second while the song plays, a line along each playing clip.
- **Random** in the rack is greyed for a device with no controls.
- **No Print to Arrangement**: built, then taken out at the musician's
  word (its sound can be put on a track as audio as anything else's can).
- **Exports** play it as the song does (the render's play head gives it
  the song's position): the clips that are on, in time; not those off. Which
  are on is a setting, not recorded as it's switched. Its clips don't make
  the song longer (`Project::songEnd` is the arrangement's); with the loop
  range on, an export is the loop range. In a Record the Tail export it
  stops at the end (the play head stops) and fades in 5 ms.

## Consequences

Tested: the grid's buttons, lengths, saving (core); in time at 120 and 60
BPM, two at once, round the loop, silent stopped and off, saved and read
back, a sample's tempo from its name, a MIDI clip rendered as long as the
clip in one undo step, the window's clicks, a clip dragged out of the
arrangement with the lower zone put back (app). Tried in the app on Linux:
a MIDI clip dragged from the arrangement onto a slot, rendered and shown.
Not yet on the Mac, or with long loops at other tempos (tape-style
stretching changes their pitch).
