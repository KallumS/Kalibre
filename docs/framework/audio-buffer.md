# A block of sound (`kf::audio::Buffer`)

**In one sentence:** the samples of one block of sound, channel by channel,
kept and worked on by Kalibre's own code instead of JUCE's, with the very
same results.

**Status:** Kalibre's own, no JUCE (stage 6, decision 0199, layer 3; written
again for Kalibre, 0201); the same samples as JUCE's `AudioBuffer` gave, bit
for bit, on the Mac (CI checks Windows and Linux).
**Code:** `Source/Framework/AudioBuffer.*` · **Tests:**
`Tests/Framework/TestAudioBuffer.cpp`; `Tests/App/TestJuceGone.cpp` ("stage 6
(0199, layer 3)") · **Decision:** 0199

## What it does

Everything Kalibre plays goes through blocks of samples: a few milliseconds
of each channel at a time, handed from the sound card to each track, each
instrument and effect, and summed on the way out. Until now each block was
JUCE's `AudioBuffer`. This is Kalibre's own, made to give exactly the same
samples, so that when the graph's nodes become Kalibre's own processors
(the rest of layer 3) nothing you hear changes. The cancellation tests
(0081) will say so then.

It keeps JUCE's "cleared" mark, because Kalibre's devices rely on what it
does: a block marked cleared (silence) is skipped by clearing, gain and
reversing, and adding sound to it copies instead of adding; asking for a
pointer to write to removes the mark. It keeps JUCE's rules for resizing
(keeping what's there or not; reusing its room only when asked, decided by
the same sums), for pointing at someone else's samples (a copy then points
there too), and for float and double (Kalibre sums at 64 bits, 0081).

The sums are done as JUCE does them on each system, so the samples are the
same to the last bit: on the Mac by the Mac's own vector maths (vDSP, from
Accelerate), elsewhere a step at a time with a multiply and an add never
fused into one (as JUCE's SSE code). The ramps are written as JUCE writes
them, so the compiler treats them alike.

## How to use it

```cpp
#include "AudioBuffer.h"

kf::audio::Buffer<float> block (2, 512);   // on the message thread: room for 2 channels of 512
block.clear();                              // silence, marked cleared
block.addFrom (0, 0, other, 0, 0, 512, 0.5f);   // half of another's left, into the left
block.applyGainRamp (0, 512, 1.0f, 0.0f);   // a fade
const float peak = block.getMagnitude (0, 512);
kf::audio::Buffer<double> wide;
wide.makeCopyOf (block);                    // float to double
```

The names are JUCE's (`getWritePointer`, `addFrom`, `setSize`,
`hasBeenCleared`), so moving code from JUCE's is a change of type, not of
calls. `findMinMax` gives a `kf::audio::MinMax` with JUCE's `getStart()` and
`getEnd()`.

## Threads

Any one thread at a time; nothing inside locks or waits. On the audio
thread nothing allocates but `setSize` past its room and copying a whole
buffer, which belong on the message thread, before it plays, as with JUCE's.

## Each system

- The Mac: clearing, gain, copying with gain, adding and adding with gain
  by vDSP (`vDSP_vclr`, `vDSP_vsmul`, `vDSP_vadd`, `vDSP_vsma`), as JUCE's.
- Windows and Linux: a step at a time, a multiply rounded before its add;
  `AudioBuffer.cpp` is built with fused multiply-adds off (GCC and Clang).
  JUCE's SSE does the same sums.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A cancellation test off by a hair once nodes use it | A sum done differently from JUCE's (fused, or another order) | Run "stage 6 (0199, layer 3): Kalibre's own audio buffer gives the same samples…"; check `AudioBuffer.cpp` is built with `-ffp-contract=off` |
| Silence where there should be sound, or sound left over | The cleared mark read differently from JUCE's | The same test compares the mark after every change |

It writes nothing to the log.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The same samples, bit for bit, and the same cleared mark, after the same random sets, adds, gains, ramps, copies, clears, reverses and resizes, float and double | app test "stage 6 (0199, layer 3): Kalibre's own audio buffer gives the same samples…" (180 rounds of 80 changes) | passes | passes on the Mac; CI for Windows and Linux |
| Magnitude, RMS, lowest and highest | the same test | passes | passes |
| One block added to another (`vec::add`, JUCE's `FloatVectorOperations::add`) | app test "stage 6 (0199, layer 7): Kalibre's own decibels, block add and no-denormals switch…" | passes | passes, 0 differ |
| The cleared mark's rules, resizing, pointing at another's, copies, moves, float to double | core tests "audio buffer (0199, layer 3)…" | passes | passes |

Since piece 8 of layer 7 (20 December), JUCE's answers to the random
changes are kept, a file per system (JUCE adds and multiplies through each
system's vector maths, Accelerate on the Mac):
`Tests/App/References/juce-gone/audio-buffer-mac.txt`. The level, loudest
and lowest are kept as values, -0 as +0 (a stretch holding both gives either
as its lowest, Accelerate's way: the first test compared them with `==`), and
a buffer resized without keeping its samples is cleared before they're
kept (what's in it until then is whatever the memory held).

## Measures

None yet: it's measured once the graph hands it to its nodes
(KalibreBench's graph measures).

## History

- 14 December 2026: made, the same as JUCE's `AudioBuffer` bit for bit
  (stage 6, 0199 layer 3), tests first.
- 14 December 2026, from CI's Mac (the app tests crashed): resized to fewer,
  longer channels with its room reused, it wrote past the end of its room.
  JUCE's byte sum, which decides "reuse", counts its list of channels too;
  ours keeps that list apart, so the sum can say "fits" when the samples
  don't. The room now grows when they don't fit (the choice still JUCE's).
  Core test first: "audio buffer (0199, layer 3): its room reused for
  fewer channels but longer ones holds every sample of them…"; the same
  random changes as the app test, 80,000 of them, clean under
  AddressSanitizer (`samplesHeld()` added for tests).
- 16 December 2026: `vec::add` (one block added to another, vDSP on the
  Mac, as JUCE's); every use of JUCE's `FloatVectorOperations` in
  Kalibre moved onto `kf::audio::vec` (0199, layer 7, piece 5a).
- 17 December 2026: the whole app's sound on it (0199 layer 7, piece 5c,
  step 5, part 1): files read and written, editing, previews, Orchestra,
  the devices' workings; JUCE's `AudioBuffer` left only in `OwnProcessor`
  and a plug-in apart's helper, for part 4.
- 21 December 2026 (0201): written again for Kalibre, from what each call
  does, not after JUCE's code; the same samples and the same room reused
  (its tests and the neutral, engine, drums, sampler, synth, container,
  fader, meter, LV2, freeze and graph tests pass unchanged).
- 23 December 2026 (0220): `vec::allFinite` (is every sample a number: not
  infinite, nor what a broken filter gives), looked at after every plug-in.
- 27 December 2026 (0239): `vec::allWithin` (every sample within a limit; what
  isn't a number never is), one comparison a sample, in its place after every
  plug-in. `allFinite` then says which of the two it was.
