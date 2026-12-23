# Plan: a UAT of the audio and every export

Asked for by the musician on 23 December 2026, for when the build that carries Beats, Voice and Texture, the three new ways to warp, passes ("Start the UAT after the new inclusions have been added"): "make sure sine waves null
properly, that the different formats get exported correctly, that volumes are all correct when bouncing or exporting, that sample
rates and bit rates are consistent and correct, and generally that the audio side of the DAW is working 100% correctly". Then: "Can we add resampling, warping and dithering to the tests".

## How

- **In the build itself**, not a build made here, in a song of its own. The musician's songs aren't touched.
- **Test sounds made outside Kalibre**, by a script: sines (30 Hz to 18 kHz), clicks one sample long, noise, silence, full scale. So what
  should come out is known to the sample.
- **Files read by programs that aren't Kalibre's**: `afinfo`, `ffprobe` and `ffmpeg` for what a file says it is and for decoding it, and a
  script for the numbers. Kalibre reading its own file back proves too little.
- **A null**: one file turned upside down and added to the other. What's left is measured. "Silent" below means every sample is 0.
- Each check is written down with its number, whether it passed or not. Nothing's fixed during the UAT; what's found is reported first.

## What's checked, and what counts as right

| # | Check | Right when |
| --- | --- | --- |
| 1 | A sine on a track, and the same one with Polarity turned over, played together and exported | Silent |
| 2 | A clip exported at 32-bit float against its own file, at 0 dB, for each test sound | Silent |
| 3 | The same through a folder, a return, a bypassed plug-in, an empty Container, Multiband and Stereo Split, and a plug-in with latency | Silent, lined up to the sample |
| 4 | A split clip, a duplicated one, a trimmed one, a warped one at its own tempo | Silent against the whole one |
| 5 | WAV, AIFF and FLAC, each at every depth offered | The header is right (rate, bits, channels, length); the sound is within one step of the 32-bit one; dither only where bits are lost, and never at 32 |
| 6 | MP3 | 320 kb/s in every frame, the song's rate, its tags; each tone within 0.05 dB; where its start falls, measured |
| 7 | Volume: tones at 0, -6, -12, -18 and -60 dB; the clip's gain, the track's fader, a send, a folder, the master, pan at the middle, the sides and between | Within 0.01 dB of what the control says |
| 8 | The same part heard, exported, bounced in place, frozen, and as Every Track | The same loudness, and silent against each other where nothing random plays; a clip isn't turned down twice |
| 9 | Stems That Add Up to the Mix, summed | Silent against the mix |
| 10 | 44.1, 48, 88.2, 96 and 192 kHz, as far as the Mac's own output goes | The file has that rate; a 1 kHz tone is 1 kHz; its length is right to the sample |
| 11 | A 44.1 kHz file in a 48 kHz song, and the other way round | In tune, in time at the end of a long file, the same level |
| 12 | Changing the rate with a song open, then exporting | As 10; frozen and bounced files still in tune and in time |
| 13 | -14, -16 and -23 LUFS | Within 0.2 LUFS by ffmpeg's own meter, true peak not over -1 dBTP; or quieter, and Kalibre says so |
| 14 | A mix over full scale | 32-bit float keeps it; the others say it clipped and by how much |
| 15 | Record the Tail, the Second Pass, a Seamless Loop | The length each promises; the loop's join has no click |
| 16 | The same song exported twice | The same file to the bit; dithered ones the same but for the dither |
| 17 | Long and heavy: many tracks, automation, modulators, tempo changes | No gap, click or dropout; the clicks land on their beats |
| 18 | The master's meters and the Loudness panel | Agree with the file's own measurements |
| 19 | Exports of a song with real plug-ins (SINE Player, Kontakt, FabFilter) | Nothing missing, the same length and level each time; plug-ins with chance in them won't null, and are said to be so |

### Resampling

Written again just before this UAT (0218): the tests' numbers are there to be held to in the build itself.

A change of sample rate, or of speed as on tape, can't null against the original: new samples are worked out between the old ones.
So each is measured against the best answer, worked out outside Kalibre at 64 bits, and against ffmpeg's
and the Mac's own converters (`afconvert`), as other programs would have it.

