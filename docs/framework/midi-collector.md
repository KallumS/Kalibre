# Live MIDI gathered for the next block (`kf::midi::Collector`), and the player (`kal::OwnPlayer`)

**In one sentence:** a note played on a keyboard (or auditioned from the
piano roll) is put in the very next block the sound card plays, at the
place in it that matches when it came, and the sound card's blocks are
played through Kalibre's graph, all without JUCE.

**Status:** Kalibre's own, no JUCE in the collector (0199, layer 3); the
player is Kalibre's own with Kalibre's own graph, the only one since 0199
layer 7 (JUCE's `AudioProcessorPlayer` a test's reference until piece 9,
its answers kept).
**Code:** `Source/Framework/MidiCollector.h`, `Source/Engine/OwnPlayer.h` ·
**Tests:** "stage 6 (0199, layer 3): Kalibre's own MIDI collector…" and
"…Kalibre's own player…" (`Tests/App/TestJuceGone.cpp`) · **Decision:** 0199

## What it does

The sound card asks for a block of sound every few milliseconds. MIDI
from a keyboard arrives in between, whenever it's played. The collector
holds each message until the next block, then places it in that block by
how long after the last block it came, so a quickly played phrase keeps
its rhythm. It does JUCE's `MidiMessageCollector`'s sums exactly: when
more time has passed than the block lasts (the sound card was late), the
messages are squeezed into the block in order, from no more than 32
blocks back; when less, they're put towards its end; anything a second
older than the newest is let go.

The player is what the sound card calls: it hands the device's channels
to the graph (one input copied to every channel the graph takes in; no
inputs, silence; outputs the graph doesn't fill, silenced), adds the MIDI
the collector placed, and plays the graph on Kalibre's own buffers
(`ParallelGraph::playOwn`). It replaced JUCE's `AudioProcessorPlayer` and
`MidiMessageCollector` for Kalibre's own graph.

## How to use it

```cpp
kf::midi::Collector c;               // the steady clock; a test gives its own
c.reset (48000);                     // when the sound card starts
c.add (bytes, 3);                    // any thread: a message that came now
c.take (block, 256, room);           // audio thread: into the next block
```

`add` returns false (and counts it in `dropped`) when 4096 messages are
already waiting or a message is longer than 48 bytes. `take` leaves out
(and counts) what doesn't fit in `room` bytes.

The engine: `Engine::collect (message)` sends a message to whichever
player plays; `Engine::ownPlayer()` says which.

## Threads

`add` on any threads at once (each MIDI port's, the message thread's for
an audition): no lock, no allocation, a fixed ring of slots. `take` on the
audio thread only: no lock, no allocation. `reset` only while no block is
being taken. The player's `play` is the device's thread; `setGraph`,
`aboutToStart` and `stopped` as JUCE's player's (under its lock).

## Each system

The same everywhere. The clock is the steady clock in milliseconds; only
the time between messages and blocks counts, so it needn't be JUCE's.

## Switches and settings

None: the graph's switch back to JUCE's player and collector is gone (0199
layer 7, piece 5c), and JUCE with it (piece 9).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Notes played live come in late or bunched | The sound card's blocks come unevenly (the collector squeezes what came over a long gap into one block, as JUCE's did) | Try another buffer size or sound card (the Audio tab); the collector's test (above) shows whether Kalibre's still places them as JUCE's did |
| A note played live is missing | More than 4096 messages waited (nothing played for a long time), or a long system exclusive | `dropped` counts them |
| No sound at all with an interface plugged in | The player wasn't given the graph, or the graph is suspended | `Engine::ownPlayer()`; the crash report names `OwnPlayer::play` |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Live MIDI placed in a block, to the sample and byte | "…own MIDI collector…": 4,800 blocks of random messages and gaps against JUCE's collector's sums | passes | passes |
| Messages from several threads at once, none lost, each thread's in order | the same test, four threads | (JUCE's locks) | passes, no lock |
| The device's blocks through the graph: one input, two, none, more outputs than the graph has | "…own player…": the same samples as JUCE's player, bit for bit, five layouts | passes | passes |
| A note from a keyboard reaches the tracks | the same test (a note heard once, both ways); by hand: play a keyboard (UAT) | passes | passes |

Since piece 8 of layer 7 (20 December), the collector is held to JUCE's
sums on Kalibre's own MIDI buffer and message (each held to JUCE's in their
own tests): no JUCE in that part of the test.

## Measures

None yet of its own; KalibreBench's engine measures play through the
graph directly.

## History

- 14 December 2026: made (0199, layer 3), Kalibre's own graph's player.
- 21 December 2026 (0201): the collector's placing written again for
  Kalibre, from what it gives, not after JUCE's code; its 4,800 blocks the
  same as before, to the sample.
