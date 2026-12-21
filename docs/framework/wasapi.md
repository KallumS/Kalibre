# Windows' sound devices (`kf::wasapi`)

**In one sentence:** Kalibre talks to Windows' sound devices itself, through
WASAPI, instead of through JUCE.

**Status:** Kalibre's own, no JUCE (decision 0193, layer 6 of stage 2). The
default since 0199 layer 2. The only one since 0199 layer 7, piece 5b: JUCE's and `KALIBRE_JUCE_DEVICES` are gone.
**Code:** `Source/Framework/Wasapi.*`; given to Kalibre's own device manager ([device-manager.md](device-manager.md)) by
`Source/Engine/OwnAudioDevice.*` as "Windows Audio (Kalibre)", "Windows
Audio (Exclusive Mode) (Kalibre)" and "Windows Audio (Low Latency Mode)
(Kalibre)" · **Tests:** `Tests/App/TestOwnDevicesWindows.cpp` ("devices
(0193, layer 6): Kalibre's own WASAPI …") · **Decision:** 0193

## What it does

The three ways JUCE offers, the same:

- **Shared**: Windows mixes Kalibre with other programs and converts the
  sample rate if needed; the buffer size is Windows' own.
- **Exclusive**: Kalibre has the device to itself, at the rate and buffer
  size chosen.
- **Low latency**: shared, at the smaller periods Windows 10 allows.

Lists the devices as JUCE does (the names Windows shows, the default first,
two of one name told apart), works out each output and input's channels
("Output channel 1"…), rates and buffer sizes the way JUCE does, and plays
an output and an input together on a thread of its own at Windows' "Pro
Audio" priority. Windows hands over blocks of its own size; they're kept in
a reservoir and given to the engine in the size asked. The device's format
(32-bit float, 32-, 24- or 16-bit whole numbers) is converted to and from
one float buffer per channel. A device unplugged, or its rate changed by
another program, is followed as JUCE's does.

## How to use it

```cpp
#include "Wasapi.h"
namespace wa = kf::wasapi;

auto l = wa::list();
auto d = wa::describe (l.outIds[0], l.inIds[0], wa::Mode::shared);
wa::Stream s;
s.open (l.outIds[0], l.inIds[0], wa::Mode::shared, { 0, 1 }, { 0, 1 }, 0, 0);   // 0: the defaults
s.start ([] (const float* const* ins, int numIns, float* const* outs, int numOuts, int n) { /* … */ });
s.close();
```

`open` returns JUCE's sentences when it can't ("Couldn't open the output
device!").

## Threads

Listing, describing and opening are for the message thread (COM is set up
there). The callback runs on the stream's thread: every buffer is made when
it opens, and it only tries the lock `start` and `stop` take. Windows tells
of devices and sessions changing on threads of its own; they're dealt with
on the message thread.

## Each system

Windows only. ASIO isn't in Kalibre's JUCE build, so there's nothing of
JUCE's to match; DirectSound stays JUCE's (old, and slower than WASAPI).

## Switches and settings

None: Kalibre's own three "Windows Audio" kinds are the engine's; an
Audio.xml naming one of JUCE's finds Kalibre's own of the same way.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| "Couldn't open the output device!" in exclusive mode | Another program has the device, or it doesn't take that rate | Shared mode, or close the other program |
| "The audio device … was unplugged." | It went while playing | Plug it back and choose it in Settings |
| Crackles | Dropouts | A larger buffer size, or shared mode |

A crash inside it shows `kf::wasapi::Stream::Impl::run` on the stream's thread.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/devices/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The same devices, channels, rates, buffer sizes, all three ways | "… Kalibre's own WASAPI lists Windows' devices as JUCE's does" (VB-CABLE on CI) | passes | on CI |
| Plays out and in together, on time, the same latency and channels | "… plays an output and an input together, all three ways" | passes | on CI |
| Real sound through | "… what Kalibre's own WASAPI plays into VB-CABLE comes back" | passes | on CI |
| Chosen by the device manager with the switch on | "… the device manager plays through Kalibre's own WASAPI" | passes | on CI |
| A device unplugged, a rate changed by another program | as JUCE's, by hand | passes | not yet checked |

## Measures

None yet.

## History

- 16 December 2026: the only one (0199 layer 7, piece 5b): JUCE's device manager, its devices and the way back to them gone; given to Kalibre's own device manager.
- 14 December 2026: **the default** (0199, layer 2), as the Mac's own
  devices already were: every row CI checks passes; the rows by hand wait for
  a person on that system. `KALIBRE_JUCE_DEVICES=on` (or
  `KALIBRE_OWN_DEVICES=off`) for JUCE's. The musician's OK.
- 12 December 2026: made (0193, layer 6), tested on CI with VB-CABLE (VB-
  Audio's free virtual cable, installed by the Windows job once its
  driver's signature checks out).
- 21 December 2026 (0201): `Wasapi.cpp`'s and `Wasapi.h`'s notes written again without JUCE, and its long steps split: a session's news by name (`News`) rather than numbers, the buffer sizes on offer (`addBufferSizes`), a device's name (`friendlyName`), and the stream's thread in steps (`readInput`, `playBlock`, `makeBuffers`), every Windows call where it was. Proved on CI's Windows.
