# Audio files (`kf::audio`)

**In one sentence:** Kalibre reads and writes its WAV and AIFF files itself, decodes FLAC, Ogg Vorbis and Opus with its own copy of their decoders, MP3 with its own reader where JUCE has one of its own, and MP3, M4A and CAF with the Mac's and Windows' own, getting what JUCE gets, sample for sample and tag for tag (MP3 to within the last bits of a float).

**Status:** Kalibre's own, no JUCE; proved against JUCE's readers and writers (0195, layers 2 to 5); every sound Kalibre reads and writes goes through it (layer 6), JUCE's way back gone since (layer 7), and JUCE itself since piece 9; MP3 export is Kalibre's own encoder (`Mp3Encoder`, 0200), shine's written again, its bytes exactly when a test asks (`Settings::asShine`), and otherwise at the song's own loudness (shine's is 9/8, 1.02 dB, louder: UAT 22 December); MPEG 1's rates (32, 44.1 and 48 kHz: every export's) go to `Mp3Hearing` (0229) unless a test asks for shine's; shine is no longer downloaded (its answers kept on each system, `Tests/App/References/audio-files/mp3-by-shine-*.txt`).
**Code:** `Source/Framework/AudioFormats.*`, `AudioSource.h`, `AudioCodecs.cpp`, `codecs/`, `AudioSystem.cpp` · **Tests:** `Tests/Framework/TestAudioFormats.cpp` (on its own), `Tests/App/TestOwnAudioFiles.cpp` (against JUCE's) · **Decision:** 0195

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
  FLAC (`Writer::flac`) as JUCE's `FlacWriter`, and since 20 December
  (0199 layer 7, piece 8) Ogg Vorbis (`Writer::oggVorbis`) and Opus
  (`Writer::opus`), each with an `InMemory` twin, as JUCE's `OggWriter` and
  `OpusWriter`: Vorbis at quality `qualityOptionIndex` x 0.1, Opus at JUCE's
  bitrate for it (0 automatic, 1 to 11 for 64 to 510 kbps), any rate
  (libopusenc resamples to 48 kHz), 1 to 8 channels put in Opus's order,
  the same tags (`encoder`, `id3title`, ... as JUCE's names). Their stream
  number is `WriterOptions::streamSerial`, or one by chance (as JUCE's), so
  a test can ask for JUCE's and get its bytes. Nothing in the app writes
  them yet; the tests make their Ogg and Opus files with them. A writer
  that's refused leaves nothing in its file or memory.
  A WAV's ASWG tags ("project", "category" ... as the reader names them)
  go in an iXML chunk, as JUCE's `IXMLChunk` writes it (since 20 December:
  the tests' made-up WAVs carry them).

- **FLAC and Ogg Vorbis** (layer 4) are decoded by libFLAC 1.5.0 and
  libvorbis 1.3.7 with libogg 1.3.6, the copies JUCE 9.0.5 carried (all
  three under BSD-style licences, which allow this; their notices are
  beside them). Kalibre builds them as its own library,
  `KalibreCodecs` (`Source/Framework/codecs/`), from its own copy of those
  sources in `ThirdParty/codecs` (taken from JUCE's download, the same
  files, at 0199's layer 7, so they no longer come with JUCE); and drives them
  as JUCE's `FlacReader` and `OggReader` do, the same buffer of decoded
  samples, the same seeks, the same callbacks, so the samples come out the
  same. FLAC gives 16- or 24-bit whole numbers, Ogg floats; Ogg's tags come
  under JUCE's names (`encoder`, `id3title`, `id3artist`, `id3album`,
  `id3comment`, `id3date`, `id3genre`, `id3trackNumber`).

- **MP3, M4A (AAC and Apple Lossless), AAC, CAF and the rest** (layer 5)
  are decoded by the system, as JUCE has them decoded: on the Mac by Core
  Audio (`ExtAudioFile`), driven as JUCE's `CoreAudioFormat` drives it
  (named "CoreAudio supported file", floats, read 8192 frames at a time);
  on Windows by Windows Media (`IWMSyncReader`, from `Wmvcore.dll`), as
  JUCE's `WindowsMediaAudioFormat` ("Windows Media", 16-bit). The same
  decoder asked the same things gives the same samples, so these too are
  the same bit for bit, not "near enough". On the Mac a CAF file's tags
  come under JUCE's names: its `info` and `uuid` chunks as they are, and
  from its `midi` chunk (Apple Loops have one) `tempo`, `time signature`,
  `key signature`, their `... sequence` when there are several, and
  `midiDataBase64`; and a surround file's channels are put in JUCE's
  order (left, right, centre, LFE, ...) from the file's own, as JUCE's
  `CoreAudioLayouts` does. Linux has no decoder of its own: there,
  `openSystem` gives nothing.

- **MP3 by Kalibre's own reader** (layer 5, its second half), for where
  JUCE reads MP3 with a decoder of its own (`MP3AudioFormat`): Linux, and
  Windows, where JUCE tries it before Windows Media. The frames are found
  as JUCE's `MP3Reader` finds them, step for step (the ID3 tag skipped, a
  search of up to 32 KB for the next header, the Xing or Info frame read
  for the length, seeks four frames at a time with a fresh start there),
  so a file has the same length and every sample is at the same place,
  damaged and odd files too. Each frame is decoded by minimp3 (a small
  free decoder, CC0), not JUCE's decoder, so the samples agree to within
  the last bits of a float rather than exactly: about 1/1,000,000 in real
  music. Where JUCE's decoder decodes a frame otherwise than minimp3 (a
  slip in JUCE's, or damaged data each bends its own way), Kalibre's does
  as JUCE's: its windowing of block types in any order, the top of a
  short block's third window left out, a granule's last signs read only
  while it has bits, side info minimp3 refuses, where JUCE stops part way
  through a frame, layers 1 and 2 reading on past the frame, the mode
  extension heeded only in joint stereo (`codecs/KfMp3.c` lists them).
  One difference is kept on purpose: JUCE's layer 1 reader reads 16 bits
  at a time and drops the lowest bits of samples longer than 9 bits;
  Kalibre's reads them whole. Layer 1 is almost never used, and the
  difference is below -60 dB.

- **Opus** (layer 5), which JUCE 9 reads: by Kalibre's own copy of
  libopus and opusfile, the sources JUCE carried (libopus 1.6.1, BSD; in
  `ThirdParty/codecs/opus` since 0199 layer 7), built
  with JUCE's settings, driven as JUCE's `OpusReader` drives JUCE's copy.
  Always 48 kHz floats, as Opus decodes; 1 to 8 channels, put in JUCE's
  order (Opus keeps Vorbis's order: left, centre, right, ...; JUCE's is
  left, right, centre, LFE, ...); the tags as Ogg Vorbis's. The same
  decoder, so the same samples, bit for bit. A file of more than 8
  channels: JUCE's reader has no order for it and may crash; Kalibre's
  refuses it.

A damaged file is treated as JUCE treats it: refused, or opened with what
JUCE would have kept (a cut-short file opens with the length it really
has; a chunk whose size runs past the end stops the reading there, and in
a WAV the tags gathered so far are dropped, as JUCE drops them).

## How to use it

In Kalibre's engine and app, a sound file is opened in one place,
`kal::audiofile::open` (`Source/Engine/AudioFiles.h`), which is
`Reader::openAny`:

```cpp
if (auto r = kal::audiofile::open (file))             // any kind, chosen as JUCE's AudioFormatManager chooses
{
    juce::AudioBuffer<float> buffer (2, (int) r->lengthInSamples);
    kal::audiofile::read (*r, buffer, 0, buffer.getNumSamples(), 0, true, true);   // as JUCE's read into a buffer
    const auto tempo = audioFileTempo (name, kal::audiofile::metadataOf (*r));
}
```

Writing goes the same way: `kal::audiofile::writer ("wav" | "aiff" |
"flac", file, rate, channels, bits, tags)` for exports, `floatWav` for
Kalibre's own files, `audiofile::write` as JUCE's
`writeFromAudioSampleBuffer`. Recordings go through
`kf::audio::ThreadedWriter` (`AudioWriting.h`): the audio thread copies
into its ring and goes on; its own thread writes to the file.

```cpp
if (auto w = kal::audiofile::writer ("flac", file, 48000, 2, 24))   // Writer::flac: JUCE's FlacWriter's bytes
    kal::audiofile::write (*w, buffer, 0, buffer.getNumSamples());

kf::audio::ThreadedWriter recording (kal::audiofile::floatWav (file, 48000, 2), 1 << 17);
recording.write (channels, numSamples);   // from the audio thread: no wait, lock or allocation
```

**Is all of it there?** (0220) A write can seem to work and the disk refuse it
a moment later, so ask at the end: `Writer::finish()` finishes the file (its
header, its encoder's last block) and is false if any of it wouldn't go;
nothing more can be written after. `kal::audiofile::writeWhole` writes a
buffer and finishes. Destroying a writer finishes it too, but nobody hears.
For a take, `ThreadedWriter::record` makes up what the ring had no room for as
silence of the same length, so what follows stays in time; `lost()` says how
much, `failed()` that the file takes no more, and `finish()` whether all of it
is there. Tests: "review (0220): sound the disk has no room for…", "…a take
there's no room for…", "…a disk that takes no more…" (`TestReview.cpp`; a full
disk is made by capping how big a file may grow).

`Reader::openAny` tries each kind whose extensions the file has, in JUCE's
order (WAV, AIFF, FLAC, Ogg Vorbis, Opus, then the Mac's Core Audio and
MP3, or MP3 and Windows Media), the next when one refuses, so an MP3 named
`.wav` opens on the Mac as it did. WAV and AIFF are read mapped. One
difference, on purpose: a WAV, AIFF, FLAC or Ogg file named `.mp3` is read
as what its first bytes say it is. JUCE's MP3 reader finds false frames in
such bytes and plays noise.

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

`openFlac`, `openOgg`, `flacFromBytes` and `oggFromBytes` open only the
one kind; `open` and `fromBytes` try WAV and AIFF first, then FLAC, then
Ogg. They're only in the app's build (the core build fetches nothing, so
hasn't the codecs' source): `Reader::hasCodecs()` says, and without them
the four give nullptr.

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

MP3, M4A and the rest come through the system's decoder, asked for by name,
as `open` keeps to what Kalibre's own code reads (layer 6 chooses as JUCE's
`AudioFormatManager` does: by the file's extension, in JUCE's order):

Where JUCE reads MP3 itself (Linux, Windows), Kalibre's own MP3 reader,
also asked for by name:

```cpp
if (auto r = kf::audio::Reader::openMp3 (file))      // "MP3 file", as JUCE's names it
    r->read (channels, 2, 0, (int) r->lengthInSamples);
```

Opus, by name too (`opusFromBytes` for bytes in memory):

```cpp
if (auto r = kf::audio::Reader::openOpus (file))     // "Opus file", always 48 kHz
    r->read (channels, 2, 0, (int) r->lengthInSamples);
```

```cpp
if (auto r = kf::audio::Reader::openSystem (file))   // nullptr on Linux, or when it can't be read
{
    const auto tempo = kf::audio::valueOf (r->metadata, "tempo");   // an Apple Loop's, from its CAF
    r->read (channels, 2, 0, (int) r->lengthInSamples);
}
```

`readMaxLevels` works on any reader, mapped or not. Silence before the
start and past the end counts as 0, as with JUCE's ordinary reader, which
is the one Kalibre uses for the Sounds tab today (JUCE's mapped reader
leaves out what's past the end, so it can give a different answer).

### How an MP3 is written

`Mp3Hearing` (0229) makes a frame (1152 samples) of two granules at a time, one frame behind what it's given:

1. **The sound's lines.** The filter bank splits it into 32 bands, the MDCT each band into 18 lines. Where something starts sharply (a third of a granule 8 times louder, high up, than what's before it) the granule is three
   short blocks of 6 lines, with a start block before and a stop after.
2. **What's hidden** (`hearLong`, `hearShort`). A spectrum over 1024 samples, in parts a third of a critical band wide. How well each line goes on from the last two says how much of a tone it is; what's hidden is 18 dB under a
   tone and 12 under a noise, spread to its neighbours, never under the quietest that's heard, nor more than twice what it was a granule ago.
3. **What's aimed for** (`Lines::ready`): the geometric mean of that and the same everywhere. The shape alone measured worse.
4. **Rounding** (`round`): for each scale factor band, the coarsest step whose noise is within its aim times the frame's `ease` (in dB, one for all its granules and channels). Then the granule's gain, scale factors and the Huffman tables, the
   cheapest of every way to cut it in three.
5. **Fitting**: the ease the last frames had, or the nearest that takes at least 85 % of a frame's room and at most that and 60 % of what's been saved (all of it for a sharp start). Left and right, or middle and sides, whichever's less.

The choices were made by measuring: `docs/uat/2026-12-24-studio-pro/measure/mp3/`. To change one, build `enc.cpp` there and score it beside LAME first.

## Threads

Any thread, one reader or writer per thread at a time (a reader keeps a
little room of its own for reading, so two threads need two readers; a
mapped file can be opened by as many as want it). Not for the audio
thread: opening a file and reading from it wait for the disk, and the
reader and writer allocate. Kalibre reads samples before they're played,
as it does now. On Windows the system's reader starts COM on the thread
that opens or reads (as JUCE's does), so open and read it on the same
thread, or threads that have COM started.

## Each system

The same on all three: plain C++ and the C library's files (`_wfopen` on
Windows, so any file name works). Mapping is `mmap` on the Mac and Linux,
`CreateFileMappingW` and `MapViewOfFile` on Windows; the file is opened for
reading only and shared, so others may read or even delete it while it's
mapped (on Windows deleting waits until the map is closed). Big-endian and little-endian files are
both read on any machine.

How the codecs are built: libFLAC, libogg and libvorbis are their releases'
own files (`ThirdParty/codecs`, each library's `UPSTREAM.txt`), built as C:
FLAC in two pieces (`codecs/KfFlac.c`, `KfFlacEncoder.c`), Ogg in one
(`KfOgg.c`), and each of Vorbis's 21 files on its own, as libvorbis's own
build does (two of them define the same name, so they can't share one).
Every one of them reads `codecs/CodecSettings.h` first, which sets them up
(FLAC's processor-specific code, Vorbis's rounding; Vorbis's files read C's
`<tgmath.h>` next, so their sums on floats are done in float, as when they
were built as C++) and puts "kf_" in front
of every global name (`kf_FLAC__stream_decoder_new`, `kf_ov_open_callbacks`)
through `Source/Framework/codecs/CodecNames.h`, so no other copy in the
program can meet them. `CodecNames.h` is made by `tools/codec_names.py`,
which builds the codec files for both kinds of Mac processor and lists their
names with `nm` (and reads the Windows-only file's names from its source).
libvorbis has two changes of Kalibre's own, marked in its files, so it plays
and writes as Kalibre's copy always has: the same rounding on every system,
and a seek's first-page case (`ThirdParty/codecs/vorbis/UPSTREAM.txt`). minimp3 (`codecs/KfMp3.c`, fetched by
`cmake/App.cmake` at a fixed commit) is built into `KalibreCodecs` too,
its names made "kf_" by `codecs/KfMp3.h`. libopus 1.6.1,
opusfile and libopusenc 0.3, Opus's writer (`ThirdParty/codecs/opus`, their
makers' own files since 21 December, `UPSTREAM.txt` in each), are built a
file at a time as well, each opened by a small file `cmake/App.cmake` makes
that reads `codecs/OpusSettings.h` first (the floating-point build, NEON on
Apple silicon and 64-bit Arm, SSE2 on 64-bit Intel; libopus's processor
files are built only for their processor) and gives what each library's
own build gives it (the versions, and libopusenc's resampler's prefix
`libopusenc_`); their names are in `CodecNames.h` too, and
`tools/codec_names.py` reads their lists from `cmake/App.cmake`. opusfile
reads its pages with Kalibre's libogg.
Vorbis's encoder is among its 21 files (`vorbisenc.c`).

The system's decoders: on the Mac, Core Audio (`AudioToolbox`, which
`KalibreFramework` links), reading the file through Kalibre's own source,
so a mapped file or bytes in memory work too. On Windows, Windows Media's
`Wmvcore.dll`, loaded when a file is opened (Windows "N" editions haven't
it without the Media Feature Pack: then nothing opens this way, as with
JUCE). Windows Media there is JUCE's choice, the older reader rather than
Media Foundation, kept so the samples are the same. Linux: none.

## Switches and settings

None. `KALIBRE_JUCE_AUDIO_FILES`, which brought JUCE's readers and writers
back, is gone (0199 layer 7, piece 5c).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A WAV or AIFF that Kalibre won't open | It's damaged in a way JUCE refuses too, or it isn't really a WAV or AIFF (an MP3 named `.wav`) | Open it in another program to see; layers 4 and 5 bring the other kinds |
| A WAV with Ogg Vorbis inside isn't opened | JUCE hands those to its Ogg reader; Kalibre's comes in layer 4 | Waits for layer 4 |
| A mapped file read while another program cuts it short | The map ends where the file did when it was opened; the Mac and Linux stop Kalibre with a bus error (SIGBUS) if pages past the new end are read | Rare (a file being written while it plays); open it again once it's finished. Crash reports name `kf::audio::Reader::read` or `readMaxLevels` |
| The build stops with "duplicate symbol" or "multiple definition" naming a FLAC, ogg or vorbis function | JUCE's codecs changed (a new JUCE) and a new global name isn't in `CodecNames.h`, so Kalibre's copy and JUCE's both define it | Run `python3 tools/codec_names.py` on a Mac and commit `CodecNames.h` |
| An M4A won't open on Linux | Linux has no decoder of its own, and JUCE's has none either | Nothing to do: the same as with JUCE |
| An MP3 sounds slightly different from JUCE's reading of it (below -60 dB) | A layer 1 MP3 (very rare) with long samples, which JUCE's reader cuts short; or a decoding difference not yet found | Run the app test "a folder of real MP3s ..." with `KALIBRE_AUDIO_FOLDER` on the file's folder: it names the file and sample. `codecs/KfMp3.c` lists the JUCE ways already copied |
| An MP3 opens with JUCE but not with Kalibre's reader | A file of only a Xing frame: JUCE's opens it with no channels and crashes reading it; Kalibre's refuses it | Nothing: it has no sound |
| A tiny MP3 (a Xing frame and a frame cut short) opens with no channels in JUCE on some machines, and with sound in Kalibre | JUCE's reader looks for a second Xing frame, reads 194 bytes into a buffer it never cleared, and finds whatever was left there | Nothing: Kalibre reads it by its frames |
| A damaged MP3 sounds different from JUCE's reading inside a damaged frame | JUCE's decoder and minimp3, given the same damaged bits (a false header's frame, one JUCE's decoder gives up on part way), agree on where everything is but not on the noise in it | Nothing; the made-up MP3 test allows 1 file in 100 to differ this way, and nothing else |
| A `.mp3` file plays as a WAV, AIFF, FLAC or Ogg file | It is one, renamed | Nothing: JUCE played it as noise |
| On Windows no MP3 or WMA opens this way | `Wmvcore.dll` is missing (Windows N without the Media Feature Pack) | Install the Media Feature Pack; JUCE's reader needs it too |
| A CAF file whose chunk sizes point backwards opens instead of hanging | JUCE's reader goes round such a chunk for ever; Kalibre's stops at it | Nothing: it's a damaged file |
| A surround file read into fewer channels than it has puts nothing in some | JUCE's would write past the channels it was given (a crash, or worse); Kalibre's leaves those alone | Read all its channels |
| An Ogg or Opus file's title or artist with accents reads "cafÃ©" | Not since 21 December: JUCE read Ogg tags a byte per letter (Latin-1) though they're UTF-8, and Kalibre's did the same until then, so they matched | Mended: Kalibre's reads them as UTF-8 ("an Ogg Vorbis or Opus file's tags with accents…"); one that isn't valid UTF-8 (another program's Latin-1, or damage) is still read a byte per letter. The parity tests compare JUCE's kept answers with Kalibre's tags spoilt as JUCE spoilt them (`asJuceReadOggTag`) |
| A WAV's ASWG tags (iXML) in another order than JUCE wrote them | JUCE's writer puts them in its hash map's order, which differs from system to system; Kalibre's in their names' order | Nothing: readers find them by name (the test compares the chunk's lines in any order) |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/audio-files/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

Since 20 December (0199 layer 7, piece 8, step d) every test here builds
without JUCE: the files are written by Kalibre's own writers (JUCE's bytes,
proved while JUCE is here), and what JUCE's readers answered is kept a line a
file, a file per system, in `Tests/App/References/audio-files/` (the Mac's
recorded on the Mac; Windows' and Linux's by CI's recording run before JUCE's
fetch goes). While JUCE is still fetched each test asks it live too and checks
it still answers as kept. The music-folder tests compare only while JUCE is
here; MP3's kept answers are Kalibre's own exact ones where JUCE's agreed
within the rounding.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Every WAV and AIFF in the test set (8 to 32 bits, float, 1 to 8 channels, 44.1 to 192 kHz, with tags, and damaged) reads the same: header, every tag, every sample bit for bit | app test "every WAV and AIFF in the test set reads the same ..." | passes | passes (137 files, 0 differ) |
| Thousands of made-up files, whole and damaged (cut, bytes changed, chunk sizes wrong), with tags chosen by chance | app test "thousands of made-up WAV and AIFF files ..." | passes | passes (3000 files, 0 differ) |
| Text in tags (UTF-8, UTF-16 with a byte-order mark, Windows-1252) | app test "text in tags reads as JUCE's does ..." | passes | passes (20,000 made-up texts) |
| Writing: every depth, 1 to 10 channels, odd rates, tags, samples past full scale, written in pieces with flushes, to memory and to disk | app test "Kalibre's own writer writes WAV and AIFF byte for byte as JUCE's does ..." | passes | passes (3000 files, 25 MB, 0 differ) |
| Written and read back without JUCE | core tests "audio files: ..." | n/a | passes |
| Ogg Vorbis and Opus written: 160 made up by chance (1 to 9 channels, every rate, every quality, tags with accents and empty ones, written in pieces), given JUCE's stream number; refused where JUCE's is (9 channels for Opus), and nothing left behind then | app test "Kalibre's own Ogg Vorbis and Opus writers write byte for byte what JUCE's did ..." (JUCE's answers kept per system in `References/audio-files/`) | passes | passes (156 written, every one JUCE's bytes) |
| Mapped files: every WAV and AIFF in the set and 300 made-up ones, whole and damaged, read the same as JUCE's ordinary reader, tags, header and samples bit for bit | app test "every WAV and AIFF read from the file mapped into memory ..." | passes | passes (411 files, 390 mapped, 0 differ) |
| Waveform levels (the Sounds tab's scan): 400 stretches of every file, the last running past the end | the same test, against JUCE's `readMaxLevels` | passes | passes, every stretch the same |
| FLAC and Ogg: every one in the test set (16 and 24 bits, 1 to 8 channels, 44.1 to 192 kHz) decodes the same, header, tags and every sample bit for bit, read whole, in 60 random reads (on, back, before the start, past the end) and as waveform levels | app test "every FLAC and Ogg file in the test set reads the same through Kalibre's own decoders ..." | passes | passes (28 files, 0 differ) |
| FLAC and Ogg made up by chance (channels, rates, lengths, compression, quality, tags with accents), whole or damaged (cut, bytes changed), each read in 25 random reads | app test "hundreds of made-up FLAC and Ogg files ..." | passes | passes (500 files, 463 opened, 0 differ) |
| MP3, M4A (AAC), Apple Lossless (1 to 8 channels), AAC (ADTS and in CAF) and CAF (16-bit, with 5.1 and Atmos channel orders), made by `afconvert` and Kalibre's MP3 writer from the set's WAVs, and damaged ones: header, tags, every sample, in any order | app test "every MP3, M4A, Apple Lossless, AAC and CAF in the test set ..." (Mac: 62 files, 57 opening) | passes | passes |
| CAF files made up by chance: tags (`info`, `uuid`, text that isn't UTF-8 too), tempo maps (`midi`: tempo, time and key events across tracks, sysex, running status, files JUCE won't read), channel orders (every kind: tags, bitmaps, descriptions, ambisonics), 1 to 12 channels, whole or damaged | app test "thousands of made-up CAF files ..." (2500; 1847 opening, 821 with a tempo map) | passes | passes |
| Real music: 250 MP3s from the musician's sample drive, read whole and in random order | app test "a folder of real music ..." with `KALIBRE_AUDIO_FOLDER` | passes | passes |
| MP3 through Windows Media on Windows | the same test-set test, on CI's Windows | passes | to be seen on CI |
| MP3 written by Kalibre's own encoder (0200) as by shine, byte for byte: every rate and bitrate each takes, mono and stereo, by channel or interleaved, six kinds of samples, the header's words by chance, and the 41 both refuse | app test "audio files (0200): Kalibre's own MP3 encoder writes shine's bytes..." (264 encodes, 264 the same, on all three systems while shine was there; since, held to shine's answers kept on each) | passes | passes (Builds 918 and 919) |
| MP3 by Kalibre's own reader, where JUCE uses its own: 98 MP3s at every rate (8 to 48 kHz, MPEG 1, 2 and 2.5), mono and stereo, low to high bitrates, from shine (Kalibre's own MP3 encoder, as MP3 export uses), with Kalibre's export's ID3 tag, cut short, and only the start: length, header, every sample in its place within 1/1024, read whole and in random order | app test "MP3s of every rate ..." (95 opening; worst 0.0000036) | passes | passes |
| MP3s made up by chance: tags, Xing frames, junk between frames, streams of two kinds, false headers, layers 1 and 2, cut short | app test "hundreds of made-up MP3s ..." (504, 484 opening; worst 0.00054, layer 1's lost bits). Lengths, places, reads and headers exactly; the sound inside damaged frames may differ in 1 file in 100 (CI's Release builds made 3 of 509); a file whose result in JUCE comes from memory it never set is left out | passes | passes |
| Real music: 300 MP3s from the musician's sample drive through Kalibre's own MP3 reader | app test "a folder of real MP3s ..." with `KALIBRE_AUDIO_FOLDER` | passes | passes (worst 0.0000013) |
| A granule whose bits run out in a sign, with intensity stereo: where it starts | read from JUCE's code and copied; no test file reaches it yet | passes | copied, not proved |
| Layer 1 samples longer than 9 bits | deliberately not the same: JUCE's drops their lowest bits | drops them | reads them whole |
| Opus (`.opus`; JUCE 9 reads it): 400 made up by chance by JUCE's writer (1 to 8 channels, every rate it takes, any quality, tags with accents), whole or damaged (cut, bytes changed, the start lost, not Opus at all), header, tags and every sample bit for bit, read whole and in 25 random reads; one read from disk; ten of 20 seconds, timed | app test "hundreds of made-up Opus files ..." (194 opening, 42 of them surround) | passes | passes (0 differ) |
| Any file, chosen by its extension as JUCE's `AudioFormatManager` chooses: the whole test set, Core Audio's set, Opus and MP3, and each again under another kind's extension (an MP3 named `.wav`, upper case, `.txt`, none) | app test "any file, of every kind and with the wrong extension too, ..." (478 files, 405 opening) | passes | passes (0 differ) |
| A WAV, AIFF, FLAC or Ogg file named `.mp3` | the same test: compared with what JUCE reads from its bytes alone (11 such files on the Mac) | noise, from false MP3 frames | **better**: read as what it is |
| AIFF cue notes (COMT), short and long texts | core test "an AIFF's cue notes ..." (under AddressSanitizer too) | as written | the same bytes (a length written wrong on Windows before 13 December) |
| Read into a buffer as Kalibre's code reads (JUCE's `read` into an `AudioBuffer`: mono into stereo, one side, 1 to 4 channels, before the start, past the end), the tags, the list of files the Sounds tab looks for, and the copy into 32-bit float WAV (0079) | app test "Kalibre's way in reads into buffers as JUCE's did ..." (150 files, 12 ways each, 40 copies) | passes | passes (0 differ, the copies byte for byte) |
| The sampler, drums, Drum Pads, Clip Launcher, X/Y Morph, Warp, freeze, bounce, the Sounds tab's scan, ARA, DAWproject import on Kalibre's own reader | their app tests (61) | passes | passes |
| FLAC written: 120 made by chance (1 to 8 channels, 16 and 24 bits, 8 to 192 kHz, every quality option, written in pieces) | app test "Kalibre's own FLAC writer, its export writer and its threaded writer ..." | passes | passes, byte for byte |
| The export's writer: WAV (with the Song Details' tags), AIFF and FLAC at 8, 16, 24 and 32 bits, to disk, as the export called JUCE's (AIFF at 32 and FLAC at 8 or 32 refused by both) | the same test (60 files) | passes | passes, byte for byte |
| Recordings through the threaded writer, fed in blocks from another thread, against the same sound written at once; a full ring refuses as JUCE's `AbstractFifo` does | the same test (6 recordings) | passes | passes, byte for byte; the audio thread never waits or locks (JUCE's woke its thread with a lock) |
| Exports, stems, seamless loops, freezes, bounces, recording, summing, note fixing, the Random song on Kalibre's own writers | their app tests | passes | passes |
| Opus of more than 8 channels | read from JUCE's code: it has no channel order for them | may crash | refuses the file |

