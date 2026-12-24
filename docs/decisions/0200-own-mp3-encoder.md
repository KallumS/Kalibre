# 0200. Kalibre's own MP3 encoder, written after shine's

## Context

Since 0041, an export as MP3 has gone through shine
(https://github.com/toots/shine, commit ab5e352): about 2,200 lines of
fixed-point C, downloaded when Kalibre is built (`cmake/App.cmake`,
`KalibreShine`). 0195 kept it ("replacing it is a choice for later: an
encoder is a large piece of work, and shine works"). With JUCE gone
(0199), the musician's order for what comes after stage 6 puts shine
first, then the libraries left from JUCE, nlohmann/json, the DSP, OSC
and video parts, and Signalsmith Stretch only if it can be improved
(20 December).

Shine is used in two places: `Source/Engine/Mp3Writer.cpp` (the export)
and the app tests, which make MP3s of every rate with it for the MP3
reader's tests (0195, layer 5).

Shine is under the GNU Library General Public License, version 2. Its
section 3 lets a copy be used under the GPL version 2 or later instead,
and so under the AGPLv3 Kalibre is under, with shine's authors credited.
(Not legal advice: the musician's call, as for the other notices.)

## Decision

**Kalibre's own encoder, `kf::audio::Mp3Encoder`** (`Source/Framework/
Mp3Encoder.h/.cpp`, its tables in `Mp3EncoderTables.h`), written again
from shine's, step for step and sum for sum, so it writes shine's bytes:

- The same passes: the polyphase filter bank, the MDCT with its aliasing
  butterfly, the quantising loops (a binary search for the step, then the
  inner loop), the bit reservoir, the Huffman coding and the frame
  writer, a pass of 1152 samples (MPEG 1) or 576 (MPEG 2 and 2.5).
- The same arithmetic: shine's 32-bit fixed point (a product's top 32 or
  31 bits, rounded where shine rounds), and its few doubles made the same
  way (the tables at its start, a frame's padding, the energies). Where
  shine's C adds past 32 bits or negates the lowest number (undefined in
  C, wrapping on every compiler it's built with), Kalibre's wraps on
  purpose. Where shine reads past an array's end (its inner loop's step
  table, into the next table, which reads 0), Kalibre's holds the two
  tables one after the other and reads the same.
- The same rates and bitrates, mono and stereo, the header's other words
  (mode, emphasis, copyright, original), and its odd frames kept (shine
  writes some longer or shorter than their headers say: mono at its
  highest bitrates, 32 kHz at 192 kbps; the MP3 tests already leave
  those out). Making a better encoder is another choice, for later.
- Its tables (the standard's scale-factor bands, analysis window and
  Huffman codes) copied from shine's by a script, with where they came
  from at the top.

**Proved against shine while shine is still downloaded**, as JUCE's
writers were (0195, layer 5): the app test "audio files (0200): Kalibre's
own MP3 encoder writes shine's bytes…" encodes the same samples with both
at every rate and every bitrate each takes (264 encodes: MPEG 1 and 2 at
14 bitrates, MPEG 2.5 at 8, mono and stereo, a tone with noise, silence,
silence then sound, full-scale noise, a quiet tone and full-scale steps,
by channel or interleaved, with the header's words chosen by chance),
plus 41 that both refuse. Shine's answers are kept a file per system
(`Tests/App/References/audio-files/mp3-by-shine-<system>.txt`, each
case's length and fingerprint), so the test still holds Kalibre's
encoder to them once shine's download goes.

**Then shine goes**, in this order, each step built and tested:

1. The encoder and its test, with shine still downloaded; CI shows the
   bytes are shine's on all three systems and prints each system's
   answers to keep.
2. Each system's answers kept; `Mp3Writer.cpp` and the tests' MP3 maker
   switched to Kalibre's encoder.
3. Shine's download (`KalibreShine`) removed, its notice changed to
   credit the code Kalibre's follows, and the docs.

## Consequences

- Kalibre downloads one library fewer when it's built, and its MP3
  export is Kalibre's own code, under the AGPLv3 with shine's authors
  credited (Licences.txt).
- What Kalibre writes as MP3 doesn't change by a byte (until 22 December,
  below).
- Shine's limits stay (no psychoacoustic model, constant bitrate, long
  blocks only). A better encoder can be built on this one later, held to
  a listening test rather than to shine's bytes.

## Progress

- Step 1 (20 December): the encoder written; on this Mac all 264 encodes
  are shine's bytes, first time; this Mac's answers kept
  (`mp3-by-shine-mac.txt`).
- Step 2, the export (20 December): `Mp3Writer.cpp` writes through
  Kalibre's encoder; the 0200 test holds it to the song's tag and then
  shine's bytes of the same samples (12 exports: 44.1 and 48 kHz, mono and
  stereo, 128, 192 and 320 kbps; all the same on this Mac).
- Step 3, shine gone (20 December): shine's answers kept on each system
  (`Tests/App/References/audio-files/mp3-by-shine-mac.txt` from this Mac,
  `-linux.txt` from Build 918, `-windows.txt` from Build 919; CI's Mac
  Release matched the Mac's; they differ between systems only because the
  samples come from each C++ library's own random numbers), and Kalibre's
  encoder gave the same bytes on all three. Then the fetch went from
  `cmake/App.cmake`, the tests' MP3 maker (`shineMp3`, its name kept) uses
  Kalibre's encoder, and the 0200 test holds each case's length and
  fingerprint to shine's kept ones (proved by breaking a header bit: 24
  cases apart). Licences.txt keeps shine's entry, now crediting the code
  Kalibre's follows, with its licence text in `ThirdParty/shine/COPYING`.
  Build 920, the first without shine, passed on all three: 264 encodes on
  each, none apart from shine's kept answers.

## Amended 22 December: the song's own loudness

The UAT of 22 December measured exports 1.02 dB louder than the song at every
frequency: shine's MDCT gives exactly 9/8 of what a decoder turns back into
the same sound. The musician chose to have it fixed. `mdctInitialise`
multiplies its table by 8/9, once, so everything after it is as before. The
test for it found another of shine's faults: at 32 kHz and 192 kbps a frame
is 864 bytes, worked out in floating point as 863 and a fraction, so frames
came out a byte short and nothing could follow the file. Those sums are in
whole numbers now.

`Settings::asShine` writes shine's own bytes, both faults too. Only the tests
ask for it: the encoder is still held to shine's 264 kept answers, and the
MP3 files JUCE's kept reader answers are of are still made the same, so no
kept answer changed.
