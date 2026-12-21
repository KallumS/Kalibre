# MIDI files and sequences (`kf::midi::Sequence`, `kf::midi::MidiFile`)

**In one sentence:** a Standard MIDI File (`.mid`) read and written, and
its tracks' messages kept in time order, by Kalibre's own code instead of
JUCE's.

**Status:** Kalibre's own, no JUCE (stage 6, decision 0199, layer 7, piece
5a); proved the same as JUCE's `MidiMessageSequence` and `MidiFile`, byte
for byte, broken files too. Kalibre's MIDI import, MIDI export, the
browser's preview and its scan of MIDI files, and KalibreRender's made-up
library use it.
**Code:** `Source/Framework/MidiFile.*` · **Tests:**
`Tests/App/TestOwnSoundTypes.cpp` ("stage 6 (0199, layer 7): Kalibre's own
MIDI sequence and MIDI file…") · **Decision:** 0199

## What it does

Import a `.mid` (File > Import…) and its notes become clips; export the
song as MIDI (File > Export…) and its notes, tempos and time signatures
are written to one; the
browser plays a MIDI file when it's chosen, and reads its notes when it
scans a folder. All of that goes through these two.

A **sequence** keeps messages in time order: one added at a time already
there goes after those. Each note-on can find its note-off, as JUCE's
`updateMatchedPairs` finds it: the next note-off of the same note and
channel, or, where the note starts again before it ended, a note-off made
there.

A **MIDI file** reads a `.mid` as JUCE reads one: a file wrapped in RIFF
(`.rmi`), each track's running status, a SysEx's length, note-offs moved
before note-ons at the same time, every chunk accounted for or the file
refused; and writes one as JUCE writes it, byte for byte (running status,
each SysEx's length, an end of track added). Its times stay in the file's
ticks until `convertTimestampTicksToSeconds` is asked.

## How to use it

```cpp
#include "MidiFile.h"

kf::FileInputStream in (file);
kf::midi::MidiFile mf;
if (! in.openedOk() || ! mf.readFrom (in)) return false;   // false: not a MIDI file Kalibre can read
for (int t = 0; t < mf.getNumTracks(); ++t)
{
    auto seq = *mf.getTrack (t);
    seq.updateMatchedPairs();
    for (int e = 0; e < seq.getNumEvents(); ++e) { /* seq.getEventPointer (e)->message */ }
}

kf::midi::MidiFile out;
out.setTicksPerQuarterNote (960);
out.addTrack (seq);
kf::FileOutputStream stream (where);   // delete the file first: it writes from the end
out.writeTo (stream);                  // false if the stream refused
```

A file read stops at 200 MB, as JUCE's.

## Threads

Any one thread at a time. Not for the audio thread: they allocate.

## Each system

The same on all three.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| "That MIDI file couldn't be read." | Its header or a chunk isn't as a Standard MIDI File's, as JUCE's reader would also refuse | Open it in another program and save it again |
| A note's end is wrong after events were deleted | A note-on whose note-off was deleted no longer points at it (in JUCE it points at freed memory) | Call `updateMatchedPairs()` after deleting, as JUCE asks |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/sound-types/`, `Tests/App/References/text/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Sequences: added, sorted, matched, joined, cut, copied; files written, read back, read from random and broken bytes | `stage 6 (0199, layer 7): Kalibre's own MIDI sequence and MIDI file…` (10,113 lines) | passes | passes, 0 differ (fails first: 58 differ with running status broken) |
| MIDI import and export, the browser's preview and scan | `MIDI files: `, `sounds: a preview follows…`, `sounds: the chosen folders are scanned…` | passes | passes |

The one difference: JUCE's note-on keeps pointing at a deleted note-off
(its time read from freed memory, or from a new event made at the same
address); Kalibre's lets go of it. The comparison matches pairs again
after deleting, as JUCE's comments ask.

Since piece 8 of layer 7 (20 December), the 400 files are made by one
piece of code on either side's types, JUCE's only while JUCE is here;
JUCE's sequences, bytes and readings are kept as fingerprints, a file per
system (`Tests/App/References/sound-types/midi-files-mac.txt`). The broken
files are made from each side's own bytes (the same, while the bytes
line agrees). The "RIFF" one has only ever been "RIFF" and the file: the
test's text stops at its first zero byte, as it always has.

## Measures

None: files are read when imported or scanned, not while playing.

## History

- 16 December 2026: written and proved against JUCE's; import, export,
  the preview, the scan and KalibreRender moved onto it (0199, layer 7,
  piece 5a).
- 20 December 2026 (0199 layer 7, piece 8): JUCE's answers kept, a file per system.
- 21 December 2026 (0201): `MidiFile.cpp` written again for Kalibre, from
  the Standard MIDI File specification and what each call does, not after
  JUCE's code; the same events, files and bytes (its test and the MIDI
  files, swing and gate, engine, piano roll and drums tests pass unchanged).
