# 0162. Track presets

## Context

The orchestral DAW saves a set-up track, or a whole section, to bring into any
project. Kalibre had plug-in presets (0039) and song templates (0041).

## Decision

- **File > Track Presets > Save the Chosen Tracks as a Preset…**: the chosen
  tracks as they're set up (instruments and effects with their settings,
  sends and the returns they go to, routing, volume, pan, delay, range,
  modulators, articulation map); a folder brings everything inside it.
  Not clips, takes or automation. A `.kalibretrack` file (JSON) in Track
  Presets, beside the plug-in list.
- Each preset in the menu loads it after the chosen track (inside its
  folder): new ids throughout, a modulator following its device; returns
  already in the song (by name) used instead of added; articulation maps
  the song has by name used. One undo step.

## Consequences

Tested (`TestTrackPresets.cpp`, `TestOrchestra.cpp`).
