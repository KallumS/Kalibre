# 0219. Beats, Voice and Texture: three more ways to warp

Status: accepted (23 December), to hear on the Mac.

## Context

Asked whether there were more ways to warp, the musician was offered three and said "Do all 3". Granular, Spectral and Repitch (0022) each change the
sound a little everywhere. A drum loop wants its hits left alone; a voice moved in pitch wants its character kept; and a pad wants grains that can be shaped.

## Decision

- **Beats** cuts the sound at its hits and moves each to its time. None is stretched: untransposed, it's the file's own samples. The hits are the ones
  Split at Transients finds, in the whole file, so a clip cut in two sounds the same; then each one's own start is found, as the finder can take the ringing of the
  drum before for it, 5 ms early. One gives way to the next in the 3 ms before it. Slower, a hit's end fades into the gap; faster, the next takes over sooner.
- **Voice** is Spectral with the formants, the mouth's own shape, left where they are when the clip's transposed (Signalsmith Stretch's own way to). Not
  transposed, it is Spectral.
- **Texture** makes the sound again from grains, two at once. **Grain Size** (10 to 500 ms, usually 80) and **Randomness** (0 to 100% of a grain's length, usually 25%) are in Warp >
  Texture…. Grains out of step add up quieter, so each moment is brought to the level its grains have in the file.
- **The same every time.** Texture's chance is the same chance at each render, so what's exported is what was heard. **Spectral wasn't**: past double length the library took its chance from the
  clock. It's given a number of its own now.
- At the song's own tempo, untransposed, all of them copy the file, as the others do (0081).
- Old songs sound as they did, but for Spectral past double length. A DAWproject says "beats", "voice" and "texture"; one that comes in saying "texture" is Texture, which was Granular.

## Measured (`Tests/App/TestWarpModes.cpp`)

| | |
| --- | --- |
| Beats, a loop of 16 drums at 60 to 180 BPM from 120 | Every hit's first 20 ms the file's own to the bit, within 1 ms of its time; no step steeper than the loop's own |
| Voice, an "ah" 3 to 12 semitones up and down | Each harmonic 0.8 to 1.7 dB from what that mouth would make it; Spectral 2.8 to 5.9 |
| Texture, noise and a chord, 10 to 500 ms, 0 to 100% | At most 0.63 dB from as loud as the file |

## What it costs

Beats suits what has hits: a long held note played much slower stops before the next hit is due. Spectral or Texture is for those. Quantise Audio still
turns on Granular when a clip isn't warped, as before.
