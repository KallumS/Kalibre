# Decibels and smoothed levels (`kf::audio::decibelsToGain`, `kf::audio::Smoothed`)

**In one sentence:** a level in decibels turned into a gain, and a gain
moved smoothly from one value to the next so a fader never clicks, Kalibre's
own instead of JUCE's `Decibels` and `SmoothedValue`.

**Status:** Kalibre's own, no JUCE (stage 6, decision 0199, layer 3). In
use by the fader, the sends and the metronome.
**Code:** `Source/Framework/Gain.h` · **Tests:** `Tests/Framework/TestGain.cpp`
(core), `Tests/App/TestJuceGone.cpp` ("stage 6 (0199, layer 3): Kalibre's own
decibels and smoothed level give JUCE's values to the last bit…") ·
**Decision:** 0199

## What it does

`decibelsToGain (db)` is 10 to the power db/20, or silence at or below the
floor (-100 dB unless another is given): the same sum, in the same type, as
JUCE's, so a level comes out the same to the last bit. `gainToDecibels
(gain)` is the way back, JUCE's sum too (log10 in the type's own
precision, times 20; silence or below the floor gives the floor): the
meters, the tuner's and export's levels, the spectrum devices use it.

`Smoothed<T>` moves a value to each new target in a straight line over a
set number of samples (the fader's 20 ms). Its last step lands on the
target exactly; the same target again doesn't start the ramp over; with no
ramp it goes straight there. Step for step JUCE's linear `SmoothedValue`,
down to how it decides a target is "the same" (within a part in epsilon).

## How to use it

```cpp
kf::audio::Smoothed<float> level { 1.0f };
level.reset (sampleRate, 0.02);                        // prepareToPlay: a 20 ms ramp
level.setTargetValue (kf::audio::decibelsToGain (-6.0f)); // each block
for (int i = 0; i < n; ++i) samples[i] *= level.getNextValue();
```

## Threads

`Smoothed` belongs to whoever plays it (the audio thread): no allocation,
no locks. `decibelsToGain` is a sum, safe anywhere.

## Each system

The same everywhere: `std::pow` is the system's own, as it is for JUCE's.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A fader's level not where it was, by a hair | A sum not JUCE's (another type, another order) | The parity test compares 20,000 random levels and ramps |
| A click when a fader moves | No ramp (`reset` not called) | `prepareToPlay` resets it at the rate |

It writes nothing to the log.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Decibels to a gain, the floor too, float and double | app test "Kalibre's own decibels and smoothed level…" | passes | passes |
| A smoothed value's every step after random targets, ramps and jumps | the same | passes | passes |
| A gain as decibels, the floor too, float and double | app test "stage 6 (0199, layer 7): Kalibre's own decibels, block add and no-denormals switch…" | passes | passes, 0 differ (fails first: 24,727 with the log's precision changed) |

Since piece 8 of layer 7 (20 December), JUCE's decibels and adds are kept
as fingerprints, a line a thousand cases or a block, a file per system
(`decibels-and-adds-mac.txt`: `log10` is the system's); the bits JUCE's
no-denormals switch turns on are kept per system too
(`no-denormals-mac.txt`).

Since piece 8 of layer 7 (20 December), the decibels and the smoothed
level's answers are kept too, a file per system
(`Tests/App/References/juce-gone/levels-mac.txt`).

## Measures

None: they're a few sums.

## History

- 14 December 2026: made (stage 6, 0199 layer 3), for the fader, sends and
  metronome moving to Kalibre's own processor. Tests first.
- 16 December 2026: `gainToDecibels`, JUCE's `Decibels::gainToDecibels`;
  every use of JUCE's `Decibels` in Kalibre moved onto these (0199,
  layer 7, piece 5a).
- 20 December 2026 (0199 layer 7, piece 8): JUCE's answers kept, a file per system.
- 21 December 2026 (0201): written again for Kalibre, from what it must
  do, not after JUCE's code; the same values to the last bit (its tests,
  the fader's, the neutral and modulation tests pass unchanged).
