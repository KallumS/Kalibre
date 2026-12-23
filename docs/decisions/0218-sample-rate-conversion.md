# 0218. Sample rate conversion, Repitch, and long files

Status: accepted (23 December), to hear on the Mac.

## Context

Planning a UAT of the audio, the musician asked for a better way to convert sample rates before it. A sound at another
rate than the song's was read through a five-point Lagrange curve with nothing taken out first. Measured: from 44.1 to 48 kHz a
15 kHz tone came 1.2 dB quiet with false tones 19 dB under it, and a 30 kHz tone in a 96 kHz file, which nobody could
hear, came back at 48 as an 18 kHz one, as loud. A file longer than half an hour was cut there without a word.

Writing the tests found a third thing: Repitch asked where it was in the file by whole ticks, some 25 samples each, so it held a
sample and jumped. A 10 kHz tone came out as nothing but noise.

## Decision

- **A resampler of Kalibre's own** (`kf::dsp::Resampler`, `Source/Framework/Resampler.*`): each new sample from 192 of the old (more
  going down), a sinc weighted by a Kaiser window, 120 dB of stopband. The sound is kept to 20 kHz at 44.1 and up; what's too high for the new rate is
  taken out first. Places are counted in whole numbers, so an hour in it's still exact, and nothing comes late (the Lagrange one gave everything 2 samples late).
- **Used wherever a file is read at the song's rate**: clips, Drums and Drum Pads, the Clip Launcher, sounds heard in the browser; and an MP3
  of a song over 48 kHz.
- **Repitch reads with the same weights** (`VarispeedReader`), at the speed it has at each sample, and from the exact place: ticks between ticks
  (`audiotools::sourceSecondsBetween`). Faster, what would go too high is taken out. Granular and Spectral ask for the exact place too.
- **A file is read whole**, up to what a buffer can count (over 11 hours at 48 kHz).
- **A file at the song's rate, or a warped clip at its own tempo, is copied**, as before: not a bit changes.
- The Lagrange resampler stays for the tests' own MP3s, which JUCE's kept answers were made of; nothing else uses it.

Not done: **Kalibre Sampler** reads a sample at a note's speed as it plays, mixing two neighbours. Better there costs the CPU for every note, so it's
to be measured first ([the audio UAT](../uat/AUDIO-AND-EXPORT-PLAN.md)). So is Granular when it's transposed.

## Measured

| | Was | Is |
| --- | --- | --- |
| 15 kHz, 44.1 to 48 | -1.24 dB, false tones at -19 dB | within 0.001 dB, false tones at -141 dB |
| 30 kHz in a 96 kHz file, at 48 | as loud, as 18 kHz | -145 dB |
| A click | 2 samples late | on its sample, an hour in too |
| Repitch, 10 kHz at half speed | noise | within 0.001 dB, false tones at -145 dB |
| Five minutes of stereo, 44.1 to 48 (a release build) | | half a second, as it's loaded |

## What it costs

A song with files at another rate loads a little slower, and plays as lightly as before. Those files sound a little different: brighter and cleaner, and 2 samples
earlier. An hour of stereo at 48 kHz is 1.4 GB of memory while the song's open, where half of it was before.
