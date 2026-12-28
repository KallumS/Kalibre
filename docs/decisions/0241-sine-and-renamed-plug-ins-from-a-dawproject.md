# 0241. SINE Players from a DAWproject play, and renamed plug-ins are found

## Context

Three faults were left once 1.0.3 was tested with the musician's templates and with exports from Cubase, Bitwig and
Fender Studio Pro (28 December).

- **Some SINE tracks were silent**, 117 of the 213 with settings in one template. SINE has two kinds of articulation: ones with
  samples of their own, and ones made of others ("Shorts length CC"). Its own settings say which, `"tag": "poly"` for the second. The
  settings in these files leave it out. SINE then takes each for the first kind, finds no samples, and loads nothing for the whole
  instrument. Once saved again they say `"tag": "single"`, as wrong.
- **Some had no settings at all**, 48 of 261 in the same template, and opened empty, as Kontakts did (0240).
- **Studio Pro names a second copy "SINE Player 2"**. Kalibre looked for a plug-in of that name and there's none.

## Decision

- **SINE's settings are mended as SINE is given them** (`players::sineMended`, in `DeviceInstance::setStateInformation`): an articulation
  with no layers of loudness, its kind missing or "single", is said to be "poly". In SINE's own list of 645 combined articulations none has layers, and every
  other one has. Nothing else changes, and settings with nothing wrong are given as they are. Done there, songs already imported are mended too,
  and an import doesn't read hundreds of settings.
- **An empty SINE gets the instrument its track is named after**, by the names' rules of 0240. SINE takes it as settings (0183), with no
  window and no wait, so it's done as a DAWproject is opened or brought in, and in the same undo step as switching on; also as a waiting track is chosen (0167).
  Several of one name aren't guessed between.
- **Only if its samples are there.** SINE lists instruments whose samples are gone, and opens them with no articulations; saved like that,
  one could stay hollow even once they're downloaded. All but a few of the template's 48 were from two libraries not on the drive (Berlin Orchestra Inspire 1 and 2). The library is named, and the SINE left
  empty, to be filled when it's next switched on with the samples there.
- **Empty** is no settings, or SINE's own with no instrument in them.
- **A plug-in not found by its name is looked for by its id**, then by its name without a number at the end. The exact name comes first, so "Kontakt 8" is itself.
- **The import's message counts only those still empty.**

## Consequences

- A combined articulation chosen by itself can still be silent: the file doesn't say which others it's made of. The rest of the instrument plays.
- The instrument filled in is the library's as it comes, not as it was changed in the other program.
- Kontakt is still filled when it's switched on, not at import: each takes seconds and megabytes.
