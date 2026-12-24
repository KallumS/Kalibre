# The graph (`kf::graph`)

**In one sentence:** works out the order Kalibre plays a song's parts in, and
how much to delay each path so everything meeting at a mix lines up.

**Status:** layer 1 in use (the shape is Kalibre's own). Layer 2, the
default since 0199 layer 2, the only one since layer 7: Kalibre
holds, prepares and plays the parts itself; since 0199 layer 7 (piece 5c,
part 4) `ParallelGraph` is no longer JUCE's graph at all: its parts are
Kalibre's own devices (`DeviceInstance`), its ends Kalibre's (`GraphEnd`),
its ids and connections Kalibre's (`kal::graph::NodeID`, `Connection`), by
JUCE's rules. Layer 3 in use: a change remakes only what it touched.
**Code:** `Source/Framework/Graph.*`, used by `Source/Engine/ParallelGraph.*`
(layer 2: `GraphNode`, and the own store in `ParallelGraph`) ·
**Tests:** `Tests/Framework/TestGraph.cpp`; "own graph" and "quick changes" in `Tests/App/TestEngine.cpp`;
the app's cancellation tests ·
**Decision:** 0193

## What it does

A song plays as a graph: each track's source, its devices and fader, folders
summing their tracks, sends into returns, everything into the master. Each
block every part must play after everything that feeds it, and where paths
meet, a quicker one is delayed to match a slower one (a plug-in with latency):
plug-in delay compensation (0086). When rendering, parts that can't be heard
aren't played at all.

Since 0203 (`ParallelGraph`): a channel that's only silence isn't added into
any sum or run through a delay line (`Item::quiet`, `Line::zeros`;
`quietInLastBlock()` counts them), and a part that makes the next one ready is
followed by it on the same thread (`Plan::runChain`), so a track stays on one
core. `handedOut` and `playedInLastBlock` say how many went through the queue.

Since 0204 a track nobody's touching is one item in the plan (`Item::ahead`,
`AheadTrack`): its source and plug-ins are played by threads of their own
(`ParallelGraph::Ahead`) up to 43 ms ahead of the block, which takes their
sound from a ring. `GraphParts.h` is what the plan and `AheadTrack` share:
a part, its delay lines, and gathering, playing and listening to one.
`SongClock.h` is the song's time, the block's or a track's own
(`Clock::here`). Which tracks go is asked of the engine (`aheadSource`,
`mayPlayAhead`), and asked again ten times a second as part of the plan's
signature, so opening a plug-in's window makes a new plan. A track that stops
going ahead is `Plan::Leaving` until its ring's played out.
**Anything that needs the graph held still must use `suspendProcessing`**: it
stops these threads too; the callback lock alone doesn't.
`aheadTracks()`, `aheadBlocks()`, `aheadWaits()` and `aheadBusySeconds()` say
what they're doing.

`kf::graph::shapeOf` works that out from numbers alone: the nodes, their
connections, each one's latency, and which are heard. `ParallelGraph` (0078)
asks it after every rebuild and makes its plan from the answer. Before
stage 2 it did the same work itself, from JUCE's graph.

## How to use it

```cpp
std::vector<int> latency { 0, 300, 0, 0, 0 };                    // each node's own
std::vector<kf::graph::Connection> c { { 0, 1 }, { 0, 2 }, { 1, 3 }, { 2, 3 }, { 3, 4 } };
auto shape = kf::graph::shapeOf (latency, c, { 4 } /* heard */, false /* rendering */);
if (shape.loop) { /* no order: don't play it this way */ }
shape.order;                 // 0 1 2 3 4
shape.delayOn ({ 2, 3 });    // 300: the quick path waits for the slow one
shape.inLatency[4];          // 300: what the output hears is that late
```

## Threads

