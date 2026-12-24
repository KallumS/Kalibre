# UAT, 24 December 2026: Kalibre against Cubase

Asked: the same songs exported from Kalibre and from Cubase, taken from each other: do they null, and if not, what's
different? MIDI with instruments and effects, audio with effects, then all of it together; carried across as a
DAWproject, then built by hand in Cubase; at several sample rates and bit depths, as WAV, FLAC and MP3; every
export at exactly the same volume; and pan left in the middle if the two programs' pan rules differ (they do).

**The programs**: Kalibre's own code at Build 952's, built on the musician's Mac (Build 953 made no Mac app), run by
[`measure/TestDawCompare.cpp`](measure/TestDawCompare.cpp); Cubase Pro 15.0.40. **The nine faults found in
the DAWproject were mended the same day (0225) and tried in Cubase again: [below](#mended-and-tried-again).**

## In short

- **The two sound the same.** Every song's volume matches to between 0.000 and 0.012 dB. The audio songs null
  to about -115 dB at the worst moment and -150 dB on average: silence. What's left in the MIDI songs has a cause, and none of
  it is Kalibre playing something wrong.
- **By hand or by DAWproject, the result is the same**, once the DAWproject is one Cubase can read.
- **The DAWproject Kalibre wrote was not one Cubase could read.** It opened empty, without plug-ins. Those
  and seven other faults in it are below, with what was tried to put each right. **All nine are mended.**
- **WAV, FLAC and MP3 are all right.** Kalibre adds dither to 16 and 24-bit files and Cubase doesn't; Kalibre's MP3s are in time and
  closer to the WAV than Cubase's.

## How

Three songs, each at 44.1, 48 and 96 kHz, 120 bpm, everything panned to the middle, faders at different places:

| Song | What's in it |
| --- | --- |
| 1 MIDI | Serum 2, CS40, Neon, VB-1 and LM-7, each with one or two Kilohearts effects (distortion, EQ, chorus, reverb, delay, compressor, transient shaper) |
| 2 Audio | drums, a voice, music in stereo and a tone, with transient shaper, limiter, EQ, reverb and compressor |
| 3 Both | Serum 2, Neon, drums and a voice, with compressor, EQ, distortion and reverb, and two sends to an echo |

Each was exported from both as WAV 32, 24 and 16-bit, FLAC 24 and 16-bit, and MP3 at 320 kb/s (Kalibre has no other; Cubase's 192 and
128 were made at 48 kHz too), with every track on its own as well. Plug-ins had the same settings in
both, saved as `.vstpreset` files. Then "4 Carry" to "7 Times" tried what a DAWproject can carry, one thing at a time.

A null is one file taken from the other: what's left is all that differs. -100 dB can't be heard; -150 dB is the last digit of the sum.

**Because Kalibre's own DAWproject opened empty**, the songs in the table went across in a mended copy (findings 1 to 3
put right in the file, nothing else touched).

## The songs

The 32-bit mixes. "Left" is the loudest moment, then the average, of what doesn't cancel.

| Song | Volume apart | Left, by DAWproject | Left, by hand |
| --- | --- | --- | --- |
| 1 MIDI, 44.1 | 0.005 dB | -13.0 / -39.1 dB | -13.0 / -39.2 dB |
| 1 MIDI, 48 | 0.008 dB | -13.7 / -39.3 dB | the same |
| 1 MIDI, 96 | 0.012 dB | -19.1 / -39.2 dB | the same |
| 2 Audio, 44.1 | 0.000 dB | -114.6 / -149.9 dB | -114.5 / -149.8 dB |
| 2 Audio, 48 | 0.000 dB | -114.6 / -150.0 dB | the same |
| 2 Audio, 96 | 0.000 dB | -112.7 / -148.9 dB | the same |
| 3 Both, 44.1 | 0.000 dB | -20.5 / -62.6 dB | the same |
| 3 Both, 48 | 0.000 dB | -20.5 / -63.0 dB | the same |
| 3 Both, 96 | 0.000 dB | -20.3 / -65.6 dB | the same |

What's left, and why:

