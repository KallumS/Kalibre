# Plug-ins apart (stage 1)

**In one sentence:** each plug-in in a helper process of its own, so a
plug-in that crashes stops only its own sound, never Kalibre.

**Status:** being built, layers 1 to 5 of 7 done (the channel; the helper
and the stand-in; its window; crashes; speed). Nothing changes in Kalibre until the switch
is on, and it's off.
**Code:** `Source/Framework/Apart.*` (layer 1, the channel);
`Source/Engine/PluginApart.*` (the stand-in and the helper) and
`PluginApartWire.h` (what they write to each other);
`Source/Engine/PluginApartWindow.*` and `PluginApartWindowMac.mm` (its
window); `Source/Engine/PluginApartWorkgroup.*` (the Mac's audio workgroup) · **Tests:**
`Tests/App/TestApartPlugins.cpp` · **Decision:** 0192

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
| 6 | Kalibre's own VST3 and AU hosting, inside the helper, proved against JUCE's in the same helper ([vst3-host.md](vst3-host.md)) | Built: VST3 on every system, AU on the Mac; a test plug-in the build makes nulls through both hostings, in Kalibre and (VST3) in a helper, with the same states and windows; off unless `KALIBRE_OWN_HOSTING`. By hand with real plug-ins: to try |
| 7 | ARA (Melodyne), through the ARA SDK's own IPC | |

## How it's put together (layer 2)

- **Where a plug-in is made.** `PluginManager::create`, the one place every
  plug-in is made, asks `PluginApart::rule()` first. If the rule says
  apart, it returns `PluginApart::create (ref, …)`: a stand-in, which
  starts a helper and asks it to open the plug-in. Everything after that
  (the graph, `TimedPlugin`'s automation, the mixer, the rack, saving)
  sees an ordinary `juce::AudioPluginInstance`.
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
  there. Inside, it uses the rack's own `PluginClip`, so the plug-in is
  shrunk and cut exactly as it is in Kalibre (0058).
  - **Mac:** an `NSPanel` that doesn't make the helper the active app when
    clicked (Kalibre's menus stay), but takes the plug-in's typing. It's
    kept just over Kalibre's window (`orderWindow:relativeTo:`), so
    Kalibre's other windows and other apps cover it as they cover
    Kalibre's. A click in Kalibre, or Kalibre coming forward, puts it back
    over. Hidden when Kalibre's window is minimised or on another Space.
  - **Windows:** a window owned by Kalibre's: always over it, minimised
    with it.
  - **Linux:** a window transient for Kalibre's.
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

## Switches and settings

- **`KALIBRE_PLUGINS_APART`**: `none` (the default: every plug-in in
  Kalibre, as now) or `all`: every plug-in from a file (VST3, AU, CLAP,
  LV2, LADSPA) apart, except ARA ones (layer 7). Kalibre's own devices stay
  in Kalibre. Tests set `PluginApart::rule()` themselves.
- **`KALIBRE_OWN_HOSTING`** (`vst3`, `au`): Kalibre's own hosting
  (layer 6, [vst3-host.md](vst3-host.md)), in Kalibre and in each helper,
  which is told the choice when it opens its plug-in.
- **`PluginApart::deadlineMicros`**: 0 (the block's length) unless a test
  sets it; the null tests set it long so a busy CI machine is never late.
- Later, **Run Apart** for each plug-in in the Plug-in Manager. Helpers
  aren't shared: one each (0192); sharing stays a later option.

## Parity with JUCE

Every feature that goes through a plug-in, how it will be checked, and its
state. The switch's default changes only when every row passes on all
three systems (the parity aim, [README.md](README.md)).

Every "passes" in the Apart column is proved by a phase cancellation test:
the same thing played JUCE's way and apart, one turned upside down and
added to the other at 64 bits, leaves exact silence (the README's
"Proving parity").

| Feature | Checked by | In Kalibre (JUCE's way) | Apart |
| --- | --- | --- | --- |
| Loading a plug-in, its error when it can't | app tests (`TestPlugins.cpp`), both ways | passes | Kalibre's devices pass; the error words, both ways on CI: not yet |
| Sound in and out, bit for bit | phase cancellation, Kalibre Synth apart against JUCE's way (`TestApartPlugins.cpp`, "cancels bit for bit") | passes | passes (Mac) |
| A whole song, heavy automation and modulation, through the engine | phase cancellation: 4 synth tracks, 6 lanes and 2 LFOs each, rendered both ways ("a whole song") | passes | passes (Mac) |
| MIDI in, and the MIDI a plug-in sends (Riffer, ScaleView) | phase cancellation and the MIDI out event for event, Arp Test ("test devices") | passes | passes (Mac) |
| Parameters: automation, modulators (0148), last touched (0024), MIDI learn | the song's lanes and LFOs; Parameter Gain Test; names, steps and words ("parameters") | passes | automation and modulators pass (Mac); last touched, MIDI learn: not yet |
| A plug-in's own knob turned, written as automation | its changes and gestures told to Kalibre's listeners after each block | passes | built; test with its window (layer 3) |
| States saved and restored, versions (0050), presets | a state given apart, read back, against JUCE's way ("parameters"); by hand: a song with Kontakt and SINE saved and opened | passes | Kalibre Synth passes (Mac); by hand: not yet |
| Programs | built (set, rename); no test device has programs yet | passes | not yet |
| Latency and its compensation (0086) | Latency Test, 300 samples: told, and nulls ("test devices") | passes | passes (Mac) |
| Sidechains, several outputs | Sidechain Test and Multi-Out Test, their second bus turned on, null ("test devices") | passes | passes (Mac) |
| Its window in the rack, fitted (0056, 0058), in its own window, closed in place (0186) | "its own window": placed, followed, cut and shrunk, hidden and shown, sized as in Kalibre, closed; pictures looked at; by hand with real plug-ins on the Mac, Windows and Linux | passes | passes (Mac test); by hand: to try |
| Typing in a plug-in's window; Space still plays | keys it doesn't use passed back to Kalibre | passes | built; by hand: to try |
| Plug-in pictures (0138) | the helper's picture of its window ("its own window") | passes | passes (Mac) |
| Kontakt's .nki drop (0182, 0190) | by hand on the Mac | passes | not yet: the drop lands on Kalibre's side |
| Two-finger swipes sideways over a plug-in move the rack | Kalibre watches its own events only | passes | not yet |
| Freeze, export, offline rendering | app tests, both ways | passes | not yet |
| ARA (Melodyne) | by hand on the Mac | passes | not yet (layer 7) |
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
| A parameter reads back what was set, not the plug-in's step | Until the next block: the helper reads it back as the plug-in has it after applying it | A block played since? |
| A sidechain or second output can't be turned on apart | The layout is asked of the plug-in itself (`CheckLayout`, `SetLayout`) | The helper's answer; the plug-in with the switch off |
| A plug-in's window apart is in the wrong place, or stays when it shouldn't | Where Kalibre last wrote, against where the helper last showed it (`wire::Window`'s `placed`/`shown`, `shownX`…) | Run "its own window" with `KALIBRE_APART_LOOK=10000` to watch it, `KALIBRE_APART_PICTURES=<folder>` for the helper's pictures |
| Its window lags a moment behind Kalibre's window while that's dragged | It follows 60 times a second, and the Mac may tell Kalibre of a move only when it ends | By hand; expected with the window over Kalibre's (layer 3) |
| Kalibre's own window covers the plug-in after a click | The helper didn't hear the click (`raise`) | `Editor::Clicks`, `placePanel`'s reorder |
| A cancellation test fails its control (JUCE's way twice) | The song itself isn't the same each time: Kalibre Synth's Noise is seeded from the clock | Not the framework: leave noise out of null tests |

## Measures

The channel's round trip, measured on the musician's Mac: 29 us for most
blocks, 114 us at the slowest, with real-time threads
([apart-channel.md](apart-channel.md)). KalibreBench's "apart" measures:
Speed (layer 5), above.

## History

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
