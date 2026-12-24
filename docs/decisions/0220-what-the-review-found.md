# 0220. What a review of the whole code found

Status: accepted (23 December), to try on the Mac.

## Context

The musician asked for a review of Kalibre, its devices and their other repositories, to see what would be done differently now, and then said
to fix all of the findings. Each fix below began with a test that failed (`Tests/App/TestReview.cpp`, "review (0220): …").

## Decision

**What can't be kept is said, never passed over.**

- **A recording whose file can't be made doesn't start**: a message says where it tried. A disk that fills while recording is said while it's still going, and
  again at the end; what was recorded before that is kept. When the disk can't keep up, the moment lost is silence of the same length, so what follows
  stays where it was played (`kf::audio::ThreadedWriter::record`, `lost`, `failed`, `finish`).
- **An autosave or a backup that can't be written is said**, once until one works again.
- **An export, a freeze, a printed device, an edited clip, a capture and an IVI multisample the disk has no room for** say so and leave no half a file. All of them said
  "Exported" before, in every format. `kf::audio::Writer::finish` finishes a file and says whether all of it went; `audiofile::writeWhole` writes and finishes.
- **A project's text that isn't UTF-8** (a name from an old DAWproject) is mended on the way in and out. It stopped every save before.
- **Files written in place of others go onto the disk itself** before they take the old one's name (`onDisk`, an `fsync`). No test can show this one: it only matters if the power goes.

**A MIDI file holds what's played.** Controllers, pitch bend, pressure and programs as well as notes, each track named; muted notes and what's past a loop's end left out;
an MPE track's notes each on a channel of its own. Importing one brings the same back.

**Kalibre Synth and Kalibre Sampler hold their notes while the sustain pedal is down**, and the Synth's vibrato moves with every sample, the same at any buffer size.

**A device that puts out what isn't a number is silenced, not the song.** One such sample, going round a delay or a filter, silences everything after it for good. Each
plug-in's sound is looked at as it comes out (`kf::vec::allFinite`); one that isn't numbers is made silence, the device reset, and the message line says which it was, with Load Again.

**An edit asks only the plug-ins whose settings may have changed.** Before every edit, undo or redo, Kalibre asked every plug-in in the song for all of its settings. It now asks one that's been turned, has its
window open, or has said something changed; and one that's being taken away, copied or unloaded. A save, and everything else, still asks every one. With 16 SINE Players an edit took
**362 ms and takes 16** (the longest 567, and 26).

**The longest functions are in named parts**, nothing else about them changed: `Engine::sync` (738 lines) is `EngineSync.cpp`, a step to a function; the menus one to a menu; the agents' tools one to a
subject; the piano roll's drawing one to a layer; `Controller.cpp` (3,777 lines) is five files. Held to the same tests, and every picture KalibreRender draws, pixel for pixel but for the clocks in them.
`ParallelGraph::buildPlan` (358 lines) is left whole: its parts share nearly everything, and it's the part of the engine where a slip costs most.

**GitHub checks memory and threads on every build** ("Memory and threads (Linux)", `.github/workflows/build.yml`): the core's tests with the compiler watching for
memory used after it's let go or past its end, sums that mean nothing, and two threads at the same thing at once. The engine's own tests were run the same way on the Mac
(`tools/thread_checks.sh`), and one fault came of it: a plug-in apart was started afresh while its sound thread could still be in it (122 reports, none after: the helper stops playing first,
as for its other changes). Known and harmless ones are in `tools/thread_checks.txt`, each with why.

**Reese Basser 1.5**: Hard Sync's edges are smoothed, some 40 dB less of what isn't in the note. It sounds a little cleaner, so not the same to the bit.

## Looked at, and left

- Reverberator doesn't keep a broken sample going: tried on all 20 materials.
- Kalibre Sampler still reads a sample at a note's speed by mixing two neighbours (0218).

## The musician's other repositories

A pull request each, from a branch, nothing pushed to `main`: Reese Basser, Memories, Kalibre Player, Scan Sorter, KalibreOS and Dance Zombies mended; 24 more now have their own tests run by GitHub; Miderator and
Noterator have the engines' newest copies. Steal a Rotting Brain and King of the Hill are archived, so read-only: not touched.