- **The song's very first note.** Cubase plays it one sample early, only that one. It's the -13 to -20 dB, and it's over in a
  moment: after the first second "3 Both" nulls to -71 dB at worst and -101 on average at 44.1, and to about -82 and -120 at 48 and 96.
- **The pad's chorus** ("1 MIDI" only). kHs Chorus's wobble starts from a different place every time, so
  Cubase's own export doesn't null with Cubase's own second export either (-33 dB). Bass, keys and pluck, without it, null after the
  first second to -86 dB at worst and -119 or better on average at 48 and 96.
- **LM-7's open hat** is cut off at the start of whichever block of sound the next hit falls in: the plug-in's doing (-46 to -66 dB).
- **At 44.1 kHz only**, faint leftovers where a note falls exactly between two samples, and each program picks a side. That's
  inferred from where they are, not seen in either program.
- Cubase shortens every note by 2 ticks unless told not to (Preferences > MIDI > Length Adjustment). It was set to 0 for these, and is back at -2.

## The files

| | Kalibre | Cubase |
| --- | --- | --- |
| 24-bit against its own 32-bit | -135 dB at worst: dither | -144.5: rounded, no dither |
| 16-bit against its own 32-bit | -86.8 dB at worst: dither | -96.3: rounded, no dither |
| FLAC against WAV of the same depth | identical | identical |
| MP3's volume against its own WAV | 0.01 to 0.02 dB quieter | 0.08 dB quieter |
| MP3's timing | in time, same length | starts 1,201 samples (about 25 ms) late, and longer |

