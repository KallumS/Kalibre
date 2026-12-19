# 0195. Audio files (stage 4): Kalibre's own readers and writers, measured first

## Context

Stage 4 of Kalibre's own framework (`docs/research/OWN-FRAMEWORK.md`).
Every sound Kalibre reads or writes goes through JUCE's audio formats
today: `AudioFormatManager::registerBasicFormats` (17 places), its readers
and writers in 20 files, counted on 12 December. The most:

| Where | What |
|---|---|
| `Engine.cpp` (13) | exports: WAV, AIFF, FLAC, MP3 (shine), their tags |
| `tools/RenderWindow.cpp` (12) | the pictures' and tests' sounds |
| `LibraryScanner` (14) | the Sounds tab: every file's length, tempo and key, heard |
| `AudioFiles.cpp` (9) | 32-bit float WAV, Kalibre's own format for audio (0079) |
| `Warp.cpp` (6) | every clip's audio, read into memory (up to 30 minutes) |
| `Controller.cpp` (6) | importing, tempo from a file |
| the sampler, drums, Morph, Clip Launcher, ARA, the preview | their samples |
| `TrackProcessors` | recording, written on a thread |

What JUCE reads on each system (`cmake/App.cmake`: `JUCE_USE_MP3AUDIOFORMAT`,
`JUCE_USE_FLAC`, `JUCE_USE_OGGVORBIS`, and Windows Media on Windows):
WAV (with Broadcast WAV, `smpl` loops, `cue` markers, `LIST`/`INFO` tags),
AIFF (with `MARK` and `INST`), FLAC, Ogg Vorbis and MP3 everywhere; on the
Mac also whatever Core Audio reads (M4A, AAC, CAF, ALAC); on Windows what
Windows Media reads. MP3 export is shine's (LGPL), the only part of Kalibre
not under a permissive licence or JUCE's.

The plan's measure: every file in a test set read the same, sample for
sample; waveform drawing and song loading faster. The musician's aims
(0191) lead: nothing lost or worse than with JUCE.

## Decision

Six layers, in order, each built, tested and documented before the next,
as in stages 1 to 3:

1. **Measured first, and a test set.** The app tests write a set of files
   with JUCE's writers, so nothing is downloaded: WAV at 8, 16, 24 and 32
   bits and 32-bit float, 1 to 8 channels, 44.1 to 192 kHz, with and
   without Broadcast WAV, loops, markers and tags; AIFF the same; FLAC,
   Ogg and MP3 (shine's); and files damaged on purpose (cut short, chunks
   with wrong sizes, a header and nothing else). On the Mac, M4A and CAF
   from `afconvert`. Measured on each: how long JUCE takes to open it,
   read it all, and read a second from the middle; how long a song of 200
   clips takes to load; how long the arrangement's waveforms take to draw.
2. **`kf::audio`: WAV and AIFF of its own** (`Source/Framework/AudioFormats.*`,
   no JUCE): a reader that gives `float` samples, as JUCE's do, from every
   kind JUCE reads, and the same metadata under the same names (JUCE's
   `metadataValues`, which Kalibre's tempo and loop code reads); a writer
   for what Kalibre writes (32-bit float WAV, 16/24-bit WAV and AIFF for
   export, with their tags). Proved against JUCE's: every file in the set
   and thousands made by chance read sample for sample the same, the same
   length, rate, channels and metadata; damaged files refused or read as
   JUCE reads them; written files byte for byte JUCE's.
3. **Read from memory, not copied** (`kf::audio::MappedReader`): a WAV or
   AIFF of Kalibre's own read straight from the file mapped into memory,
   for the sampler, the Warp cache and the waveforms, where today the
   whole file is copied in. Measured against layer 1's numbers.
4. **FLAC and Ogg Vorbis**: libFLAC and libvorbis (both BSD licensed) are
   already in JUCE's source that Kalibre fetches; they're built as
   Kalibre's own library and called directly, with Kalibre's reader around
   them. Nothing new downloaded. Proved sample for sample against JUCE's.
5. **MP3, M4A and the rest**: on the Mac, Core Audio's own reader
   (`ExtAudioFile`), as JUCE's `CoreAudioFormat` is; on Windows, Media
   Foundation, as JUCE's Windows Media format is; MP3 everywhere else
   through a small permissively licensed decoder (minimp3, public domain),
   which is a new download and so waits for the musician's yes. Proved
   against JUCE's to within the decoders' own rounding (MP3 decoders differ
   in the last bits), and by length and position exactly. MP3 writing
   stays shine's for now: replacing it is a choice for later (an encoder
   is a large piece of work, and shine works).
6. **Switched over**: Kalibre's own by default once every parity list is
   green, JUCE's kept behind `KALIBRE_JUCE_AUDIO_FILES=on` for a few
   builds, then gone; `tools/juce_uses.py` counts the audio-format uses
   and they go to zero. A page for each part in `docs/framework/`.

