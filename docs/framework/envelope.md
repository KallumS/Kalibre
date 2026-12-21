# Envelope and the no-denormals switch (`kf::audio::ADSR`, `kf::audio::ScopedNoDenormals`)

**In one sentence:** the built-in instruments' attack, decay, sustain and
release, and the switch that keeps sound from slowing down as it fades
to nothing, by Kalibre's own code instead of JUCE's.

**Status:** Kalibre's own, no JUCE (stage 6, decision 0199, layer 7, piece
5a); the envelope gives JUCE's samples bit for bit, the switch sets what
JUCE's sets. The built-in synth and sampler use the envelope; the engine,
the graph, the drum devices, the clip launcher and JSFX the switch.
**Code:** `Source/Framework/Envelope.h`, `Source/Framework/Denormals.h` ·
**Tests:** `Tests/App/TestOwnSoundTypes.cpp` ("stage 6 (0199, layer 7):
Kalibre's own envelope (ADSR)…", "…decibels, block add and no-denormals
switch…") · **Decision:** 0199

## What it does

**The envelope** shapes each note of Kalibre Synth and Kalibre Sampler:
it rises over the attack, falls over the decay to the sustain level, and
falls to silence over the release once the key is let go. It works each
step out as JUCE's `ADSR` does (each rate a float distance over the time
in seconds times the sample rate, then each sample's step), so a note
sounds exactly as before, to the last bit.

**The no-denormals switch** is held while sound is worked out. Numbers
too small to hear (a reverb's tail fading away) can make the processor
many times slower; with it on they're treated as 0. On Intel and AMD it
sets the SSE register's two bits for this (0x8040), on Apple silicon and
other Arm the FPCR's (1 << 24), and puts them back after, as JUCE's
`ScopedNoDenormals` does.

## How to use it

```cpp
#include "Envelope.h"
#include "Denormals.h"

kf::audio::ADSR env;
env.setSampleRate (48000);
env.setParameters ({ 0.01f, 0.2f, 0.7f, 0.5f });   // attack, decay (s), sustain (0..1), release (s)
env.noteOn();
const float level = env.getNextSample();
env.noteOff();
env.applyEnvelopeToBuffer (buffer, 0, n);           // JUCE's buffer or Kalibre's

const kf::audio::ScopedNoDenormals noDenormals;     // for this block of sound
```

## Threads

The audio thread's: neither allocates, locks or waits. The switch is the
thread's own: hold it on the thread working the sound out.

## Each system

The envelope is the same everywhere. The switch: SSE's register on Intel
and AMD (the Mac's older machines, Windows, Linux), FPCR on Arm (Apple
silicon, Windows and Linux on Arm; MSVC on Arm through `_control87`).

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A synth or sampler note sounds different | The envelope's sums changed | The comparison test lists every sample against JUCE's |
| The processor meter climbs as a sound fades out | The switch isn't held on that thread | Hold `ScopedNoDenormals` where that node's sound is worked out |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/sound-types/`, `Tests/App/References/text/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The envelope through random notes, settings, rates and on a buffer | `stage 6 (0199, layer 7): Kalibre's own envelope (ADSR)…` (17,950,430 samples) | passes | passes, 0 differ (fails first: 32,191 differ with a rate's sum changed) |
| The switch's register inside and after | `…decibels, block add and no-denormals switch…` | passes | passes (the Mac: 0 outside, 16777216 inside, as JUCE's) |
| The built-in instruments' sound and state | `instruments: the built-in synth…`, `state (0194, layer 6): the built-in instruments…`, `sampler: `, `drums: `, `drum pads: ` | passes | passes |

Since piece 8 of layer 7 (20 December), JUCE's samples are kept as a
fingerprint a round, a file per system
(`Tests/App/References/sound-types/envelope-mac.txt`).

## Measures

None of their own; they're in every block KalibreBench plays.

## History

- 16 December 2026: written and proved against JUCE's; the built-in
  instruments and the engine moved onto them (0199, layer 7, piece 5a).
- 20 December 2026 (0199 layer 7, piece 8): JUCE's answers kept, a file per system.
- 21 December 2026 (0201): the envelope written again for Kalibre, from
  what it must do, not after JUCE's code; the same samples, bit for bit
  (its test, the synth's and the sampler's pass unchanged).
