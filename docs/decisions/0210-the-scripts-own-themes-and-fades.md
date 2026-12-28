# 0210. The family's scripts have the themes and fades of their own, for REAPER

## Context

The musician asked (22 December 2026) for "our latest device changes to their
respective repos: the new framework, animations and the theme changer", and
chose "Themes and line removal" once shown that what Kalibre does to a script
(its colours, 0205; its fades, 0207) is done from outside, so a script in
REAPER has none of it. The animations go too, as far as REAPER lets a script.

## Decision

- **Every script of the family that draws its window has Kalibre's eleven
  themes**, chosen in its View or Options menu, and starts in the first, as it
  always looked. The rule that turns a colour is `theme::deviceColour`'s,
  written again in EEL2 (`kt_turn`, the same in each JSFX) and Lua
  (`gi_look.lua` and its sisters), and held to Kalibre's own answers.
- **Fades** (0.14 seconds, as Kalibre's), with a switch, since REAPER doesn't
  pass on Reduce Motion: a JSFX or a `gfx` window keeps its last picture and
  fades it over the new one after a click; a ReaImGui window can't be copied, so there
  its buttons' colours ease.
- **No line under a chosen button**, now in the scripts themselves: Kalibre's
  "edits" to its copies (0205) are gone, and the copies are the scripts unchanged
  again.
- **In Kalibre the script does neither.** Kalibre sets `kt_host` (a JSFX's
  variable, before each drawing) or `KT_HOST` (a Lua global): the menu leaves
  Theme and Fades out and nothing is turned twice. The JSFX's two hidden sliders for them
  aren't parameters here, so automation and MIDI learn never offer them, though the
  script's own state still holds them.
- The scripts' sliders keep their numbers; Theme and Fades come after the rest.

## Consequences

- A change to the themes in `Theme.cpp` has to be made in the scripts too: the
  second test below finds it, and "devices (0243)" for every theme and colour. Done for
  the twenty-one on 28 December (0243).
- A see-through fill is turned before it's laid on by the script, after by
  Kalibre, so AutoCC's curve is a shade apart in Porcelain. Everything else is the same but for
  the edges of a few lines and letters.
- DAW Battle Pass has the same in its repository; Kalibre's is its own version (0111).
- Instant Virtual Instrument and ScaleView stay as they are in their repositories: they'd
  need a part of `kf` that makes plug-ins.
- Not tried in REAPER itself.
- Tests (`Tests/App/TestLively.cpp`): "devices (0210): a script's own theme and
  fades are left to Kalibre..." (failed first) and "devices (0210): in REAPER, a
  script's own themes show it as Kalibre's do" (every script in two themes,
  its own picture beside Kalibre's).
