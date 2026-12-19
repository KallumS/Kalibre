# 0192. Plug-ins apart (stage 1): each plug-in in a helper of its own, behind a stand-in

## Context

Stage 1 of Kalibre's own framework (`docs/research/OWN-FRAMEWORK.md`):
nothing a plug-in does should take Kalibre down. Builds 471, 473 and 489
all crashed inside a plug-in (Kontakt twice, SINE once), and Kalibre went
with it, losing whatever wasn't saved. The musician's aims (0191) set the
bar: rock-solid stability, but **nothing lost or worse than with JUCE**,
hundreds of tracks, and a window that never waits for a plug-in.

What Kalibre does with a plug-in today, all through JUCE's
`AudioPluginInstance`: makes it in one place (`PluginManager::create`),
plays it in the graph on several threads (0078), sends it MIDI and reads
the MIDI it sends, its parameters (automation, modulators 0148, last
touched 0024, MIDI learn), its state saved and restored (`SharedText`, 0050
versions, presets), programs, latency (0086), sidechains, several outputs,
ARA (Melodyne), and its window in the rack or a window of its own (0056,
0058, 0186), the Kontakt drop (0182, 0190) and pictures (0138).

## Decision

**A stand-in in Kalibre, the plug-in in a helper.**

- `PluginManager::create` is the one place plug-ins are made. With the
  switch on, it returns a **stand-in** (`kal::PluginApart`, a
  `juce::AudioPluginInstance` like any other device), and the real plug-in
  is made in a **helper**: Kalibre's own program started again, as the
  scanner is (0047), `Kalibre --kalibre-plugin …`. Everything else in
  Kalibre (engine, controller, views, tests) sees a plug-in as before.
  That's what makes parity provable: the same tests run both ways.
- **The sound** goes through shared memory: for each block the stand-in
  writes the inputs, MIDI, parameter changes and the transport, wakes the
  helper, and waits for its answer, which carries the outputs, the MIDI it
  sent, parameters it moved and any latency change. No latency added: the
  answer is used in the same block, as now.
- **The audio thread never waits past a deadline.** If the answer isn't in
  by then (a fraction of the block), the block is silence from that
  plug-in, counted as late in its track's load (0038), and the late answer
  is thrown away by its number. A helper that has gone is noticed at once.
- **A crash only stops that plug-in.** Its sound stops; the message line
  says which plug-in stopped and offers **Load Again**, which starts a new
  helper with the state Kalibre last kept. The helper leaves its own crash
  report naming the plug-in (0073).
- **Control**: states, programs, the parameter list, names and latency go
  through a second, ordinary channel (a stream, not real time). Parameter
  values are mirrored in shared memory, so Kalibre reads them without
  asking and a plug-in's own knob turns reach automation and last touched.
- **Windows**: the window must look and behave as it does now, in the rack
  and in its own window. Per system: on Windows, the helper's window is a
  child of Kalibre's (Win32 allows a parent in another process); on Linux,
  reparented (X11 allows it); on the Mac, which doesn't, the helper's
  window sits exactly over the rack's space and moves with Kalibre's window.
  Prototyped and judged by hand on the Mac before any plug-in's window goes
  apart; until it passes, a plug-in with its window open can stay together.
- **Kalibre's own hosting** of VST3 and AU, straight on the standards, is
  built inside the helper, where JUCE's hosting in the same helper is the
  reference it's proved against. ARA, which needs the plug-in to read
  Kalibre's audio, goes apart last, through the ARA SDK's own IPC.
- **Who shares a helper**: each plug-in in its own by default (safest);
  later, by developer, or all together, as the musician chooses. Each
  helper costs memory; the benchmark measures how much.
- **Switches**: `KALIBRE_PLUGINS_APART` (`none`, the default, or `all`) for
  the whole app, and in time a per-plug-in **Run Apart** in the Plug-in
  Manager. CI runs the app tests and the benchmark both ways once the
  stand-in exists.
- **The layers, built and proved one at a time**: (1) the channel between
  the processes (`kf::apart`: shared memory, the doorbells, the helper
  process): this decision's first code; (2) the helper and the stand-in for
  sound, MIDI, parameters and states, proved with Kalibre's built-in
  devices (Kalibre Synth apart and together must cancel, bit for bit);
  (3) windows, per system; (4) crashes and Load Again; (5) shared helpers,
  the audio workgroup across processes on the Mac, and the parallel graph
  starting a helper's block and doing other work while it runs; (6)
  Kalibre's own VST3 and AU hosting in the helper; (7) ARA.

## Consequences

- Nothing changes for the musician until the switch is on: the default is
  JUCE's way, in Kalibre's process, as now (the parity aim).
- Each block of a plug-in apart costs a round trip between processes:
  `kf::apart`'s tests measure it on each system, and it's in the
  benchmark. At 64 samples a block is 1,333 us.
