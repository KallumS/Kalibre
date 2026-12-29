# 0246. Nothing lost on the way: exports, autosaves and Save As

Status: accepted (29 December), to try on the Mac.

## Context

The musician had another review of Kalibre and chose what to fix from it. Its four faults were all there, and each fix began with a test that
failed (`Tests/App/TestKeepingSafe.cpp`, "kept safe (0246): …"). Two more were found on the way.

- An export deleted the file it was replacing before it had anything to put there.
- An export went on without audio that was missing, or that took over 30 seconds to load, and said "Exported".
- Two songs of one name, or two never saved, shared an autosave.
- Save As forgot where the song was before it was answered: cancelled, the next Save asked again.
- (Found here) Save As to another folder lost the audio that Collect All Files had put beside the song.
- (Found here) A frozen track was silent once its song's files had been collected.

## Decision

**An export is made beside the file it's to be, and takes its place once it's whole.** Stopped, refused or out of room, the file before it is as it
was, with nothing left beside it (`kf::File::hiddenSibling`, `swapInto`).

**An export waits for its audio, and is refused without it.** The message names what's missing. Only what would be heard counts: not a muted clip or
track, nor one outside the range. It waits as long as loading takes, up to ten minutes, and can be stopped.

**A long export isn't held in memory.** The sound goes to a file on the disk as it's played (`SoundOnDisk`), is measured, then written, a piece at a time. Ten
minutes held 220 MB more before; now about 1 MB. Stems that add up are taken from the mix the same way, so songs over an hour work too. It needs room on the disk for
both files for a while: that's said if there isn't any.

**Each song has an autosave of its own.** A saved song's is named by its name and its place, with that place kept in a `.song` file beside it; one never
saved by when it was begun, the newest 12 kept. File > Open an Autosave lists them, in place of Open the Last Autosave. One opens as its own song, edited, so Save
puts it where it belongs.

**After a crash, the newest autosave that wasn't saved since is offered**, over the Start Screen: Restore, or Don't Restore, which leaves it in the menu. On Linux it could be missed: file times were read there in whole seconds, so one written in the same second as the song's save looked no newer (found by GitHub's tests). They're read to the millisecond now, as on the Mac and Windows.

**Save As changes nothing until it has worked**: cancelled or failed, the song keeps its file, name and log. Files kept beside the song are found where they are
from its new place, after Undo too.

**The memory check on GitHub is as strict as it goes.** It had been told to pass over one kind of mistake, because of the window tests: a made-up screen was let go of
before the window using it. The tests are put right and the exception is gone. Leaks still aren't looked for.

## Consequences

- An export with missing audio stops, where it went on before: relink the file, or mute its clips.
- Autosaves from before 1.1.1 are left where they are and listed too. They don't know their song, so Save asks where.
- An MP3 at another sample rate is converted a piece at a time, to the same bytes as whole (tested).
