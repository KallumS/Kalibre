# Zips and squeezing (`kf::ZipFile`, `kf::GZIPCompressorOutputStream`, `kf::zlib`)

**In one sentence:** a song's folder archived as a zip, a DAWproject
written and read, a MusicXML `.mxl` opened and a Falcon patch's squeezed
words read, all by Kalibre's own code, the same bytes as JUCE's.

**Status:** Kalibre's own, no JUCE in its code (0199, layer 6, its fourth
piece); zlib is Kalibre's own copy of the one JUCE carried (`ThirdParty/zlib`); proved against
JUCE's, byte for byte.
**Code:** `Source/Framework/Zip.h`, `Zip.cpp`, `ThirdParty/zlib` (built by `cmake/App.cmake`),
`KfZlibSettings.h` · **Tests:** "stage 6 (0199, layer 6): zlib's
squeezing…", "…a zip Kalibre writes is JUCE's to the byte…", "…zips of no
one's making…" (`Tests/App/TestOwnStreams.cpp`) · **Decision:** 0199

## What it does

- `kf::ZipFile`: a zip read from a file or from bytes: its entries (name,
  size, date, attributes, whether it's a link) and each entry's bytes, as
  JUCE's `ZipFile` finds them (its way of finding the zip's directory,
  names as UTF-8, dates in the computer's own time zone).
- `kf::ZipFile::Builder`: a zip written, as JUCE's builder writes it,
  byte for byte: files (links kept as links, not on Windows) and bytes,
  each squeezed or stored.
- `kf::GZIPCompressorOutputStream`, `kf::GZIPDecompressorInputStream`:
  squeezing and unsqueezing as a stream, in zlib's own format, gzip's or
  raw deflate's.
- `kf::zlib::compressData`, `kf::zlib::decompressData`: the same in one
  call.

Kalibre uses it for File > Archive (the song and its audio in one zip),
DAWproject export and import, MusicXML's `.mxl`, and a UVI Falcon patch's
words (`PatchSources.cpp`).

## How to use it

```cpp
#include "Zip.h"
kf::ZipFile::Builder b;
b.addEntry (text, 9, "Song/Song.kalibre", kf::Time::now());
b.addFile (wav, 0, "Song/Audio/take.wav");   // stored, not squeezed
kf::FileOutputStream out (zipFile);
const bool ok = out.openedOk() && b.writeToStream (out, nullptr);

kf::ZipFile zip (zipFile);
if (auto* e = zip.getEntry ("Song/Song.kalibre"))
    if (auto in = zip.createStreamForEntry (*e))
        text = in->readEntireStreamAsString();
```

An entry that can't be read gives no stream (`nullptr`); a zip that
isn't one has no entries. Spoilt squeezed bytes give what could be read
before the spoilt part.

## Threads

Any thread, one zip on one thread at a time. Not on the audio thread.

## Each system

The same code and the same zlib on all three. On Windows a link isn't
written as a link (as JUCE's); the target of a link elsewhere is read with
`std::filesystem::read_symlink`.

### Which zlib, and why

Kalibre builds its own copy of zlib (`ThirdParty/zlib`, in
`KalibreCodecs`, each file on its own as zlib's own build does), with
zlib's own `Z_PREFIX` (every name `z_…`, and its one left-over name renamed
`kf_z_errmsg`), so no other zlib in the program clashes with it. (While JUCE
was here it carried zlib 1.3.2 too, with zlib's plain names.) Chosen because:

- it is the very zlib JUCE uses, so the squeezed bytes are JUCE's to the
  byte, at every level;
- nothing is downloaded, and Linux needs no `zlib1g-dev`;
- a system zlib linked beside JUCE's would be shadowed by JUCE's copy
  while JUCE is linked, which is less certain.

Since stage 6's layer 7 the sources come with Kalibre (`ThirdParty/zlib`,
the same files JUCE's download carried), so JUCE's fetch can go. On 21
December they were updated to zlib 1.4 (its fixes are to reading broken
data and to parts Kalibre doesn't build, gz files and minizip); every
squeezing level still gives JUCE's bytes (the zlib and zip parity tests
pass unchanged). Later that day JUCE's two include guards went too (0201,
step 11): they were only there because JUCE built zlib as one file, and
Kalibre now builds each file on its own, so zlib's files are as zlib.net
gives them.

## Switches and settings

None: Kalibre's own code uses it.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| An archive or DAWproject won't open elsewhere | A zip written wrongly | The parity test opens Kalibre's zips in JUCE's reader and compares them with JUCE's own, byte for byte |
| A zip opened shows the wrong time | Dates are read in the computer's own time zone, as JUCE's | Compare with JUCE's reading ("…the same entries, contents, dates…") |
| A squeezed entry is cut short | The zip is spoilt | Kalibre keeps what could be read; JUCE's loses the last piece read |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/streams/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Squeezing at every level and in every format, the same bytes; each unsqueezes the other's: random, empty, 8 MB, noise (400 rounds) | "stage 6 (0199, layer 6): zlib's squeezing gives JUCE's bytes at every level and in every format, and each unsqueezes the other's: random, empty and huge" | passes | passes |
| Zips written: the same bytes; each opens the other's with the same entries, contents, dates and odd names; links (not on Windows) | "stage 6 (0199, layer 6): a zip Kalibre writes is JUCE's to the byte, and each opens the other's: the same entries, contents, dates and odd names" (120 zips) | passes | passes |
| Zips spoilt and cut short read as JUCE reads them (1,500) | "stage 6 (0199, layer 6): zips of no one's making, spoilt and cut short, are read as JUCE reads them" | passes | passes (spoilt squeezed data: JUCE's bytes and perhaps a few more) |
| File > Archive, DAWproject out and in, `.mxl` | "archive", "dawproject: …", "musicxml: …" tests | passes | passes |

Since piece 8 of layer 7 (20 December), JUCE's answers are kept
(`Tests/App/References/streams/zips-…`, `spoilt-zips-…`), a file per
system: a zip keeps its dates as the computer's own time, so these tests
run in one time zone of their own (London's rules, set by `TZ`; Windows'
C library reads only "GMT0BST" of it, with its own summer rule), and a
file found on the disk keeps its permissions. JUCE reads its own zip
from the disk; Kalibre's is read from memory and from the disk, each
the same.

## Measures

None yet: the same zlib as JUCE's.

## History

- 15 December 2026: made (0199, layer 6, its fourth piece), and Kalibre's
  own zips moved onto it: File > Archive, DAWproject, `.mxl`, Falcon
  patches.
- 21 December 2026 (0201): `Zip.cpp` written again for Kalibre, not after
  JUCE's code (zlib called the same way, so the bytes are the same); its
  tests and the archive, MusicXML and DAWproject tests pass unchanged.
- 21 December 2026 (0201, step 11): zlib's files as zlib.net gives them,
  JUCE's two include guards taken out, each file built on its own
  (`codecs/KfZlib.c` gone); the zlib, zip and PNG tests pass unchanged.
