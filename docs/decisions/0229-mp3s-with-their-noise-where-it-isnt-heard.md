# 0229. MP3s with their noise where it isn't heard, and what Studio Pro's comparison found, mended

Status: accepted (24 December).

## Context

[The comparison with Fender Studio Pro](../uat/2026-12-24-studio-pro/README.md) found eight things. The musician chose all eight: the seven small ones first, each from a test that failed first, then the MP3 encoder.

An MP3 always adds noise. A good encoder puts it where the sound itself hides it: under what's loud, and close to it in pitch. Kalibre's (0200, after shine) didn't know what's hidden. It rounded every pitch alike, so at 192 and
128 kb/s everything above 5 kHz came out 1 dB louder or more, and a sharp start could be heard before it happened.

## Decision

**Every MP3 is written by an encoder that hears** (`Mp3Hearing`, `Source/Framework`), Kalibre's own, written from the format's standard and what's published on hearing; no code is anybody else's.

- **A model of hearing** works out, for every 13 ms and each part of the spectrum, how much noise the sound hides: 18 dB under a tone, 12 under a noise, spread to the pitches beside it, never less than the quietest that's heard at all, and
  no more than twice what it was just before.
- **The noise is shaped to that, half way.** Following it to the letter was worse, to measure and by the bands lost: without the bits to hide it all, whole bands were given up.
- **Three short blocks for a sharp start**, so its noise begins with it.
- **Left and right as their middle and sides**, whichever takes fewer bits.
- **Bits left over are kept** for the frames that need more (the reservoir), and what's put in a frame is what it needs, within that.
- **What's above 16.5 kHz is left out at 128 kb/s, 19 kHz at 192, 20 kHz at 256 and 320**: the bits do more lower down. Every encoder does so.
- An export goes in at 16 bits, as it always has (the tests hold it to that): that rounding is some 98 dB down, far under an MP3's own noise. The encoder takes floats too.

shine's way stays, for the tests that hold it to shine's bytes (`Settings::asShine`) and the rates no export uses (24 kHz and under).

**DAWprojects from others.** An effect channel with no track of its own is a return, with its plug-ins, fader, automation and what's sent to it. A clip that says where it stops playing, not how long it is, is as long as it plays. Nothing's said to be
missing when nothing is: an empty master, an equaliser that does nothing.

**Said in full.** A DAWproject's export says to set the other program to the song's sample rate, as the file can't. A mix that clips and isn't at the song's rate says both. The Export Queue's messages go on under themselves.

**A first start leaves the computer's sample rate as it is.** A sound card not opened yet says the rate it's at (it said none, and 44.1 kHz was taken).

## Measured

Nine songs and sounds, each through Kalibre's old encoder, the new one and LAME 4.0, scored by a listening model written apart from the encoder's (`docs/uat/2026-12-24-studio-pro/measure/mp3/`). "Heard" is the noise over what's hidden, on the whole
(lower is better); "over" is how much of the spectrum and time has noise that isn't hidden.

| kb/s | Heard: old | new | LAME | Over: old | new | LAME |
|---|---|---|---|---|---|---|
| 128 | +4.9 dB | -3.2 | -5.0 | 30 % | 9.4 % | 13 % |
| 192 | +0.1 | -8.9 | -9.8 | 17 % | 2.2 % | 3.1 % |
| 320 | -8.7 | -19.0 | -17.7 | 2.4 % | 0.2 % | 0.0 % |

So it's LAME's equal: better on average, a little worse in its worst moments at 128. Just before a sharp start its noise is 13 to 27 dB lower than the old one's.

## Consequences

- MP3s are different files from those of earlier builds. They're as loud, begin and end in the same places, and are the same size.
- With the noise shaped, a plain subtraction at 320 can leave more than the old one did where a song has sound over 20 kHz (the audio song: -19 dB, as LAME's and Studio Pro's, for -24.9): what's left is what's above 20 kHz.
- Writing one takes about a second and a half for each minute of song.
- 234 files of extreme sounds, at every rate and seven ways, read without a fault by ffmpeg, LAME and Apple's decoder.
- Tested: `Tests/App/TestOwnAudioFiles.cpp` ("MP3 encoder (0229)"), `Tests/App/TestAudioUatTwo.cpp` ("beside Studio Pro"), `Tests/TestDawProject.cpp`.
