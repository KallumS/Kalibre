# 0184. A patch's articulation map, linked once, on every track it goes onto

## Context

Asked (10 December): the musician's Cubase expression maps linked to the
patches in the Patches tab (0183), loaded with the patch, so By Length
(0179, "Auto Articulation") plays from them.

On the Mac: 30,804 expression maps, nearly all Art Conductor's
(`Downloads/Art Conductor Cubase`, maker / library / ... / one map a
patch). Kalibre's importer reads all 30,720 of them; By Length finds lengths
in 19,386 (the rest are percussion and effects). Their names are Art
Conductor's ("OTSYS Violin 1 A" for Berlin Symphonic Strings' Violins I,
"SFA7 a - GUT - Main Techniques A ~"), so a patch's map can be guessed from
names but not known.

## Decision

- **The maps folders**: chosen in the Patches tab (right-click a patch,
  Maps Folders > Add a Maps Folder…). With none chosen, an Art Conductor
  folder holding expression maps in Downloads, Documents or Music is taken
  (one with "Cubase" in its name first). The files' names and folders are
  read with the patches, in the background (about 6 s for 30,720); a map is
  read when it's used.
- **A link** from a patch to a map is the musician's: right-click a patch,
  **Articulation Map >** Kalibre's guesses (up to six), **Choose a Map…**,
  or **None**. **Link This Library's Maps…** shows Kalibre's guess for each
  of the library's patches without a map, ✓ where it's sure, and links the
  sure ones or every guess. A linked patch shows "Map: …" under its name.
- **Guessing**: only maps whose folders hold the patch's library's words (a
  map from another library is seldom right: none is offered then), then the
  most words shared with the patch's name and group, the words made alike
  first (plurals, "I" as 1, "Celli" as cello, "V" as 5); Art Conductor's
  "A" (Attribute) maps before its "D" (Direction) ones, as By Length gives
  each note its own. Sure: every library word found, half the patch's words
  in the map's name, and nothing else as near. On the Mac: 2,732 of 4,871
  SINE and Kontakt patches have a guess, 547 sure; Berlin Symphonic Strings'
  six all sure and right.
- **Kept** in `Patch Maps.json` beside the plug-in list: the folders and the
  links by patch (SINE by its id, the others by their file), for every
  song. Not in the song's undo: a link is a setting.
- **+ Track** with a linked patch: the map is read, added to the song (or
  the song's own of that name used), put on the track, and By Length
  switched on when the map has lengths to pick, all in the new track's undo
  step. The library's settings (0164) still give their delay and range but
  not their map; SINE's own map (0182) never replaces a map not made by
  SINE.

## Consequences

- Most links take a check by the musician; Kalibre never links unasked.
- Logic articulation sets and Reaticulate banks can be chosen too (Choose a
  Map…); only expression maps are looked for in the folders.
