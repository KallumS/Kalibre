# UAT, 24 December 2026: Kalibre against Fender Studio Pro

Asked: the same songs as with [Cubase](../2026-12-24-cubase/README.md) and [Bitwig](../2026-12-24-bitwig/README.md) (MIDI with instruments and effects, audio with effects, both together), exported from Kalibre and
from Studio Pro and taken from each other; by DAWproject, then built by hand; at several sample rates, bit depths and MP3 bit rates; every export at exactly the same volume. Then the programs' own DAWprojects
brought back into Kalibre, and the spectrum of every program's exports. Everything is panned to the middle, as the pan rules may differ (the musician's word).

**The programs**: Kalibre's own code after Build 957's (with findings 23 to 35 mended, 0228), built on the musician's Mac and run by its test program; Fender Studio Pro 8.2.2.

## In short

- **The two sound the same.** Every mix has the same volume to 0.001 dB, the same length, and is in time to the sample. Audio songs cancel to -165 dB: silence.
- **By DAWproject or by hand, the result is the same.**
- **The balance from bottom to top is the same**: 0.000 dB apart for audio, 0.02 dB at most for the rest.
- **DAWprojects come back into Kalibre right from Bitwig**. From Studio Pro and Cubase, a song with an effect channel loses it, and Studio Pro's sounds can come in too short: two faults in Kalibre's import, below.
- **Kalibre's MP3s at 192 and 128 kb/s are noisier at the top** than Studio Pro's. At 320 the two are close.
- **None of the five findings is mended yet**: they're the musician's to choose.

## The songs

The 32-bit mixes, Studio Pro's taken from Kalibre's. "Left" is the loudest moment, then the average, of what doesn't cancel. -100 dB can't be heard.

| Song | 44.1 kHz | 48 kHz | 96 kHz | 48 kHz, by hand |
| --- | --- | --- | --- | --- |
| 1 MIDI | -18.1 / -62.9 dB | -44.3 / -71.1 dB | -43.3 / -71.9 dB | -44.3 / -71.1 dB |
| 2 Audio | -144.5 / -165.4 dB | -144.5 / -165.4 dB | -144.5 / -165.7 dB | - / -165.4 dB |
| 3 Both | -52.1 / -83.1 dB | -52.8 / -83.3 dB | -52.5 / -83.3 dB | -52.8 / -83.1 dB |

Studio Pro's two versions of a song, by hand and by DAWproject, taken from each other: 1 MIDI -173.5 dB, 3 Both -99.3 dB on average (most likely a send typed as -6.0 dB where the DAWproject has -6.02).

What's left, and why:

- **Studio Pro lets go of every note 2 to 4 samples early** (under a ten-thousandth of a second). By track, at 48 kHz: Bass -73.5, Pluck -74.8, Pad -89.4, Keys -96.0, Beat -107.7 dB.
- **At 44.1 kHz it plays one bass note a sample late**: that's the -18.1 dB, for a moment.
- **None of it is Kalibre's**: Kalibre plays each note where it's written, and exporting twice gives the same to the last bit for audio and to -210 dB for plug-ins.

## The formats

"3 Both" at 48 kHz, each file against its own program's 32-bit mix, on average:

| Format | Kalibre | Studio Pro |
| --- | --- | --- |
| WAV 24-bit | -144.5 dB | -121.2 dB |
| WAV 16-bit | -96.3 dB | -73.1 dB |
| FLAC 24-bit | -144.5 dB | -140.7 dB |
| FLAC 16-bit | -96.3 dB | -92.5 dB |
| MP3 320 | -48.2 dB, volume -0.015 dB | -51.9 dB, volume -0.002 dB |
| MP3 192 | -38.6 dB, volume +0.053 dB | -43.1 dB, volume **-0.268 dB** |
| MP3 128 | -32.5 dB, volume +0.051 dB | -38.6 dB, volume **-0.450 dB** |

- Every file is the same length and in time, MP3s too. MP3s of a 96 kHz song are at 48 kHz in both, as MP3 goes no higher; Studio Pro's are 34 samples longer.
- Studio Pro's 24 and 16-bit WAVs have about 23 dB more noise than Kalibre's: its dither. Its FLACs don't.
- **Every WAV and FLAC is at the same volume in both.** Studio Pro's own MP3s are quieter than its mixes at 192 and 128.

## The spectrum

Each mix averaged over the whole song in third-octave bands, 20 Hz to 20 kHz ([the program](measure/spectrum.cpp)). The most any band differs by between Kalibre and each program, over 44.1, 48 and 96 kHz:

| Song | Studio Pro | Cubase | Bitwig |
| --- | --- | --- | --- |
| 2 Audio | **0.000 dB** | **0.000 dB** | **0.000 dB** |
| 3 Both | 0.013 dB (at 20 to 25 Hz) | 0.001 dB | 0.007 dB |
| 1 MIDI | 0.019 dB (at 25 to 31 Hz) | 0.058 dB | 0.062 dB |

