# Linux's MIDI ports (`kf::alsamidi`)

**In one sentence:** Kalibre talks to Linux's MIDI keyboards and gear
itself, through ALSA's sequencer, instead of through JUCE.

**Status:** Kalibre's own, no JUCE (decision 0193, layer 6 of stage 2). The
default since 0199 layer 2. The only one since 0199 layer 7, piece 5b: JUCE's and `KALIBRE_JUCE_DEVICES` are gone.
**Code:** `Source/Framework/AlsaMidi.*`, `Source/Framework/MidiTimed.h`; used
by `Source/Engine/OwnMidi.*` · **Tests:** `Tests/App/TestOwnMidi.cpp`
("MIDI devices (0193, layer 6) …") · **Decision:** 0193

## What it does

Lists the sequencer's ports as JUCE does: every port others can connect to,
named as the port calls itself, its identifier "client-port" (what a song
keeps for a track's MIDI input), in JUCE's order; a MIDI 2.0 device's
groups named by its blocks, as JUCE names them. Listens to a port (a long
system exclusive message put back together from its pieces) and sends to
one. Timed by the same clock as JUCE's (`CLOCK_MONOTONIC`). Messages sent
for a later time (MIDI clock to other gear, 0033) wait on the output's own
thread (`kf::miditimed`), handed over without locking.

## How to use it

```cpp
#include "AlsaMidi.h"
namespace am = kf::alsamidi;
for (auto& p : am::sources()) { /* p.name, p.identifier */ }
am::Input in;
in.open ("20-0", [] (const std::uint8_t* bytes, int size, double seconds) { /* … */ });
am::Output out;
out.open ("128-0");
out.send (noteOn, 3);                    // now
out.send (clock, 1, am::now() + 0.01);   // in 10 ms
```

## Threads

Listing and opening on the message thread. Each input reads on a thread of
its own and nothing there allocates. `send` with a time doesn't lock; sent
now, it may wait for a timed message being sent.

## Each system

Linux with ALSA only. The tests need ALSA's sequencer (`/dev/snd/seq`): CI
loads its kernel module (`snd-seq-dummy`); without it the tests say so.

## Switches and settings

None: Kalibre's own MIDI whenever the build has ALSA. The Audio tab's
Active MIDI Inputs switch a port off until Kalibre is quit.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| No MIDI ports at all | No sequencer (`snd-seq` not loaded) | `sudo modprobe snd-seq` |
| A port missing | Its program offers no connection | Connect it with `aconnect` |

A crash inside it shows `kf::alsamidi::(anonymous)::Reader::run` on the input's thread.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. the comparisons with JUCE's own MIDI ports (this computer's, which can't be kept) went with it; the rows' tests now check Kalibre's against the system's own ports alone.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The same ports, names, identifiers and order | "… lists the system's ports with JUCE's names and identifiers" | passes | on CI |
| Every message heard whole, long system exclusive too | "… hears a source's every message whole" | passes | on CI |
| Sent whole, now or at a time | "… sends whole messages to a destination" | passes | on CI |
| Told when a port comes or goes | "… is told when a port comes or goes" | passes | on CI |
| MIDI clock each at its time | "… sends a block of MIDI clock each at its own time" | passes | on CI |
| The same clock | "… is on the same clock as JUCE's" | passes | on CI |
| MIDI 2.0 devices' names | by hand (no such device on CI) | passes | not yet checked |

## Measures

None yet.

## History

- 16 December 2026: the only one (0199 layer 7, piece 5b): JUCE's device manager, its devices and the way back to them gone; given to Kalibre's own device manager.
- 14 December 2026: **the default** (0199, layer 2), as the Mac's own
  devices already were: every row CI checks passes; the rows by hand wait for
  a person on that system. `KALIBRE_JUCE_DEVICES=on` (or
  `KALIBRE_OWN_DEVICES=off`) for JUCE's. The musician's OK.
- 12 December 2026: made (0193, layer 6).
