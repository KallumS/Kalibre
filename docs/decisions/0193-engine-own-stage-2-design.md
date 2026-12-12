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

## Layer 5 as built (12 December)

- Measured first: a test (`Tests/App/TestEngine.cpp`, "audio thread") plays
  a busy song for 400 blocks on one thread, with the Mac's allocator telling
  it of every allocation on that thread (checked first by one made on
  purpose). A busy song with notes, automation, a modulator, sends, delays
  and a loop: none. The same song with a burst of 2,000 controller moves in
  one block: 10. JUCE's `MidiBuffer` grew past the 8 KB each node was given,
  in the graph's gathering, in the track's source and in a plug-in played
  in pieces (`TimedPlugin`, whose own buffers were also swapped into the
  graph's place).
- `kf::events` (new, no JUCE): the busiest stretch of a list of times, and
  the room for that many messages. The engine works out each track's MIDI
  room when its data is made (a 4,096-sample stretch, doubled for a loop's
  wrap); the plan gives each node its own room or the sum of what feeds it,
  whichever is more, and tells plug-ins played in pieces (theirs posted
  through `Swap`, taken at their next block). A track whose room grows makes
  a new plan (it's in the plan's signature).
- On the audio thread, nothing is added past a buffer's room: the plan's
  gathering, the track's source and the pieces leave it out and count it
  (`ParallelGraph::midiDropped`, `TrackSource::midiDropped`). A
  plug-in's buffer is copied back into the graph's, not swapped. The burst
  plays with no allocation and nothing left out.
- The 64-bit sums where signals meet were already the plan's (0081), with
  JUCE's graph or Kalibre's own.
- Not done: Kalibre's own buffer and event types in place of JUCE's
  `AudioBuffer` and `MidiBuffer` between nodes. The nodes are still JUCE
  processors and take JUCE's types; that changes with stage 3, when Kalibre
  hosts its own plug-ins by default. A plug-in that adds more MIDI than
  its room in one block still grows its buffer itself.

## Layer 6 as built, first part (12 December)

- `kf::coreaudio` (new, no JUCE, Mac only): the Mac's devices listed as
  JUCE's CoreAudio lists them (names, each channel's name, an aggregate
  device's sub-devices after its channels, sample rates from JUCE's common
  list within each range, buffer sizes the powers of two in range, 512 by
  default), and a `Stream` that plays one device's inputs and outputs from
  CoreAudio's own I/O thread, one buffer per channel, its streams
  interleaved or not; nothing allocated there.
- `Source/Engine/OwnAudioDevice.*`: the same given to JUCE's device
  manager as one more kind of device, "CoreAudio (Kalibre)", so the engine
  and Settings are unchanged. Chosen when `KALIBRE_OWN_DEVICES=on`, over
  what Audio.xml saved.
- Checked on the musician's Mac (`Tests/App/TestOwnDevices.cpp`): the same
  devices and details as JUCE's; 188 blocks of 256 samples in a second at
  48 kHz, none of another size; the workgroup handed on; latency 1,364
  samples, as JUCE's; the device manager plays through it and saves it.
- Not done yet: an input on another device than the output (JUCE joins them
  in a private aggregate device), devices plugged in or out or changed
  while open, the rate changed by another app; WASAPI and ASIO; ALSA, JACK
  and PipeWire; CoreMIDI, Windows MIDI Services and ALSA MIDI. JUCE's stay
  the default until each is as good (the parity aim).

## Layer 6 as built, the rest so far (12 December)

- The Mac, the rest: an output and an input on different devices joined
  in a private aggregate device as JUCE joins them (output first, clocked
  by it, drift corrected on the other; taken away when closed, a stale one
  from a crash cleared); the device list followed (the device manager told,
  and moving to another device when its own is unplugged mid-play); a rate
  changed by another app followed (closed and opened again at it); dropouts
  counted. Tested with a private stand-in device unplugged while playing.
- `kf::coremidi` (new): the Mac's MIDI ports with JUCE's names and
  identifiers (songs keep them), whole messages heard (long system
  exclusive put together), sent now or held by CoreMIDI until their time
  (MIDI clock, 0033, within 0.13 ms), ports coming and going followed. The
  engine's inputs, sync and control surfaces use it through
  `Source/Engine/OwnMidi.*` with the switch on. Tested with private ports
  beside JUCE's own input.
- Linux: `kf::alsa` (JUCE's "ALSA" listing, its settings, so its latency; a
  thread of its own, real-time where allowed, the card's format converted)
  and `kf::jack` (libjack loaded when needed, JACK's clients as devices,
  played in JACK's callback, the server stopping said). "ALSA (Kalibre)" and
  "JACK (Kalibre)" chosen in place of JUCE's with the switch on. Tested on
  CI with an ALSA test device and a JACK server of their own. PipeWire is
  reached through both, as with JUCE (which has no PipeWire of its own).
- Windows: `kf::wasapi`, JUCE's three "Windows Audio" ways (shared,
  exclusive, low latency) worked out and opened as JUCE's are, played on a
  "Pro Audio" thread of its own, Windows' blocks reshaped to the size asked;
  a device unplugged or its rate changed followed. ASIO isn't in Kalibre's
  JUCE build, so there's nothing to match; DirectSound stays JUCE's. Tested
  on CI with a virtual sound card the musician chose (VB-CABLE, installed
  by the Windows job once its driver's signature checks out): the same
  listing as JUCE's, played beside it, and a tone played into the cable
  heard coming out of it.
- MIDI on Windows (`kf::winmidi`, WinMM, as Kalibre's JUCE build uses) and
  Linux (`kf::alsamidi`, ALSA's sequencer), the same names, identifiers
  and order as JUCE's; messages for a later time held on the output's own
  thread (`kf::miditimed`) without locking. The MIDI tests run on all three
  systems (CI's Linux loads the sequencer); WinMM can't make ports of its
  own, so Windows checks the ports it has. Windows MIDI Services isn't in
  Kalibre's JUCE build either.

## Stage 2 as built (12 December)

All six layers built. What stays behind a switch until its parity list is
all green on the three systems, as the musician's aims ask: Kalibre's own
graph (`KALIBRE_OWN_GRAPH`) and its own devices and MIDI
(`KALIBRE_OWN_DEVICES`). Left for later, named in the pages: the nodes
take JUCE's buffer types until stage 3's; a device unplugged on Windows and
Linux and a MIDI 2.0 device on Linux checked by hand; the measure of more
tracks before a dropout than JUCE's, at 64 samples, taken on the musician's
Mac with both switches on.
