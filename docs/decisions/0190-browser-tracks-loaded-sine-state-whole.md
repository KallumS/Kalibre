# 0190. A track made from the browser is loaded; SINE's state written whole; Kontakt's .nki dropped on Kontakt's own view

## Context

The musician, on Build 489 with Load Instruments Only When Needed on (0167):

1. **A patch put on a track from the Patches tab came in unloaded**, though
   the new track showed as chosen. Fine for DAWproject imports (0188), not
   for a plug-in, patch or preset put on a track from the browser.
   `Controller::addPluginOnNewTrack` (and `presetOnNewTrack`) made the track
   in one edit, whose sync ran with the track before it still chosen, so the
   new one, empty, was left waiting; it was then marked chosen without the
   engine being told. For Kontakt this also meant no .nki was dropped: the
   drop waits for Kontakt to be loaded, and it wasn't, so Kontakt opened empty.
2. **A crash** (Build 489's report, and macOS's): choosing that track loaded
   SINE Player with the state Kalibre wrote (0183), and SINE crashed reading
   it, in `Sampler::JSONNode::getAbsolutePath`. Tried on the musician's Mac
   with SINE alone in a small VST3 host (in a scratch folder, not the repo):
   the state Kalibre wrote crashed it every time; SINE's own state for a new
   instance has `keyswitchOptions`, `renderer` (with its 13
   `controllerMappingRules`) and `preloader`, and without `renderer` or
   `preloader` SINE crashes. With all of them it loaded Violins I (16
   articulations, 7 mics), Tongue drum and Meristem.

3. **Kontakt still opened empty** once the drop ran (tried in the musician's
   Kalibre, Build 489, Mens Choir from Eternity Choir): "Kontakt's state
   didn't change in 30 s, dropped 1 time (dropped on JUCEView_…)". The .nki
   went to Kalibre's own view, not Kontakt's. Kontakt 8 says how big its
   view is only once it's open, so the hidden window was 0×0, the point
   dropped at hit nothing, and the first view found taking files was the
   window's own, JUCE's. With Kontakt 8 alone in the small VST3 host: its
   view is NI's `NICocoaView` holding a Qt view; dropped on NI's, Kontakt
   offered nothing; on Qt's, it loaded Mens Choir within a second (its state
   4 KB to 7.2 MB), though it answers "no" to the drop. And Kontakt's state is
   a few bytes different every time it's read, loaded or not, so "the same
   twice running" never came and nothing was dropped again.

## Decision

- A track made from the browser is chosen with `focusOn`, which tells the
  engine, so its instrument loads at once and Kontakt's .nki is dropped.
  The track chosen before, if empty, waits again as usual.
- `patches::sineState` writes SINE's own settings as a new SINE 1.4.5
  writes them, in its order, then the instrument by its id.

- The .nki is dropped on the innermost view that takes files inside the
  editor's own view (never the window's, which is Kalibre's), at a point
  across and down that view. The hidden window follows its editor's size.
- Kontakt's state is judged by its size: loaded when it's over 2 KB bigger
  than before and keeps its size (within 64 bytes) twice running; dropped
  again while it hasn't grown.

## Consequences

- Tests: `patches: SINE's state holds the player's own settings…` (Core),
  `loading as needed: a plug-in, patch or preset put on a new track from the
  browser is loaded…` (app, on CI), `patches: a Kontakt .nki is dropped on
  Kontakt's own view, not Kalibre's…` (app, Mac only: views shaped as
  Kontakt 8's, in a window sized and at 0×0; `TestKontaktDropMac.mm`).
- A SINE track made by an earlier build with the short state still has it in
  the song: delete that track and add the patch again.
- Kalibre's new drop, copied into the small host, loaded Mens Choir into
  Kontakt 8 with its window sized and at 0×0. Still to try in Kalibre itself
  with the new build. A load that works is kept (Kontakt States), so the
  same .nki then loads at once.
