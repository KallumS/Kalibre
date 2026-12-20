# Room for a block's MIDI (`kf::events`)

**In one sentence:** however dense a song's MIDI, the room to play a block of
it is made before it plays, so the audio thread never stops to ask for memory.

**Status:** Kalibre's own, no JUCE (decision 0193, layer 5 of stage 2); in use
for every node of the graph's plan. The buffers themselves are still JUCE's
`MidiBuffer`, which the nodes (JUCE processors) take.
**Code:** `Source/Framework/Events.*`, used by `Source/Engine/Engine.cpp`,
`ParallelGraph.*`, `TrackProcessors.cpp` and `TimedPlugin.h` ·
**Tests:** `Tests/Framework/TestEvents.cpp`; `Tests/App/TestEngine.cpp`
("audio thread (0193, layer 5)") · **Decision:** 0193

## What it does

A block's MIDI is kept in a buffer. If more arrives than the buffer holds,
JUCE's buffer grows itself, and growing means asking the system for memory.
On the audio thread that can wait on a lock another thread holds, and a wait
there is heard as a click or a dropout. Each node used to be given room for
about 680 short messages. A track with a controller drawn densely (2,000
moves in a block) went past that, and the audio thread asked for memory ten
times in four seconds.

Now each track's room is worked out from its own song, on the message thread,
whenever the track changes: the most messages that fall within any stretch as
long as the longest block a sound card gives (4,096 samples), doubled
because a block where the loop wraps plays two stretches, plus some for notes
played late. Whatever a node is handed from several (a plug-in fed by the
track, the next one along) gets the sum of their rooms. Plug-ins played in
pieces (automation, 0089) get the same room for their pieces.

If more still arrives (a MIDI keyboard played impossibly fast, a plug-in's own
MIDI), it's left out of that block and counted, not made room for.

## How to use it

```cpp
#include "Events.h"

// The busiest stretch of a sorted list of times, in seconds:
std::size_t most = kf::events::densest (times.data(), times.size(), 4096.0 / rate);
// Room in bytes for that many 3-byte messages, a power of two, at least 8 KB:
std::size_t bytes = kf::events::room (2 * most + 256);
```

`densest` of an empty list is 0. `room` never returns less than its `least`
(8,192 bytes unless asked). Neither can fail.

In the engine: `TrackSource::midiRoom` holds a track's room, set when its data
is posted. `ParallelGraph::midiRoomOf` reads it when a plan is made, and
`ParallelGraph::madeMidiRoom` tells nodes with buffers of their own (a
`TimedPlugin`). `midiFits (buffer, size)` says on the audio thread whether a
message still fits in the buffer of the node being played.

## Threads

`densest` and `room` are for the message thread (they're called when a track
changes and when a plan is made). On the audio thread only `midiFits` is used:
it reads a number, allocates nothing, locks nothing. A plug-in's piece
buffers are made on the message thread and handed over through `Swap`.

## Each system

The same on the Mac, Windows and Linux. The test that counts allocations uses
the Mac's allocator's logger (`malloc_logger`), so it runs on the Mac only.

## Switches and settings

None. It's the same with JUCE's graph or Kalibre's own (`KALIBRE_OWN_GRAPH`).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A controller sweep or a dense run of notes is missing a few messages | More arrived in a block than its room: live input or a plug-in's own MIDI, which can't be known beforehand | `ParallelGraph::midiDropped` and `TrackSource::midiDropped` count them. Raise `least` in `room`, or the 256 spare in `Engine.cpp` |
| A click while a very dense MIDI clip plays | A buffer still grew on the audio thread | Run "audio thread (0193, layer 5)" on the Mac; it lists none. Profile with `sample` and look for `MidiBuffer::addEvent` under `processBlock` |
| A note held on | A note's end was left out for want of room (only past the room, very rare) | Stop playing (all notes end). Then as above |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/graph/`, `Tests/App/References/lua/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| A busy song plays with nothing allocated on the audio thread | "audio thread (0193, layer 5): a busy song…" | passes | passes |
| A burst of 2,000 controller moves in one block: nothing allocated, nothing left out | "audio thread (0193, layer 5): a burst of MIDI…" | failed (10 allocations) before layer 5 | passes |
| MIDI timing, notes, controllers, arpeggiators | "sample accurate", "midi", "note", "modulat", "automation", "delay compensation" | passes | passes |

## Measures

KalibreBench `--changes`, 128 tracks, Release, the musician's Mac: a moved
note 1.3 ms and a fader 1.0 ms, as before layer 5 (the room is worked out
with the track's data, and only for tracks that changed).

## History

- 12 December 2026: made (0193, layer 5), from a test that counted ten
  allocations on the audio thread for a dense controller burst.
