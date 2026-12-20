# Linux's sound cards (`kf::alsa`)

**In one sentence:** Kalibre talks to Linux's sound cards itself, through
ALSA, instead of through JUCE.

**Status:** Kalibre's own, no JUCE (decision 0193, layer 6 of stage 2). The
default since 0199 layer 2. The only one since 0199 layer 7, piece 5b: JUCE's and `KALIBRE_JUCE_DEVICES` are gone.
**Code:** `Source/Framework/Alsa.*`; given to Kalibre's own device manager ([device-manager.md](device-manager.md)) as
"ALSA (Kalibre)" by `Source/Engine/OwnAudioDevice.*` · **Tests:**
`Tests/App/TestOwnDevicesLinux.cpp` ("devices (0193, layer 6): Kalibre's own
ALSA …") · **Decision:** 0193

## What it does

Lists ALSA's devices as JUCE's "ALSA" kind does: the ones `aplay -L` shows
(PipeWire's and PulseAudio's ALSA devices among them), "default" first and
then "pulse", each with "channel 1", "channel 2"… and the common sample rates
it takes. With an input and an output, only the rates both take.

Plays an output and an input together on a thread of its own, at real-time
priority where the system allows it (JUCE's asks only for "high"): the input
read, the engine called, the output written, block by block. The card's own
sample format (32-bit float, 32-, 24- or 16-bit whole numbers, interleaved or
not) is converted to and from one float buffer per channel. The same
settings as JUCE's (four periods of the buffer size), so the same latency.

## How to use it

```cpp
#include "Alsa.h"
namespace al = kf::alsa;

auto l = al::list();   // l.outIds, l.outNames, l.inIds, l.inNames
auto p = al::properties ("default", "default");   // channels, rates
al::Stream s;
s.open ("default", "default", 2, 2, { 0, 1 }, { 0, 1 }, 48000, 256);
s.start ([] (const float* const* ins, int numIns, float* const* outs, int numOuts, int n) { /* … */ });
s.close();
```

`open` returns JUCE's sentences when it can't ("The device "hw:1" is busy
(another application is using it).").

## Threads

Listing and opening are for the message thread. The callback runs on the
stream's thread: nothing there allocates (every buffer is made when it
opens), and it only tries the lock that `start` and `stop` take, so it
never waits for them. `stop` returns once the thread has left the callback.

## Each system

Linux only, and only where ALSA's headers were there when Kalibre was built
(`KF_HAS_ALSA`). PipeWire is reached through its ALSA device (and its JACK,
[jack.md](jack.md)); JUCE has no PipeWire of its own either.

## Switches and settings

None: "ALSA (Kalibre)" is the engine's kind; an Audio.xml naming JUCE's
"ALSA" finds the same device by name in it.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| "The device … is busy" | Another program holds a `hw:` device | Choose "default" or "pipewire", which share it |
| No sound, the device is listed | It didn't start ("device didn't start") | Compare with the switch off; `aplay -L` shows what ALSA has |
| Crackles | Dropouts; Settings' dropout count rises | A larger buffer size; real-time priority for your user (`/etc/security/limits.d`) |

A crash inside it shows `kf::alsa::Stream::Impl::run` on the stream's thread.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/devices/`, `Tests/App/References/system/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The same devices, ids, names, default first | "… Kalibre's own ALSA lists Linux's devices as JUCE's does" (a test device of its own, on CI) | passes | on CI |
| Each device's channels, rates, buffer sizes, default size | the same test | passes | on CI |
| An output and an input played together, blocks of the size asked | "… Kalibre's own ALSA plays an output and an input together" | passes | on CI |
| The same latency, bit depth and channels | the same test | passes | on CI |
| Chosen by the device manager with the switch on | "… the device manager plays through Kalibre's own ALSA" | passes | on CI |
| Recovering from a dropout | `snd_pcm_recover`, as JUCE's; by hand | passes | not yet checked |
| A real card's sound | by hand, on a Linux machine | passes | not yet checked |

## Measures

None yet.

## History

- 16 December 2026: the only one (0199 layer 7, piece 5b): JUCE's device manager, its devices and the way back to them gone; given to Kalibre's own device manager.
- 14 December 2026: **the default** (0199, layer 2), as the Mac's own
  devices already were: every row CI checks passes; the rows by hand wait for
  a person on that system. `KALIBRE_JUCE_DEVICES=on` (or
  `KALIBRE_OWN_DEVICES=off`) for JUCE's. The musician's OK.
- 12 December 2026: made (0193, layer 6), tested on CI with a test device.
