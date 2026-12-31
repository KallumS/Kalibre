# Plug-ins apart (stage 1)

**In one sentence:** each plug-in in a helper process of its own, so a
plug-in that crashes stops only its own sound, never Kalibre.

**Status:** built, layers 1 to 7 done (the channel; the helper and the
stand-in; its window; crashes; speed; Kalibre's own hosting; ARA). Nothing
changes in Kalibre until the switch is on, and it's off.
**Code:** `Source/Framework/Apart.*` (layer 1, the channel);
`Source/Engine/PluginApart.*` (the stand-in and the helper) and
`PluginApartWire.h` (what they write to each other);
`Source/Engine/PluginApartWindow.*` and `PluginApartWindowMac.mm` (its
window); `Source/Engine/PluginApartWorkgroup.*` (the Mac's audio workgroup);
`Source/Engine/AraHost.*` (ARA, layer 7); `Source/App/SwipeWatch.cpp` and
`KontaktDrop*` (swipes and drops passed to a helper) · **Tests:**
`Tests/App/TestApartPlugins.cpp`, `Tests/App/TestAra.cpp`,
`Tests/App/TestOwnHosting.cpp`, `Tests/Framework/TestApart.cpp` · **Decision:** 0192

## What it does

Today every plug-in runs inside Kalibre. When one crashes (Kontakt in
Builds 471 and 473, SINE in 489), Kalibre crashes with it, and whatever
wasn't saved is lost. Stage 1 moves each plug-in into a **helper**:
Kalibre's own program started again, as the plug-in scanner already is
(0047), holding just that plug-in.

Inside Kalibre, a **stand-in** takes the plug-in's place. To the rest of
Kalibre (the engine, the mixer, automation, the rack, the tests) it looks
like the plug-in itself. For each block of sound it passes the input to the
helper and the output back, through the [channel](apart-channel.md). If
the helper crashes, the stand-in goes silent, the message line says which
plug-in stopped, and **Load Again** starts a new helper with the plug-in's
last kept state. Kalibre carries on playing everything else.

## The layers

Each layer is built, tested and documented before the next:

| | Layer | State |
| --- | --- | --- |
| 1 | The channel: shared memory, doorbells, the helper process, numbered calls with deadlines ([apart-channel.md](apart-channel.md)) | Done, tested on the Mac; CI tests Windows and Linux |
| 2 | The helper and the stand-in: sound, MIDI, parameters, states, programs, latency, buses. Proved with Kalibre's built-in devices, so CI can test it: Kalibre Synth apart and together cancel, bit for bit, alone and in a whole song with heavy automation and modulation | Done, tested on the Mac; CI tests Windows and Linux |
| 3 | Its window: in the rack and in a window of its own, as now; the helper's window kept exactly over the place Kalibre shows it, on every system (below) | Done; tested on the Mac, pictures looked at; by hand with real plug-ins: to try |
| 4 | Crashes: the message line, Load Again, the helper's crash report naming the plug-in (below) | Done, tested on the Mac with a test device that crashes; CI tests Windows and Linux |
| 5 | Speed: helpers shared (by developer, or all together, as the musician chooses); the helper joining Kalibre's audio workgroup on the Mac; the parallel graph doing other work while a helper plays | Done, tested on the Mac (below): the graph's other work while helpers play, an automated block in one call, the waits that sleep, the Mac's audio workgroup. Sharing: the musician chose one helper each, for now (0192) |
| 6 | Kalibre's own VST3 and AU hosting, inside the helper, proved against JUCE's in the same helper ([vst3-host.md](vst3-host.md)) | Built: VST3 on every system, AU on the Mac; a test plug-in the build makes nulls through both hostings, in Kalibre and (VST3) in a helper, with the same states and windows; off unless `KALIBRE_OWN_HOSTING` at first, the only hosting since 0199 layer 7, piece 5c. By hand with real plug-ins: to try |
| 7 | ARA (Melodyne): its session in the helper, beside the plug-in; Kalibre sends the track's layout (below) | Built: the ARA test plug-in apart cancels against it in Kalibre, keeps the same archive and its news reaches Kalibre, and a crashed or hung helper isn't waited for; on CI (Mac, Windows); by hand with Melodyne: to try |

## ARA apart (layer 7)

An ARA plug-in (Melodyne) doesn't wait for sound to be played into it: it
reads the track's recordings itself and plays its regions back edited
(decision 0028, `AraHost.h`). Apart, its ARA session runs in its helper,
beside it:

- Kalibre works out what the plug-in's document should hold, as before, but
  as plain data (`AraLayout`: the tempo entries, the bars, and for each
  audio clip its file and where it plays), and sends it (`AraUpdate`) only
  when it changes, with the plug-in stopped (`Release`, then `Prepare`), as
  ARA asks.
- The helper makes the document with Kalibre's own ARA model (`AraModel.h`,
  since 0199 layer 7, piece 5c, step 8; written for Kalibre, 0201), as Kalibre does in
  its own process, joins the plug-in to it (stopped while it's joined),
  reads the recordings from the files itself, gives the tempo, and asks for
  the plug-in's news several times a second.
- Kalibre asks for the session's state (`AraState`: ready, the news
  counted) 20 times a second, and its archive (`AraArchive`) when saving,
  after a change of regions, and once a second at most while the plug-in
  has news. The last archive is kept in Kalibre: a save after the helper
  crashed keeps the edit.
- `AraStart` begins it (with the archive the song kept); `AraEnd` ends it,
  the plug-in stopped. A plug-in that doesn't offer ARA says so to
  `AraStart`, and is an ordinary effect, as in Kalibre.

## How it's put together (layer 2)

- **Where a plug-in is made.** `PluginManager::create`, the one place every
  plug-in is made, asks `PluginApart::rule()` first. If the rule says
  apart, it makes `PluginApart::create (ref, …)`: a stand-in, which
  starts a helper and asks it to open the plug-in. The stand-in is a
  plug-in of Kalibre's own (`kf::plugins::Plugin`, since 0199 layer 7,
  piece 5c), held in `OwnProcessor` as every other plug-in Kalibre hosts
  itself; everything after that (the graph, `TimedPlugin`'s automation,
  the mixer, the rack, saving) sees what it sees for those. Code that
  needs the stand-in itself finds it with `kfOf<PluginApart> (instance)`.
  Its window is the device's panel for its kind (`DeviceInstance::setPanel`,
  set on the first `create`; `OwnProcessor::setPanel` until 17 December),
  so it's opened as before.
