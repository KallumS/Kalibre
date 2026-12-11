# Plug-ins apart (stage 1)

**In one sentence:** each plug-in in a helper process of its own, so a
plug-in that crashes stops only its own sound, never Kalibre.

**Status:** being built, layer 1 of 7 done (the channel). Nothing changes
in Kalibre until the switch is on, and it's off.
**Code:** `Source/Framework/Apart.*` (layer 1); the stand-in and the helper
to come · **Decision:** 0192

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
| 2 | The helper and the stand-in: sound, MIDI, parameters, states, programs, latency. Proved with Kalibre's built-in devices, so CI can test it: Kalibre Synth apart and together must cancel, bit for bit | Next |
| 3 | Windows: the plug-in's window in the rack and in its own window, as now. Windows: a child window across processes; Linux: reparented; Mac: the helper's window kept exactly over the rack's space. Judged by hand on the Mac | |
| 4 | Crashes: the message line, Load Again, the helper's crash report naming the plug-in | |
| 5 | Speed: helpers shared (by developer, or all together, as the musician chooses); the helper joining Kalibre's audio workgroup on the Mac; the parallel graph doing other work while a helper plays | |
| 6 | Kalibre's own VST3 and AU hosting, inside the helper, proved against JUCE's in the same helper | |
| 7 | ARA (Melodyne), through the ARA SDK's own IPC | |

## Switches and settings

- **`KALIBRE_PLUGINS_APART`** (from layer 2): `none` (the default: every
  plug-in in Kalibre, as now) or `all`. CI will run the app tests and the
  benchmark both ways.
- Later, **Run Apart** for each plug-in in the Plug-in Manager, and how
  helpers are shared.

## Parity with JUCE

Every feature that goes through a plug-in, how it will be checked, and its
state. The switch's default changes only when every row passes on all
three systems (the parity aim, [README.md](README.md)).

| Feature | Checked by | In Kalibre (JUCE's way) | Apart |
| --- | --- | --- | --- |
| Loading a plug-in, its error when it can't | app tests (`TestPlugins.cpp`), both ways | passes | not yet |
| Sound in and out, bit for bit | a cancellation test, Kalibre Synth apart against together (`TestNeutral.cpp`) | passes | not yet |
| MIDI in, and the MIDI a plug-in sends (Riffer, ScaleView) | app tests, both ways | passes | not yet |
| Parameters: automation, modulators (0148), last touched (0024), MIDI learn | app tests, both ways | passes | not yet |
| A plug-in's own knob turned, written as automation | app tests, both ways | passes | not yet |
| States saved and restored, versions (0050), presets | app tests, both ways; by hand: a song with Kontakt and SINE saved and opened | passes | not yet |
| Programs | app tests, both ways | passes | not yet |
| Latency and its compensation (0086) | app tests, both ways | passes | not yet |
| Sidechains, several outputs | app tests, both ways | passes | not yet |
| Its window in the rack, fitted (0056, 0058), in its own window, closed in place (0186) | by hand on the Mac, Windows and Linux | passes | not yet |
| Kontakt's .nki drop (0182, 0190), plug-in pictures (0138) | by hand on the Mac | passes | not yet |
| Freeze, export, offline rendering | app tests, both ways | passes | not yet |
| ARA (Melodyne) | by hand on the Mac | passes | not yet (layer 7) |
| CLAP plug-ins (Kalibre's own hosting, 0021) | app tests, both ways | passes | not yet |
| Speed: the load of N plug-ins | KalibreBench both ways | measured | not yet |
| Memory per plug-in | KalibreBench both ways | measured | not yet |

## When it goes wrong

The [channel's page](apart-channel.md) covers late blocks, helpers that
have gone and helpers left running. More rows here as layers 2 to 7 land.

## Measures

The channel's round trip, measured on the musician's Mac: 29 us for most
blocks, 114 us at the slowest, with real-time threads
([apart-channel.md](apart-channel.md)). KalibreBench gains its "apart"
measures with layer 2.

## History

- 11 December 2026: designed (0192); layer 1, the channel, made and
  tested.
