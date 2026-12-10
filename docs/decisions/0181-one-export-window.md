# 0181. File > Export…: every export in one window

## Context

Asked (10 December): the File menu's exports had grown to eleven items and a
submenu (the mix, three loudnesses, every track, MIDI, MusicXML, its timing
tick, DAWproject, Final Cut XML, several at once, the export queue), making
the menu long. The musician asked for one **Export…** item opening a dialog.

## Decision

- **File > Export…** is the menu's one export. It opens a question window
  (`ui::present`, as every question is, 0002), **Export**, with a button for
  each export in four groups: **The Mix** (The Mix…, For Streaming (-14
  LUFS)…, For Apple Music (-16 LUFS)…, For Broadcast (-23 LUFS)…), **Tracks
  and Notes** (Every Track…, MIDI…, MusicXML…), **For Other Programs** (A
  DAWproject…, Final Cut XML…), **In One Go** (Several at Once…, The Export
  Queue…), and Cancel.
- **A click closes it and starts that export**, which asks exactly what it
  asked from the menu before (the file, and for audio Record the Tail and
  Export the Second Pass, 0097). Nothing about the exports themselves changes.
- **Clean Up MusicXML's Timing** (0160) moves from the menu into the window,
  a tick beside MusicXML…, still the same setting, kept between runs.
- **⇧⌘E** still exports the mix straight away, without the window.
- **Imports stay in the menu**: Import Final Cut XML… moves up with the other
  imports, now that the exports have left.

## Consequences

One click more to reach an export from the menu; in return the menu is
short and every export, with what it makes, is in one place. Tested: the
menu has one Export item, the window holds every export and the tick, and
The Mix… opens Export the Mix's question (`TestWindow`). Render
`38-export-window`, in the guide as `export-window.png`.
