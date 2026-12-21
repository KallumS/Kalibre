# JACK (`kf::jack`)

**In one sentence:** Kalibre plays through a JACK server (or PipeWire's
JACK) itself, instead of through JUCE.

**Status:** Kalibre's own, no JUCE (decision 0193, layer 6 of stage 2). The
default since 0199 layer 2. The only one since 0199 layer 7, piece 5b: JUCE's and `KALIBRE_JUCE_DEVICES` are gone.
**Code:** `Source/Framework/Jack.*`; given to Kalibre's own device manager ([device-manager.md](device-manager.md)) as
"JACK (Kalibre)" by `Source/Engine/OwnAudioDevice.*` · **Tests:**
`Tests/App/TestOwnDevicesLinux.cpp` ("devices (0193, layer 6): Kalibre's own
JACK …", "… when the JACK server stops …") · **Decision:** 0193

## What it does

Lists JACK's clients as devices, as JUCE's "JACK" kind does: a client with
ports that take sound ("system" for the sound card) is an output, one with
ports that give it an input; its ports are the channels ("playback_1"…). The
only sample rate and buffer size are the server's.

Opening makes a client called "Kalibre" (JUCE's is called "JUCEJack") with
a port for each channel, `in_1`… and `out_1`…, and connects the ones chosen.
JACK calls Kalibre on its own real-time thread and Kalibre's engine reads
and writes JACK's own buffers. What's played is what's connected: patch
Kalibre's ports elsewhere in a patchbay and it follows, as JUCE's does.

JACK's library is loaded when first needed (`libjack.so.0`), so Kalibre
runs where JACK isn't installed; it never starts a server.

## How to use it

```cpp
#include "Jack.h"
namespace jk = kf::jack;

auto l = jk::list();   // l.outputs, l.inputs: client names
jk::Client c ("system", "system");
c.open ({ 0, 1 }, { 0, 1 });
c.start ([] (const float* const* ins, int numIns, float* const* outs, int numOuts, int n) { /* … */ });
c.close();
```

`open` says "No JACK client running" when there's no server.

## Threads

Listing and opening are for the message thread. The callback runs on JACK's
thread: it allocates nothing and only tries the lock that choosing channels
takes. When ports are connected or the server stops, the device is told on
JACK's thread and deals with it on the message thread.

## Each system

Linux only. (JUCE's JACK also runs on the Mac and Windows; Kalibre builds it
only on Linux, so nothing is lost.)

## Switches and settings

None: "JACK (Kalibre)" is the engine's kind; an Audio.xml naming JUCE's
"JACK" finds it.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| No JACK devices listed | No server running, or the library isn't installed | Start JACK (or PipeWire's `pipewire-jack`) |
| "JACK stopped." | The server went while playing | Start it again and choose the device in Settings |
| Silence, Kalibre playing | Its ports aren't connected (patched away) | Connect `Kalibre:out_1`… in a patchbay |

A crash inside it shows `kf::jack::Client::Impl::process` on JACK's thread.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/devices/`, `Tests/App/References/system/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The same devices, channels, rate, buffer size | "… Kalibre's own JACK lists JACK's clients as JUCE's does" (a server of its own, dummy driver, on CI) | passes | on CI |
| Plays on time, the chosen channels connected | "… Kalibre's own JACK plays in JACK's own callback" | passes | on CI |
| Latency reported | the same test | passes | on CI |
| Patched elsewhere: follows what's connected | by hand | passes | not yet checked |
| The server stopping while playing | "… when the JACK server stops …" (also says so, which JUCE's doesn't) | passes | on CI |

## Measures

None yet.

## History

- 16 December 2026: the only one (0199 layer 7, piece 5b): JUCE's device manager, its devices and the way back to them gone; given to Kalibre's own device manager.
- 14 December 2026: **the default** (0199, layer 2), as the Mac's own
  devices already were: every row CI checks passes; the rows by hand wait for
  a person on that system. `KALIBRE_JUCE_DEVICES=on` (or
  `KALIBRE_OWN_DEVICES=off`) for JUCE's. The musician's OK.
- 12 December 2026: made (0193, layer 6), tested on CI with a server of its
  own.
