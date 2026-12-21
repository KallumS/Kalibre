# The Mac's MIDI ports (`kf::coremidi`)

**In one sentence:** Kalibre hears MIDI keyboards and sends MIDI clock and
control surface lights through the Mac's CoreMIDI itself, instead of through
JUCE.

**Status:** Kalibre's own, no JUCE (decision 0193, layer 6 of stage 2). The
default since 0199 layer 2. The only one since 0199 layer 7, piece 5b: JUCE's and `KALIBRE_JUCE_DEVICES` are gone.
**Code:** `Source/Framework/CoreMidi.*`; used by the engine, sync and control
surfaces through `Source/Engine/OwnMidi.*` · **Tests:**
`Tests/App/TestOwnMidi.cpp` ("MIDI devices (0193, layer 6)") ·
**Decision:** 0193

## What it does

Lists the Mac's MIDI sources (keyboards, controllers, other apps' ports) and
destinations (synths, drum machines, control surfaces) with exactly the
names and identifiers JUCE gives them. Songs keep a track's MIDI input, and
Settings keeps the clock and surface outputs, by those identifiers, so they
find the same port either way.

Inputs: every source is listened to, those plugged in later too, and each
whole message (a long system exclusive message put together from its
pieces) goes to the engine's `incoming` with its port's identifier, timed by
the Mac's clock, as JUCE's device manager does.

Outputs: messages sent now (control surface lights) or held by CoreMIDI
until their time (MIDI clock and timecode, 0033): JUCE's way sends a timed
block from a thread of its own that sleeps until each message is due;
Kalibre's own hands each message to CoreMIDI with its time and lets the Mac
do the waiting.

Underneath are CoreMIDI's MIDI 1.0 event lists (the Mac's newer interface;
the old packet lists are deprecated).

## How to use it

```cpp
#include "CoreMidi.h"
namespace cm = kf::coremidi;

for (auto& p : cm::sources()) { /* p.name, p.identifier */ }
cm::Input in;
in.open (identifier, [] (const std::uint8_t* bytes, int size, double seconds) { /* a whole message */ });
cm::Output out;
out.open (identifier);
out.send (bytes, size);                    // now
out.send (bytes, size, cm::now() + 0.01);  // held until then
auto watch = cm::watchPorts ([] { /* a port came or went */ });
```

`open` returns a sentence saying why not ("That MIDI input isn't there."),
or nothing. In the app: `kal::ownmidi::Inputs`, `kal::ownmidi::openOutput`,
and `inputPorts()` / `outputPorts()` (the lists the track input menu and the
Studio panel offer, in JUCE's order); JUCE's ports are gone (0199 layer 7,
piece 5b).

## Threads

Listing and opening are for the message thread (the CoreMIDI client is made
there, and its notices of ports coming and going arrive there). What's
received is told on CoreMIDI's own thread; putting messages together
allocates nothing there (the system exclusive buffer is made once, 64 KB).
`send` may be called from any thread but allocates its event list, so it
isn't for the audio thread (Kalibre sends from the message thread and sync's
own thread, as before).

## Each system

Mac only. On Windows and Linux the file is empty and JUCE's MIDI is used
(ALSA sequencer and Windows MIDI are later parts of layer 6).

## Switches and settings

On by default since 14 December (0199 layer 2), with the Mac's own
CoreAudio, and the only MIDI since 0199 layer 7 (piece 5b): the switches
back to JUCE's are gone. The Audio tab's Active MIDI Inputs switch a port
off until Kalibre is quit. Nothing kept in songs or settings changes: identifiers are
the same. Sync and control surfaces send through it now by default: their
row by hand is the UAT's.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A keyboard plays nothing | Its port isn't listed (unplugged, or its driver didn't start) | Audio MIDI Setup's MIDI Studio shows it; with the switch off, compare with JUCE's |
| A track no longer hears its chosen keyboard | The port's identifier changed (another USB socket can do that, with JUCE's too) | Choose the input again on the track |
| Clock to a drum machine early or late | The time handed to CoreMIDI | The test "… sends a block of MIDI clock each at its own time" measures it |

A crash inside it shows `kf::coremidi::(anonymous namespace)::Parser::parse`
under CoreMIDI's thread.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. the comparisons with JUCE's own MIDI ports (this computer's, which can't be kept) went with it; the rows' tests now check Kalibre's against the system's own ports alone.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The same ports, names and identifiers | "MIDI devices … lists the Mac's MIDI ports with JUCE's names and identifiers" | passes | passes |
| Every message heard whole: notes, controllers, program, bend, pressure, clock, song position, system exclusive short and 300 bytes long | "… hears a source's every message whole" (beside JUCE's input on the same port) | passes | passes |
| Messages sent whole, several in one call | "… sends whole messages to a destination" | passes | passes |
| Clock and timecode sent at their times | "… sends a block of MIDI clock each at its own time" (within 0.13 ms) | passes (a thread that sleeps) | passes (CoreMIDI holds them) |
| A keyboard plugged in while Kalibre runs is heard | "… a keyboard plugged in later too" | passes | passes |
| Told when ports come or go | "… is told when a port comes or goes" | passes | passes |
| Sync and control surfaces through it | the "sync", "surface", "clock", "Mackie" and "HUI" tests | passes | uses JUCE's in tests (the switch off); by hand with it on |

The ports are this computer's own, so nothing is kept (0199 layer 7, piece
8, step c, as the disk's roots): JUCE's are asked beside Kalibre's while
it's here, and without it Kalibre's are held to the system's own list and
the ports the tests make, a plain thread woken at each time standing in
for JUCE's to show how busy the machine is. While JUCE is here the
system's own order is checked to be JUCE's, so the check without JUCE
means the same. Broken on purpose (the menus' ports in the opposite
order), it fails.

## Measures

None yet.

## History

- 20 December 2026: the tests without JUCE once it's gone (0199 layer 7,
  piece 8, step c); WinMM's and ALSA's the same.
- 16 December 2026: the only one (0199 layer 7, piece 5b): JUCE's device manager, its devices and the way back to them gone; given to Kalibre's own device manager.
- 14 December 2026: on by default on the Mac (0199 layer 2), JUCE's behind
  `KALIBRE_JUCE_DEVICES=on`; app test "stage 6 (0199, layer 2): on the Mac
  Kalibre's own sound and MIDI ports are used by default…", failing first.

- 12 December 2026: made (0193, layer 6), tested on the musician's MacBook
  Air with private test ports beside JUCE's.
