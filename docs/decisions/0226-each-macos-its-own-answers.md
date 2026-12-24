# 0226. Each macOS its own kept answers

Status: accepted (24 December), the musician's word.

## Context

The tests hold Kalibre's sound to answers kept in `Tests/App/References/`, on the Mac to the last bit. An optimised build's were recorded on macOS 15.
GitHub's Macs are macOS 26 now, with a newer compiler, and ten tests failed there (Build 953): the last bits of a sum change with Apple's compiler, and Apple's own decoders, Audio Units
and windows change with macOS. When a test fails, no Mac app is made.

Most answers are kept as fingerprints, which say that a sound changed but not by how much.

## Decision

- **A macOS has a set of its own, only where it differs**: `<name>-mac-release-26…` beside `<name>-mac-release…`, found by the macOS the tests run on (`References.h`, `file`). The old set stays, and is
  still what every other macOS is held to.
- **Measured before it's kept.** With `KALIBRE_WRITE_ANSWERS=<folder>` a test writes its answers and the sound behind each. `tools/mac_answers.py` runs the ten and takes one macOS's sound from another's.
  GitHub does it on both (Actions > Build > Run workflow > "Only write the Mac tests' own answers…"). The old macOS must give the answers already kept, or the comparison means nothing.
- **Anything over -120 dB is shown to the musician first.**

## What was found

macOS 15.8 gave every kept answer to the bit; macOS 26.7 gave the same twice, on two machines. [The whole comparison](../uat/2026-12-24-macos-26/report.md). At worst, below each sound's own loudest:

| What | Apart | Why |
|---|---|---|
| The FFT, worked out by Apple's Accelerate | -134 dB | Rounding |
| Instant Virtual Instrument: engine, processor | -134 dB, -132 dB | Rounding |
| Its export | -110 dB, in a quiet sample | One step of 24 bits, -138 dB of full scale |
| Opus: 3 files of 195 read, 1 of 156 written | -39 to -63 dB | The encoder chooses differently after rounding; about 40 dB under what Opus itself loses |
| Apple's AUPitch | -112 dB | Apple's |
| Apple's AUNewPitch | Doesn't cancel | Apple's |
| 3 files with the wrong ending, read by Apple's decoder | +18 dB | A fault of Kalibre's (below) |
| Two settings windows | 11 points shorter | The screen's room there |
| An LV2 plug-in's window | Its corners and top edge | macOS 26 draws them so |

**The fault**: where Apple's decoder ends before the file says it does, Kalibre left the rest of the stretch as it was, not silent. macOS 26 and 27 end three such files early. Mended the
same day (`AudioSystem.cpp`), from a test that failed first ("audio files (0226)"): an uncompressed file cut short used to be imported with its last block over and over to the end. A compressed one is refused, as before. The mend
changed the kept answers of 9 files of 478, 136 made-up CAF files of 2500 and 1 file of 62; in every one only places never written became silence, checked sample by sample.

macOS 26's own answer for that test was recorded again after the mend (Build 956): the same 9 files of 478 changed as on this Mac, and nothing else; macOS 15 still gave every kept answer to the bit.
macOS 26 still ends the three wrongly named files sooner than macOS 15 does: silent after that now, where macOS 15 reads on.

## Consequences

- The next macOS or compiler: run the comparison with the new one in the list, read it, keep what differs.
- This Mac's own answers (not optimised, macOS 27) are apart from all this: `<name>-mac…`.
