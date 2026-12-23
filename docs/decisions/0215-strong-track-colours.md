# 0215. Strong track colours, and maps in the theme's

Status: accepted (23 December), to try on the Mac. The sixteen were chosen by the musician from
[a picture of them](0215-track-colours.png) before any was used.

## Context

The musician, on 0212's colours: "The gradients are looking good but could we make the track colours brighter
and less like pastel colours? Close to primary colours would be ideal", the notes in the lower zone too. Then:
"Can we make the galaxy maps follow the currently selected theme", and "slightly animated so they have movement when the user
pans around and when they stop".

Two things made them pale. The colours themselves; and that a note's name, written on it in the dark ink, has to read
at 7:1, so a deep blue or red was lightened until it did, which is a pastel.

## Decision

- **Sixteen colours again, in the same places**: the grey, then blue, turquoise, lime, gold, orange, rose, magenta, indigo, sky,
  green, chartreuse, pink, red, purple and rust. Gold, not yellow: the yellow is the accent, which says "on".
- **A note is its track's full colour**, softer notes darker (`theme::noteBody`), its name in black. Where black doesn't reach 7:1
  on the colour (blue, rose, indigo, red, purple, rust; white doesn't either), the name's in white on a small dark patch of the same
  colour (`theme::namePatch`). It's settled by the track's colour, not each note's own shade, so one track's notes are all named the same way.
- **Hits in Drums and Steps, and the Euclidean rings, are the track's colour too.** They were the accent.
- **A clip is its track's full colour, and its notes and waveform are black or white on it**, whichever reads better
  (`theme::clipMarks`). The musician again: "could the midi/ audio change to black or white depending on the colour selected". One of the two is always
  at least 4.58:1 from any colour there is, so a clip needn't be darkened to carry them. It's asked of what's seen: the clip at 82% over the theme's
  ground. The slight shade over a clip (0212) goes away from them: lighter at the top under black, darker at the foot under white. Its
  name's bar is as dark as it was; an FX clip, which has words in it, is as it was. The sample editor's waveform stays in the track's colour: there it's on
  the theme's ground.
- **Clips are 18% see-through**, the musician's number, having tried 25% (0212: "a bit much").
- **Songs saved with the paler sixteen open in the new ones**, tracks, clips and sections, song versions, templates and track
  presets too (`theme::savedTrackColour`). Any other colour, an import's say, is left alone. The song isn't "Edited" for it, and the file
  has the new ones once it's saved.
- **A map's galaxies are in the theme's own colours** (`theme::galaxyColour`): from its ground's hue toward its accent's, by the short way round,
  five steps and three shades. Never the accent itself: that's what's chosen. An open map changes with the theme.

- **Panned, what's on a map moves a little by itself**, asked for the same day: the map goes with the hand to the point, and the lights and stars trail it, each
  by its own depth (`GalaxyMap::pan`), swing a little past their places when it stops, and are at rest in well under a second. Names, near enough to
  read, move least, and the galaxies' names not at all. A click's on what was seen under the press. Nothing trails with Reduce Motion on, nor in
  a flight, and no frames are drawn once it's at rest.

Left as they were: notes coloured by velocity or by pitch, and articulations' colours.

## Consequences

The test of a clip's opacity (`TestOwnDraw.cpp`) asks for 82% now, as the musician asked for that number to change.

Tested (`TestLively.cpp`, "track colours (0215)"; `TestGalaxyMap.cpp`), every colour in every theme: names 7:1, notes
3:1 from their outline, clips' contents 4.5:1, measured on what's drawn. The words' rule (7:1) is kept. Of 0212's tests, new the
day before and never yet passed on Linux, one is corrected: the lower zone's shading was read across the velocities as well as the
note where the editor is a little shorter (Build 948); it reads the note alone now, against the same numbers.
