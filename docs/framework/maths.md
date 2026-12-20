# The small sums (`kf::largest`, `kf::limit`, `kf::roundToInt`, `kf::Random`…)

**In one sentence:** the little calculations used everywhere in Kalibre
(the larger of two numbers, keeping a number between two others,
rounding, pi, random numbers), giving exactly the answers JUCE's gave.

**Status:** Kalibre's own, no JUCE (0199, layer 6); in use throughout the
app, the engine and the tools; the tests keep JUCE's as their yardstick.
**Code:** `Source/Framework/Maths.h` · **Tests:** "stage 6 (0199, layer 6):
Kalibre's maths helpers…" and "…a slider of Kalibre's own shows a
whole-number value…" (`Tests/App/TestJuceGone.cpp`) · **Decision:** 0199

## What it does

These replace JUCE's `jmax`, `jmin`, `jlimit`, `roundToInt`, `jmap`,
`nextPowerOfTwo`, `approximatelyEqual`, `ignoreUnused`, `MathConstants`
and `Random`. Most are what the standard library has, but a few of JUCE's
answer differently, and Kalibre's sound and screens were made with
JUCE's, so these keep JUCE's answers:

- **Rounding** goes to the nearest whole number, and an exact half to the
  even one (2.5 is 2, 3.5 is 4), where the standard library's `lround`
  goes away from zero (2.5 is 3).
- **Keeping a number between limits** (`limit`) answers JUCE's way even
  when the limits are given the wrong way round.
- **Random numbers** come from JUCE's recipe, the same numbers from the
  same starting point, so the built-in instruments' noise is the same.
- `largest` and `smallest` aren't called `max` and `min`: Windows' own
  headers may turn those words into something else.

## How to use it

```cpp
#include "Maths.h"
const int n = kf::roundToInt (x);                 // halves to even
const float g = kf::limit (0.0f, 1.0f, gain);     // lowest, highest, value
const double w = kf::twoPi<double> * f / rate;
kf::Random r (42);  r.nextFloat();                // or kf::Random::system()
```

## Threads

All of it on any thread, the audio thread included: nothing allocates or
waits. A `kf::Random` belongs to one thread; `Random::system()` is one per
thread.

## Each system

The same answers everywhere (rounding by the bits of a double, as JUCE's).

## Switches and settings

None: JUCE's helpers aren't kept behind a switch; the parity test holds
these to them.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A number on screen one off from before | Rounding a half the other way | The parity test compares with JUCE's; a new use should use `kf::roundToInt`, not `std::lround` |
| A sound fingerprint changes | A random sequence or a rounding moved | Run the parity test; check the device's own `kf::Random` seed |
| Windows won't build, "max" in the error | A `max (` met Windows' macro | Use `kf::largest` (or `(std::max)`) |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Rounding, largest, smallest, limit, map, near-equality | the parity test: 200,000 rounds of halves, huge numbers, not-a-number and infinities | passes | passes |
| Powers of two, the constants | the same test | passes | passes |
| Random numbers, every kind, from six seeds | the same test, 120,000 numbers | passes | passes |
| A whole-number slider's words | "…a slider of Kalibre's own…" (it failed first: 2.5 showed 3) | passes | passes |

Since piece 8 of layer 7 (20 December), JUCE's answers are kept
(`Tests/App/References/juce-gone/maths.txt`; a not-a-number kept as
"nan", as each processor makes its own), and the slider's words
(`slider-words.txt`). The numbers made by chance come from
`Tests/App/Chance.h`, the same on every system.

## Measures

None: these are a few instructions each, as JUCE's.

## History

- 14 December 2026: made (0199, layer 6, its first piece), and the app,
  engine and tools moved onto them (about 1,000 places, by a script that
  touched code only, never comments). On the way, Kalibre's own slider was
  found rounding halves away from zero (a whole-number value of 2.5 showed
  3, JUCE's 2): fixed, its test first; and three copies of JUCE's rounding
  in the framework (controls, parameters, the MP3 reader) are now this one.
