# 0193. The engine's own (stage 2): the graph first, its shape worked out by Kalibre

## Context

Stage 2 of Kalibre's own framework (`docs/research/OWN-FRAMEWORK.md`): the
engine. Today Kalibre's song becomes a `juce::AudioProcessorGraph` (0016).
Kalibre already plays it its own way on every core (`ParallelGraph`, 0078),
with 64-bit sums where signals meet (0081), but JUCE's graph still holds
the nodes and connections, prepares and releases them, and after every
change plays one block itself, so it can let go of nodes it no longer
needs. The musician's aims (0191): nothing lost or worse than with JUCE,
hundreds of tracks, heavy automation and modulation, a window that never
waits, rock-solid stability. Stage 1's way of working stays: layers, each
built, tested and documented before the next; Kalibre's own behind a switch
until every row of its parity list passes on all three systems.

## Decision

Six layers, in order of risk:

1. **The graph's shape** (`kf::graph::shapeOf`, `Source/Framework/Graph.*`):
   the order to play the nodes in, which can be heard when rendering, how
   late each path is and the delay each connection needs (plug-in delay
   compensation), and whether there's a loop. No JUCE. `ParallelGraph`
   uses it in place of the same work it did on JUCE's graph, so it's in use
   from the start, proved by the cancellation tests and its own core tests
   (a thousand graphs made by chance: every path meeting at a node lines up).
2. **Kalibre's own nodes and connections**: a graph Kalibre holds itself,
   built off the audio thread, prepared, and swapped in whole (`Swap`),
   with no block handed to JUCE's graph after a change. Behind
   `KALIBRE_OWN_GRAPH` until the cancellation tests pass both ways on all
   three systems.
3. **A change rebuilds only what it touched**: a note moved on track 300 of
   500 doesn't make a new plan for the other 499.
4. **Automation and modulation**: each lane read from where the last block
   left off, each modulator once a block, values smoothed sample by sample,
   nothing allocated.
5. **Buffers and MIDI**: `kf` buffers and events, 64-bit sums built in.
6. **Audio and MIDI devices**: CoreAudio with its workgroup, WASAPI and
   ASIO, ALSA, JACK and PipeWire; CoreMIDI, Windows MIDI Services, ALSA MIDI.

Measures: the cancellation tests bit for bit both ways; more tracks before
a dropout at 64 samples than with JUCE's graph (KalibreBench); a rebuild
never heard.

## Consequences

- Layer 1 changes nothing the musician hears: the same order and delays,
  now from code Kalibre owns and can test without JUCE.
- Each later layer is off by default until its parity list is green;
  `docs/framework/graph.md` keeps that list.
- Plug-ins apart (stage 1) sit in the same graph: its lending (layer 5 of
  0192) carries over, and stage 2's speed work ("ring early, collect late",
  `plugins-apart.md`, Speed) belongs to layer 2 here.

## Layer 2 as built (12 December)

- The engine's parts are Kalibre's `GraphNode`s. With `KALIBRE_OWN_GRAPH`
  on, `ParallelGraph` keeps them and their connections by JUCE's graph's
  rules (a test runs the same steps both ways), prepares them when JUCE's
  graph would, plans and plays every block, and hands none to JUCE's
  graph. Off, each `GraphNode` stands for JUCE's node: the default is
  unchanged.
- A new plan takes on its delay lines from the plan before, so a change
  made while playing isn't heard; JUCE's graph starts them empty. This is
  the one place Kalibre's own way deliberately sounds different from JUCE's
  (better), so the reference for it is the sound it should be, worked out,
  not JUCE's.
- Kept from JUCE on purpose: a part taken out is forgotten, not released;
  a loop isn't played (silence, where JUCE's graph played it).

## Layer 3 as built (12 December)

- The engine checks the wiring as numbers, not text, and keeps each
  track's playing data unless the track, the parts its data points at,
  its audio, the tempo, the articulation maps or the song's folder
  changed. The graph's ten-a-second check is numbers too. In use both
  ways: it isn't the graph's, it's the engine's.
- Proved by which tracks' data a change makes new (seven kinds of change),
  and by a song changed ten times rendering the same, sample for sample,
  as the same song given to a new engine.
- A note moved in a 2,000-track song: 25 ms to 5 ms. A track added: 53 ms
  with Kalibre's own graph (now 26 ms), 11.4 s with JUCE's, which rebuilds
  itself twice for every plug-in added.
- Left for later: rewiring only the connections that changed, and a plan
  that keeps the parts it had. Both under 10 ms at 2,000 tracks.

## Layer 4 as built (12 December)

- Each lane is read on from where it was (`edit::valueAtTicks` with a hint
  kept beside it on the audio thread), not searched for every sample: the
  same value to the last bit (a core test, 800,000 reads with jumps). A
  plug-in's parameter values are worked out only where its pieces start,
  which is all it's ever played with.
- Each modulator is still worked out once a block, but its plug-in
  parameters glide there through the block in the same 16-sample pieces
  automation uses (`TrackSource::glide`). A 4 Hz LFO on a gain jumped 0.033
  at each 512-sample block's start; now 0.001 at most. A parameter a lane
  moves in that block is the lane's, as before.
- KalibreBench `--automation`: 128 automated tracks at 128 samples, 47.5%
  of real time to about 31% (15.5% without automation): automation's
  own cost about a third of what it was.
- Not done: a plug-in only modulated (no lanes) is now played in pieces,
  as an automated one always was; the values aren't smoothed sample by
  sample inside a piece (plug-ins take a parameter once a call).
