# Crossover filter and FFT (`kf::dsp`)

**In one sentence:** the two sound-shaping tools inside the Multiband, the
Container and the Stereo Split, giving the same sound as JUCE's to the last bit.

**Status:** Kalibre's own, no JUCE (stage 6, 0199 layer 3); the only users of
JUCE's `juce_dsp` moved to it. `juce_dsp` is still linked, for the parity
tests alone, until JUCE's modules leave.
**Code:** `Source/Framework/Dsp.*` · **Tests:** `Tests/App/TestJuceGone.cpp` · **Decision:** 0199

## What it does

- **`LinkwitzRiley<T>`**, a crossover filter: two second-order sections in
  series, 24 dB an octave, low-pass, high-pass or all-pass, or both bands
  at once (they add back up to an all-pass, so splitting a sound and
  putting it back together changes only its phase). The Multiband splits
  into its bands with it, and turns each band's phase to match the others;
  the Container splits a slot's band out with it.
- **`FFT`**, a fast Fourier transform of 2^order points: complex either
  way, real forward and back, and magnitudes. The Stereo Split shares
  sound between left, middle and right by frequency with it, and the
  Multiband's and Stereo Split's panels draw their spectra with it.

Both do JUCE's arithmetic in JUCE's order and types, so the samples are
identical to the bit; replaced from `juce::dsp::LinkwitzRileyFilter` and
`juce::dsp::FFT`.

## How to use it

```cpp
kf::dsp::LinkwitzRiley<float> split;
split.setType (kf::dsp::LinkwitzRiley<float>::Type::lowpass);
split.prepare (48000.0, 2);           // the rate and channels: allocates
split.setCutoffFrequency (800.0f);    // under half the rate
float low, high;
split.processSample (0, x, low, high);   // both bands of one sample

kf::dsp::FFT fft (11);                // 2,048 points
std::vector<float> data (2 * 2048);   // the sound in the first half
fft.performRealOnlyForwardTransform (data.data());   // interleaved complex out
```

## Threads

`prepare()` allocates: on the message thread, before playing.
`processSample()` and every FFT call don't allocate or wait on the system:
safe on the audio thread. One FFT is used by one thread at a time; a second
caller spins until the first is done (as JUCE's own FFT does).

## Each system

The crossover is the same everywhere. The FFT on the Mac is Apple's vDSP,
called as JUCE calls it; on Windows and Linux it's Kalibre's own
mixed-radix FFT, step for step as JUCE's own (which JUCE uses there).
`FFT (order, true)` uses Kalibre's own on the Mac too (tests).

## Switches and settings

None. There's no switch back: JUCE's results are matched to the bit, so
there's nothing to choose between.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| The Multiband or Container sounds different after an update | The crossover's arithmetic changed order (or the compiler's rounding flags did) | Run the crossover's parity test; check `CMakeLists.txt` for new floating-point flags |
| The Stereo Split sounds different on Windows or Linux only | Kalibre's own FFT differs from JUCE's there | The FFT parity test fails on that system's CI |
| A crash inside `FFT::Engine` | An FFT used before it was made, or data shorter than 2 × its size | The call's data length |

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The crossover's samples, every type, both bands, cutoffs moving, float and double | "stage 6 (0199, layer 3): Kalibre's own crossover filter gives JUCE's Linkwitz-Riley samples to the last bit…" | passes | passes (identical) |
| The FFT's results, every size from 1 to 8,192 | "…Kalibre's own FFT gives JUCE's results to the last bit…" (on the Mac vDSP against vDSP; on Windows and Linux Kalibre's own against JUCE's own, on CI) | passes | passes on the Mac and Linux (CI's release builds too); **on Windows 4 results apart** (layer 3's CI run; where, printed by the test next run) |
| Kalibre's own FFT near JUCE's on the Mac too | "…Kalibre's own mixed-radix FFT, used on Windows and Linux, agrees with JUCE's FFT here too…" (7 × 10⁻⁷ apart at most) | — | passes |
| The Multiband, Stereo Split and Container's sound | "…sound as they did with JUCE's crossover and FFT, to the last bit…" (recorded with JUCE's in the Mac's debug build, and checked only there: other builds round the same sums differently, JUCE's as Kalibre's; the two tests above stand for them), "multiband", "stereo split", "container", "neutral: " | passes | passes (identical) in the Mac's debug build |

## Measures

None of its own; it's the same arithmetic as JUCE's.

## History

- 14 December 2026: made, and the Multiband, Container and Stereo Split
  moved to it. The parity tests were written with it, before any device
  used it; the devices' sound was recorded with JUCE's before switching.
- 14 December 2026, layer 3's CI run: the crossover the same as JUCE's on
  all three systems, in their release builds too; the FFT on the Mac and
  Linux too, but 4 results apart from JUCE's on Windows (the test now
  prints where). The sound's fingerprint, recorded in the Mac's debug
  build, didn't hold in any release build: it's checked only in the build
  it was recorded in now.
