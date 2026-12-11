# Plug-ins apart (stage 1)

**In one sentence:** each plug-in in a helper process of its own, so a
plug-in that crashes stops only its own sound, never Kalibre.

**Status:** being built, layers 1 and 2 of 7 done (the channel; the helper
and the stand-in). Nothing changes in Kalibre until the switch is on, and
it's off.
**Code:** `Source/Framework/Apart.*` (layer 1, the channel);
`Source/Engine/PluginApart.*` (the stand-in and the helper) and
`PluginApartWire.h` (what they write to each other) · **Tests:**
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
| 3 | Windows: the plug-in's window in the rack and in its own window, as now. Windows: a child window across processes; Linux: reparented; Mac: the helper's window kept exactly over the rack's space. Judged by hand on the Mac | |
| 4 | Crashes: the message line, Load Again, the helper's crash report naming the plug-in | |
| 5 | Speed: helpers shared (by developer, or all together, as the musician chooses); the helper joining Kalibre's audio workgroup on the Mac; the parallel graph doing other work while a helper plays | |
| 6 | Kalibre's own VST3 and AU hosting, inside the helper, proved against JUCE's in the same helper | |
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

## Switches and settings

- **`KALIBRE_PLUGINS_APART`**: `none` (the default: every plug-in in
  Kalibre, as now) or `all`: every plug-in from a file (VST3, AU, CLAP,
  LV2, LADSPA) apart, except ARA ones (layer 7). Kalibre's own devices stay
  in Kalibre. Tests set `PluginApart::rule()` themselves.
- **`PluginApart::deadlineMicros`**: 0 (the block's length) unless a test
  sets it; the null tests set it long so a busy CI machine is never late.
- Later, **Run Apart** for each plug-in in the Plug-in Manager, and how
  helpers are shared.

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
| Its window in the rack, fitted (0056, 0058), in its own window, closed in place (0186) | by hand on the Mac, Windows and Linux | passes | not yet |
| Kontakt's .nki drop (0182, 0190), plug-in pictures (0138) | by hand on the Mac | passes | not yet |
| Freeze, export, offline rendering | app tests, both ways | passes | not yet |
| ARA (Melodyne) | by hand on the Mac | passes | not yet (layer 7) |
| CLAP plug-ins (Kalibre's own hosting, 0021) | app tests, both ways | passes | not yet |
| A helper that crashes | silence at once, never a hang; every call answers at once ("a helper that goes") | Kalibre crashes | passes (Mac): what the musician sees, layer 4 |
| Speed: the load of N plug-ins | KalibreBench both ways | measured | not yet |
| Memory per plug-in | KalibreBench both ways | measured | not yet |

## When it goes wrong

The [channel's page](apart-channel.md) covers late blocks, helpers that
have gone and helpers left running.

| What's seen | Why | Look at |
| --- | --- | --- |
| A plug-in won't load apart: "its helper has gone (its helper ended with N)" | The helper ended while opening it. N is its exit code, or minus the signal that ended it (−11: a crash, −9: ended) | Run the program by hand with `--kalibre-plugin`? It needs the handles, so instead: the plug-in in Kalibre with the switch off; the helper's crash report |
| "its helper ended with 0" at once, before opening anything | The helper's message loop returned (AppKit's `[NSApp run]` does in a program with no app around it) | `runHelper` runs the loop in steps (`runDispatchLoopUntil`): found while building layer 2 |
| A parameter reads back what was set, not the plug-in's step | Until the next block: the helper reads it back as the plug-in has it after applying it | A block played since? |
| A sidechain or second output can't be turned on apart | The layout is asked of the plug-in itself (`CheckLayout`, `SetLayout`) | The helper's answer; the plug-in with the switch off |
| A cancellation test fails its control (JUCE's way twice) | The song itself isn't the same each time: Kalibre Synth's Noise is seeded from the clock | Not the framework: leave noise out of null tests |

## Measures

The channel's round trip, measured on the musician's Mac: 29 us for most
blocks, 114 us at the slowest, with real-time threads
([apart-channel.md](apart-channel.md)). Layer 2 is measured for
correctness only (the null tests); KalibreBench's "apart" measures come
with layer 5, the speed layer.

## History

- 11 December 2026: designed (0192); layer 1, the channel, made and
  tested. Layer 2, the helper and the stand-in, made; Kalibre Synth, a
  whole automated song and five test devices null against JUCE's way.
