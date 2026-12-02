# 0153. Legato Creator and Audio Drawer

## Context

2 December: the musician made two new REAPER JSFX, Legato Creator
(KallumS/Legato-Creator) and Audio Drawer (KallumS/Audio-Drawer), and asked
for them as devices in Kalibre, as the family's other JSFX are (0066).

## Decision

- **Carried unchanged** in `Engines/jsfx/legato-creator/` and
  `Engines/jsfx/audio-drawer/`, listed in `engines.json` (from each
  repository's only branch until it's merged into `main`) and
  `VENDORED.md`, run by ysfx: Legato Creator MIDI a MIDI effect, Legato
  Creator an audio effect, Audio Drawer an instrument, under Add > Kalibre.
- **`get_host_placement` answered.** Legato Creator's two halves find each
  other by track: the MIDI half writes the notes into shared memory (`gmem`,
  "LegatoCreator") in a slot for its track, the audio half reads that slot.
  ysfx answered 0 for every effect, so every pair in a song would have
  shared one slot (and two tracks' threads written it at once). Now
  `cmake/App.cmake` patches ysfx's stub to ask Kalibre, as it does for
  `export_buffer_to_project`; `Engine::sync` tells each JSFX its track's
  place in the song and its place in the chain (`setJsfxPlacement`); on the
  audio thread the answer is read from the JSFX running there, without a
  lock. A pair meets only on its own track, in the chain's order.
- **A JSFX's visible sliders shown.** REAPER shows the sliders a JSFX
  doesn't hide above its window; Kalibre's earlier JSFX hide all theirs and
  draw their own controls, so Kalibre never showed them. Legato Creator's
  seven settings are only there. Now a row each above the window (a list
  for a choice such as Style), moving the slider's parameter: automation,
  MIDI learn, modulation and last touched follow. A JSFX with none shows
  none, as before.
- **Audio Drawer 1.0 didn't compile**: `oldest = 1e30;`, and EEL2's numbers
  have no exponent. Every one of its 882 checks had passed in its own
  Python stand-in, which read `1e30` as Python does. At the musician's word
  the fix went to its repository first (1.0.1, `10^30`, the stand-in now
  refusing exponents, published in its `index.xml`), then was copied in.
- `jsfxVariable` reads a name the effect hasn't got as 0 (it crashed).
- The family-device test asks each JSFX for its compile error instead of
  requiring sliders (Legato Creator MIDI has none).
- Audio Drawer's **Insert in Project** puts the sound on a new track at the
  cursor, as Kalibre's other prints do (REAPER: the same track).

## Consequences

Tested: both halves on two tracks, a legato line on one: joined there,
nothing on the other; the engine places each JSFX (moved tracks told
again; the master -1); Audio Drawer compiles and plays the library's sine
at 440 Hz for an A; Legato Creator's window shows six sliders and Style's
list, which move its sliders; AutoCC's shows none; every JSFX's window
drawn and closed cleanly. Not yet heard with a real library or tried by
hand on the Mac.
