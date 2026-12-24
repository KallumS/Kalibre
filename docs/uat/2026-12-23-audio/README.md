# UAT, 23 December 2026: the audio and every export

Asked: "do sine waves null, are the formats, volumes, sample rates and bit rates right, and is the audio side
100% correct", with resampling, warping and dithering. The checks are
[the plan's 41](../AUDIO-AND-EXPORT-PLAN.md); the numbers in brackets below are theirs.
**The 22 of part one have all been fixed since** ("Fix all 22"), each from a test that failed first: [decision 0221](../../decisions/0221-what-the-audio-uat-found.md).
What's below is as it was found.

**The app**: Build 951's code, built on the musician's Mac by GitHub's own recipe ("Use the one here"). GitHub gave
Build 951's Mac part no machine, three times (the last given up on at 21:36). Once it makes one, the most exact
checks (nulls, sample rate conversion, dither) are to be repeated on it. Every result here is from the app built here.

**Repeated on GitHub's own app, Build 957's, on 24 December**, once there was one: the 57 nulls at 48 kHz are silent (one, a return before the fader, at -156.5 dB; clips and faders within rounding);
sample rate conversion from 44.1, 48, 88.2, 96 and 192 kHz is right to 0.001 dB up to 20 kHz, with what's added at -134 dB or less; 16 and 24-bit dither is the right size (half a step), even across the pitches
and apart on each side, and a -100 dB tone survives in 16 bits. Two 32-bit exports are the same to the bit; two 16 or 24-bit ones differ by their dither alone. The rest of the results are still from the app built here.

**How**: songs of its own, exported by Kalibre and read by ffmpeg, LAME and numpy, never by Kalibre itself; the
checkers were tried on files with known faults first. It ran on copies of the settings, and on a copy of
"UAT 23 December" for the real plug-ins. The Mac's output was put back to 44.1 kHz. No audio interface or MIDI
keyboard. Kalibre didn't crash.

## In short

(What was left out is measured in [part two](#part-two-recording-surround-modulators-several-at-once-the-clip-launcher-and-the-preview), further down.)

**The heart of it is right**: everything that should cancel out is completely silent, volumes are right to a
thousandth of a dB, sample rate conversion and dither are as good as any I could compare them with, and the
same song exports to the same file, to the bit. **What isn't right is round the edges of that**: MP3s of loud bass,
Kalibre Sampler, freezing and bouncing, and one missing note.

## What was found, most important first

### Wrong sound in a finished file

1. **An MP3 of a loud, deep, plain sound is garbled.** An 808 at full scale comes out with its shape broken
   (picture and sounds below); the error is nearly as loud as the bass itself (-2 dB). Plain tones: 45 Hz at 0 dB,
   100 and 440 Hz from -2 dB up, 1 kHz at 0 dB. From -3 dB down they're clean, and so were 3 kHz, 8 kHz and
   the two pieces of music tried (as clean as LAME). LAME was clean on all of them. The cause isn't known yet.
   Until it's fixed, export WAV and make the MP3 elsewhere for anything with a big sub.

   ![An 808, as it should be and from Kalibre's MP3](1-mp3-808.png)

   To hear it: [808 as it should be.wav](808%20as%20it%20should%20be.wav), [808 from Kalibre's MP3.wav](808%20from%20Kalibre's%20MP3.wav) (the MP3 turned back into a WAV; both 3 dB down).
2. **Kalibre Sampler changes pitch roughly** (24). It mixes two neighbouring samples, where everything else now uses
   the good converter; 0218 left it to be measured here. A 44.1 kHz sample in a 48 kHz song, on its own root note:

   | Tone in the sample | Sound added, below the tone | Quieter by |
   | --- | --- | --- |
   | 1 kHz | 62 dB | 0.0 dB |
   | 5 kHz | 34 dB | 0.4 dB |
   | 10 kHz | 20 dB | 1.5 dB |
   | 15 kHz | 11 dB | 3.4 dB |

   So it's duller and grittier than the sample. Played higher, what's too high to hear comes back down as other
   notes, at full level. Drums and Drum Pads, the same tones: at least 131 dB, no change in level.
3. **A note can go missing where the tempo changes** (17, 30). In a song with a ramp, the drum hit on beat 12 never
   played: 1 of 23,040 notes tried, the same one both times. It falls exactly where one block of sound gives way to the next,
   and a hair's rounding makes each leave it to the other (`TrackSource::playSegment`). Rare, but always the same note.
   By the same code a note's end could be missed, and the note hang; that didn't happen here.

### Freezing and bouncing

4. **Freezing a track with Polarity (Ø) on turns it back over** (8). It's turned in the frozen file, then again as it
   plays. With a second mic on the same drum, that's the difference between a full sound and a thin one.
5. **Bounce in Place forgets the volume line** (8). A track rising from -20 to 0 dB bounced to a flat 0 dB. By the code
   its pan and mute lines are left behind too (not tried).
6. **Long tails are cut** (8, 15). Freeze and Bounce in Place keep 4 seconds after the last clip: an 8-second release stopped dead, still
   loud. And with Record the Tail, an export stops a frozen track's tail dead at the song's end, as nothing new plays
   after it.

   Everything else frozen or bounced was the same to the bit, but that an instrument's notes can sit one sample
   (0.02 ms) apart, as a note starts up to a sample early depending on where the block falls. Nobody would hear it.

### Warping

7. **Splitting a stretched clip leaves a click** (30) with Granular, Spectral, Voice and Texture: each half is stretched by itself, and they
   don't meet. Repitch and Beats join perfectly.
8. **Granular doesn't hold a plain tone's pitch** (27): up to 35 cents out and 6 dB quieter when stretched, and up to 150 cents out when transposed an
   octave down. The plan wanted 1 cent. Drums and noise are fine, which is what the guide says it's for.
   Spectral and Voice hold it exactly when stretched, and are up to 7 cents out when transposed.
9. **Voice gets quieter as it's transposed** (40): up to 7.5 dB on a sung vowel. It does keep the character (up to 4 dB from the
   voice's own shape, where Spectral is 8 to 11), but not within the plan's 2 dB.

### What's drawn

10. **Clips in the arrangement with no waveform**, where the audio is in the song's own folder and the song keeps its
    short name ("Audio/…"): the whole Loop track in "UAT 23 December"; 22 December's song keeps long names, so it isn't touched. They play, and the
    editor below draws them. The top clip here is the same sound as the one under it:

    ![The same drums twice, one without its waveform](2-waveform-missing.png)
11. **After changing the sample rate with a song open, waveforms stop short** (at 96 kHz from 48, halfway), until Kalibre's opened again. The sound is right.

    ![Two clips whose waveforms stop halfway](3-waveforms-after-rate-change.png)

### Exports

12. **AIFF and FLAC at 32-bit are offered in Add an Export…, but fail** (5): "The file couldn't be written.", and an empty file is left.
13. **An MP3 starts 22 ms late** (6), and doesn't tell players so, so a loop made as an MP3 has a gap (LAME's don't).
    An MP3's peaks can also go up to 2 dB over the WAV's: one held to -1 dB peaked at +1.1.
14. **The Mix… is always 24-bit** (5): nothing asks, though the guide says 16, 24 or 32. Only the Export Queue offers them.
15. **Stems That Add Up, with plug-ins that play differently each time** (Superior Drummer, Diva, Repro-1, FutureVerb): they do add up,
    but **The Rest** was as loud as the whole mix, as it holds the difference between one performance
    and the next, turned-over bass and all. Fine to play together; not to remix from. With Kalibre's own devices The Rest is silent.

### Small

16. A frozen track's device says in red "This plug-in isn't installed, or didn't load."
17. The Export Queue doesn't say when a file was held quieter than its LUFS target by its peaks (it was: -18.3 for -14).
18. Every Track makes silent files for returns.
19. AIFF and FLAC have no song details in them (the guide says only WAV and MP3 do).
20. A song made at 48 kHz exports at 44.1 if that's what the Mac is at, and nothing says so.
21. A transposed clip goes back to its own pitch with Warp Off, without a word.
22. A song file that can't be read gives a technical message; a long warning from the queue is cut off.

## Every check

| # | Check | Result |
| --- | --- | --- |
| 1 | Polarity, a file turned over, a clip inverted | **Silent**, at 44.1, 48 and 96 kHz |
| 2 | Every test sound against its own file | **Silent**, to the bit |
| 3 | Folders, returns, summing, plug-ins off or bypassed, Container, Multiband, Stereo Split, a limiter's delay | **Silent**, lined up to the sample |
| 4 | Split, trimmed, reversed | **Silent** |
| 5 | WAV, AIFF, FLAC at every depth | Right: rate, bits, length and sound; but 12 and 14 |
| 6 | MP3 | 320 kb/s in every frame; but 1 and 13 |
| 7 | Volume: clips, faders, sends, folders, pan | Within 0.001 dB; pan is 0 dB in the middle, +3 dB at the sides, as the guide says |
| 8 | Exported, bounced, frozen, Every Track | To the bit, but 4, 5 and 6. What's heard was checked by the meters (18), as sound can't be caught on its way to the speakers |
| 9 | Stems That Add Up | Add up (-150 dB); 15 |
| 10 | Sample rates | Right at 44.1, 48 and 96 kHz; 88.2 not exported, and 192 is more than this Mac's output has |
| 11 | Files at other rates, and a long one | In tune, and to the sample over 65 minutes |
| 12 | Changing the rate with a song open | Right, frozen tracks too; 11 |
| 13 | -14, -16, -23 LUFS | Exact by ffmpeg; held to -1 dB peak when it must be; 13 and 17 |
| 14 | Over full scale | Cut cleanly, and it says by how much; 32-bit keeps it |
| 15 | Record the Tail, Second Pass, Seamless Loop | The loop joins exactly, with its loop points; 6 |
| 16 | Exported twice | The same to the bit |
| 17 | Automation, tempo changes and ramps | Clicks on every beat within 0.01 ms (Repitch, Beats); 3. Modulators not tried |
| 18 | The meters | The Loudness panel says what ffmpeg does (-13.9 LUFS, -0.1 dBTP) |
| 19 | Your song with SINE, Kontakt, FabFilter and the rest | Every part there, right length, no gaps, within 0.2 LUFS each time |
| 20 to 22 | Resampling | Pitch exact, level within 0.001 dB to 20 kHz; what's added is about 130 dB below the tone or less (ffmpeg's: 95 to 110); nothing folded back |
| 23 | Clicks, and over an hour | To the sample. Normalising and editing one that long not tried |
| 24 | Everywhere else speed changes | Drums and Drum Pads as good as clips; the Sampler isn't (2). The Clip Launcher and the browser's preview use the same converter by the code, not measured |
| 25 | Six ways at their own tempo | **Silent** |
| 26 | 50 to 200% | Lengths right; clicks within 0 ms (Repitch, Beats), 0.8 ms (Spectral, Voice), 4.2 ms (Granular); Texture scatters them on purpose |
| 27 | Pitch | Repitch and Beats exact; 8 |
| 28 | Loudness stretched | Noise within 0.5 LU only for Beats and Texture; Granular 1.3 quieter, Spectral and Voice 0.6 to 2.4 |
| 29 | A mono sound stays in the middle | To the bit but in Spectral and Voice, where the sides differ 68 dB or more down: not heard |
| 30 | Markers, tempo changes, splits, loops | On their beats; 7. A looped clip's join: each time round is the same, but my tones faded at their ends, so a click there wasn't tested |
| 31 | Warped, then exported, bounced, frozen, twice | To the bit (Spectral; all six exported twice) |
| 32 to 35 | Dither | Right: the right size and kind, the same at every pitch, apart on each side; a tone under the last bit stays clean; a fade is smooth to the end |
| 36 | No dither in Kalibre's own files | None in bounces, freezes or 32-bit |
| 37 | Dithered once only | Once, in The Mix, the queue and the LUFS exports |
| 38 | Digital silence | Has the dither's noise in it at 16 and 24 bits. Usual; the musician's to say |
| 39 | Beats | Each hit's first 20 ms the file's own, to the bit; a held tone breaks up under about 90%, as the guide says |
| 40 | Voice | 9 |
| 41 | Texture | Within 0.3 dB of the file on noise, 0.7 on a tone; the same every time |

## Part two: recording, surround, modulators, Several at Once, the Clip Launcher and the preview

Measured on 24 December, once the 22 were fixed, on the code Build 952 was made from. **All thirteen have been mended since**
([0228](../../decisions/0228-what-part-two-found.md)), each from a test that failed first; what they measure now is at the end. The program that measured it is [measure/TestMeasure.cpp](measure/TestMeasure.cpp) (how to run it is at its top).

**No interface was plugged in**, so recording was tried on a made-up sound card inside Kalibre: known sound in at its inputs, or its
own output back in as through a cable, with the delays a real interface has.

### In short

**What's recorded is right to the bit**, at every rate and buffer tried, and loops, punches and count-ins cut it on the sample. **But a take of sound
lands late.** Surround places a single sound properly, but freezing, MP3s and loudness haven't caught up with it. The Clip Launcher is exact at a clip's own tempo and
rough at any other. Modulators in time with the song run a buffer behind.

### What was found, most important first

23. **A recorded take lands late.** You play to what you hear, which has come out through the interface, and what you play takes time to come in; Kalibre puts the take
    where it arrived, and doesn't take that time off. A click track played out and recorded back in:

    | The sound card | The take is late by |
    | --- | --- |
    | No delays at all | 0 ms |
    | 256 samples out, 256 in, at 48 kHz | 10.7 ms |
    | 700 out, 500 in | 25 ms |
    | The same, and a plug-in on another track that delays by 2,000 | 66.7 ms |

    Every other DAW takes this off. MIDI you play in should be late too, by what comes out late, from the code (not measured). A Summing track's recording of the master is right: it allows for it.
24. **Freezing or bouncing a track in a surround song silences it, unless it's at the front left or right.** The frozen file has all six channels, and only its first two are played.
25. **An MP3 of a surround mix has only the front left and right in it.** A sound straight ahead is in the centre speaker, so the MP3 of it is silent. Nothing's said.
26. **A loudness target in a surround song listens to the front left and right only.** Asked for -23 LUFS, a mix half in front and half behind came to -19.2 by ffmpeg, and one all behind to -6.2; Kalibre said -23.0 for both.
27. **A stereo sound in a surround song becomes mono.** One that's only on its left is 6 dB quieter than in a stereo song, and one whose two sides are opposites is gone.
28. **The Clip Launcher is rough at any tempo but the clip's own**, in the way Kalibre Sampler was: it mixes two neighbouring samples.

    | Tone in the clip, a clip of 120 BPM in a song at 126 | Sound added, below the tone | Quieter by |
    | --- | --- | --- |
    | 1 kHz | 64 dB | 0.0 dB |
    | 5 kHz | 36 dB | 0.3 dB |
    | 10 kHz | 23 dB | 1.3 dB |
    | 15 kHz | 16 dB | 2.9 dB |

    Its pitch moves with the tempo too, as a tape's does; the arrangement's clips have eight ways not to.
29. **The Clip Launcher's first hit is lost.** What's on fades in over 5 ms when the song starts, an export too, so the start of a kick on the very first beat isn't there (0.004 of its 0.9). The hits after it are whole.
30. **A modulator in time with the song runs one buffer behind**: 0.5 ms at a buffer of 32, 10.5 at 512, 42.5 at 2,048. Exports always work in 512s, so what you hear and what's exported differ unless that's your
    buffer. An LFO with Sync off isn't late. An envelope starts at the beginning of the buffer its note is in, up to 9 ms early at 512, and gets there up to 10 ms late.
31. **Two exports of a song with a modulator aren't the same.** The first 11 ms glide from wherever the knob was left; and Sample and Hold draws new values each time, in time with the song or not.
32. **Several at Once doesn't say a mix clips.** The Mix… said "it clips: its loudest moment is 1.6 dB over full scale"; the same song from Several at Once said only "Exported 5 things". The message about another sample rate is lost in the same way.
33. **A sound heard in the browser with Sync comes in up to a buffer after the beat** (10.7 ms at 512), and doesn't allow for the song itself being heard late when plug-ins delay it (that part from the code).
34. **Stopping a sound in the browser, or choosing another while it plays, clicks**: it's cut in one sample (from 0.53 to 0).
35. Small: a plug-in on the master of a surround song works on the front two speakers only, and the guide doesn't say so; a sound at "left, ahead" in 5.1 is a little in the left surround too (11 dB down), as the direction is taken as 45°.

### Measured again, once mended

| Finding | Before | Now |
| --- | --- | --- |
| 23. A click track recorded back, 700 samples out and 500 in, a plug-in delaying by 2,000 | 66.7 ms late | on the sample |
| 24. A frozen or bounced track in a surround song | silent, unless at the front left or right | the same as it was, to the bit |
| 25. An MP3 of a surround mix | the front two speakers only | every speaker's, folded down to stereo, and it says so |
| 26. -23 LUFS asked for, all of it behind | -6.2 | -23.0 |
| 27. A sound only on its left, in a surround song | mono, 6 dB down | on the left, 3 dB down beside one in the middle, as in stereo |
| 28. The Clip Launcher at 126 BPM, a 10 kHz tone | added 23 dB below, 1.3 dB quieter | added 111 dB below, no quieter |
| 29. Its first hit | 0.004 of 0.9 | 0.9 |
| 30. A modulator in time with the song, in an export | 504 samples late | on time; live at 64 and 2,048 too |
| 30. An envelope on a note | up to 9 ms early | on the note's sample |
| 31. Two exports of a song with a modulator | 8 dB apart | the same to the bit, Sample and Hold too |
| 32. Several at Once | "Exported 5 things" | says what clips, by how much, and the rate |
| 33. A sound heard with Sync | up to a buffer late | on the sample |
| 34. Stopping one | a jump of 0.53 | under 0.01 from one sample to the next |
| 35. Fully left and ahead, in 5.1 | a little in the left surround | the left speaker alone |

### What's right

| Part | Result |
| --- | --- |
| Recording: the file | What came in, to the bit, louder than full scale too: 44.1, 48 and 96 kHz, buffers of 32, 512 and 1,024 |
| Recording: where it starts | From the middle of a beat at 97 BPM, after a count-in: on the sample (but 23) |
| Recording: loops and punch | Each time round is a take of exactly the loop; the punch cut on its edges |
| Recording: the Summing track | **Silent** beside the song, with a plug-in delaying by 1,000 too |
| Surround: placing a sound | Quad, 5.1 and 7.1: the right speakers, the same loudness all the way round; nothing in the bass channel by itself |
| Surround: files | WAV, AIFF and FLAC have every channel, 24-bit, read by ffmpeg; faders, folders and the master's level right; a plug-in's delay on the master keeps every speaker together |
| Modulators | Smooth; after the first 11 ms, the same in every export but for Sample and Hold |
| Several at Once | Every file asked for, the same as made by itself but for the dither's own noise; -14.0 LUFS. (Two MP3s differ by the dither too, and each is as close to the WAV as the other) |
| Clip Launcher at its own tempo | Within the last bit of the same clip in the arrangement; its volume exact; files at 44.1 and 96 kHz clean (142 dB); the loop's join silent; on the beat through a tempo change |
| The browser's preview | The file's own sound, 1.9 dB quieter on purpose; with Sync the right length at 100, 120 and 150 BPM |

## Not tried

A real interface, and hearing an input through one; MIDI played in; Capture Audio; the envelope follower and the drawn wavetable; and GitHub's own Mac app.
