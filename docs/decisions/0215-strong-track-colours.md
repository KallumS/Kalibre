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
- **Two sets of them, by the theme** (`theme::trackColour`): lighter in the dark themes, deeper in the light one, so that **what's written on
  them is all black in a dark theme and all white in a light** (`theme::marks`): clips' notes and waveforms, notes' names, the marks in hits.
  The musician's choice, after trying black or white by each colour: "I'd rather have the notes and midi all black or all white - not white on some
  tracks or black on other". A song keeps which of the sixteen (the dark themes' value), never the shade shown, so a change of theme alters nothing in it.
- **Each of the sixteen is 7:1 from what's written on it**, so a name needs no patch behind it. Any other colour, an import's, is shown lightened or
  deepened until it's 4.5:1, and no more, so it stays near its own.
- **A note is its track's full colour, a softer one greyer** (`theme::noteBody`), no darker or lighter, so its name reads as well.
- **Hits in Drums and Steps, and the Euclidean rings, are the track's colour too.** They were the accent.
- **A clip is its track's full colour**, a muted one nearly grey; its contents are 4.5:1 or more on what's seen, the clip over the theme's ground. The slight
  shade over a clip (0212) goes away from them: lighter at the top under black, darker at the foot under white. Its name's bar is as it was; so is an FX
  clip, which has words in it. The sample editor's waveform stays in the track's colour: there it's on the theme's ground.
- **Clips are solid, and 20% see-through while they're chosen**, the musician's numbers, having tried every clip at 25% (0212: "a bit much"), 18%
  and 20%. So the colours are at their full strength, and a clip being moved shows the bar lines under it.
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

The test of a clip's opacity (`TestOwnDraw.cpp`) asks for 80% now, as the musician asked for that number to change.

"draw (0196, layer 2): ... through a kept list" holds the arrangement to the picture JUCE drew of it, whose clip was dark with pale
notes. A clip in the look chosen here can't match that: 28 pixels in 1,000 are far from JUCE's, where 3 are allowed, all of them in the clip but the words' edges.
The musician said yes, 23 December: the clip's place alone is left out of that one comparison. All round it is held to JUCE's as before
(no pixel far from it), and the byte-for-byte half still covers the clip; what's drawn in a clip is held by the tests below.

Tested (`TestLively.cpp`, "track colours (0215)"; `TestGalaxyMap.cpp`), every colour in every theme: names 7:1 at any velocity,
clips' contents 4.5:1 (a muted clip's are drawn fainter on purpose, as before), measured on what's drawn in the first theme and the light one. The words' rule (7:1) is kept. Of 0212's tests, new the
day before and never yet passed on Linux, one is corrected: the lower zone's shading was read across the velocities as well as the
note where the editor is a little shorter (Build 948); it reads the note alone now, against the same numbers.
