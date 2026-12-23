# 0212. Clips you can see through, lit as they play, in their track's colour

*Since 0215 only the clips chosen are seen through; the rest are solid.*

Status: accepted (23 December), to try on the Mac.

## Context

The musician, trying Build 946: the notes lighter as the playhead passes are liked, so could a
waveform's part light up as it's run over; a clip's gain changes its waveform in the arrangement
but not in the lower zone; clips on a new track are grey; clips could have a slight gradient and
be about 10% more see-through; and in the lower zone a clip's notes and waveform should wear the
track's colour, from sixteen colours, not eight. Then: notes and audio in the lower zone could
have a slight gradient too.

## Decision

- **A waveform's lit part** is the quarter of a second the playhead has just run over, brightest at
  the playhead and fading behind it, as a note fades (`theme::Playing`, asked a column at a time).
  The clip stays a little lighter for as long as it plays, as before (0207). Only that strip is
  asked to be drawn again as it goes. With Reduce Motion there's no fading strip.
- **The sample editor draws the clip as loud as it plays**: the waveform's height by the clip's gain, cut at
  its box as in the arrangement, and the spectrum's brightness too (its levels are kept, so a change of gain
  doesn't work them out again). The file isn't changed, and its buttons work on it as before.
- **A new track has a colour at random, however it's made**: Add Track, a sample, plug-in, preset or patch dropped,
  a new song's first track, an import, an agent or a script. `edit::addTrack` asks `edit::newTrackColour`, which the app sets
  to `Controller::randomTrackColour`: never the grey, and none a second time while another is on fewer of the song's
  tracks, so fifteen new tracks have fifteen colours. Before, only Add Track gave one, in turn, the grey
  among them. In the tests it isn't set, so their songs are the same each time. A clip has no colour of its own
  unless an import gave it one: it wears its track's, and another track's when it's moved there. A template's and an
  opened song's tracks keep the colours they were saved with.
- **Sixteen track colours** (stronger ones since, [0215](0215-strong-track-colours.md)): the eight there were, in their places, and eight a little stronger in the gaps between
  them, chosen by how far apart they look (Oklab), and away from the accent, which means "on".
- **A clip is 75% opaque** (85% since 0198; 80% since [0215](0215-strong-track-colours.md): 75% was "a bit much"), its name bar too: nothing's drawn under that now, so the
  bar lines show through it as well.
- **A slight gradient**, deeper toward the clip's foot (lighter in a light theme: away from the words' own colour, so
  they read as well). One picture four pixels by 64 stretched over every clip: `kf::draw` has no
  gradient, and this costs less than a hundredth of the arrangement's drawing.
- **The same gradient in the lower zone**: the piano roll's notes, the hits in Drums and Steps, and the sample
  editor's waveform (`theme::noteShade`, `theme::waveShade`), by the same small stretched picture.
- **The sample editor's waveform wears the track's colour** (or the clip's own), lighter or darker only as much as it needs to be
  4.5:1 on what's behind it (`theme::clearOf`). The spectrum stays grey: there brightness is loudness.
  The piano roll's notes wore it already (View > Note Colours > By Track): they looked grey as the track was.

## Consequences

Tested (`TestLively.cpp`, "clips (0212)"), in every theme. The test of 85% now asks for 75%, as the musician
asked for that number to change.
