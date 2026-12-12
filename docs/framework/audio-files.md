# Audio files (`kf::audio`)

**In one sentence:** Kalibre reads and writes its WAV and AIFF files itself, getting exactly what JUCE gets, sample for sample and tag for tag.

**Status:** Kalibre's own, no JUCE; proved against JUCE's readers and writers (0195, layer 2); not used by any file yet (layer 6 switches it on).
**Code:** `Source/Framework/AudioFormats.*` · **Tests:** `Tests/Framework/TestAudioFormats.cpp` (on its own), `Tests/App/TestOwnAudioFiles.cpp` (against JUCE's) · **Decision:** 0195

## What it does

Every sound Kalibre keeps (recordings, frozen tracks, bounces, exports,
the Sounds tab's samples) is a file, nearly always a WAV or an AIFF. Today
JUCE's `WavAudioFormat` and `AiffAudioFormat` read and write them. This
part does the same work without JUCE:

- **The reader** (`kf::audio::Reader`) opens a WAV (RIFF or RF64) or an
  AIFF (AIFF or AIFC) and gives its rate, channels, depth, length and every
  sample as a float, the same floats JUCE gives: whole-number samples are
  scaled by 2⁻³¹ (JUCE's `1.0f / 0x7fffffff`, which rounds to that), float
  files are copied as they are. Its tags come under JUCE's names, so the
  code that reads a loop's tempo or a sampler's loop points doesn't change:
  Broadcast WAV (`bwav description` ...), loops (`NumSampleLoops`,
  `Loop0Start` ...), the instrument chunk, cues with their labels, notes
  and regions, RIFF INFO (`INAM`, `IART` ...), the ISRC, iXML's ASWG
  fields, ACID (`acid tempo` ...), Tracktion's loop info, and AIFF's
  markers, comments, instrument and Apple Loops fields (`apple beats` ...).
- **The writer** (`kf::audio::Writer`) writes WAV at 8, 16, 24 and 32 bits
  (32-bit float unless whole numbers are asked for, as JUCE does) and AIFF
  at 8, 16 and 24, with the same tags, byte for byte as JUCE writes them.

A damaged file is treated as JUCE treats it: refused, or opened with what
JUCE would have kept (a cut-short file opens with the length it really
has; a chunk whose size runs past the end stops the reading there, and in
a WAV the tags gathered so far are dropped, as JUCE drops them).

## How to use it

```cpp
#include "AudioFormats.h"

// Reading: nullptr if it's neither a WAV nor an AIFF, or JUCE would refuse it.
if (auto r = kf::audio::Reader::open (file))
{
    std::vector<float> left (r->lengthInSamples), right (r->lengthInSamples);
    float* channels[] = { left.data(), right.data() };
    r->read (channels, 2, 0, (int) r->lengthInSamples);      // a mono file: right is silence
    r->read (channels, 2, 0, (int) r->lengthInSamples, true); // ... or a copy of the left
    auto tempo = kf::audio::valueOf (r->metadata, "acid tempo", "0").getDoubleValue();
}

// Writing: nullptr where JUCE would refuse the options.
kf::audio::WriterOptions o;
o.sampleRate = 48000;
o.numChannels = 2;
o.bitsPerSample = 24;
o.metadata = { { "INAM", "Song" }, { "international standard recording code", "GBABC2600001" } };
if (auto w = kf::audio::Writer::wav (file, o))
    w->write (channels, 2, numSamples);   // as often as wanted; the header is finished when w goes
```

`openWav`, `openAiff` (and `wavFromBytes`, `aiffFromBytes`, `fromBytes`
for bytes in memory) open only the one kind, as JUCE's format classes do.
`read` returns false only when asked for no channels.

**Mapped** (layer 3): `Reader::openMapped (file)` gives the same reader,
but the file is mapped into memory instead of read through a stream: the
samples are turned into floats straight from the file's own bytes, with no
copy in between, and the operating system loads only the parts read. The
same answers as `open`, sample for sample; nullptr for an empty file and
for what `open` refuses. `isMapped()` says it worked. This is what the
sampler, the Warp cache and the waveforms will use (layer 6). The plan
(0195) called it `MappedReader`; it's the same `Reader`, opened another way,
so everything that takes a reader takes it.

```cpp
if (auto r = kf::audio::Reader::openMapped (file))
{
    // A waveform: the lowest and highest of each channel over each stretch,
    // as JUCE's AudioFormatReader::readMaxLevels gives them.
    kf::audio::Reader::Levels levels[2];
    r->readMaxLevels (from, count, levels, 2);
}
```

`readMaxLevels` works on any reader, mapped or not. Silence before the
start and past the end counts as 0, as with JUCE's ordinary reader, which
is the one Kalibre uses for the Sounds tab today (JUCE's mapped reader
leaves out what's past the end, so it can give a different answer).

## Threads

Any thread, one reader or writer per thread at a time (a reader keeps a
little room of its own for reading, so two threads need two readers; a
mapped file can be opened by as many as want it). Not for the audio
thread: opening a file and reading from it wait for the disk, and the
reader and writer allocate. Kalibre reads samples before they're played,
as it does now.

## Each system

The same on all three: plain C++ and the C library's files (`_wfopen` on
Windows, so any file name works). Mapping is `mmap` on the Mac and Linux,
`CreateFileMappingW` and `MapViewOfFile` on Windows; the file is opened for
reading only and shared, so others may read or even delete it while it's
mapped (on Windows deleting waits until the map is closed). Big-endian and little-endian files are
both read on any machine.

## Switches and settings

None yet: nothing uses it until layer 6, which makes it the default once
every row below is green, with JUCE's kept behind
`KALIBRE_JUCE_AUDIO_FILES=on` for a few builds.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A WAV or AIFF that Kalibre won't open | It's damaged in a way JUCE refuses too, or it isn't really a WAV or AIFF (an MP3 named `.wav`) | Open it in another program to see; layers 4 and 5 bring the other kinds |
| A WAV with Ogg Vorbis inside isn't opened | JUCE hands those to its Ogg reader; Kalibre's comes in layer 4 | Waits for layer 4 |
| A mapped file read while another program cuts it short | The map ends where the file did when it was opened; the Mac and Linux stop Kalibre with a bus error (SIGBUS) if pages past the new end are read | Rare (a file being written while it plays); open it again once it's finished. Crash reports name `kf::audio::Reader::read` or `readMaxLevels` |
| ASWG tags (iXML) not kept when a file is written | The writer doesn't write iXML: Kalibre never writes ASWG tags | Read them, they're kept in memory; writing them is for later if wanted |

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Every WAV and AIFF in the test set (8 to 32 bits, float, 1 to 8 channels, 44.1 to 192 kHz, with tags, and damaged) reads the same: header, every tag, every sample bit for bit | app test "every WAV and AIFF in the test set reads the same ..." | passes | passes (137 files, 0 differ) |
| Thousands of made-up files, whole and damaged (cut, bytes changed, chunk sizes wrong), with tags chosen by chance | app test "thousands of made-up WAV and AIFF files ..." | passes | passes (3000 files, 0 differ) |
| Text in tags (UTF-8, UTF-16 with a byte-order mark, Windows-1252) | app test "text in tags reads as JUCE's does ..." | passes | passes (20,000 made-up texts) |
| Writing: every depth, 1 to 10 channels, odd rates, tags, samples past full scale, written in pieces with flushes, to memory and to disk | app test "Kalibre's own writer writes WAV and AIFF byte for byte as JUCE's does ..." | passes | passes (3000 files, 25 MB, 0 differ) |
| Written and read back without JUCE | core tests "audio files: ..." | n/a | passes |
| Mapped files: every WAV and AIFF in the set and 300 made-up ones, whole and damaged, read the same as JUCE's ordinary reader, tags, header and samples bit for bit | app test "every WAV and AIFF read from the file mapped into memory ..." | passes | passes (411 files, 390 mapped, 0 differ) |
| Waveform levels (the Sounds tab's scan): 400 stretches of every file, the last running past the end | the same test, against JUCE's `readMaxLevels` | passes | passes, every stretch the same |
| FLAC, Ogg, MP3, M4A | layers 4 and 5 | passes | not yet |

## Measures

From the app tests' own timing, on the musician's Mac (Apple silicon),
12 December 2026, Release build (Debug is 4 to 20 times slower for both):

| The test set (126 WAV and AIFF files, 57 MB) | JUCE | JUCE mapped | Kalibre's | Kalibre's mapped |
| --- | --- | --- | --- | --- |
| Open (411 files, damaged ones too) | 342 ms | | | 167 ms |
| Read every file whole | 19.8 ms | 17.5 ms | 12.9 ms | 10.2 ms |
| Read a second from the middle of each | 10.0 ms | 6.5 ms | 6.5 ms | 5.0 ms |
| Waveform scan, 400 stretches a file | 31.2 ms | 10.1 ms | 20.4 ms | 10.6 ms |

What Kalibre does today is the first column (JUCE's ordinary reader):
Kalibre's mapped reader is 2 to 3 times faster at each. JUCE's own mapped
scan is about 3% faster than Kalibre's mapped one, but leaves out silence
past a file's end, so it doesn't give the same answer: Kalibre's matches
what Kalibre uses now. Opening takes half JUCE's time. A damaged file claiming
thousands of cue points had been slow to open, and now is quick (comparing
plain-ASCII names in `kf::String` no longer copies them, [text.md](text.md)).

## History

- 12 December 2026: the reader and writer, proved against JUCE's (0195, layer 2).
- 12 December 2026: the files renamed `AudioFormats.*`, as `Source/Engine/AudioFiles.h` already had the name and a Release build picked the wrong one.
- 12 December 2026: read from the file mapped into memory, `openMapped`, and waveform levels, `readMaxLevels`; whole words loaded at once (0195, layer 3).
