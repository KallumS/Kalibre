# 0154. Filter Drawer, EQ Drawer and Waveshape Drawer

## Context

3 December: three more of the musician's JSFX as devices: Filter Drawer
(KallumS/Filter-Drawer), EQ Drawer (KallumS/EQ-Drawer) and Waveshape
Drawer (KallumS/Waveshape-Drawer; asked for as "Wavetable Drawer", the one
Drawer not yet in Kalibre, a distortion drawn as a curve). Audio Drawer
and Legato Creator (0153) had moved on too.

## Decision

- **Carried unchanged** in `Engines/jsfx/filter-drawer/`, `eq-drawer/` and
  `waveshape-drawer/`, each from its working branch (each repository's
  `main` holds only its licence), listed in `engines.json` and
  `VENDORED.md`; audio effects under Add > Kalibre. None needs anything of
  REAPER that Kalibre doesn't answer: their delay (Linear phase,
  oversampling) is read and made up for, as before; none writes a number
  as `1e30` (0153).
- **The slider panel folds.** Each Drawer shows its sliders (Filter and
  Waveshape seven, EQ Drawer 52: four for each of twelve bands) and draws
  its own controls for every one of them; REAPER's panel above would only
  repeat them, and EQ Drawer's would push its window down by 1,400
  points. `JsfxSpec::ownControls` marks the JSFX that draw their own: their
  panel starts folded to one strip, **Show Sliders (n)**; a click opens it,
  **Hide Sliders** folds it; each device keeps its choice in its state
  (`slidersShown`), so the song remembers it. Open, at most eight rows
  show and the rest scroll. Legato Creator and Audio Drawer, whose
  windows don't have all their sliders, start open as before.
- The window's saved height is its drawing's, without the panel: folding
  changes the window, not the drawing.
- Audio Drawer at 77916e7 (its licence now AGPL 3.0, Kalibre's own), Legato
  Creator at 1ba5a3a (nothing Kalibre carries changed).

## Consequences

Tested: as each starts (flat, flat, Clean), it leaves a 220 Hz sine as it
was, delayed by what it says: Filter Drawer and EQ Drawer exactly (512
samples, and none), Waveshape Drawer to −44 dB, its oversampling filters
delaying a low note a fraction of a sample less than the 75 it reports (at
1 and 4 kHz exactly 75). The panel: Filter Drawer's folded, "Show Sliders
(7)", opens to its four sliders and three lists, the window growing, kept
open by the song; EQ Drawer's 52 open eight rows high; Legato Creator's
open from the start. Their drawing, the fit and the sound with music are
untried in Kalibre by hand.
