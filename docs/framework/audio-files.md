# Audio files (`kf::audio`)

**In one sentence:** Kalibre reads and writes its WAV and AIFF files itself, getting exactly what JUCE gets, sample for sample and tag for tag.

**Status:** Kalibre's own, no JUCE; proved against JUCE's readers and writers (0195, layer 2); not used by any file yet (layer 6 switches it on).
**Code:** `Source/Framework/AudioFiles.*` · **Tests:** `Tests/Framework/TestAudioFiles.cpp` (on its own), `Tests/App/TestOwnAudioFiles.cpp` (against JUCE's) · **Decision:** 0195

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
#include "AudioFiles.h"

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

## Threads

Any thread, one reader or writer per thread at a time. Not for the audio
thread: opening a file and reading from it wait for the disk, and the
reader and writer allocate. Kalibre reads samples before they're played,
as it does now.

## Each system

The same on all three: plain C++ and the C library's files (`_wfopen` on
Windows, so any file name works). Big-endian and little-endian files are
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
| ASWG tags (iXML) not kept when a file is written | The writer doesn't write iXML: Kalibre never writes ASWG tags | Read them, they're kept in memory; writing them is for later if wanted |

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Every WAV and AIFF in the test set (8 to 32 bits, float, 1 to 8 channels, 44.1 to 192 kHz, with tags, and damaged) reads the same: header, every tag, every sample bit for bit | app test "every WAV and AIFF in the test set reads the same ..." | passes | passes (137 files, 0 differ) |
| Thousands of made-up files, whole and damaged (cut, bytes changed, chunk sizes wrong), with tags chosen by chance | app test "thousands of made-up WAV and AIFF files ..." | passes | passes (3000 files, 0 differ) |
| Text in tags (UTF-8, UTF-16 with a byte-order mark, Windows-1252) | app test "text in tags reads as JUCE's does ..." | passes | passes (20,000 made-up texts) |
| Writing: every depth, 1 to 10 channels, odd rates, tags, samples past full scale, written in pieces with flushes, to memory and to disk | app test "Kalibre's own writer writes WAV and AIFF byte for byte as JUCE's does ..." | passes | passes (3000 files, 25 MB, 0 differ) |
| Written and read back without JUCE | core tests "audio files: ..." | n/a | passes |
| Mapped files (the sampler, waveforms) | layer 3 | passes | not yet |
| FLAC, Ogg, MP3, M4A | layers 4 and 5 | passes | not yet |

## Measures

Reading the test set whole, on the Mac (M-series, Debug build, the app
test's own timing): WAV 70 files, JUCE 235.8 ms, Kalibre's 70.6 ms; AIFF 42
files, JUCE 165.2 ms, Kalibre's 35.8 ms; opening about the same (WAV 5.4
and 4.4 ms). Kalibre's reads whole blocks and converts straight to floats,
where JUCE's goes through 32-bit whole numbers first. Release numbers come
from CI's run of the same test.

## History

- 12 December 2026: the reader and writer, proved against JUCE's (0195, layer 2).
