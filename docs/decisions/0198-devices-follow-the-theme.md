# 0198. The family's devices follow the theme; clips let the grid show through

Amended by 0205: the accent is the theme's own brightness, not yellow's.

## Context

The musician asked (13 December 2026): "Make the Kalibre devices
automatically follow the current DAW theme", and "Make the audio and MIDI
clips on the timeline have 85% opacity so that the grid lines can be seen
through them".

Kalibre's own devices written in C++ (Kalibre Synth and Sampler, the Drum
Machine, the racks) already drew with the theme's colours (0132). The
family's devices didn't: the JSFX (Reverberator, Reese Basser, the Drawers,
Midular...) draw themselves in EEL with colours of their own, and the Lua
tools (Midi Catalogue, Starting Blocks, Good Idea, Orchestration Helper...)
through ImGui or REAPER's gfx with theirs, several with Kalibre's first
palette written in. Their files are copied unchanged from their own projects
(`Engines/VENDORED.md`), so the colours can't be changed there.

## Decision

Kalibre turns each colour a device draws into the theme's as it puts it on
the screen (`theme::deviceColour`, `theme::deviceColours` for a picture):

- **Greys follow the theme's ramp**: Kalibre's first palette's greys, darkest
  ground to brightest words, each stands for the same in the theme now; a
  device grey between two of them comes out between the theme's two. In a
  light theme the ramp runs the other way: dark grounds come out light, light
  words dark. Only grounds and words are on the ramp, each further from the
  ground than the last, so an edge between words and their ground stays
  smooth.
- **A colour keeps its hue**, at the brightness the ramp gives it, so it
  reads on the theme's ground as it did on the device's.
- **The family's yellows and oranges** (within 0.08 of Kalibre's first
  accent's hue, not grey) take the theme's accent hue, all the way: part of
  the way round the colour wheel made colours nobody chose (Reverberator's
  orange came out olive in Porcelain).
- **Nothing is swapped for the theme's colour of the same name.** Tried:
  Kalibre's control grey and ink matched exactly gave Midi Catalogue
  Porcelain's own light buttons, but Orchestration Helper writes its family
  names in the same grey, which then vanished, and Porcelain's light accent
  wants dark words where the ramp makes them light. The ramp keeps every pair
  of colours as far apart as the device made them; in a light theme a tool's
  Kalibre-style buttons come out dark with light words.

Where: the JSFX's view (ysfx's `YsfxGraphicsView`, drawn into a picture then
turned, `ThemedGraphicsView` in `JsfxDevice.cpp`) and its window's ground;
ImGui's colours as `drawImGui` draws them; a gfx tool's picture as its
window draws it. ysfx and the devices' files are as they were. A colour is
worked out once a theme and kept; a frame's pixels are looked up in a table.

Clips in the arrangement are drawn at 85% opacity, the body and the name bar
(they were 90% and 95%).

## Consequences

- In Midnight Yellow, the devices look very nearly as they did (greys within
  a shade or two); Reverberator's orange highlights become Kalibre's yellow.
- In a light theme the family's devices are light, with dark words; their
  highlights the theme's accent hue.
- A Retina-sized JSFX frame (1520 by 960) costs 2.8 ms to turn on the
  musician's Mac (`ui.deviceTheme`, `KalibreBench --ui`, Release), against
  the 16.7 ms a frame has at 60 a second.
- Kalibre's grid lines are faint by design (a shade or two off the ground),
  so at 85% they show only faintly through a clip: a bar line 3 to 4 shades,
  a beat line 1.
- Tests: app tests "themes: the family's devices...", "themes: a JSFX's own
  window follows the theme...", "themes: the family's Lua tools follow the
  theme..." (each failed first), "arrangement: audio and MIDI clips are drawn
  at 85% opacity...". `KALIBRE_TEST_PICTURES=<folder>` keeps the pictures
  the theme tests take.
