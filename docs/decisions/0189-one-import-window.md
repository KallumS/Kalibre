# 0189. File > Import…: every import in one window

## Context

Asked (11 December): the File menu's imports as a window like the exports'
(0181). The menu had six: Import Audio or MIDI…, Import MusicXML…, Open a
DAWproject…, Import DAWproject Tracks…, Import Final Cut XML…, Import
Video…; and DAWproject Tracks then asked a question of its own, whether to
bring the tracks in turned off (0188).

## Decision

- **File > Import…** is the menu's one import. It opens a question window
  (`ui::present`, 0002), **Import**, in three groups: **Audio and Notes**
  (Audio or MIDI…, MusicXML…), **From Other Programs** (A DAWproject as a
  New Song…, Final Cut XML…, DAWproject Tracks…) and **Video** (Video…),
  and Cancel. A click closes it and starts that import, which asks for its
  files as before.
- **Bring Them In Turned Off** is a tick beside DAWproject Tracks…, as Clean
  Up MusicXML's Timing is beside MusicXML… in Export, instead of a second
  question after the files are chosen; on at first, kept between runs
  (`Controller::importTurnedOff`, Editing.json).
- Export's panel is shared (`Choices`: groups of buttons, a tick beside one).
- **⌘I** still imports audio or MIDI straight away, as ⇧⌘E exports the mix.
  **Remove the Video** stays in the menu: it isn't an import.

## Consequences

One click more to reach an import from the menu; the menu is shorter and the
imports are where the exports are. Tested (`TestWindow.cpp`, on CI): the
menu's one Import item, the window's buttons, the tick beside DAWproject
Tracks… and kept. Render `38-import-window`, in the guide as
`import-window.png` once taken from CI's renders.
