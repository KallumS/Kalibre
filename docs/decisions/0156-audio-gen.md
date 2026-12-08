# 0156. Audio Gen

## Context

4 December: the musician made a new REAPER JSFX, Audio Gen
(KallumS/Audio-Gen): a drum machine of sixteen sounds, each an equation
(sines that rise, ring and fall in pitch, and a band of noise), on a
pattern of steps. Generate makes a loop from a number; any number of any
equation can be changed; a drum loop dropped on its window is listened to
and turned into the equations that come closest. Asked for as a device.

## Decision

- **Carried unchanged** in `Engines/jsfx/audio-gen/` (its five files and
  its licence), listed in `engines.json` (from its only working branch;
  its `main` holds only the licence) and `VENDORED.md`, run by ysfx as an
  instrument under Add > Kalibre > Instruments. It needs nothing Kalibre
  doesn't already give the family: dropped files (0153), Insert in Project
  (a new track at the cursor, stereo), the song's tempo and position, menus.
  Its window draws no controls for its four sliders (Volume, Release, Loop
  with Project, MIDI Plays), so they show above it, as Audio Drawer's do.
- **1.1 didn't load.** REAPER's own EEL2 (ysfx) said `'do_action'
  undefined`: the function called itself, for `[`, `]` and Makes, and
  EEL2 can't (a function is added once compiled). All 667 of its checks
  had passed in its Python stand-in, which allowed it. As with Audio
  Drawer's `1e30` (0153), the fix went to its repository first, with the
  musician's leave to push there: 1.1.1 works out the action those choose
  first, the stand-in refuses a function calling itself, published in its
  `index.xml`; then copied in.
- Ten seconds of tail, for its bells and pads.

## Consequences

Tested (`Tests/App/TestFamilyDevices.cpp`): it loads; pads 36 and 37 play
the loop's kick and snare in both sides (peaks 0.28 and 0.64 at its
−10 dB), nothing when nothing is asked (it keeps 10^−16 there against
denormals); Loop with Project starts on the bar's first sample while the
song plays, a bar repeats to 0.3%, and stops with the song; G in its window
makes a new loop, and the song keeps it (every pad the same, to 0.1%,
opened again: its numbers go through 32 bits and are tidied when read, as
in REAPER); a drum loop of kicks at 120 BPM dropped on its window comes
back at 120.00 BPM with one on each beat. Not yet tried by hand on the Mac.