- **What the helper plays** is an `apartplayed::Played`
  (`Source/Engine/PluginApartPlayed.h`): Kalibre's own device. Until 0199
  layer 7, piece 9, a test that started the helper could ask for JUCE's
  hosting of the plug-in, played by the test program's own JUCE player
  (`Tests/App/JucePlayed.h`, through `PluginApart::otherPlayedForTests`,
  its window through `apartwindow::Host::open (opener, …)`); Kalibre itself
  has had none since piece 5c, step 7, and wrote the same bytes on the wire
  either way.
- **Its sets of channels** go over by count: Kalibre's side gives each
  set the plug-in's own arrangement for that many channels when it has one
  (as it made the set, or as it was at first), and the helper otherwise
  takes JUCE's usual one (mono, stereo, else discrete), as Kalibre's own
  processors are given. A layout set is passed on when Kalibre sets the
  sets (`kf::audio::Processor::busesChanged`); asked about first, the
  plug-in's own answer. Renaming a program isn't passed on any more:
  Kalibre's plug-ins, hosted in or apart, keep no renames (nothing asks).
- **The helper** is Kalibre's own program run again with
  `--kalibre-plugin`. Every program that can make plug-ins hands that flag
  to `PluginApart::runHelper` first in its `main` (Kalibre, KalibreAppTests,
  KalibreBench). It makes the plug-in with its own `PluginManager`, from
  the same plug-in list, so built-in devices, CLAP and blocked plug-ins
  behave as in Kalibre. It never puts anything apart itself.
