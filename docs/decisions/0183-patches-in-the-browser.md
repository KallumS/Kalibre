# 0183. Sampler players' patches in the browser, one click to a track

## Context

Asked (10 December): every patch of the sampler players in Kalibre's
browser, one click to a track, as the orchestral DAW lists them. What each player
keeps was looked at on the musician's Mac, read only (0182,
`docs/sessions/2026-12-10.md`).

## Decision

A **Patches** tab in the browser, beside Plug-ins and Presets: a heading
for each player (folded away with a click, as the Plug-ins tab's are), each
patch with its library under its name and a **+ Track** button. A click on
it, or a double-click on the patch, makes a new track after the chosen one,
named after the patch, with the player on it and the patch loaded. The
search finds every word typed, in the name, library, bank or player. The
lists are read in the background the first time the tab is shown (under two
seconds on the Mac: 938 SINE instruments, 3,933 Kontakt .nki, 1,470 Engine
instruments in 8 libraries); **Look Again** reads them again.

Where each list comes from: the player's own, never a list of Kalibre's.

- **SINE Player**: `SINELibrary.db`, its instruments with files installed,
  by collection, in SINE's order.
- **Kontakt**: `komplete.db3` (Kontakt 9, 8 or 7, the newest found), its
  .nki files, by library and bank; snapshots (.nksn) and what Kontakt hides
  left out, as the orchestral DAW does.
- **Engine Player** keeps no list: its libraries are the folders "<Name>
  Library" holding an `instruments` folder and a `.content` file, looked for
  two folders down on each drive and in the home folder.

Both databases are opened read only and "immutable" (SQLite's own word: its
journal isn't touched either); the test checks neither file changes. SQLite
is the system's own (macOS's `libsqlite3`, Windows' `winsqlite3`); Linux,
which has none of these players, doesn't read them.

How a patch is loaded, in one undo step (the new track, the player, its
state):

- **SINE**: Kalibre writes SINE's state itself, as the orchestral DAW does: SINE's
  JSON naming the instrument by its SINE id, in SINE's VST2-style preset
  ("VstW", an FXB bank, id `D355`). SINE fills in the rest from its own
  files. Kalibre then reads SINE's state back until the instrument shows
  with its articulations, which make the track's map (0182). If it doesn't
  within ten seconds and the orchestral DAW has saved a state for that instrument,
  that one is tried; then the message line says what happened.
- **Engine**: its state is the same preset shape around an `eaep` block
  holding the .epi's own `inst` block, the patch's path
  (`engine.audio.dark.era.2/instruments/Percussion/Anvil.epi`), then the
  player's own settings. Kalibre builds it from the .epi, taking those
  settings from an Engine track already in the song when there is one.
  Checked: the musician's Anvil state rebuilt from its own parts comes out
  byte for byte. Not yet known: whether Engine takes an .epi's block as
  written (its version is a little older than the state's); Kalibre reads
  the state back and says.
- **Kontakt**: by the drop (0182): at once when that .nki was loaded
  before, else Kontakt's window opened out of sight and the .nki dropped
  on it. Two undo steps when dropped: the track, then the load.

**UVI** (asked the same day): the soundbanks themselves, not their presets.
A soundbank (.ufs) is one file whose contents are encrypted past its name,
and Falcon keeps no list of what's inside, so a soundbank is a row of its
own. They're read from UVI Portal's install folder (the `InstallFolder` in
its settings, the only value read there; the file also holds its sign-in,
left alone) and any `UVI` folder at the top of a drive; Falcon's resources
and tag list are left out (54 on the Mac).

Falcon's state, read from the musician's song, is "UVI4", the XML's size,
then the XML compressed by zlib, in the same preset shape (id `Flcn`). Its
program is named by a path inside the soundbank (`$BeatBox Anthology
2.ufs/Presets/BeatBox Anthology 2.uvip`) and the soundbank by its file
(`NeededFS`). **+ Track** puts Falcon on a new track named after the
soundbank, its one part holding the soundbank's preset of its own name (as
BeatBox Anthology 2's is), and Falcon's browser opened at the soundbank's
presets. Kalibre reads the state back: if Falcon filled in that program's
layers, it's loaded; if the soundbank has no preset of its name, the message
line says to open Falcon and double-click one of its presets, which its
browser is already showing. Not yet known: whether Falcon loads a program
from its path alone (its own states hold the whole program).

## Consequences

- To try on the Mac: a SINE, a Kontakt and an Engine patch and a UVI
  soundbank each put on a track, and what the message line says.
- Untried on Windows (the same lists, under AppData).
- The VST3 of SINE, Engine and Falcon is used: the states written are VST3's.
  UVI Workstation isn't used yet (its state's id is unknown).
