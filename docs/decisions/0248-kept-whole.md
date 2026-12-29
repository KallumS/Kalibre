# 0248. Kept whole: archives, stems, long MIDI takes, and no guessing

Status: accepted (29 December), to try on the Mac.

## Context

The musician asked another LLM for a second review, of 1.1.1 before its release, and chose to have all nine of its faults fixed in it. Each was read in
the code, then made to happen by a test that failed first (`Tests/App/TestKeptWhole.cpp`, "kept whole (0248): …").

## Decision

- **An archive is written beside the one before, checked, and only then put in its place** (0246's way for exports). A full disk cost the last good one.
  With audio missing it asks: Find Them…, Archive Without Them or Cancel. One made without says what's left out. Over 4 GB, the most a `.zip` holds, it says so and isn't made: it would have been damaged.
- **A stem with nothing in it is never written**, so an earlier export's stays; the message names it, as it isn't part of the new mix. The same for the stems that add up
  (`RenderOptions::unlessSilent`). Several exports at once say which weren't made, not only what the last one said.
- **A MIDI take is as long as it's played.** The lists the audio thread fills held 8,192 messages played in and 16,384 caught at a plug-in: about 82 seconds at a hundred a second, and what
  came after was lost without a word. The window empties them 30 times a second (`Controller::gatherMidi`). If it's ever held up for so long that one fills, what's lost is counted and said.
- **A Save As that fails changes nothing.** The song's collected audio had been pointed at by its whole path first, in Undo's steps too. The song is put back, and Undo's steps are changed only once it's saved.
- **Collect All Files says what happened**: missing files in the song's own folder are counted too, and a save that failed isn't "saved".
- **Relink never guesses** (`projecttools::relink`). A file is taken without asking only if it's long enough, and is the only one of its name, or a copy, or in the folders most like the missing one's; and one file is
  never two recordings. Otherwise it asks which, with each one's folder and length, and Listen. A moved song's folder (0247) is searched by the same rule.
- **The interface's outputs have their memory before the sound starts**, not in the first block. A block longer than the interface said is played in parts, so nothing it meets needs more room.

## Consequences

- A MIDI take isn't on the disk until recording stops, so a crash while recording loses it. Audio takes are written as they're played. Autosaves and backups wait for the end of a recording.
- Relink asks more often than it did. It took the first file of the name before, whichever folder it was in.
- Files aren't told apart by a mark of their own kept in the song, as the review suggested: name, folder, length and content do for now.
- Not done from the review: files taken out of the Controller, which changes nothing the musician sees.