The volumes match in every format (the MP3s to 0.07 dB, all of it Cubase's side). Dither is right for 16-bit; Cubase leaves
it to a plug-in on the master. An MP3 of a 96 kHz song is at 48 kHz in both.

## Pan and volume

- **Faders are the same** at every setting tried (-24 to +6 dB): -141 dB or better.
- **Pan rules differ.** Kalibre keeps the middle at 0 dB and lifts the sides 3 dB. None of Cubase's five rules does the
  same. With Cubase's Project Setup > Stereo Pan Law at **0 dB**, the middle is identical (-199 dB), so that's what everything above used. A song with
  panned tracks will sound a little different across the two, up to 3 dB on a hard-panned track. That's a choice, not a fault.

## What's wrong in Kalibre's DAWproject

Found by opening it in Cubase; the most serious first. "Tried" says what made Cubase take it.

1. **Cubase opens it empty.** Every track is marked as holding "audio notes" and Cubase drops such tracks.
   Tried: "audio" or "notes", whichever the track holds. All tracks came in.
2. **No plug-ins arrive.** The file names each by where it is on this Mac, not its VST3 class ID, and keeps its settings where
   only Kalibre looks. Tried: the class ID and a `.vstpreset` inside the file. All loaded, with their settings.
3. **A clip trimmed at its start is silent in Cubase**, warped ones too. Tried: the clip written as a clip inside a clip,
   as Bitwig does. Identical to the bit.
4. **Tempo changes land in the wrong place.** Kalibre leaves out the unit the format asks for on tempo changes, time
   signatures and markers. Cubase also has a fault of its own: it turns beats into time as if the tempo never changed. Tried: those three
   and every clip's place written in seconds. All 14 clicks across three tempo changes landed on their exact sample. Notes inside a
   clip must be in seconds too: left in beats, Cubase read each beat as a second. (Notes in seconds weren't tried; Cubase writes its own that way.)
5. **Half the notes' strengths arrive one lower**, 63 of the 127: six decimals isn't enough for them. Tried: all the decimals. All 127 right.
6. **Stepped volume automation arrives as slopes**: Cubase ignores "hold". Tried: two points at the same moment. A proper step.
7. **Straight volume lines have another shape**, up to 1.3 dB apart: Kalibre's are straight in dB, the file's in loudness.
   Tried: a point every 1/8 beat. Within -62 dB at worst.
8. **The master arrives as an extra, empty audio track.** Tried: written as a channel, not a track. Gone.
9. **What's left out isn't said**: Polarity, Reverse and Track Delay are dropped without a word. Reverse and
   Track Delay could be carried (a reversed file; the clips moved).

### Mended, and tried again

All nine mended (0225), each from a test that failed first, and a new song made with everything they touched ("8 All nine"). It was exported from Kalibre and opened in Cubase as it was, nothing put right by hand. The first try
found five things more that Cubase does its own way, mended too: it reads no loops; it takes a warped clip for its whole file; it ignores warp points in the middle; it leaves out the master's fader, plug-ins and
automation; and it leaves out a folder's plug-ins. The last try, Cubase's export taken from Kalibre's:

| Part | Volume differs by | What's left, at worst |
|---|---|---|
| Plain, clip gain, trimmed at the start | 0.00 dB | -147 dB or less: silence |
| Reversed; Track Delay, late and early | 0.00 dB | -140 dB or less |
| Loops of audio and of notes; notes trimmed | 0.00 dB | -140 dB or less |
| A folder's EQ and fader | 0.00 dB | -145 dB |
| Volume line; the master's volume line | 0.00 dB | -84 dB; -87 dB |
| A knob's line | 0.00 dB | -94 dB |
| A stepped volume | 0.00 dB | -34 dB for a moment at the step (each fades a step its own way), -83 dB on average |
| Clips through a jump and a ramp in tempo | 0.00 dB | -88 dB, every click on its sample |
| Warped: trimmed, looped, bent | 0.1 to 0.8 dB | In time to within a millisecond; each program stretches its own way |

All 127 strengths, every note and every marker arrive exactly. The song with instruments, effects and sends ("3 Both, 48"), straight from Kalibre's file, leaves -107 dB at worst after the first two seconds (the first is above), as good as the one built by hand. That's with
Cubase's Length Adjustment at 0; at the musician's own -2 ticks its notes end a hair sooner, which leaves about -30 dB.

Not carried, and now said when exporting: a line on a knob of a plug-in on a folder or the master.

One more, in the **MIDI export**: every note, length and strength arrives exactly, but the file has empty tracks for the
audio tracks and returns.

### What the format or Cubase can't carry

Not Kalibre's faults:

- **Clip gain and transposing**: Cubase takes neither from a DAWproject in any form tried, and leaves both out of its own. (Kalibre now writes clip gain into the audio itself.)
- **The shape of a fade**: the format has only its length. Cubase's are straight, so up to about 2.8 dB apart during the fade.
- **Warped clips** arrive on time, but Cubase stretches them its own way, so they don't null.

### What arrives right

Notes and names, colours, faders, returns, sends, a folder's volume, a plug-in switched off, a plug-in's knob automation (-87 dB), mute
automation (within a fade of about a millisecond), markers, plain clips (-193 dB).

## Not done

- Surround, other DAWs (Bitwig, Studio One), other makers' plug-ins (SINE Player, Kontakt), and Windows.
- The panned songs were measured at 48 kHz only.
- What's in the table is from Kalibre's test program, not its window. An app from GitHub is to be tried once one's made.

## The files themselves

On the musician's Mac, in `Kalibre Share/Cubase tests` (2.9 GB, not in git): a folder for each song with its exports from both, the
Cubase projects built by hand, and the DAWprojects. The scripts are in [`measure/`](measure/).

## The spectrum

Asked for afterwards: Kalibre's 32-bit mix of each of the nine songs beside Cubase's, by DAWproject and by hand, at 44.1, 48 and 96 kHz: each averaged over the whole song in third-octave bands, 20 Hz to 20 kHz
([the program](../2026-12-24-studio-pro/measure/spectrum.cpp)). The most any band differs by:

| Song | Most apart, in any band |
| --- | --- |
| 2 Audio | **0.000 dB** |
| 3 Both | 0.000 to 0.001 dB |
| 1 MIDI | 0.050 to 0.058 dB |

They're the same balance from bottom to top. By DAWproject or by hand, the figures are the same to 0.001 dB.

## Back into Kalibre

Cubase's own DAWprojects of the songs, opened in Kalibre at 48 kHz and taken from Kalibre's first export: 1 MIDI leaves -142.9 dB on average, 2 Audio -139.7 dB. 3 Both leaves **-36.0 dB**: Cubase writes its effect
channel without a track, and Kalibre doesn't bring it in ([finding 1](../2026-12-24-studio-pro/README.md#found), not mended yet).