What's there comes from notes ending a hair apart and plug-ins that don't start from the same place, not from Kalibre's sound. WAV and FLAC are the same.

**MP3s**, each against its own mix:

| MP3 | Kalibre | Studio Pro |
| --- | --- | --- |
| 320 | up to +0.4 dB (3 Both), +0.65 (2 Audio, 8 kHz), +1.2 (1 MIDI, 20 kHz) | within 0.09 dB, but 0.3 to 4 dB lost at 20 kHz |
| 192 | +1.0 to +1.25 dB from 5 kHz up | within 0.2 dB, but 3.3 dB lost at 20 kHz |
| 128 | +1.1 to +1.5 dB above 8 kHz, +1.9 at 20 Hz | +0.4 to +0.7 dB, 1.8 lost at 16 kHz, 20 kHz cut out |

Kalibre's extra is noise its MP3 encoder adds; it doesn't choose what to throw away by what the ear hides, as most do.

**Since mended (0229)**, and measured again on the same three songs. "Heard" is the noise over what the sound hides, on the whole (lower is better); the level is how far it's out from 5 to 12 kHz, where it was worst:

| MP3 | Heard: Kalibre before | Kalibre now | Studio Pro | Level: before | now | Studio Pro |
| --- | --- | --- | --- | --- | --- | --- |
| 320, 1 MIDI | -11.0 dB | -23.5 | -18.0 | up to +0.51 dB | -0.04 | +0.02 |
| 320, 2 Audio | -7.6 | -20.8 | -17.0 | +0.62 | -0.05 | +0.04 |
| 320, 3 Both | -7.9 | -20.8 | -18.6 | +0.08 | -0.03 | -0.02 |
| 192, 3 Both | +2.3 | -7.2 | -9.2 | +1.31 | -0.09 | -0.23 |
| 128, 3 Both | +7.5 | -2.3 | -3.9 | +1.35 | -0.17 | +0.20 |

Kalibre's now has less noise that's heard than Studio Pro's at 320. At 192 and 128 fewer moments have any (0.9 against 2.2 %, 4.2 against 10.2 %), but the few there are, are a little louder.

## DAWprojects back into Kalibre

Each program's own DAWproject of the songs, at 48 kHz, opened in Kalibre and exported. The average left when it's taken from Kalibre's first export:

| Song | From Bitwig | From Cubase | From Studio Pro |
| --- | --- | --- | --- |
| 1 MIDI | -142.9 dB | -142.9 dB | -142.9 dB |
| 2 Audio | -139.7 dB | -139.7 dB | -139.7 dB (built there by hand) |
| 3 Both | -142.4 dB | **-36.0 dB** | **-25.0 dB** |

So most songs go there and back unchanged. The two that don't are findings 1 and 2: with both put right in Studio Pro's file, "3 Both" came back at -142.4 dB too.

## Found

All eight mended the same day (0229).

1. **An effect channel from Studio Pro or Cubase isn't brought in.** They write it without a track of its own; Kalibre says "Not carried: groups with no track of their own" and the echo is gone.
2. **Studio Pro's audio clips can come in too short.** It gives a clip's start and end in the file, but no length; Kalibre then makes it 4 beats.
3. **Two messages say something's missing when nothing is**: Bitwig's empty master ("clips on folders or the master") and Cubase's untouched EQ ("another program's own devices").
4. **Studio Pro always opens a DAWproject at 44.1 kHz**, as the format has no place for the rate. Left there, a 48 kHz song came to -31 dB. Session > Session Setup sets it. Kalibre could say so when it exports one.
5. **Kalibre's MP3s at 192 and 128 kb/s add more noise at the top** than Studio Pro's (above). At 320, which Kalibre makes unless told otherwise, it's small.

Three small ones, seen while trying Build 957's own app the same day:

6. **The Export Queue's message is cut off** when an export has something to say ("its loudest moment is 6.…").
7. **When a mix clips and is at another rate than the song's, only the clipping is said.**
8. **On its first ever start, Kalibre can turn the Mac's sound from 48 to 44.1 kHz.** Once a rate's been chosen, it's kept.

## Not done

- Panning, on purpose. Other makers' plug-ins (SINE Player, Kontakt). Windows.
- Songs built by hand were compared at 48 kHz only.
- Kalibre's side is its test program, not its window.

## The files themselves

On the musician's Mac, in `Kalibre Share/Studio Pro tests` (not in git): a folder for each song, with `Studio Pro from DAWproject` and `Studio Pro built by hand`, and `Back into Kalibre`. The scripts: [`measure/`](measure/README.md).