Message thread (or any thread that isn't the audio thread): it allocates.
The audio thread only reads the plan built from it.

## Each system

The same everywhere: plain C++.

## Switches and settings

`KALIBRE_AHEAD=off` in the environment plays every track in the block, as
before 0204; `AheadTrack::allowed` is off in tests unless they turn it on.

Otherwise none: Kalibre's own is the only graph. `KALIBRE_JUCE_GRAPH` and
`KALIBRE_OWN_GRAPH` are gone (0199 layer 7, piece 5c), and with part 4 JUCE's
graph is gone from under it too. What JUCE's graph played and said was kept
first, as files in `Tests/App/References/graph/` (recorded with
`KALIBRE_RECORD_REFERENCES=1` while it was there): the tests compare
Kalibre's with them.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Two tracks with the same part drift apart, or flam | a delay wrong where paths meet | `ParallelGraph::describePlan()` lists each connection's delay (`d<n>`); the core test "every path meeting at a node lines up" should fail too |
| The song goes silent after a change | a loop: `shape.loop`, and a graph with a loop plays nothing (`ParallelGraph`; until 0199 layer 7, piece 5c, JUCE's graph played it, slower) | look for a send into itself |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/graph/`, `Tests/App/References/lua/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The order, the delays, what's heard when rendering | the app's cancellation tests (`TestNeutral.cpp`, "a whole song", Latency Test) with it in use; core tests | passes | in use (layer 1): on CI |
| Each node prepared and released when JUCE's graph would | "own graph: each node is prepared and released…" (`TestEngine.cpp`): the steps JUCE's took, kept (`References/graph/prepared-and-released.txt`) | passes | passes (Mac) |
| A song rendered the same, no block played by JUCE's graph | "own graph: a busy song rendered…" and "multi-core: a song played on every core…" (`TestEngine.cpp`): against JUCE's renders, kept (`References/graph/*.wav`); the Mac to the last bit, elsewhere within 1e-5 | passes | passes (Mac) |
| The parts and connections kept by JUCE's rules | "own graph: Kalibre keeps the parts and connections…": ids, 12 connections tried, what feeds what, taking out; JUCE's answers kept (`References/graph/parts-and-connections.txt`) | passes | passes (Mac) |
| A change made while playing isn't heard | "own graph: a change made while playing isn't heard" | heard (lines start empty) | passes (Mac): not heard |
| Every app test with it on | every app test, it being the default (CI's "App tests"); "stage 6 (0199, layer 2): Kalibre's own graph is used by default…" | passes | passes (Mac, the musician's: every group the rules allow); CI: Build 879 and after |
| A change remakes only the tracks it touched | "quick changes: a change remakes what only the tracks it touched play…": seven changes, which tracks' data is new | in use (layer 3) | in use (layer 3) |
| A song changed many times sounds as one loaded fresh | "quick changes: a song changed many times…": ten changes, then a render against a new engine's, sample for sample | passes (Mac) | passes (Mac) |
| A track added doesn't stop the window | KalibreBench `--changes`, 2,000 tracks | 11.4 s | 26 ms |

## Layer 2, as built (12 December)

All five steps are built, behind `KALIBRE_OWN_GRAPH` (`ParallelGraph`):

1. **Kalibre holds the parts.** The engine's parts are Kalibre's own
   `GraphNode`s (a processor, its id, whether it's bypassed). Switched on,
   `ParallelGraph` keeps them and their connections itself, by JUCE's
   graph's rules: the next id after the last unless one is asked for (and
   free); a connection only between two different parts, on channels each
   has, audio to audio or MIDI from a part that makes it to one that takes
   it, never twice; a part taken out takes its connections with it; what
   feeds what (`isAnInputTo`) through any number of parts. JUCE's graph
   holds nothing. Switched off, each `GraphNode` stands for JUCE's node, so
   the default way is JUCE's as before. The engine's 30 calls didn't change.
2. **Kalibre prepares the parts** at the moments JUCE's graph would: as one
   is added with an update now, at the next change that asks for one, or
   when the settings change (every part released, then prepared again). A
   part taken out is forgotten, not released, as JUCE does. The graph's own
   inputs and outputs are given the graph as they're added, as JUCE does.
3. **The plan is made from Kalibre's parts** through `shapeOf`, and says
   how late the output is. No block is ever handed to JUCE's graph, so a
   part taken out is held by nothing once the plan is made again (JUCE's
   graph held it until its next block). With no plan yet, a block is
   silence; so is a loop (JUCE's graph would play it).
4. **The delay lines go on across a change.** A new plan takes on what each
   line on the same connection (same parts, same channels, same length)
   held, at its first block on the audio thread, so a change made while
   playing isn't heard. The plan before is kept, without its parts, until
   then. A line whose length changed starts empty. JUCE's graph starts
   them all empty, and the test's change was heard at full scale there.
5. **CI both ways**: the "Kalibre's own way" pass runs every app test with
   it on, on all three systems.

Its parity list, all to pass both ways before it's on by default: the
cancellation tests (`TestNeutral.cpp`, a whole song, the Latency Test),
bypass, sidechains, MIDI between tracks, the hardware insert playing alone
(`runsAlone`), rendering only what's heard, plug-ins apart in it, a change
while playing not heard, and KalibreBench's `audio.*` no worse.

## Layer 3, as built (12 December)

After every change the engine (`Engine::sync`) used to go through the
whole song: it wrote the wiring out as text to see whether it had changed,
and made every track's playing data again. Now:

- **The wiring is a list of numbers** (`Engine::shape`), each part after a
  mark of its own, so no two wirings give the same list. Rewired only
  when it differs, as before.
- **A track keeps its playing data** (`TrackSource::Data`) unless the
  track itself changed, or the parts its data points at did (its fader,
  its sends, the plug-ins its lanes and modulators move, the faders its
  envelope followers hear: `usesOf`), or its audio became ready, or the
  tempo, the articulation maps or the song's folder changed. Rewiring the
  song keeps the rest. Faders, sends and what's soloed are still set on
  every track every time: they're a few numbers each.
- **The graph's own check for changes** (`ParallelGraph::currentSignature`,
  ten times a second) is numbers too, and a new plan finds each delay
  line's match at once.

The numbers are in benchmark.md, "Changes, after layer 3". Two things
still grow with the song when a track is added: the engine rewiring every
connection, and the plan made again whole. Neither is heard: the plan
goes in between blocks, its delay lines carried over (layer 2).

## Measures

KalibreBench's `audio.*` and `change.*` (benchmark.md; `--changes` for the
changes alone, at 128 and 2,000 tracks): layer 1 changes none of them;
layer 2 is measured against them; layer 3 made `change.*` grow with the
change, not the song.

## History

- 22 December 2026 (0204): tracks nobody's touching played ahead of the block; then its
  threads kept out of the block's way (an empty track begun only between blocks, no lock on
  their list, a track they're at put back once: `Part::putBack`).
- 22 December 2026 (0203): silence left out of sums and delay lines, a track played through on one thread.

- 17 December 2026: no longer JUCE's graph (0199 layer 7, piece 5c, part 4):
  the nodes hold Kalibre's own devices (`DeviceInstance`), the mixer's parts
  and the plug-ins' wrapper (`TimedPlugin`) are Kalibre's own processors, the
  ends `GraphEnd`, the play head the engine's `kf::audio::PlayHead`, the
  workers join the sound card's workgroup by its `os_workgroup_t`. JUCE's
  player and its sound card stand-in gone from the engine. JUCE's answers
  were kept as files first, and the tests compare with them.
- 16 December 2026: the only graph: `KALIBRE_JUCE_GRAPH` and `KALIBRE_OWN_GRAPH`
  gone (0199 layer 7, piece 5c), from a test that failed first.
- 14 December 2026: **the default** (0199, layer 2), `KALIBRE_JUCE_GRAPH=on`
  for JUCE's. The test failed first. Then (layer 3) its parts of Kalibre's own
  played straight on Kalibre's own buffers (`OwnProcessor::playOwn`), the
  plan's buffers Kalibre's (`kf::audio::Buffer`, `kf::midi::Buffer`); a JUCE
  processor's turn has JUCE's views of the same samples and bytes. Then the
  plug-ins: `TimedPlugin::playOwn` plays a plug-in of Kalibre's own hosting
  on Kalibre's buffers (Match Loudness, the MIDI tap, automation in pieces
  and the switched-off delay on them too); one through JUCE's hosting, or
  apart, gets JUCE's views. Then the graph's own entry on Kalibre's buffers
  (`ParallelGraph::playOwn`), played by Kalibre's own player (`OwnPlayer`,
  [midi-collector.md](midi-collector.md)) in place of JUCE's; JUCE's graph
  keeps JUCE's player.
- 12 December 2026: begun (0193): `kf::graph::shapeOf`, used by `ParallelGraph`.
  Then layer 2 behind `KALIBRE_OWN_GRAPH`: Kalibre prepares and plays the
  nodes; then holds them and their connections itself (`GraphNode`), by
  JUCE's rules; and a new plan takes on the delay lines, so a change while
  playing isn't heard. CI's own-way pass runs with it. Then layer 3: the
  wiring checked as numbers, and a track's data made again only when it
  changed; a note moved in a 2,000-track song from 25 ms to 5 ms.