- A thread waiting for a helper is idle: layer (5) gives it other work.
- Layer 2 as built (11 December): two lines per helper (sound, control);
  parameter changes mirrored in shared memory and read back as the
  plug-in rounds them; the buses' layout asked of the plug-in itself. Its
  proof is phase cancellation against JUCE's way, a rule now for every
  framework part that touches sound (`docs/framework/README.md`).
- Layer 3 as built (11 December): on every system the helper shows the
  plug-in's window in a frameless window of its own kept over Kalibre's
  place for it (the Mac's way), not a child window on Windows and Linux.
  The plug-in's window has to exist before Kalibre's place for it does
  (the rack measures it first), so a child window would be moved from one
  parent to another while the plug-in is showing in it, the riskiest thing
  to do to a plug-in's window (Kontakt, 0186). Where it's shown is written
  to shared memory 60 times a second, never asked for, so Kalibre's window
  never waits for a helper's.
- Layer 4 as built (11 December): as designed. The helper's report goes
  where Kalibre names it, as "Kalibre Plug-in Crash …", so a helper's crash
  is never taken for Kalibre's own at the next start (nor is macOS's report
  of it). Load Again is the engine making the device afresh, not the
  stand-in restarting its helper in place: the rack, windows and automation
  already follow a new plug-in. It also sets again the knobs turned since
  the settings were last kept, but not those moved in the last second
  before the crash, which may have caused it. Found on the way: a save
  after a crash wrote an empty state over the plug-in's settings; the
  stand-in now keeps the last one.
- Layer 5 so far (11 December): measured first. A call apart is mostly
  waiting (the helper waking, the answer coming back), so the graph's
  threads lend that wait to the next ready part of the song, through a
  plain function the channel's `call` runs while it waits
  (`kf::apart::whileWaiting`): helpers side by side play at once, with no
  change to the graph's plan or to anything not apart. Not chosen: split
  every node into "begin" and "finish" in the plan, which would touch
  every node's code for the same effect. Also an automated block goes in
  one call, and the Mac's and Windows' waits sleep instead of spinning.
  The Mac's audio workgroup: Kalibre offers its own to the helpers as a
  Mach service they look up by name (a workgroup can't be looked up from
  another process: each has its own), the way Chrome hands its helpers
  ports.
- Sharing helpers (11 December, the musician's choice): **one helper each,
  for now.** Measured, a helper costs about 25 MB, small beside what a
  sampler loads. Sharing would save that memory but little time (each
  plug-in would still need a playing thread of its own to wake), and it
  would cost what the stage is for: shared by developer, one Kontakt
  crashing would stop every Kontakt in the song. Sharing stays an option
  for later, should memory become the problem with hundreds of plug-ins
  apart. Layer 5 is done with that.
- Layer 6 as built (11 December): Kalibre's own hosting, `kal::vst3` on
  every system and `kal::au` on the Mac, made to JUCE's hosting's choices
  one by one (its MIDI, parameters at the block's start, the song's
  position, states kept as JUCE keeps them, parameter groups, bypass,
  restart requests, its window). Proved by a test plug-in the build makes
  and never installs (Kalibre Test Plugin, VST3 and AU): through both
  hostings it cancels to exact silence, with the same MIDI out, words,
  programs, latency, states (the same bytes) and window (the same
  pixels), in Kalibre and, for VST3, in a helper. The helper is told
  Kalibre's choice (`KALIBRE_OWN_HOSTING`), which stays off by default
  until real plug-ins pass by hand: `docs/framework/vst3-host.md`.
- Layer 7 as built (12 December): ARA's session runs in the helper,
  beside the plug-in, not in Kalibre with ARA's calls passed across.
  Celemony's own IPC library was ruled out on 11 December (an unreleased
  draft that waits forever for a crashed helper), and the musician chose
  "Kalibre's own, no draft". The first design passed each of ARA's
  sixty-odd calls between the processes, with a second line back from the
  helper for the plug-in's calls to Kalibre (reading the audio, the tempo,
  archiving). Built instead, still Kalibre's own: Kalibre's ARA session
  was already one small interface (the track's clips and tempo in; the
  archive and the plug-in's news out), and everything the plug-in asks of
  the host in between (the recordings, the tempo map, archiving) the
  helper can answer itself, on the same computer with the same files. So
  Kalibre works out the track's layout (`AraLayout`: tempo, bars, each
  clip's file and where it plays) and sends it; the helper makes the
  document, reads the recordings and answers the plug-in there. Five
  requests on the control line instead of sixty calls and a line back; a
  plug-in analysing for a long time never holds Kalibre's thread, and a
  crash leaves Kalibre the last archive it was given. What's given up: the
  plug-in's content (Melodyne's notes) can't be read by Kalibre itself
  without a request added for it, which nothing in Kalibre needs yet.
  Found on the way, and fixed both ways: Kalibre joined an ARA plug-in to
  its document while it was ready to play, which ARA forbids; it's now
  stopped while it's joined, as it already was for a change of regions.
- The full design, the parity list (every feature above, how it's checked,
  its state) and what to do when it goes wrong:
  `docs/framework/plugins-apart.md`; the channel's own page,
  `docs/framework/apart-channel.md`.
