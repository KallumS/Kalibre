# A block's MIDI (`kf::midi::Buffer`)

**In one sentence:** the notes and controllers that play in one block of
sound, kept in order of time, by Kalibre's own code instead of JUCE's.

**Status:** Kalibre's own, no JUCE (stage 6, decision 0199, layer 3); proved
the same as JUCE's `MidiBuffer`, byte for byte; not yet handed to the graph's
nodes, which are still JUCE's processors and take JUCE's.
**Code:** `Source/Framework/MidiBuffer.*` · **Tests:**
`Tests/Framework/TestMidiBuffer.cpp`; `Tests/App/TestJuceGone.cpp` ("stage 6
(0199, layer 3)") · **Decision:** 0199

## What it does

Every block of sound Kalibre plays (a few milliseconds) comes with the MIDI
that falls inside it: a note starting at its 120th sample, a controller
moving at its 300th. Each instrument and effect is handed that list.
Until now the list was JUCE's `MidiBuffer`. This is Kalibre's own, made to
keep exactly the same bytes in the same order, so that when the graph's
nodes become Kalibre's own processors (the rest of layer 3) nothing about
the MIDI they get changes.

A message is kept as its time in the block (4 bytes), its length (2) and its
bytes. Messages stay in order of time; one added at a time already there goes
after those. How long a message is comes from its first byte, as JUCE reads
it: a note is 3 bytes, a program change 2, a clock 1; a SysEx runs to its
F7; a byte below 0x80 on its own (running status) isn't a message and is
passed over; an FF is read by the variable-length number in the byte after
it, as JUCE does.

## How to use it

```cpp
#include "MidiBuffer.h"

kf::midi::Buffer midi;
midi.ensureSize (kf::events::room (densest));   // on the message thread, before it plays
const std::uint8_t on[] { 0x90, 60, 100 };
midi.addEvent (on, 3, 120);                     // false only for a message of 65,536 bytes or more
for (auto i = midi.begin(); i != midi.end(); ++i)
{
    const auto e = *i;                          // e.data, e.numBytes, e.samplePosition
}
midi.clear (0, 64);                             // a stretch gone
other.addEvents (midi, 0, -1, 256);             // all of it, 256 samples later
midi.clear();                                   // all gone, its room kept
```

The names are JUCE's (`addEvent`, `getNumEvents`, `findNextSamplePosition`),
so moving code from JUCE's is a change of type, not of calls.

## Threads

Any one thread at a time; nothing inside locks or waits. On the audio
thread, adding doesn't allocate while it fits the room made with
`ensureSize`; `clear` never gives the room back. Past the room it grows, as
JUCE's did: `kf::events` works out the room so it doesn't.

## Each system

The same on the Mac, Windows and Linux: the time and length are kept in the
computer's own byte order, as JUCE's are (all three are little-endian).

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A note or controller missing, early or late, once nodes use it | A message's length or place read differently from JUCE's | Run the app test "stage 6 (0199, layer 3): Kalibre's own MIDI buffer keeps the same bytes as JUCE's…"; add the message that differs to it |
| A dropout when a dense controller plays | It grew on the audio thread: its room was too small | `kf::events::room` for that track (events.md) |

It writes nothing to the log.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The same bytes after the same adds (cut short, running status, SysEx with and without its end, FF, every status), clears and copies | app test "stage 6 (0199, layer 3): Kalibre's own MIDI buffer keeps the same bytes…" (200 random rounds) | passes | passes |
| Count, first and last time, the first at a sample | the same test | passes | passes |
| Order, lengths, stretches cleared and copied, room kept | core tests "midi buffer (0199, layer 3)…" | passes | passes |

Since piece 8 of layer 7 (20 December), JUCE's 200 rounds are kept
(`Tests/App/References/juce-gone/midi-buffer.txt`, a fingerprint a round):
one template plays either buffer.

## Measures

None yet: it's measured once the graph hands it to its nodes
(KalibreBench's graph measures).

## History

- 17 December 2026: `addEvent` takes a whole message too (a
  `kf::midi::Message`, or anything with its bytes), as JUCE's
  `addEvent (const MidiMessage&, int)`, for the devices moved off JUCE's
  buffer (0199 layer 7, piece 5c, step 5); a core test holds it to the bytes
  added by hand.
- 14 December 2026: made, the same as JUCE's `MidiBuffer` byte for byte
  (stage 6, 0199 layer 3), tests first.
- 21 December 2026 (0201): written again for Kalibre, from its layout and
  the MIDI standard's lengths, not after JUCE's code; the same bytes (its
  tests, the engine's and the drums' pass unchanged).
