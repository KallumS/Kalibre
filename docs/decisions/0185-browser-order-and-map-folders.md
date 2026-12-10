# 0185. Plug-ins and patches ordered as sounds are, by developer, with favourites; maps imported by the folder

## Context

Asked (10 December), after trying 0182-0184: the Articulation Manager to
import folders and their folders (Art Conductor's maps are filed maker /
library / one map a patch), and the Plug-ins and Patches tabs to sort by
developer, keep favourites, and have the Sounds tab's ordering (0094: A to
Z, Z to A, Shuffle, ★ Only).

## Decision

- **The Plug-ins and Patches tabs** get the Sounds tab's row: **By Type**
  (**By Player** on Patches) | **By Developer** | **★ Only** | the order
  (**A to Z ▾**). By Developer puts a heading for each maker, A to Z (Z to
  A with Z to A), "Other" last, each folding away as the type headings do;
  a plug-in's maker is its own `manufacturerName`, a row under a maker says
  what the plug-in is (Instrument, Audio Effect) and a patch which player.
- **The order** under each heading: A to Z, Z to A, Shuffle (Shuffle Again),
  numbers by value ("Synth 9" before "Synth 10"). The Patches tab's first
  is **As Each Library Lists Them**, its order before (SINE's own: Violins
  I, Violins II, Violas…), and A to Z there is by library, then name, so a
  library's patches stay together. The Sounds tab's Longest/Slowest orders
  aren't carried over: plug-ins and patches have no length or tempo.
- **Favourites**: a star at the left of every row, clicked to keep it, or
  right-click Add to Favourites. ★ Only shows just those. A plug-in is kept
  by JUCE's identifier for it (format, name, file, id), a patch by its key
  (0184: SINE's id, the others' file).
- **Kept** in `Browser.json` beside the plug-in list, each tab its own,
  written whenever something changes (not only on quitting).
- **A patch's developer**: SINE's are Orchestral Tools', UVI's UVI's;
  Kontakt's from its list's `vendor` column when it has one (asked for
  without it when it hasn't: not seen on the Mac yet); otherwise the folder
  at the top of a drive other than the system's that holds the library
  (`/Volumes/Music/Spitfire/…` is Spitfire's, on the musician's Mac every
  maker has one), unless every word of its name only says it holds libraries
  ("Kontakt Libraries", "Samples"); then Engine's are Best Service's.
  Searching finds a patch by its developer too.
- **Import Folder…** in the Articulation Manager reads every map in the
  folders chosen and the folders inside them (.expressionmap, .plist,
  .reabank), in the background. Each map keeps its folder, from the one
  chosen down ("Art Conductor/Spitfire/Albion ONE"): a map is the same map
  when its name *and* folder are, so Art Conductor's many maps of one name
  in different libraries stay apart. Other .plist files in the folders
  aren't maps and are only counted. Over 2,000 maps it asks first, pointing
  to the Patches tab's maps folders (0184), which link maps without
  importing them.
- **Shown**: the manager lists maps without a folder first, then by folder;
  each row shows its folder's last parts (the library), the info line the
  whole; a **Search** finds maps by name or folder. The piano roll's
  Articulation Map menu puts the library's maps under a submenu for each
  folder, so thousands stay reachable.
- **The library is read once** and again only when its file changes (it
  was read whole every time the manager or the menu was shown).

## Consequences

- `ArticulationMap` has a `folder`, saved in the library and in songs (an
  older song's maps have none; one of a library map's name is taken as its
  copy). A delay set in the manager changes only the chosen folder's map.
- The Plug-ins tab's type headings stay kept as before (MainComponent's
  settings); a maker's heading folded is kept in `Browser.json`.
- The row of four hides when the browser is too short to show it above
  the list (the smallest window at 200% text).
- Untried on the Mac: Kontakt's `vendor` column, and how quickly a folder
  of Art Conductor's whole 30,720 maps imports (each map is read; the
  library then holds them all).