| # | Check | Right when |
| --- | --- | --- |
| 20 | Tones from 30 Hz to 20 kHz, 44.1 to 48, 48 to 44.1, 96 to 48, 48 to 96, 192 to 48 | Pitch right to 0.01 Hz; level within 0.1 dB up to 18 kHz |
| 21 | What it adds: the same tones, everything but the tone itself | Measured in dB below the tone, for each; reported with what's usual in other programs. Over -100 dB is a finding, and so is anything that could be heard |
| 22 | Tones too high for the lower rate (25 to 45 kHz, 96 to 48) | Gone, not folded back down as other notes |
| 23 | A click, and an hour's length; a file over an hour, played, normalised and edited | The click where it was, to the sample; no drift at the end; nothing cut off or refused (editing still refuses more than an hour at 48 kHz, half that at 96) |
| 24 | Everywhere a sound changes speed: clips, Repitch, Kalibre Sampler, Drums, Drum Pads, the Clip Launcher, hearing a file in the browser | As 20 to 22, each by itself: they needn't be done the same way inside |

### Warping

| # | Check | Right when |
| --- | --- | --- |
| 25 | Granular, Spectral and Repitch at the file's own tempo | Silent against the file |
| 26 | Each at 50, 75, 90, 110, 150 and 200% | The length right to the sample; clicks on their beats, measured in ms; still so at the end of a long clip |
| 27 | Pitch: Granular and Spectral hold it, Repitch moves it as tape would; and transposed by semitones and cents | Within 1 cent |
| 28 | Level: tones, noise and a drum loop, stretched | Loudness within 0.5 dB of the original; hits not softened out of measure, the figure given for each way |
| 29 | Left and right the same, and a mono sound | Still the same as each other: the middle doesn't wander |
| 30 | Warp markers, a tempo change in the middle of a clip, a split warped clip, a looped one | Each marker's moment on its beat; no click at the joins |
| 31 | Warped, then exported, bounced and frozen, and exported twice | All the same, to the bit |

Beats, Voice and Texture are held to 25 to 31 too, and each to what it's for:

| # | Check | Right when |
| --- | --- | --- |
| 39 | Beats, a drum loop at every tempo in 26 | Each hit's first 20 ms is the file's own, to the bit; no click where one gives way to the next |
| 40 | Voice, transposed 3, 5, 7 and 12 semitones each way | The pitch moves and the vowel's peaks stay, within 2 dB of the voice's own shape; beside Spectral, where they move |
| 41 | Texture, its grain size and randomness from end to end | As loud as the file within 1 dB; the same each time it's played and exported |

Stretched sound is never the original's to the bit, in any program, so the numbers are given rather than a null, with files to listen to.

### Dithering

| # | Check | Right when |
| --- | --- | --- |
| 32 | To 16 and 24 bits, WAV, AIFF and FLAC | What's added is noise of the right size (triangular, two steps from end to end: with the rounding, 93.3 dB under a full-scale tone at 16 bits), the same at every pitch, its average nought |
| 33 | A tone quieter than one step of 16 bits | Heard through the noise as a clean tone, no harmonics; without dither it vanishes or buzzes, tried beside it |
| 34 | A fade to nothing at 16 bits | Smooth to the end, the noise steady under it and not moving with the sound |
| 35 | Left and right | Noise of their own, not the same one |
| 36 | 32-bit float; freezes, bounces, recordings and every file Kalibre keeps for itself | No dither, ever |
| 37 | Dithered once only | The Mix at -14 LUFS, stems, the queue and Several at Once have one step's worth, not two; full scale isn't pushed over |
| 38 | Digital silence | Written down: with dither it's noise at the last bit. Whether that's wanted is the musician's to say |

## What it can't cover

- **Recording from a microphone or an instrument, and Hardware Insert**: no interface is plugged in.
- **Rates the Mac's own output doesn't have**: tried only by the tests, unless an interface is there.
- **Windows and Linux**: only the Mac is UATed; the tests cover the others.
- **How it sounds**: numbers prove it's the same, not that it's nice.

The report goes in a folder of its own beside this file, by its day.
