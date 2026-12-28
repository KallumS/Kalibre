# 0240. An empty Kontakt is given the instrument its track is named after

## Context

The musician's templates came in as DAWprojects from the orchestral DAW. SINE Player had its instruments;
Kontakt opened empty, with nothing but its own browser's list to look at (27 December). The file
has settings for the Kontakts that DAW had itself loaded, 79 of them, and for the rest only
the plug-in's name (0237). But each track is named after its instrument, exactly: of 6,583 empty ones in three
of the files, 6,513 have one match in Kontakt's own list, 52 have several and 18 none.

## Decision

- **An empty Kontakt that's loaded is given the .nki its track is named after**, by the drop or its kept state
  (0182, 0187): when it's switched on, and when a track that waited unloaded (0167) is
  chosen. Not as the file is imported: thousands would load.
- **The name is all of it**, letters and numbers compared. Several of one name: the
  one in a library named as a folder the track is in, the nearest first. Never guessed: what isn't found, or is
  in several, is named in the message line and left empty (nothing's said for one that was only chosen).
- **Empty is judged by size**: under 20,000 characters of settings. One switched on with nothing in it and off again has settings all the same,
  some 8,000 characters; the least of the musician's 79 with an instrument has 104,633. One with an instrument is never touched.
- **One after another**, as Kontakt takes one drop at a time. A track left meanwhile, and so unloaded, gets its own when it's next chosen.
- **While a drop is going on, the loader's timer does nothing.** Kontakt loads the .nki inside the drop, a big one under
  a loading window that keeps Kalibre's timers going. The loader dropped it again each time, or after ten seconds closed the window
  Kontakt was loading in, and Kontakt ended the program. It could happen to any big .nki from the Patches tab too.
- **An MCP reply waits for a slow reader.** Reading a request leaves the socket not waiting, and a full one was taken for a closed one:
  `get_song` for the musician's song stopped at about 150 KB of 1.5 MB.

## Consequences

- Tried with Kontakt 8 on the musician's Mac (28 December), apart from the song: Nucleus's Full Ens Spiccato loaded in
  about 12 seconds the first time, 5 KB of settings to 3.2 MB, and played. With three other tracks beside it, one of no such name and one waiting unloaded, each did as above.
- It's the library's instrument as it comes: the other program's changes to it aren't in the file, so can't be brought.
- Some instruments' settings are big (3.2 MB for that one), so a song with hundreds of them filled grows with them.
- Each load is its own undo step.
- The first load of an .nki is by the drop, so on the Mac only; a kept state loads anywhere.