What isn't changed: the sampler's, the engine's and the export's own
logic; only where samples come from and go to. The audio thread still
reads nothing from disk (samples are read before they're played, as now).

## Consequences

- The Sounds tab's scan, song loading and waveforms should be faster:
  mapped files aren't copied, and Kalibre's reader does only what Kalibre
  needs. Measured, not assumed: a layer that's slower isn't switched on.
- One less part of JUCE the engine needs; with stage 3's types, the engine
  is then nearly JUCE-free apart from plug-in hosting and the window.
- The test set is written by the tests, so it's the same on every system
  and nothing large goes in the repository.
- A new download (minimp3) is asked for before layer 5, and only for
  systems without a decoder of their own.

## Progress

- Layer 1 (12 December): the test set, 165 files written by JUCE's own
  writers in the app tests (WAV, AIFF, FLAC and Ogg at every depth, rate
  and channel count, with tags, and 25 damaged on purpose), and JUCE's
  times reading them. One thing learned: JUCE writes a 32-bit WAV as float
  unless whole numbers are asked for, so the set's "32-bit" WAVs are float.
- Layer 2 (12 December): `kf::audio`, Kalibre's own WAV and AIFF reader
  and writer (`Source/Framework/AudioFormats.*`, `docs/framework/audio-files.md`),
  each step following JUCE 9.0.5's. Proved: every WAV and AIFF in the set
  and 3000 made-up ones, whole and damaged, read the same (header, every
  tag, every float bit for bit); 20,000 made-up tag texts become the same
  words; 3000 files written both ways, every depth, 1 to 10 channels, with
  tags, in pieces with flushes, to memory and disk, are the same bytes.
  A planted one-byte fault in the writer was caught by 13 of them. Kalibre's
  reads the set 3 to 4 times faster (Debug). Two differences, both
  outside what Kalibre does: a WAV holding Ogg Vorbis (JUCE hands it to
  its Ogg reader; Kalibre's waits for layer 4), and ASWG's iXML isn't
  written (Kalibre never writes it). JUCE 9 joins UTF-16 surrogates only
  as a true pair, unlike older JUCE: the text test found it first.
- Layer 3 (12 December): `Reader::openMapped`, the same reader on the file
  mapped into memory (`mmap`, or `MapViewOfFile` on Windows), so samples
  become floats straight from the file's bytes; and `readMaxLevels`, the
  waveform scan. Proved: 411 files (the set and 300 made-up ones, whole and
  damaged) read the same mapped as through JUCE's ordinary reader, and
  every one of 400 stretches' levels is the same. Release, on the Mac:
  reading the set whole 10.2 ms against JUCE's 19.8 (Kalibre's way today),
  a second from each middle 5.0 against 10.0, the waveform scan 10.6
  against 31.2, opening 167 ms against 342. JUCE's own mapped scan is 3%
  quicker but leaves out silence past the end, so isn't the same answer.
  Found on the way: a damaged file claiming thousands of cue points took a
  second to open, as `kf::String` compared names by copying them; plain
  ASCII is now compared as bytes. And the files were renamed
  `AudioFormats.*`: `Source/Engine/AudioFiles.h` already had the name, and
  a Release build picked the wrong one.
- Layer 4 (12 December): FLAC and Ogg Vorbis. libFLAC, libogg and
  libvorbis are built from the source JUCE carries as Kalibre's own
  library, `KalibreCodecs` (`Source/Framework/codecs/`), nothing new
  downloaded. JUCE builds FLAC and libogg as C with global names, so a
  second copy would clash at link time: Kalibre's has "kf_" put before
  each global name (`CodecNames.h`, made by `tools/codec_names.py` from
  `nm`), and its libvorbis is C++ in `kf::vorbis`, as JUCE's is in a
  namespace of its own (JUCE has made `vorbisfile.c` C++). Both copies are
  in the app until layer 6. `kf::audio::Reader` drives them as JUCE's
  `FlacReader` and `OggReader` do (`AudioCodecs.cpp`). Proved: the test
  set's 28 FLAC and Ogg files and 500 made up by chance (463 opening, the
  rest damaged past opening) decode the same as through JUCE's, bit for
  bit, read whole and in random order; two planted faults (a shift one bit
  short, Ogg tags taken as UTF-8) were caught. The same speed as JUCE's
  (Release, the Mac). Found: JUCE reads Ogg tags as Latin-1, so accents in
  UTF-8 tags come out wrong ("cafÃ©"); Kalibre's matches for now, to be
  mended deliberately at layer 6.
