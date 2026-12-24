# UAT, 24 December 2026: Kalibre against Bitwig Studio

Asked: the same tests as [with Cubase](../2026-12-24-cubase/README.md), with Bitwig. The same three songs (MIDI with instruments and effects, audio with effects, both together), at 44.1, 48 and
96 kHz, opened in Bitwig from Kalibre's DAWproject and then built there by hand, exported from both as WAV, FLAC and MP3, and taken from each other. Everything is panned to the middle, as the pan rules differ.

**The programs**: Kalibre's own code at Build 955's, built on the musician's Mac; Bitwig Studio 6.1.10.

## In short

- **The two sound the same.** Every song's volume matches to 0.001 dB. The audio songs null to -113 dB at the worst moment and -149 dB on average: silence.
- **By DAWproject or by hand, the result is the same.** The two songs with audio come out of Bitwig identical to the last bit either way.
- **WAV, FLAC and MP3 are all right in Kalibre.** Bitwig's 16-bit FLAC is the odd one: it's a hair quieter and noisier than its own 16-bit WAV.
- **Four faults in Kalibre's DAWproject**, none seen in Cubase: a second song can open with the first one's plug-in settings, and
  tempo changes, gradual tempo changes and time signature changes land in the wrong place. **All mended the same day and tried in both programs** ([0227](../../decisions/0227-a-dawproject-for-cubase-and-one-for-others.md)): [below](#mended-and-tried-again).

## The songs

The 32-bit mixes, Bitwig's taken from Kalibre's. "Left" is the loudest moment, then the average, of what doesn't cancel. -100 dB can't be heard.

| Song | Volume apart | Left, by DAWproject | Left, by hand |
| --- | --- | --- | --- |
| 1 MIDI, 44.1 | 0.000 dB | -29.2 / -44.9 dB | the same |
| 1 MIDI, 48 | 0.001 dB | -28.5 / -41.8 dB | the same |
| 1 MIDI, 96 | 0.001 dB | -26.1 / -38.3 dB | the same |
| 2 Audio, 44.1 | 0.000 dB | -112.7 / -148.7 dB | the same |
| 2 Audio, 48 | 0.000 dB | -112.7 / -148.9 dB | the same |
| 2 Audio, 96 | 0.000 dB | -112.7 / -149.0 dB | the same |
| 3 Both, 44.1 | 0.000 dB | -67.6 / -85.6 dB | the same |
| 3 Both, 48 | 0.000 dB | -67.5 / -85.7 dB | the same |
| 3 Both, 96 | 0.000 dB | -66.5 / -85.7 dB | the same |

Bitwig's own two mixes, one from the DAWproject and one built by hand, taken from each other: "2 Audio" and "3 Both" are identical at every rate. "1 MIDI" leaves -54 to -62 dB at worst and -89 to -101 on average:
it's one pluck note, every other bar, whose end falls a sample apart, as a MIDI file rounds its time and a DAWproject doesn't.

What's left between Kalibre and Bitwig, and why:

- **The pad's chorus** ("1 MIDI" only). kHs Chorus's wobble doesn't start from the same place in two programs. Without the pad, the bass is identical at 96 kHz and leaves -97 dB at 48.
- **Bitwig plays some notes and clips one sample late** (a 48,000th of a second), where Kalibre plays them on the exact one. For notes it's Bitwig's own: placed by hand, they do the same. Clips off the bar weren't tried by hand.
- **LM-7's open hat** (-61 to -65 dB), cut off where the plug-in chooses, as with Cubase.
- **The first second of "2 Audio"** holds its -112.7 dB; after it, -144 dB at worst.
- One strength, 104, comes out of Bitwig as 103. The file has it right.

## The files

| | Kalibre | Bitwig |
| --- | --- | --- |
| WAV 24-bit against its own 32-bit | -135 dB at worst: dither | -135: dither |
| WAV 16-bit against its own 32-bit | -86.9 dB at worst: dither | -86.9: dither |
| FLAC 24-bit | the same as the WAV | -138.5: rounded, no dither |
| FLAC 16-bit | the same as the WAV | -55 to -60 at worst at 44.1 and 48 kHz (its noise moved to where it's harder to hear), and 0.008 to 0.012 dB quieter; plain at 96 (-82.5) |
| MP3 320's volume against its own WAV | 0.000 to 0.018 dB quieter | 0.000 to 0.051 dB quieter |
| MP3's timing | in time, same length | in time, same length |

An MP3 of a 96 kHz song is at 48 kHz in both.

## Pan and volume

- **The middle is identical, and so are the faders**, from -24 to +6 dB (-156 dB or better).
- **Pan rules differ.** Both keep the middle at 0 dB. All the way to one side, Kalibre is 3.0 dB louder and Bitwig 4.3; three quarters of the way 2.8 and 3.6, half way 2.3 and 2.7, a
  quarter 1.4 and 1.5. A choice, not a fault: a hard-panned track is 1.3 dB louder in Bitwig.

## What's wrong in Kalibre's DAWproject

1. **A second song can open with the first one's plug-in settings.** Bitwig unpacks every song's plug-in settings into one folder of its own and never replaces a file that's there. Kalibre calls
   them `id14`, `id16` and so on in every song, so the next song with an `id14` gets the old one's. With another plug-in in that place it says it can't load; **with the same plug-in it's silently wrong**.
   Tried: a name of its own for each. Every song came in right.
2. **Tempo changes land in the wrong place.** For Cubase, a song with more than one tempo has every time in seconds (0225). Bitwig reads a tempo change's seconds as beats: one at 52 seconds comes in at beat 52, and
   everything after it is out. Tried: everything in beats. All right in Bitwig, but Cubase needs the seconds, so **one file can't serve both**.
3. **A gradual tempo change is ignored**, even in beats: Bitwig jumps at its end. Tried: every point marked as a slope, with two points at one moment for a jump. Every click landed (-137 dB). Not tried in Cubase.
4. **A time signature change lands in the wrong place**, even with one tempo: they're always in seconds too, and Bitwig reads beats. Tried: beats. Right. Markers arrive right either way.

## The song with everything ("8 All nine", 48 kHz)

In beats throughout, as findings 2 and 3 say, and with names of their own, as 1 says. What's left at worst:

| Part | Left |
| --- | --- |
| Plain; a loop of notes | nothing: identical |
| Clip gain; reversed; Track Delay; a loop of audio; notes trimmed; a folder's EQ and fader | -139 to -181 dB |
| The master's volume line | -81 dB |
| A knob's line; a volume line | -35 dB; -21 dB for a moment (-87, -74 on average): Bitwig smooths its lines |
| A stepped volume | -24 dB for a moment at each step (-68 on average): each fades a step its own way |
| Warped clips | In time to within 5 ms, about 1 dB louder in Bitwig: it stretches its own way, and takes Repitch for a stretch |

## Mended, and tried again

File > Export… has a button for Cubase and one for the other programs now (0227). A new song, "9 Four mends", is song 8 with time signature changes, markers, a loop 80 ms late and notes 35 ms late, all through a tempo step and a slide. Exported by Kalibre itself:

| | Bitwig, "A DAWproject…" | Cubase, "A DAWproject for Cubase…" |
| --- | --- | --- |
| 35 hits through the tempo changes | 1 or 2 samples from Kalibre's | on the very sample |
| Time signatures, markers | at their places | at their places |
| Plain, trimmed, looped and reversed audio; notes | as in the table above | -140 dB or better at worst |
| Plug-in settings | each song its own, opened one after the other | right |

Found on the way:

- After a tempo change, Bitwig began a clip that starts part of the way into its file in the wrong place (up to 0.2 s out). Mended: the place is on a clip inside it.
- **Bitwig takes a fade's length at the song's first tempo**, however it's written: 0.4 s comes in as 0.26 s at 150 bpm in a song that starts at 100. **Not mendable from Kalibre.**

## Not done

- Other makers' plug-ins (SINE Player, Kontakt); Windows.
- Tracks panned to the side were measured at 48 kHz only, and tempo and time signature changes too.
- Kalibre's side is its test program, not its window.

## The files themselves

On the musician's Mac, in `Kalibre Share/Bitwig tests` (not in git): a folder for each song, `dp` made from the DAWproject, `hand` by hand. The scripts: [`measure/`](measure/README.md).

## The spectrum

Asked for afterwards: Kalibre's 32-bit mix of each of the nine songs beside Bitwig's, by DAWproject and by hand, at 44.1, 48 and 96 kHz: each averaged over the whole song in third-octave bands, 20 Hz to 20 kHz
([the program](../2026-12-24-studio-pro/measure/spectrum.cpp)). The most any band differs by:

| Song | Most apart, in any band |
| --- | --- |
| 2 Audio | **0.000 dB** |
| 3 Both | 0.006 to 0.007 dB |
| 1 MIDI | 0.043 to 0.062 dB |

They're the same balance from bottom to top. By DAWproject or by hand, the figures are the same to 0.001 dB.

## Back into Kalibre

Bitwig's own DAWprojects of the songs, opened in Kalibre at 48 kHz and taken from Kalibre's first export, leave -142.9 dB (1 MIDI), -139.7 dB (2 Audio) and -142.4 dB (3 Both) on average: there and back unchanged.
