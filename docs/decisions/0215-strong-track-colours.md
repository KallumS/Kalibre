# 0215. Strong track colours, and maps in the theme's

Status: accepted (23 December), to try on the Mac. The sixteen were chosen by the musician from
[a picture of them](0215-track-colours.png) before any was used.

## Context

The musician, on 0212's colours: "The gradients are looking good but could we make the track colours brighter
and less like pastel colours? Close to primary colours would be ideal", the notes in the lower zone too. Then:
"Can we make the galaxy maps follow the currently selected theme".

Two things made them pale. The colours themselves; and that a note's name, written on it in the dark ink, has to read
at 7:1, so a deep blue or red was lightened until it did, which is a pastel.

## Decision

- **Sixteen colours again, in the same places**: the grey, then blue, turquoise, lime, gold, orange, rose, magenta, indigo, sky,
  green, chartreuse, pink, red, purple and rust. Gold, not yellow: the yellow is the accent, which says "on".
- **A note is its track's full colour**, softer notes darker (`theme::noteBody`). Where that's too deep for the ink (a colour
  under 7:1 with it: blue, orange, rose, magenta, indigo, pink, red, purple, rust), its name is in light words on a small
  dark patch of the same colour (`theme::namePatch`), as a clip's name is on its bar. It's settled by the track's colour, not
  each note's own shade, so one track's notes are all named the same way.
- **Hits in Drums and Steps, and the Euclidean rings, are the track's colour too.** They were the accent.
- **A clip is stronger**: as strong as its notes and waveform, light on it, can be told from it at 4.5:1 (`theme::clipBody`). Its name's bar is as
  dark as it was; an FX clip, which has words in it, is as it was.
- **Songs saved with the paler sixteen open in the new ones**, tracks, clips and sections, song versions, templates and track
  presets too (`theme::savedTrackColour`). Any other colour, an import's say, is left alone. The song isn't "Edited" for it, and the file
  has the new ones once it's saved.
- **A map's galaxies are in the theme's own colours** (`theme::galaxyColour`): from its ground's hue toward its accent's, by the short way round,
  five steps and three shades. Never the accent itself: that's what's chosen. An open map changes with the theme.

Left as they were: notes coloured by velocity or by pitch, and articulations' colours.

## Consequences

Tested (`TestLively.cpp`, "track colours (0215)"; `TestGalaxyMap.cpp`), every colour in every theme: names 7:1, notes
3:1 from their outline, clips 4.5:1 under their notes. The words' rule (7:1) is kept, and 0212's tests are unchanged.
