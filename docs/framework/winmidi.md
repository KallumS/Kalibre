# Windows' MIDI ports (`kf::winmidi`)

**In one sentence:** Kalibre talks to Windows' MIDI keyboards and gear
itself, through WinMM (as Kalibre's JUCE build does), instead of through JUCE.

**Status:** Kalibre's own, no JUCE (decision 0193, layer 6 of stage 2). The
default since 0199 layer 2. The only one since 0199 layer 7, piece 5b: JUCE's and `KALIBRE_JUCE_DEVICES` are gone.
**Code:** `Source/Framework/WinMidi.*`, `Source/Framework/MidiTimed.h`; used
by `Source/Engine/OwnMidi.*` · **Tests:** `Tests/App/TestOwnMidi.cpp`
("MIDI devices (0193, layer 6) …") · **Decision:** 0193

## What it does

Lists WinMM's MIDI ports as JUCE does: named as the driver names them, its
identifier the driver's interface path (or the name, where there's none),
two of one name told apart ("-2"), in JUCE's order. Listens to an input (a
long system exclusive message put back together from WinMM's buffers) and
sends to an output, a long message handed over and waited for, as JUCE
does. Timed by the same clock as JUCE's (the performance counter). Messages
sent for a later time wait on the output's own thread (`kf::miditimed`),
handed over without locking. WinMM says nothing when a port comes or goes,
so the list is looked at once a second.

Windows MIDI Services (the new MIDI 2.0 way) isn't in Kalibre's JUCE build
either; when it is, it'll be here too.

## How to use it

```cpp
#include "WinMidi.h"
namespace wm = kf::winmidi;
auto l = wm::sources();
for (auto& p : l) { /* p.name, p.identifier */ }
wm::Input in;
in.open (l[0].identifier, [] (const std::uint8_t* bytes, int size, double seconds) { /* … */ });
wm::Output out;
out.open (wm::destinations()[0].identifier);
out.send (noteOn, 3);                    // now
out.send (clock, 1, wm::now() + 0.01);   // in 10 ms
```

## Threads

Listing and opening on the message thread. What an input hears comes on
WinMM's callback, where nothing allocates. `send` with a time doesn't lock;
sent now, it may wait for a timed message being sent.

## Each system

Windows only. WinMM can't make ports of its own, so the tests use the ports
there: on CI, Microsoft's GS Wavetable Synth (an output) and no inputs. The
tests that need a port to send to and hear from run on the Mac and Linux.

## Switches and settings

None: Kalibre's own MIDI always. The Audio tab's Active MIDI Inputs switch a
port off until Kalibre is quit.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A port won't open | Another program has it (WinMM ports take one at a time) | Close the other program |
| A port plugged in appears a second later | WinMM tells nothing: the list is looked at once a second | Nothing |

A crash inside it shows `kf::winmidi::Input::Impl::callback` on WinMM's thread.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. the comparisons with JUCE's own MIDI ports (this computer's, which can't be kept) went with it; the rows' tests now check Kalibre's against the system's own ports alone.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The same ports, names, identifiers and order | "… lists the system's ports with JUCE's names and identifiers" | passes | on CI |
| Opens every output JUCE's does, sends now and at a time | "… opens every output JUCE's does" | passes | on CI |
| Listens to every input | "… every MIDI input there is listened to" | passes | on CI |
| The same clock | "… is on the same clock as JUCE's" | passes | on CI |
| Messages heard whole, long system exclusive too | by hand, with a keyboard | passes | not yet checked |

## Measures

None yet.

## History

- 16 December 2026: the only one (0199 layer 7, piece 5b): JUCE's device manager, its devices and the way back to them gone; given to Kalibre's own device manager.
- 14 December 2026: **the default** (0199, layer 2), as the Mac's own
  devices already were: every row CI checks passes; the rows by hand wait for
  a person on that system. `KALIBRE_JUCE_DEVICES=on` (or
  `KALIBRE_OWN_DEVICES=off`) for JUCE's. The musician's OK.
- 12 December 2026: made (0193, layer 6).
