# The graph (`kf::graph`)

**In one sentence:** works out the order Kalibre plays a song's parts in, and
how much to delay each path so everything meeting at a mix lines up.

**Status:** layer 1 in use (the shape is Kalibre's own). Layer 2 begun
behind `KALIBRE_OWN_GRAPH`: Kalibre prepares and plays the nodes itself, and
JUCE's graph only holds them and their connections.
**Code:** `Source/Framework/Graph.*`, used by `Source/Engine/ParallelGraph.cpp` ·
**Tests:** `Tests/Framework/TestGraph.cpp`, and the app's cancellation tests ·
**Decision:** 0193

## What it does

A song plays as a graph: each track's source, its devices and fader, folders
summing their tracks, sends into returns, everything into the master. Each
block every part must play after everything that feeds it, and where paths
meet, a quicker one is delayed to match a slower one (a plug-in with latency):
plug-in delay compensation (0086). When rendering, parts that can't be heard
aren't played at all.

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

None for layer 1: it's in use. Layer 2: `KALIBRE_OWN_GRAPH=on` (off by
default; "off", "0" or "no" are off too). Tests set
`ParallelGraph::ownGraphForTests()`, which wins over the switch.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Two tracks with the same part drift apart, or flam | a delay wrong where paths meet | `ParallelGraph::describePlan()` lists each connection's delay (`d<n>`); the core test "every path meeting at a node lines up" should fail too |
| A song plays, but slower than before, after a change | a loop: `shape.loop`, so JUCE's graph plays it | look for a send into itself |

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The order, the delays, what's heard when rendering | the app's cancellation tests (`TestNeutral.cpp`, "a whole song", Latency Test) with it in use; core tests | passes | in use (layer 1): on CI |
| Each node prepared and released when JUCE's graph would | "own graph: each node is prepared and released…" (`TestEngine.cpp`): the same steps both ways | passes | passes (Mac) |
| A song rendered the same, no block played by JUCE's graph | "own graph: a busy song rendered…" (`TestEngine.cpp`): sample for sample | passes | passes (Mac) |
| Every app test with it on | CI's "Kalibre's own way" pass | passes | on CI, not yet read |
| Nodes and connections held by Kalibre itself | — | — | not yet (layer 2, step 1) |
| A change rebuilds only what it touched | KalibreBench, changes while playing | rebuilds all | not yet (layer 3) |

## Layer 2, as planned (steps 2, 3 and 5 begun 12 December)

Built so far, behind the switch (`ParallelGraph`): JUCE's graph is never
prepared, so its rebuilds prepare nothing and it plays nothing. Kalibre
prepares each node at the moment JUCE's graph would have (as it's added
with an update now, at the next change that asks for one, or when the
settings change, when every node is released and prepared again), and
forgets a node taken out without releasing it, as JUCE does. The plan says
how late the output is. No block is handed to JUCE's graph, so a node
taken out is held by nothing once the plan is remade (JUCE's graph held it
until its next block). With no plan yet, a block is silence; a loop is
silence too (JUCE's graph would play it). Step 1, Kalibre holding the nodes
in place of JUCE's graph, is still to do: this way the engine's 30 calls
stay as they are while the rest is proved.

Kalibre holds the nodes and connections itself, and JUCE's graph is no longer
used to play or to prepare. In steps, each tested before the next:

1. **`OwnGraph`** (`Source/Engine`): the nodes (a processor, its id, whether
   it's bypassed) and the connections, with the part of JUCE's graph that
   `Engine.cpp` uses (about 30 places: add and remove a node, connect,
   disconnect, find a node, list them, the graph's own inputs and outputs).
   The engine talks to one interface both graphs give, so
   `KALIBRE_OWN_GRAPH` picks which, and nothing else in the engine changes.
2. **Preparing its own nodes**, on the message thread, before a plan that
   plays them goes in; a node taken out is released and let go of only
   once the audio thread has left the plan holding it, never on the audio
   thread. No handover block: nothing is left for JUCE to let go of.
3. **The plan from `OwnGraph`** through `shapeOf`, as now from JUCE's.
4. **Delay lines kept across a change**, by connection, so a change made
   while playing isn't heard (JUCE's graph empties them).
5. **CI both ways**, as stage 1's own-way step: every app test again with
   `KALIBRE_OWN_GRAPH=on`.

Its parity list, all to pass both ways first: the cancellation tests
(`TestNeutral.cpp`, a whole song, the Latency Test), bypass, sidechains,
MIDI between tracks, the hardware insert playing alone (`runsAlone`),
rendering only what's heard, plug-ins apart in it, a change while playing
not heard, and KalibreBench's `audio.*` no worse.

## Measures

KalibreBench's `audio.*` and `changes.*` (benchmark.md): layer 1 changes none
of them; layer 2 is measured against them.

## History

- 12 December 2026: begun (0193): `kf::graph::shapeOf`, used by `ParallelGraph`.
  Then layer 2 begun behind `KALIBRE_OWN_GRAPH`: Kalibre prepares and plays
  the nodes, JUCE's graph only holds them; CI's own-way pass runs with it.
