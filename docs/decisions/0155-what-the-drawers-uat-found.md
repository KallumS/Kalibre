# 0155. What the Drawers' UAT found

## Context

A mock song made in the real app with all four Drawers (Audio, Filter, EQ,
Waveshape) and the Clip Launcher track (0152, 0153, 0154), as a UAT
([docs/uat/2026-12-03](../uat/2026-12-03/README.md)). Two findings were
Kalibre's; two that looked like Kalibre's weren't.

## Decision

**A device in a window of its own keeps its panel's width.** A panel's
buttons are laid out from its right edge; with its plug-in's window gone
from the rack, the panel shrank to the width of its header and every button
moved left, so clicking ⧉ again where it had been pressed Random. The
panel now remembers its width when its device goes into a window
(`DevicePanel::floatingWidth`) and keeps it until it comes back.

**A device just added is scrolled into view.** The rack keeps a device new
to the track it's showing in view for a moment (`DeviceRack::revealNew`,
1.5 s, while the plug-in's window takes its size): its right edge at the
rack's, or its left edge when it's wider than the rack. A device that
appears because another track was chosen isn't "new".

**EQ Drawer's three bands were EQ Drawer's.** Its fit, run by REAPER's own
EEL2 outside Kalibre on the drawing taken from the song, keeps the same
three bands. A test draws in EQ Drawer's window inside Kalibre (mouse
events, its frames run) and checks every band its fit makes reaches its
sliders; a sabotage that sends one stale slider back each block makes it
fail.

**A hot Audio Drawer isn't clipped inside Kalibre.** A drawn cycle at
Volume 0 dB is full scale, and Filter Drawer's drawn bump added 10 dB; the
launcher's render (32-bit float) kept it, and only the 24-bit export
clipped. Left to mixing, as in any DAW; whether Audio Drawer should start
quieter is the musician's question for Audio Drawer.

## Consequences

- Tests: `rack: a device put in a window of its own keeps its panel's
  width…`, `rack: a device just added is scrolled into view…`
  (`TestTrackKinds.cpp`), `family devices: EQ Drawer's bands, fitted to a
  drawing in its window, are what its sliders say…`
  (`TestFamilyDevices.cpp`).
- The smaller findings (the launcher's thin rows in a short zone, a JSFX
  window missing a click shorter than a frame, the window placement on a
  screen with no window manager, a sideways scroll over the rack) are
  listed in the UAT's README, left as they are until the musician says.
