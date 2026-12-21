# Byte streams: in memory and in files (`kf::InputStream`, `kf::OutputStream`)

**In one sentence:** bytes written and read one after another, in memory
or in a file, as JUCE's streams wrote and read them: what carries a
plug-in's answers from its helper, ARA's layout, a project's zip and an
MP3 being written.

**Status:** Kalibre's own, no JUCE (0199, layer 6, its fourth piece);
proved against JUCE's, byte for byte; Kalibre's own code uses it in place of
JUCE's streams.
**Code:** `Source/Framework/Streams.h`, `Streams.cpp` · **Tests:** "stage 6
(0199, layer 6): kf's memory streams…" and "…kf's file streams…"
(`Tests/App/TestOwnStreams.cpp`) · **Decision:** 0199

## What it does

- `kf::InputStream` and `kf::OutputStream`: the two kinds of stream, with
  JUCE's ways of reading and writing numbers (little-endian, or big-endian
  where asked), words (`writeString`: UTF-8 then a 0), JUCE's packed
  whole numbers (`writeCompressedInt`), and whole streams copied
  (`writeFromInputStream`, `readIntoString`, `readEntireStreamAsString`).
- `kf::MemoryInputStream`, `kf::MemoryOutputStream`: in memory; the bytes
  are a `std::string` (`bytes()`), JUCE's `MemoryBlock` no longer needed.
- `kf::FileInputStream`, `kf::FileOutputStream`: in a file. A file that is
  already there is written on from its end, as JUCE's (delete it first, or
  `truncate()`, to start again); `flush()` puts it on the disk.
- `kf::textFromBytes`: bytes as words, as JUCE's `MemoryBlock::toString`
  and `MemoryOutputStream::toString` read them.

Kalibre uses it for plug-ins apart (every request and answer between
Kalibre and a helper, `PluginApart.cpp`, `PluginApartWindow.cpp`), ARA's
layout and archive (`AraHost.cpp`), the zips ([zip.md](zip.md)) and the
MP3 writer.

## How to use it

```cpp
#include "Streams.h"
kf::MemoryOutputStream o;
o.writeInt (42);
o.writeString ("Strings");
kf::MemoryInputStream in (o.bytes());        // keeps its own copy
const int n = in.readInt();                  // 42
const auto name = in.readString();           // "Strings"

kf::FileOutputStream out (file);
if (! out.openedOk()) return out.getStatus(); // the reason, in words
out.write (data, size);
```

A number that isn't all there reads as 0 (its bytes still used up), as
JUCE's; a word with no 0 at its end reads to the stream's end. A file that
can't be opened says why in `getStatus()`.

## Threads

Any thread, but one stream on one thread at a time. Not on the audio
thread: memory streams grow, file streams wait for the disk.

## Each system

| | Mac | Windows | Linux |
| --- | --- | --- | --- |
| Opening a file | `fopen` | `_wfopen` (names in any language) | `fopen` |
| Seeking | `fseeko` | `_fseeki64` | `fseeko` |
| To the disk (`flush`) | `fsync` | `_commit` | `fsync` |
| Cut short (`truncate`) | `ftruncate` | `_chsize_s` | `ftruncate` |

## Switches and settings

None: Kalibre's own code uses it. Where bytes went to a part that was
still JUCE's (a plug-in's `getStateInformation`, JUCE's MIDI file and PNG
readers and writers, the audio writers behind `KALIBRE_JUCE_AUDIO_FILES`),
JUCE's streams were used until that part was Kalibre's own; with JUCE gone
(0199 layer 7, piece 9) there are none.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A file grows each time it's written | A file stream writes on from the end of a file already there, as JUCE's | Delete the file first, or `truncate()` |
| A plug-in apart's answer reads as nothing | A request or answer is cut short | Each number reads as 0 when it isn't all there; look at the helper's report (plugins-apart.md) |
| A stream reading past the start of a file stops at once | JUCE's would loop for ever there (its `skipNextBytes` after a failed seek) | Kalibre's stops; a failed seek leaves the position at -1, as JUCE's |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/streams/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Numbers, words, packed numbers, bytes written: the same bytes; read back the same, on 2,000 sequences by chance, cut short and spoilt too | "stage 6 (0199, layer 6): kf's memory streams write and read numbers, words and bytes as JUCE's, on 2,000 sequences made by chance" | passes | passes |
| Bytes as words (`toString`), 3,000 texts, broken UTF-8 too | the same test | passes | passes |
| Positions, seeking, `writeFromInputStream`'s length | the same test | passes | passes |
| Files written, carried on from the end, sought, cut short, read: 300 files, the same bytes and positions | "stage 6 (0199, layer 6): kf's file streams write, carry on from the end, seek, cut short and read files as JUCE's" | passes | passes |
| Reading on after a seek before the start | the same test (left out for JUCE's, which loops for ever) | loops for ever | better: stops |
| A plug-in apart's requests and answers | "plug-ins apart: …" (29 tests) | passes | passes |
| ARA's layout, apart and in Kalibre | "ARA" tests | passes | passes |

Since piece 8 of layer 7 (20 December), JUCE's answers are kept
(`Tests/App/References/streams/`): one scene asks either side, a line a
case, kept as its fingerprint (memory streams, files, zlib). Where JUCE's
answer is only a start of Kalibre's (a spoilt stream: JUCE's may stop a
piece sooner), JUCE's length and the fingerprint of its bytes are kept
whole, and Kalibre's first bytes of that length must have that
fingerprint. Kalibre's own checks (its unsqueezing reaches the end, a
whole decompress gives the bytes back) run on Kalibre's alone.

## Measures

None: the same system calls as JUCE's.

## History

- 15 December 2026: made (0199, layer 6, its fourth piece), and Kalibre's
  own code moved onto it: plug-ins apart, ARA, the CLAP and AU states, the
  MP3 writer, JSFX's files, zips.
- 21 December 2026 (0201): `Streams.cpp` written again for Kalibre, not
  after JUCE's code; the same bytes (its tests and the zip, MP3, Ogg and
  plug-ins apart tests pass unchanged).
