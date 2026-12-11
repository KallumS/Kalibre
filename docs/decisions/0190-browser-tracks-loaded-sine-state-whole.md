# 0190. A track made from the browser is loaded; SINE's state written whole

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

## Decision

- A track made from the browser is chosen with `focusOn`, which tells the
  engine, so its instrument loads at once and Kontakt's .nki is dropped.
  The track chosen before, if empty, waits again as usual.
- `patches::sineState` writes SINE's own settings as a new SINE 1.4.5
  writes them, in its order, then the instrument by its id.

## Consequences

- Tests: `patches: SINE's state holds the player's own settings…` (Core),
  `loading as needed: a plug-in, patch or preset put on a new track from the
  browser is loaded…` (app, on CI).
- A SINE track made by an earlier build with the short state still has it in
  the song: delete that track and add the patch again.
- Whether Kontakt 8 takes the dropped .nki is still to be seen (0187): the
  drop never ran on the Mac before this.