- **Two lines** (`kf::apart`), each its own memory and doorbells, so the
  sound and the rest never wait for each other:
  - *Sound*: one call per block. Kalibre writes the block's samples, its
    MIDI, where the song is (the play head) and its parameter changes; the
    helper plays the block in place, on a real-time thread of its own, and
    writes back the samples, the MIDI the plug-in made and its latency.
    A block longer than 4096 samples goes in parts.
  - *Control*: opening, preparing, states, programs, a value's words, the
    buses' layout. A request or answer bigger than 4 MB (a Kontakt state
    can be 7 MB) goes in parts. The helper runs each on its message
    thread, as plug-ins expect.
- **Parameters.** The stand-in has a parameter for each of the plug-in's,
  with its name, steps and words. Their values are mirrored in the sound
  line's memory: a value Kalibre sets is applied by the helper before the
  next block, then read back as the plug-in has it (rounded to its steps).
  They're also taken before its settings are read or replaced, a program is
  chosen or its window opens, as nothing may be playing (`takeKalibresSets`).
  The plug-in's own changes and gestures (a knob turned in its window)
  are told to Kalibre's listeners after the block they happened in, so
  automation writing and Last Touched work as before.
- **Late and gone.** The audio thread waits for an answer until the
  block's own length has passed (offline, a minute). Past it, the block is
  silence and counted (`lateBlocks()`). If the helper has gone, the
  stand-in is silent from then on, every control call answers at once
  ("its helper has gone"), and `PluginApart::onGone` is called on the
  message thread (layer 4 shows it to the musician).
- **The wire** (`PluginApartWire.h`): the layout of both lines' memory,
  plain numbers only, nothing that allocates. The stand-in and the helper
  are in one file, `PluginApart.cpp`, so what one writes and the other
  reads can't drift apart.

## Its window (layer 3)

A program's window can't be put inside another program's on the Mac, so
the helper shows the plug-in's own window in a **frameless window of its
own, kept exactly over the place Kalibre shows it**: the rack's panel, or
a window of its own. The same on Windows and Linux, so it behaves alike
everywhere (decision 0192 had child windows there; see its "Layer 3 as
built").

- **Kalibre's side** (the stand-in's editor, `PluginApartEditor`) is the
  plug-in's size, can be resized as the plug-in can, and has its limits.
  The rack fits and places it as any plug-in. About 60 times a second it
  writes where it's shown into the sound line's memory: the part of it
  showing (cut to the rack), the plug-in's top left in that, how much it's
  shrunk, and Kalibre's window. Never a call: Kalibre's window never waits
  for a helper.