- Layer 5, its first half (12 December): MP3, M4A, CAF and the rest through
  the system's own decoder (`Reader::openSystem`, `AudioSystem.cpp`), with
  the musician's yes to do the Mac's and Windows' parts. On the Mac Core
  Audio's `ExtAudioFile`, driven as JUCE's `CoreAudioFormat` drives it,
  with a CAF file's tags (`info`, `uuid`, and from `midi` the tempo, time
  and key, through a small reader following JUCE's `MidiFile`) and a
  surround file's channels put in JUCE's order. Proved: the set's 62 MP3,
  M4A, Apple Lossless, AAC and CAF files (made by `afconvert` and
  Kalibre's MP3 writer), 2500 CAF files made up by chance, and 250 real
  MP3s from the musician's sample drive read the same as through JUCE's,
  bit for bit; two planted faults (the channel order ignored, a tempo map
  put in the wrong order) were caught by 145 and 277 files. Opening is
  quicker, reading the same speed. On Windows, Windows Media as JUCE's
  `WindowsMediaAudioFormat` drives it: compiled and proved on CI only.
  Found on the way, for layer 6:
  - JUCE's Windows reader is Windows Media (`IWMSyncReader`), not Media
    Foundation as written above; Kalibre's follows JUCE's, so the samples
    are the same.
  - On Windows and Linux JUCE reads MP3 with a decoder of its own
    (`MP3AudioFormat`, before Windows Media on Windows). Kalibre's MP3
    there waits for the second half of this layer, which needs minimp3
    (a download, so the musician's yes).
  - JUCE 9 also reads Opus (`JUCE_USE_OPUS` is on unless turned off),
    after Ogg Vorbis: not yet in Kalibre's.
  - JUCE's `AudioFormatManager` picks a reader by the file's extension, in
    order, and tries the next when one refuses: on the Mac a damaged
    `.wav` JUCE's WAV reader refuses goes on to Core Audio, which may read
    it. Layer 6 has to choose the same way, not by `open`'s first bytes.
- Layer 5, its second half (13 December): MP3 by Kalibre's own reader
  (`Reader::openMp3`, `AudioMp3.cpp`), for where JUCE uses its own
  `MP3AudioFormat` (Linux, Windows), with the musician's yes to download
  minimp3 (CC0, at a fixed commit). JUCE's `MP3Reader` and `MP3Stream`
  are followed step for step to find the frames, so lengths and places are
  the same; minimp3 decodes each frame, with JUCE's decoder's ways copied
  where they differ (`codecs/KfMp3.c`). Proved against JUCE's reader: 98
  MP3s of every rate from shine, Kalibre's own encoder (worst difference 0.0000036), 504 made up by chance
  with junk, false headers and damage (worst 0.00054), and 300 real MP3s
  from the sample drive (worst 0.0000013); a third faster than JUCE's.
  Found on the way:
  - JUCE's decoder windows each granule's tail with its own block's
    window, as the standard does; minimp3 with the next block's, the same
    only while block types come in an encoder's order. Kalibre's keeps the
    tails windowed, as JUCE's.
  - JUCE's short blocks leave out the third window when working out how
    many subbands to turn into sound (`jmax (max[0], max[1], max[3])`,
    where `max[2]` belongs): where the third window reaches highest, its
    top is silent. 11 of the 300 real MP3s have such a block; Kalibre's
    does the same, so they read the same.
  - JUCE's layer 1 reader reads 16 bits at a time, so samples longer than
    9 bits lose their lowest bits: kept as a deliberate difference
    (Kalibre's reads them whole), below -60 dB.
  - A file of only a Xing frame opens in JUCE's with no channels and
    crashes when read; Kalibre's refuses it.
- Layer 5, Opus (13 December): read by Kalibre's own copy of libopus 1.6.1
  and opusfile, the sources JUCE carries (no download), built with JUCE's
  settings (`codecs/OpusSettings.h`) and driven as JUCE's `OpusReader`
  (`Reader::openOpus`). Proved against JUCE's reader on 400 files made up
  by JUCE's writer, 1 to 8 channels, whole or damaged: 0 differ, bit for
  bit. A file of more than 8 channels, where JUCE's has no channel order
  and may crash, is refused. With this, everything JUCE reads Kalibre's
  own code or the system's reads; layer 6 switches over.
- Layer 6, reading (13 December): every place Kalibre reads sound (13
  files: the sampler, drums, Morph, Clip Launcher, Warp, ARA, the preview,
  the Sounds tab, import, bounce, note fixing, the rack) opens it with
  `kal::audiofile::open`, which is Kalibre's `Reader::openAny`, choosing as
  JUCE's `AudioFormatManager` does (by extension, in its order, the next
  when one refuses), or JUCE's own inside the same reader with
  `KALIBRE_JUCE_AUDIO_FILES=on`. Proved: 478 files, each kind and each under
  wrong extensions, read the same as through `AudioFormatManager`; reads
  into buffers as JUCE's `read` did, the tags, the Sounds tab's list and
  the float WAV copy byte for byte; the 61 app tests that read sound pass.
- Layer 6, writing (13 December): exports, Kalibre's own float WAVs and
  the picture tool write through `kal::audiofile::writer` and `floatWav`
  (Kalibre's `Writer`, FLAC by its own copy of libFLAC's encoder, the
  files of JUCE's first FLAC unit), recordings through
  `kf::audio::ThreadedWriter`, whose audio thread side waits for nothing
  (JUCE's woke its thread with a lock). Proved byte for byte: 120 FLACs,
  60 exports as the export called JUCE's, 6 recordings fed from another
  thread; and the app tests that write. `tools/juce_uses.py --audio`: 0 of
  JUCE's audio-file classes in Kalibre's own code (76 before), only the
  switch back and the tests comparing with JUCE. Stage 4 is done; JUCE's
  readers and writers go with the switch after a few builds.