## Measures

From the app tests' own timing, on the musician's Mac (Apple silicon),
12 December 2026, Release build (Debug is 4 to 20 times slower for both):

| The test set (126 WAV and AIFF files, 57 MB) | JUCE | JUCE mapped | Kalibre's | Kalibre's mapped |
| --- | --- | --- | --- | --- |
| Open (411 files, damaged ones too) | 342 ms | | | 167 ms |
| Read every file whole | 19.8 ms | 17.5 ms | 12.9 ms | 10.2 ms |
| Read a second from the middle of each | 10.0 ms | 6.5 ms | 6.5 ms | 5.0 ms |
| Waveform scan, 400 stretches a file | 31.2 ms | 10.1 ms | 20.4 ms | 10.6 ms |

FLAC and Ogg (same machine, Release; the same decoder, so the same speed
is the aim):

| 24 FLAC and 4 Ogg files | JUCE | Kalibre's |
| --- | --- | --- |
| FLAC: open / read whole / a second from the middle | 0.82 / 49.7 / 30.4 ms | 0.64 / 47.0 / 28.6 ms |
| Ogg: open / read whole / a second from the middle | 0.36 / 3.0 / 1.2 ms | 0.33 / 3.0 / 1.2 ms |

MP3, M4A and the rest (Debug, as the decoder does nearly all the work;
the same decoder, so the same speed is the aim, and opening is quicker as
JUCE's reads the first bytes twice):

| The set's system files | JUCE: open / read whole / a second from the middle | Kalibre's |
| --- | --- | --- |
| 8 MP3 | 7.1 / 10.1 / 5.6 ms | 2.5 / 9.7 / 5.4 ms |
| 6 M4A (AAC) | 5.0 / 2.1 / 1.1 ms | 2.6 / 2.2 / 1.0 ms |
| 12 Apple Lossless | 11.4 / 35.2 / 20.0 ms | 6.3 / 36.6 / 20.0 ms |
| 250 MP3s from the sample drive, read whole | 2266 ms | 2254 ms |

Kalibre's own MP3 reader against JUCE's own (Release, 13 December 2026;
the decoders differ, so speed is measured, not assumed):

| | JUCE's `MP3AudioFormat` | Kalibre's |
| --- | --- | --- |
| The set's 95 MP3s: open / read whole / a second from the middle | 4.1 / 31.6 / 24.1 ms | 3.4 / 21.8 / 16.5 ms |
| 300 MP3s from the sample drive, read whole | 2787 ms | 1856 ms |

Opus (Debug; the decoder is the same, so only the reading around it can
differ): ten made-up files of 20 seconds, open / read whole / a second
from the middle: JUCE's 1.4 / 1754 / 94 ms, Kalibre's 1.9 / 1754 / 93 ms.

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
- 12 December 2026: MP3, M4A, CAF and the rest through the system's own decoder, Core Audio's and Windows Media's, driven as JUCE's are, CAF tags and surround channel order included (0195, layer 5).
- 12 December 2026: FLAC and Ogg Vorbis, through Kalibre's own copy of libFLAC, libogg and libvorbis (`KalibreCodecs`, names made "kf_"), driven as JUCE's readers drive JUCE's (0195, layer 4).
- 13 December 2026: MP3 by Kalibre's own reader where JUCE uses its own (Linux, Windows): JUCE's frame finding copied step for step, each frame decoded by minimp3 with JUCE's decoder's ways where they differ; a third faster than JUCE's (0195, layer 5).
- 13 December 2026: every sound Kalibre writes too: exports (WAV, AIFF, FLAC by Kalibre's own copy of libFLAC's encoder), its own 32-bit float files, and recordings through `kf::audio::ThreadedWriter` (0195, layer 6). `tools/juce_uses.py --audio` counts 0 of JUCE's audio-file classes left in Kalibre's own code.
- 13 December 2026: every sound Kalibre reads comes through `kal::audiofile::open`, Kalibre's own reader chosen as JUCE's `AudioFormatManager` chooses (`Reader::openAny`), JUCE's behind `KALIBRE_JUCE_AUDIO_FILES=on` (0195, layer 6).
- 16 December 2026: `KALIBRE_JUCE_AUDIO_FILES` gone, and JUCE's readers and writers with it (0199 layer 7, piece 5c).
- 13 December 2026: Opus, by Kalibre's own copy of libopus and opusfile, driven as JUCE's `OpusReader` drives JUCE's: the same samples bit for bit; more than 8 channels refused rather than risked (0195, layer 5).
- 21 December 2026 (0201): `AudioFormats.cpp` and `.h` written again for Kalibre, not after JUCE's code: WAV's and AIFF's chunks each read by a function of their own into a layout the reader is made from, every tag chunk built as before, a writer's sample bytes put by one loop for every depth, an AIFF's rate by counting leading zeroes. Every audio files test passes unchanged, the thousands of made-up damaged files among them.
- 21 December 2026 (0201): `AudioCodecs.cpp` written again for Kalibre, not after JUCE's code: FLAC's, Ogg Vorbis's and Opus's readers share one buffered read, Ogg's and Opus's one way to fill it, their tags one list (the writers' too), and an Ogg tag's UTF-8 check is the WAV reader's (`isUtf8`, `AudioSource.h`). Every audio files test passes unchanged.
- 21 December 2026 (0201): `AudioMp3.cpp` written again for Kalibre, not after JUCE's code: the stream's steps each a function of their own (the header, the side information, the data, the frame's end), each in the order it always was, so every frame lands where it did; and `codecs/KfMp3.c`'s changes to minimp3 written again (how many subbands are heard, where a frame stops part way), with one copy of its Huffman tables where there were two. Every MP3 test passes unchanged: 98 files and 504 made up, none differing.
- 21 December 2026 (0201): `AudioSystem.cpp` written again for Kalibre, not after JUCE's code: Core Audio's reader in steps of its own (open, the channel order, floats asked for, the channels' places, each block decoded and put out), and Windows Media's (its details, each buffer fetched, the samples put out); a CAF file's tempo map now read by Kalibre's own MIDI file reader (`kf::midi::MidiFile`) where there was a second, smaller copy of one; the speakers `ChannelSet`'s own types. Every test passes unchanged: 62 files and 2500 made-up CAF files (821 with a tempo map), none differing.
- 21 December 2026 (0201, Build 926): Opus written on an Intel processor
  isn't byte for byte what an AMD one writes: libopus's search for a
  band's shape (`celt/x86/vq_sse2.c`) uses the processor's approximate
  reciprocal and square root (`_mm_rcp_ps`, `_mm_rsqrt_ps`), which the two
  makers round differently. Not heard; every Windows run before Build 926
  had an AMD machine, as JUCE's recordings did. The musician's choice: keep
  both makers' answers, Intel's as `*-windows-other.txt` beside AMD's,
  either held to. CI saves a machine's answers where they're apart from
  every set kept (`KALIBRE_DIFFERING_ANSWERS`, the `differing-answers-*`
  uploads), for them to be kept from its first Intel run.
- 21 December 2026 (0201, step 10): the engine's way in (`AudioFiles.cpp`'s
  `read`) written again from what it must do: a file's left, right or both
  into one or two channels, one copied into the second, or every channel in
  order. Its tests pass unchanged.
- 21 December 2026 (0201, Build 929): Intel's Opus answers kept, from the
  first Intel run since (`opus-made-up-`, `open-any-` and
  `ogg-opus-written-windows-other.txt`); either set passes on Windows.
- 21 December 2026 (0201, step 11): FLAC, libogg and libvorbis put back to
  their releases' files (compared with each, downloaded from xiph.org at the
  musician's yes): JUCE's changes out, its renamed and moved files back in
  their places, Vorbis built as C one file at a time (with `<tgmath.h>`, its
  float sums in float as before); Kalibre's two changes
  to Vorbis (its rounding, a seek's first-page case) kept, marked, so every
  kept answer stays.
- 23 December 2026 (0221): `WriterOptions::metadata` goes into a FLAC too (Vorbis comments, by the names an Ogg's have, and `isrc`), and an AIFF's
  `NAME`, `AUTH` and `ANNO` chunks; `WriterOptions::id3` is an ID3v2 tag put in an AIFF whole. A FLAC given none is the same bytes as before.
  `Mp3Encoder` works at a quarter of the size inside (a loud low tone filled all 32 bits and came out as noise), each granule's gain saying
  so; and gives the last frame's last bytes at `flush`. `Settings::asShine` is as it was, to the byte.
- 24 December 2026 (0226): where Apple's decoder ends before the file says
  it does, the rest of the stretch is silence. It was left as the memory
  held it, so an uncompressed file cut short was imported with its last
  block over and over. macOS 26 and 27 also end some whole MP3s, named as
  another kind, a few samples early.
- 24 December 2026 (0229): MP3s written by `Mp3Hearing`, Kalibre's own encoder with a model of hearing, short blocks, middle and sides, and a bit reservoir ("How an MP3 is written"); `Mp3Encoder::encode` takes floats too.
