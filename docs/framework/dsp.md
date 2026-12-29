# Crossover filter, FFT and resampler (`kf::dsp`)

**In one sentence:** the sound-shaping tools inside the Multiband, the
Container and the Stereo Split, and the resampler that plays a sample at
another rate, giving the same sound as JUCE's to the last bit.

**Status:** Kalibre's own, no JUCE (stage 6, 0199 layer 3); the only users of
JUCE's `juce_dsp` moved to it. `juce_dsp` was linked for the parity tests
alone until JUCE went (0199 layer 7, piece 9).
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
- **`LiveReader`** (`Resampler.h`, 0221), for a sound whose speed changes as it's read (a sampler's voice): `prepare` once with the
  sound, then `read (position, speed, out, Quality::fine or light, loopFrom)` for each sample. Sums of sines, 32 crossings a side
  (90 dB of stopband) or 12 (65 dB); read faster than it was recorded, it uses copies made an octave down each, so what would be too
  high to hear is gone before it could fold back. A loop's end is read on into its start. `prepare` allocates; `read` doesn't.
- **`LagrangeInterpolator`**, a resampler: a stream of samples read at
  another speed through a fourth-order Lagrange curve (five samples a
  point). A sound loaded at another rate is brought to the project's with
  it: the Drum Machine's and the Clip Launcher's samples, Warp, a sound
  previewed in the browser, and an MP3 written at another rate
  (0199 layer 7, piece 6, step 11; JUCE's `LagrangeInterpolator`, from its
  `GenericInterpolator`). Its sum of the five is a function of its own,
  never inlined, as JUCE's `valueAtOffset` is: a compiler that fuses
  multiplies and adds then fuses both alike. Inlined, CI's Xcode 16 build
  left 14 of 91,800 samples a last bit apart (Build 905); here, built with
  `-ffp-contract=fast`, thousands were, and none are now. But Build 906
  found its test read past the end of its input (the call with no count,
  at high speeds; Windows crashed, the Mac read on), which may have been
  Build 905's 14 too: what's read past the end can be what JUCE's side
  had just written. The test now reads only what's there (proved with the
  address checker), and the sum is still kept apart.

- **`Resampler` and `VarispeedReader`** (0218, `Source/Framework/Resampler.*`), Kalibre's own, with no JUCE
  behind them: a sound brought to another rate, and one read at a changing
  speed, each sample from 192 or more of its neighbours (a sinc under a
  Kaiser window, 120 dB of stopband). A long sound can go through a part at a
  time, the same to the bit (0246): `inputFor` says which input a part needs,
  `processPart` makes it. They took the Lagrange one's place
  in everything above but the tests' own MP3s.

The other three do JUCE's arithmetic in JUCE's order and types, so the samples are
identical to the bit; replaced from `juce::dsp::LinkwitzRileyFilter`,
`juce::dsp::FFT` and `juce::LagrangeInterpolator`.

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

kf::dsp::LagrangeInterpolator resample;   // one a channel; reset() where the stream breaks
// 44.1 kHz read as 48 kHz: ratio = input samples for each output one; past `available`
// it reads silence (or, with wrapAround > 0, wraps back that many samples).
const int used = resample.process (44100.0 / 48000.0, in, out, outCount, inCount, 0);
```

```cpp
const kf::dsp::Resampler convert (44100.0, 48000.0);          // allocates; one for both channels
std::vector<float> to ((size_t) convert.outputFor (count));
convert.process (from, count, to.data(), (std::int64_t) to.size());   // nothing late: to[i] is at i / 48000 s

kf::dsp::VarispeedReader tape;                                // keeps its weights by speed, 3% apart
float both[2];
tape.read (channels, 2, count, 1234.56, 1.5, both);           // the place in samples, and the speed there
```

## Threads

`Resampler` and `VarispeedReader` allocate: a background or the message thread, never the audio thread.
`prepare()` allocates: on the message thread, before playing.
`processSample()`, the resampler and every FFT call don't allocate or wait on the system:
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

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The crossover's samples, every type, both bands, cutoffs moving, float and double | "stage 6 (0199, layer 3): Kalibre's own crossover filter gives JUCE's Linkwitz-Riley samples to the last bit…" | passes | passes (identical) |
| The FFT's results, every size from 1 to 8,192 | "…Kalibre's own FFT gives JUCE's results to the last bit…" (on the Mac vDSP against vDSP; on Windows and Linux Kalibre's own against JUCE's own, on CI) | passes | passes on all three, CI's release builds too (Windows' 4 results apart in layer 3's run were JUCE's own FFT's last bits on Windows, kept since piece 9 as `Tests/App/References/juce-gone/fft-windows.txt`; Builds 917 and 919 pass) |
| The resampler's samples and the input it uses: ten speeds, past the end as silence or wrapped, added with a gain, five calls in a row and a reset | "stage 6 (0199 layer 7, piece 6, step 11): Kalibre's own Lagrange resampler gives JUCE's samples to the last bit…" (91,800 samples; broken, 71,413 apart) | passes | passes (identical) |
| Kalibre's own FFT near JUCE's on the Mac too | "…Kalibre's own mixed-radix FFT, used on Windows and Linux, agrees with JUCE's FFT here too…" (7 × 10⁻⁷ apart at most) | — | passes |
| The Multiband, Stereo Split and Container's sound | "…sound as they did with JUCE's crossover and FFT, to the last bit…" (recorded with JUCE's in the Mac's debug build, and checked only there: other builds round the same sums differently, JUCE's as Kalibre's; the two tests above stand for them), "multiband", "stereo split", "container", "neutral: " | passes | passes (identical) in the Mac's debug build |

Since piece 8 of layer 7 (20 December), JUCE's resampler, crossover and FFT
answers are kept, a file per system (a compiler may fuse a multiply and an
add on one system and not another; the Mac's FFT is Accelerate's):
`Tests/App/References/juce-gone/lagrange-mac.txt`, `crossover-mac.txt`,
`fft-mac.txt`. The resampler's input is made by `Tests/App/Chance.h`, the
same numbers on every system. The mixed-radix FFT is compared with
Kalibre's own FFT as it is on each system, which the FFT test holds to
JUCE's to the bit.

## Measures

The crossover, FFT and Lagrange: none of their own; it's the same arithmetic as JUCE's.
`Resampler`, a release build on the musician's Mac: 300 s of one channel from 44.1 to 48 kHz in 0.23 s; `VarispeedReader`, 14.7 million
stereo samples in 0.9 s. What they add to a tone is under -110 dB at every pair of rates tried (`Tests/App/TestResampling.cpp`).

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
- 21 December 2026 (0201): written again for Kalibre, from the sums
  themselves, not after JUCE's code; the same samples to the bit (its tests
  and the Multiband's, Stereo Split's and sampler's pass unchanged; the
  new code compared with the old on 181,456 cases, fused sums or not).
- 23 December 2026 (0218): `Resampler` and `VarispeedReader`, in place of the Lagrange resampler everywhere a file is read at another rate.
- 23 December 2026 (0221): `LiveReader`, for Kalibre Sampler, which mixed two neighbouring samples.
- 29 December 2026 (0246): `inputFor` and `processPart`, for long MP3s.