- **The helper's side** reads that 60 times a second and moves its window
  there. Its window is a bare window of Kalibre's own (`kf::ui::MacWindow`,
  `WindowsWindow` or `LinuxWindow` with `Options::bare`, since 0199 layer 7,
  piece 6), holding the device's panel straight, shrunk by a transform and
  cut by the window as the rack's is (`View::setTransform`,
  `Hosted::cutTo`), so the plug-in is shrunk and cut exactly as it is in
  Kalibre (0058). (The tests' JUCE editor was the tests' to hold,
  `JuceEditorShown` in `Tests/App/JucePlayed.h`, through
  `apartwindow::Host::Other`, until JUCE went: placed, not shrunk.)
  - **Mac:** an `NSPanel` that doesn't make the helper the active app when
    clicked (Kalibre's menus stay), but takes the plug-in's typing. It's
    kept just over Kalibre's window (`orderWindow:relativeTo:`), so
    Kalibre's other windows and other apps cover it as they cover
    Kalibre's. A click in Kalibre, or Kalibre coming forward, puts it back
    over. Hidden when Kalibre's window is minimised or on another Space.
  - **Windows:** a popup tool window (no frame, not in the taskbar, as
    JUCE's with no flags) owned by Kalibre's: always over it, minimised
    with it.
  - **Linux:** a window with no frame (Motif's hints), not in the taskbar,
    of JUCE's type for it, transient for Kalibre's.
- **Where Kalibre shows it**: in the rack the device's window is a view
  in the panel's clip, shrunk by a transform; the stand-in's editor asks
  Kalibre's window the part of it that shows and how much it's shrunk
  (`Window::shownOf`) and writes those, as the rack's JUCE clip told it
  before.
- **Keys** the plug-in doesn't use go back to Kalibre's window: Space
  plays, as when the plug-in is in Kalibre.
- **Sizes:** a plug-in resizing itself is told to Kalibre, which fits it
  again; the rack asking a plug-in for a size gets the size it took.
- **Its picture** for the browser (0138) is taken by the helper, since
  Kalibre can't read another program's window from the screen.

## Crashes (layer 4)

A plug-in that crashes in its helper stops only itself:

- **Heard at once.** The block it crashed in, and every one after, is
  silence; nothing waits for a deadline (layer 1).
- **Its report.** Kalibre names a file for each helper as it starts it,
  `Crash Reports/Kalibre Plug-in Crash <when> <n> <plug-in>.txt`, beside
  Kalibre's own (0073), and hands it over (`--crash-report`). The helper's
  crash handler (`crash::installForHelper`) writes there: what went wrong
  and `In the plug-in: <name> (it played apart…)`, the name set as it opens
  it (`crashcontext::helperPlugin`), so a crash in any of its threads names
  it. "Plug-in Crash" isn't "Kalibre Crash", so the next start doesn't say
  Kalibre quit; and macOS's own report of the helper (its parent is
  Kalibre) isn't brought in as Kalibre's (0140).
- **The message line** (`Controller::pluginStopped`): "Crash Test on Drums
  stopped: a bad memory access. Kalibre went on; it's silent until it's
  loaded again, with its settings as last kept", a warning, with **Load
  Again** beside it (Load Them Again when several have stopped). Why comes
  from the report, or how the helper ended (`whyGone`: "it was ended",
  "it ended by itself (with N)", "it stopped answering").
- **Its settings are kept.** The stand-in keeps the last state Kalibre had
  from it or gave it, and gives that once its helper has gone, so a save or
  the autosave after a crash keeps the plug-in's settings (before, a gone
  stand-in gave an empty state, which overwrote them). An empty state never
  overwrites the song's (`Engine::stateOf`).
- **Load Again** (`Controller::loadPluginsAgain`): the engine makes it
  afresh from the song's state (`Engine::remake`), a new helper and a new
  stand-in, so the rack and its window pick it up as any new plug-in; then
  the knobs turned since the state was kept are set again
  (`changedSinceKept`), all but those moved in the second before it went,
  which may be what crashed it. Not an undo step: nothing in the song
  changed.

## Speed (layer 5)

KalibreBench plays the same songs with every Kalibre Synth apart
(`audio.apart.*`, `automated.apart.*`), with how many blocks were late and
each helper's memory. Timing one call's parts on the musician's Mac
(64 tracks, 64-sample blocks) showed where its time goes: about 32 us for
the helper to wake, 9 us playing, 22 us for the answer to wake Kalibre.
Most of a call is waiting, so layer 5 fills the waiting:

- **Other work while a helper plays.** A call waiting for its answer runs
  `kf::apart::whileWaiting` first: Kalibre's graph sets it, for each of its
  threads, to start the next part of the song that's ready. That may be
  another helper's call, which waits in turn, up to 16 deep. So helpers
  side by side play at once, even on one thread, and each thread collects
  their answers as they come. Nothing changes where no helper is involved.
  A plug-in's CPU meter leaves out the time it lent (`kf::apart::lentMicros`),
  and the crash report's plug-in is put back after a part run inside it.
- **An automated block in one call.** Kalibre plays a block with
  automation in pieces, cut every 16 samples along a ramp (0089). A
  plug-in apart was one call a piece: 16 round trips a block. It now gets
  the block in one call with where each piece starts and what changes
  there, and its helper cuts the block in the same places: the sound is
  the same, bit for bit.
- **Waits that sleep.** The Mac's wait counted whole milliseconds and
  Windows' its timer's tick (up to 16 ms), so a waiting thread spent the
  last of each call looking again: a core kept busy that the helpers
  needed. The Mac now waits on a kqueue, timed to the microsecond, and
  Windows on a high-resolution timer ([the channel](apart-channel.md)).
- **The Mac's audio workgroup.** Kalibre's audio threads are in its audio
  device's workgroup (0078), so macOS runs them on fast cores to the
  device's deadline. A workgroup belongs to one process, so Kalibre hands
  it to each helper: it offers it under a name of its own (a Mach service,
  `com.kalibre.apart.workgroup.<pid>`, found through the bootstrap server,
  as Chrome hands ports to its helpers), Prepare tells the helper the name,
  and the helper asks, then its playing thread joins before each block.
  Kalibre's workgroup is that of JUCE's private device for its process
  (`_JucePrivateAggregateDevice_<pid>`), or else of the device the engine
  started. Asked for again when the device changes. Tested by joining the
  default output's workgroup (nothing plays in tests); its benefit shows
  only when Kalibre plays: to try by hand.

Measured on the musician's Mac (M1, 8 cores; Release; quiet), every synth
apart, the load (a block's time over its length):

| | In Kalibre | Apart, before | Apart, now |
| --- | ---: | ---: | ---: |
| 16 tracks, 64 samples | 2.8% | 23.5% | 25.9% |
| 64 tracks, 64 samples | 12.3% | 87.0% | 85.1% |
| 64 tracks, 512 samples | 9.8% | 20.8% | 17.2% |
| 128 tracks, 128 samples, heavy automation | 59.9% | 165.0%, 224 blocks late | **124.8%, none late** |

Each helper holds about 25 MB. What's left at small blocks is the Mac
waking 64 processes 750 times a second; overlapping can't lessen that,
only fewer helpers could, by sharing them. The musician chose **one
helper each, for now** (0192): sharing would save the 25 MB but little
time, as each plug-in would still have a playing thread of its own to
wake, and one plug-in crashing would stop every other in its helper.
Everything apart is the heaviest case: the switch is meant for the
plug-ins that crash.

**12 December: where the rest goes, and how low it can go.** A profile of
64 synths apart at 64 samples: Kalibre's four audio threads spend about
two thirds of their time in the system's wake call. Each ring wakes a
real-time helper, and the waker waits while it's scheduled. Two changes,
both kept:

- **A side is rung only when it's asleep** (`Header::helperAsleep`,
  `kalibreAsleep`; the header's version 2): it says so, then looks once
  more, so no call is missed. A helper's answer rings Kalibre only if
  Kalibre has gone to sleep, which while it lends its wait it hasn't.
- **On the Mac (14.4 on) the helper sleeps on the call's number itself**
  (`os_sync_wait_on_address`), woken in ~8 us where a socket's ring took
  ~11 (a socket, not a pipe, so a ring to a crashed helper can't end Kalibre).
  The doorbell stays, so each side still learns at once when the other
  has gone. A helper learns Kalibre has gone within 0.1 s.
- KalibreBench plays its blocks on a real-time thread, as the sound card's
  is (it played on an ordinary one).

Measured on the musician's Mac (M1, 8 cores, Release; `KalibreBench out --apart`):

| | In Kalibre | Apart, 11 Dec | Apart, now |
| --- | ---: | ---: | ---: |
| 16 tracks, 64 samples | 2.4% | 21.8% | 20.4% |
| 64 tracks, 64 samples | 8.3% | 80.8% | 76.7% |
| 64 tracks, 128 samples | 7.9% | 43.9% | 41.9% |
| 64 tracks, 512 samples | 7.4% | 15.8% | 15.6% |

**The floor**, measured apart from Kalibre (64 real-time processes, each
woken by its own number in shared memory, as Kalibre's helpers are): all
64 woken and answered in about 190 us, 14% of a 64-sample block; woken by
one call for all, 186 us. So of the 77%, about 14% is what a helper per
plug-in must cost on this Mac, and the rest is Kalibre's own way of
waiting: each ring is made inside the part of the graph that's ready,
nested up to 16 deep, waits that sleep and wake, and graph threads that
park and are woken. **The next step** (stage 1's open speed item): at the
block's start, ring every plug-in apart whose inputs are already there
(instruments, fed only MIDI) at once, from one thread, and collect their
answers when the graph reaches them: "ring early, collect late". The
musician's measure, "no more than a few percent higher", is met at 512
samples for real plug-ins (they take far longer than Kalibre Synth's ~2 us
a block, so the waking is a small part); at 64 samples with 64 cheap
synths it isn't yet.

## Switches and settings

- **`KALIBRE_PLUGINS_APART`**: `none` (the default: every plug-in in
  Kalibre, as now) or `all`: every plug-in from a file (VST3, AU, CLAP,
  LV2, LADSPA) apart, ARA ones too (layer 7). Kalibre's own devices stay
  in Kalibre. Tests set `PluginApart::rule()` themselves.
- `KALIBRE_JUCE_HOSTING` is gone (0199 layer 7, piece 5c), and JUCE with it
  (piece 9). Each helper is still told which hosting to use when it opens
  its plug-in: always Kalibre's now (a test could ask for JUCE's to compare
  with until piece 9, [vst3-host.md](vst3-host.md)).
- **`PluginApart::deadlineMicros`**: 0 (the block's length) unless a test
  sets it; the null tests set it long so a busy CI machine is never late.
- Later, **Run Apart** for each plug-in in the Plug-in Manager. Helpers
  aren't shared: one each (0192); sharing stays a later option.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/ara/`, `Tests/App/References/hosting/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

Every feature that goes through a plug-in, how it will be checked, and its
state. The switch's default changes only when every row passes on all
three systems (the parity aim, [README.md](README.md)).

Every "passes" in the Apart column is proved by a phase cancellation test:
the same thing played JUCE's way and apart, one turned upside down and
added to the other at 64 bits, leaves exact silence (the README's
"Proving parity").

| Feature | Checked by | In Kalibre (JUCE's way) | Apart |
| --- | --- | --- | --- |
| Loading a plug-in, its error when it can't | app tests (`TestPlugins.cpp`), both ways; a VST3 that isn't there, its words both ways ("says why in the same words") | passes | Kalibre's devices pass; the error words: test on CI |
| Sound in and out, bit for bit | phase cancellation, Kalibre Synth apart against JUCE's way (`TestApartPlugins.cpp`, "cancels bit for bit") | passes | passes (Mac) |
| A whole song, heavy automation and modulation, through the engine | phase cancellation: 4 synth tracks, 6 lanes and 2 LFOs each, rendered both ways ("a whole song") | passes | passes (Mac) |
| MIDI in, and the MIDI a plug-in sends (Riffer, ScaleView) | phase cancellation and the MIDI out event for event, Arp Test ("test devices") | passes | passes (Mac) |
| Parameters: automation, modulators (0148), last touched (0024), MIDI learn | the song's lanes and LFOs; Parameter Gain Test; names, steps and words ("parameters"); Kalibre Synth's Cutoff turned through the Controller, learned and moved by CC 74 ("last touched and MIDI learn") | passes | automation and modulators pass (Mac); last touched, MIDI learn: test on CI |
| A plug-in's own knob turned, written as automation | Kalibre Test Plugin turns Width at its top note: the values and gestures Kalibre's listeners hear, both ways ("a knob the plug-in turns itself") | passes | test on CI |
| States saved and restored, versions (0050), presets | a state given apart, read back, against JUCE's way ("parameters"); by hand: a song with Kontakt and SINE saved and opened | passes | Kalibre Synth passes (Mac); by hand: not yet |
| Programs | Kalibre Test Plugin's programs: the list, the one chosen, renamed, its latency and sound after a change, its state ("programs") | passes | test on CI |
| Latency and its compensation (0086) | Latency Test, 300 samples: told, and nulls ("test devices") | passes | passes (Mac) |
| Sidechains, several outputs | Sidechain Test and Multi-Out Test, their second bus turned on, null ("test devices") | passes | passes (Mac) |
| Its window in the rack, fitted (0056, 0058), in its own window, closed in place (0186) | "its own window": placed, followed, cut and shrunk, hidden and shown, sized as in Kalibre, closed; pictures looked at; by hand with real plug-ins on the Mac, Windows and Linux | passes | passes (Mac test); by hand: to try |
| Typing in a plug-in's window; Space still plays | keys it doesn't use passed back to Kalibre | passes | built; no test yet; by hand: to try |
| Plug-in pictures (0138) | the helper's picture of its window ("its own window"; "own hosting, VST3: apart", both hostings); Take Pictures, asking the helper on the Mac and Windows, reading the screen on Linux ("Take Pictures opens each plug-in") | passes | passes (Mac); Take Pictures: passes (Mac), test on CI; the helper's own picture on Linux: not yet, on CI's Xvfb it is of Kalibre's window behind the helper's, with either hosting |
| A plug-in turned off isn't loaded, and says so | "turned off by hand": asked in Kalibre before any helper | passes | test on CI (this Mac's scan of Apple's Audio Units outlasts the test) |
| Kontakt's .nki drop (0182, 0190) | Kalibre Test Plugin takes a dropped file into its state: dropped on its window in Kalibre and apart ("a file dropped", the Mac); by hand with Kontakt | passes | the helper drops it on the plug-in's own view (`DropFile`); test on CI; Kontakt by hand: to try |
| Two-finger swipes sideways over a plug-in move the rack | the helper watches its own window's swipes as Kalibre does (the Mac's events; elsewhere its wheel) and passes them on; Kalibre gives them to the rack's watch ("a sideways swipe") | passes | Kalibre's side: test on CI; the swipe itself by hand: to try |
| Freeze, export, offline rendering | a whole song rendered both ways ("a whole song"); one track frozen both ways ("freezing a track") | passes | the song passes (Mac); freezing: test on CI |
| ARA (Melodyne) | Kalibre ARA Test Plugin apart against in Kalibre: sound cancelled, the same archive both ways, its news reaching Kalibre ("ARA apart", `TestAra.cpp`); by hand with Melodyne on the Mac | passes | built (layer 7); test: on CI; Melodyne by hand: to try |
| CLAP plug-ins (Kalibre's own hosting, 0021) | app tests, both ways | passes | not yet |
| A helper that crashes | silence at once, never a hang; every call answers at once ("a helper that goes") | Kalibre crashes | passes (Mac) |
| A crash told, its report, its settings kept, Load Again | Crash Test, a device that crashes when asked: the message line, the report, a save after it, Load Again with the knob turned since ("a plug-in that crashes") | Kalibre crashes; the next start says so | passes (Mac) |
| Speed: the load of N plug-ins | KalibreBench both ways (`audio.apart.*`); helpers beside each other play at once ("beside each other"); an automated block is one call ("in one call") | measured | measured: slower at small blocks (Speed, above) |
| Memory per plug-in | KalibreBench both ways (`*.helperMB`) | measured | about 25 MB a helper |

## When it goes wrong

The [channel's page](apart-channel.md) covers late blocks, helpers that
have gone and helpers left running.

| What's seen | Why | Look at |
| --- | --- | --- |
| A plug-in stopped, and the message line says why | Its helper crashed or ended (layer 4) | Help > Show Crash Reports: "Kalibre Plug-in Crash … <plug-in>.txt", its stack |
| Load Again brings it back, and it stops again at once | The plug-in crashes on its settings, or on a knob set again since | Load it from the browser afresh; its report; the knobs carried are only those moved more than a second before it went |
| A plug-in apart crackles at small blocks where it doesn't in Kalibre | Its helper's playing thread isn't in Kalibre's audio workgroup (Mac), or there are many helpers to wake (Speed, above) | A test's `inWorkgroup()`; Console for `bootstrap_check_in`/`look_up` failures; fewer plug-ins apart |
| A plug-in stopped, "it stopped answering" | Its helper is alive but doesn't answer: hung, not crashed | Activity Monitor: the "Kalibre" process using the CPU; Load Again ends it and starts another |

| A plug-in won't load apart: "its helper has gone (its helper ended with N)" | The helper ended while opening it. N is its exit code, or minus the signal that ended it (−11: a crash, −9: ended) | Run the program by hand with `--kalibre-plugin`? It needs the handles, so instead: the plug-in in Kalibre with the switch off; the helper's crash report |
| "its helper ended with 0" at once, before opening anything | The helper's message loop returned (AppKit's `[NSApp run]` does in a program with no app around it) | `runHelper` runs the loop in steps (`runDispatchLoopUntil`): found while building layer 2 |
| A parameter reads back what was set, not the plug-in's step | Until the next block, or its settings are read: the helper reads it back as the plug-in has it after applying it | A block played since? |
| A sidechain or second output can't be turned on apart | The layout is asked of the plug-in itself (`CheckLayout`, `SetLayout`) | The helper's answer; the plug-in with the switch off |
| A plug-in's window apart is in the wrong place, or stays when it shouldn't | Where Kalibre last wrote, against where the helper last showed it (`wire::Window`'s `placed`/`shown`, `shownX`…) | Run "its own window" with `KALIBRE_APART_LOOK=10000` to watch it, `KALIBRE_APART_PICTURES=<folder>` for the helper's pictures |
| Its window lags a moment behind Kalibre's window while that's dragged | It follows 60 times a second, and the Mac may tell Kalibre of a move only when it ends | By hand; expected with the window over Kalibre's (layer 3) |
| Kalibre's own window covers the plug-in after a click | The helper didn't hear the click (`raise`) | `Editor::Clicks`, `placePanel`'s reorder |
| A cancellation test fails its control (JUCE's way twice) | The song itself isn't the same each time: Kalibre Synth's Noise is seeded from the clock | Not the framework: leave noise out of null tests |

## Measures

- 30 December 2026: Kalibre's own parameter sets taken before the
  plug-in's settings are read or replaced too (1.1.10): CI's run with every
  plug-in apart had failed on it, and on three tests that counted a
  plug-in's windows in Kalibre's process, not its helper's. Those are now
  always played in Kalibre, and each has its like for a helper, told what
  its windows do through a file (`KALIBRE_TEST_TELL`, `ToldByHelpers` in
  `Tests/App/TestOwnHosting.cpp`). A window kept instead of closed
  (`KeptViews`) is kept in a helper as in Kalibre.
The channel's round trip, measured on the musician's Mac: 29 us for most
blocks, 114 us at the slowest, with real-time threads
([apart-channel.md](apart-channel.md)). KalibreBench's "apart" measures:
Speed (layer 5), above.

## History

- 18 December 2026 (0199 layer 7, piece 6, steps 5b and 5c): Kalibre's
  side tells the helper the part showing and the scale from Kalibre's own
  window (`Window::shownOf`), the rack no longer a JUCE clip; the helper's
  window a bare window of Kalibre's own on each system (`Options::bare`,
  held to JUCE's peer's styles and X properties, and on the Mac to the
  panel it made itself), the device's panel held straight in it, keys
  passed back as Kalibre's own keys.
- 11 December 2026: designed (0192); layer 1, the channel, made and
  tested. Layer 2, the helper and the stand-in, made; Kalibre Synth, a
  whole automated song and five test devices null against JUCE's way.
  Layer 3, its window, made; tested on the Mac with Kalibre Synth's
  panel, and its pictures looked at. Layer 4, crashes: the message line,
  Load Again, the helper's report; a save after a crash no longer loses
  the plug-in's settings. Layer 5 begun: KalibreBench's apart measures; the graph
  does other work while helpers play; an automated block is one call; the
  Mac's and Windows' waits sleep; a helper's playing thread joins Kalibre's
  audio workgroup on the Mac. Layer 5 done: one helper each, the
  musician's choice. Layer 6: Kalibre's own VST3 and AU hosting
  ([vst3-host.md](vst3-host.md)), proved with a test plug-in the build
  makes, in Kalibre and in a helper; off unless asked.
- 12 December 2026: layer 7, ARA apart: the session in the helper, the
  layout sent from Kalibre. The parity list's "not yet"s tested both ways
  (freeze, load errors, programs, a plug-in's own knob, last touched and
  MIDI learn, drops, swipes). Rings only to a side asleep. From an audit
  of layers 1 to 7: a control call after a late one waits for that answer
  (it landed over the next request); a hung ARA helper no longer holds
  Kalibre's window; Load Again keeps an ARA plug-in's last edit; the
  helper stops playing before its plug-in is released or joined to ARA.
- 16 December 2026: the stand-in a plug-in of Kalibre's own (0199 layer 7,
  piece 5c, step 4's second part), held in `OwnProcessor`; its buffers,
  MIDI, play head, parameters (no JUCE category), states and sets of
  channels Kalibre's own. The tests find it with `kfOf` and play it
  through its holder (an API move).
- 18 December 2026: JUCE's player for a helper (`JucePlayed`), its info and
  layouts in JUCE's types and its window's opener moved out of Kalibre into
  the test program (`Tests/App/JucePlayed.h`), behind
  `PluginApart::otherPlayedForTests` (0199 layer 7, piece 5c, step 7).
