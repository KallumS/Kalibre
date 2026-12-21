# 0199. JUCE gone (stage 6): Kalibre's own by default, then JUCE's taken out, a layer at a time

## Context

Stages 0 to 5b are built (0191 to 0197): plug-ins apart, the engine's own
graph and sound and MIDI devices, the foundation types, audio files, the
window drawn on the graphics card and Kalibre's own views, menus,
controls, text and windows. The musician asked (14 December) to go
straight on from 5b to stage 6, then a full UAT, with no check-in between.

The plan (`docs/research/OWN-FRAMEWORK.md`) called stage 6 small, "once
the rest is done". It isn't small: most of Kalibre's own parts are built
beside JUCE's, not in place of them. Counted on 14 December with
`tools/juce_uses.py --everything` (every class and helper JUCE's modules
declare, found by name in Kalibre's code; a guide, not a proof):

| JUCE's module | Uses | | Folder | Uses |
| --- | --- | --- | --- | --- |
| `juce_core` (text, files, time, memory, streams, maths) | 5,718 | | `Source/App` | 3,609 (108 files) |
| `juce_gui_basics` (views, keys, menus, windows) | 1,881 | | `Source/Engine` | 3,605 (91 files) |
| `juce_graphics` (rectangles, colours, pictures, fonts) | 1,337 | | `Source/Framework` (the bridges) | 86 (32 files) |
| `juce_audio_basics` (buffers, MIDI) | 1,005 | | `Tests/App` | 4,455 (44 files) |
| `juce_audio_processors(_headless)` (hosting, the graph's nodes) | 943 | | `tools` | 341 (2 files) |
| `juce_events` (the message loop, timers) | 446 | | | |
| JUCE's macros (`JUCE_MAC`, …) | 242 | | | |
| `juce_audio_formats`, `juce_audio_devices` | 230, 180 | | **All** | **12,096 (277 files)** |
| `juce_osc`, `juce_midi_ci`, `juce_data_structures`, `juce_gui_extra`, `juce_dsp`, the rest | 116 | | | |

And what's still switched off by default, each waiting on its parity list
(each part's page in `docs/framework/`): Kalibre's own graph
(`KALIBRE_OWN_GRAPH`), sound and MIDI devices (`KALIBRE_OWN_DEVICES`),
VST3 and AU hosting (`KALIBRE_OWN_HOSTING`) and the Mac's own menus
(`KALIBRE_OWN_MENUS`). The rows still open are mostly ones only a person
can check: a real sound card's sound and its dropouts, a device unplugged,
real plug-ins (Kontakt, SINE, Serum, FabFilter, Valhalla), MIDI 2.0
devices, a long system exclusive from a keyboard.

## Decision

Stage 6 in seven layers, each measured by `--everything` going down,
built, tested on all three systems and documented before the next, every
build a Kalibre to use. JUCE's way for a part is deleted only after
Kalibre's own has been the default on CI through a layer and through the
UAT on the musician's Mac; until then it stays behind a `KALIBRE_JUCE_*`
switch, as the window's and the audio files' do.

1. **Measured.** `tools/juce_uses.py --everything` (by module; `--files`
   file by file), and the open rows of every parity list gathered here.
2. **Kalibre's own on by default**: the graph, the sound and MIDI devices
   (the Mac's first, then Windows' and Linux's), VST3 and AU hosting and
   the Mac's own menus, each as its parity list goes green: what CI can
   check (its virtual sound cards and MIDI, the test plug-ins) first, the
   by-hand rows on the musician's Mac in the UAT. JUCE's way behind
   `KALIBRE_JUCE_GRAPH`, `KALIBRE_JUCE_DEVICES`, `KALIBRE_JUCE_HOSTING`,
   `KALIBRE_JUCE_MENUS`.
3. **Sound and MIDI types**: the graph, the devices and every built-in
   device on kf's buffers and events (`kf::events` already carries the
   graph's MIDI); the built-in devices Kalibre's own processors, not
   JUCE's `AudioProcessor`; JUCE's few DSP parts replaced.
4. **Plug-ins without JUCE**: Kalibre's own plug-in descriptions, list and
   scanning in place of `PluginDescription`, `KnownPluginList` and the
   format manager; CLAP, VST3 and AU through Kalibre's own hosts only
   (CLAP's is already, 0021); LV2 and LADSPA on Linux by Kalibre's own; ARA
   through Kalibre's own; a plug-in's window a view the system embeds
   (NSView, HWND, X11), as `uikf::Foreign` holds JUCE's today.
5. **The window's leftovers**: JUCE's way behind `KALIBRE_JUCE_WINDOWS`
   deleted (once layer 2's UAT has passed with Kalibre's own); menus in a
   window of Kalibre's own on Windows and Linux (the Mac's own on the
   Mac); questions in Kalibre's own window; the bridges (`UiJuce`,
   `DrawJuce`, `JuceView`, `Pen`'s JUCE half) and the look's JUCE half
   gone; `Rectangle`, `Colour`, `Image` and `Font` kf's (`kf::draw`).
6. **The foundation's leftovers**: text, files, time, memory, streams, the
   zip, the MCP server's sockets, OSC and the maths helpers kf's or the
   standard library's (stage 3's layer 6, finished now its edges are
   gone); the Video tab on each system's own video.
7. **The app around it, and JUCE gone**: Kalibre's own start-up and
   message loop on each system, the menu bar, CMake making the app itself
   (the Mac's bundle, Info.plist, icon, entitlements and signing; Windows'
   resources; Linux's), the test plug-ins built straight on the SDKs, then
   JUCE's fetch taken out of `cmake/App.cmake`. The licences checked (0191:
   shine is LGPL, Link and the family's devices GPL).

## Consequences

- The largest stage by count: 12,096 uses in 277 files. Layers 3 to 6 are
  mostly mechanical once layer 2 has made Kalibre's own the default, and
  each moves a part at a time, the tests unchanged but for API moves.
- Some rows can only be checked by hand (real plug-ins, a real sound card
  and MIDI devices, Windows and Linux machines): those wait for the UAT
  and for the musician, and the switch back stays until they pass.
- The tests themselves use JUCE (4,455 uses): they move last in each
  layer, after the code they test, with the same rule as ever (a test
  changes only for an API move, to wait for slow CI, or when brand new).
- Kalibre Player (KallumS/Kalibre-Music-Player) follows each layer.
- After stage 6 comes a new major version of Kalibre (the musician's
  choice): settings and songs saved by older versions needn't keep
  working, so what was kept only for them may go.

## Progress

- Layer 1, measured (14 December): `tools/juce_uses.py --everything`, the
  table above. The open parity rows: ALSA's dropouts and a real card,
  ALSA MIDI 2.0 names, JACK patched elsewhere, WASAPI unplugged or its
  rate changed, WinMM's long system exclusive, the Mac's sync and control
  surfaces with Kalibre's own MIDI (all by hand); VST3 and AU with real
  plug-ins, AUv3, a plug-in's right-click menu, 64-bit and note
  expression, ARA; CLAP apart; the graph's every-test pass on CI (the
  "Kalibre's own way" step, which didn't run while the app tests failed).
- Layer 2, the Mac's sound and MIDI devices (14 December): Kalibre's own
  CoreAudio and CoreMIDI by default on the Mac (their parity lists green
  but the by-hand row of sync and surfaces, the UAT's), JUCE's with
  `KALIBRE_JUCE_DEVICES=on`. Test first: "stage 6 (0199, layer 2): on the
  Mac Kalibre's own sound and MIDI ports are used by default…".
  Then the rest of layer 2 (14 December): Kalibre's own graph by default
  (`KALIBRE_JUCE_GRAPH=on` for JUCE's) and Windows' and Linux's own sound
  and MIDI (their rows CI can check all pass; the by-hand ones wait for a
  person, the musician's OK). The wide run with the graph on found a crash
  in Kalibre's own window (an event after a question's window had gone),
  fixed. VST3 and AU hosting and the Mac's own menus were already the
  default; layer 2 is done but for its rows by hand (the UAT).
- Layer 2, the Mac's own menus (14 December): by default, JUCE's with
  `KALIBRE_JUCE_MENUS=on`. An NSMenu holds the program until a person
  answers it, so the test program holds Kalibre's menus open instead of
  putting them on the screen, answered as JUCE's open menu is (another
  opening, or let go of); the real NSMenu keeps its own test. Test first:
  "stage 6 (0199, layer 2): on the Mac a menu Kalibre opens is the Mac's
  own by default…".
- Layer 5 begun, questions (14 December): a question over Kalibre's own
  main window is a window of Kalibre's own, not JUCE's (`Window::addModal`,
  a stack the toolbox's pop-up is one of). JUCE's main window, and
  `KALIBRE_JUCE_WINDOWS=on`, still ask in JUCE's, until that way goes.
  Tests first: core "window (0199, layer 5)…", app "stage 6 (0199, layer
  5): a question over Kalibre's own main window…".
- Layer 5, the Mac's Open and Save panels (14 December): made by Kalibre,
  no JUCE (`OwnFilePanelsMac.mm`), set as JUCE's FileChooser set them,
  Kalibre's windows waiting meanwhile; `KALIBRE_JUCE_FILE_PANELS=on` for
  JUCE's. Windows' and Linux's are still JUCE's FileChooser.
- An open row (closed 15 December: the Mac's own pop-up list, below), found by the combo box's parity test once the Mac's menus
  were the default: a combo box's list as the Mac's own menu isn't yet as
  JUCE's (as wide as the box, the chosen one under the pointer, the keys),
  so lists stay JUCE's on every system (`uikf::showList`). The Mac's own
  pop-up list (NSPopUpButton's way: the chosen item placed over the box)
  is the way to close it.
- Layer 3 begun (14 December): `kf::midi::Buffer`, a block's MIDI, JUCE's
  `MidiBuffer` byte for byte (200 random rounds against JUCE's own); not
  yet handed to the graph's nodes, which wait for Kalibre's own processor.
  Then `kf::audio::Buffer`, a block of sound, JUCE's `AudioBuffer` bit for
  bit (its cleared mark, resizing, sharing; the sums by vDSP on the Mac and
  unfused elsewhere, as JUCE's), float and double. Then
  `kf::audio::Processor`, held for JUCE's graph by `kal::OwnProcessor`
  (the same samples and MIDI bytes, the cleared mark, latency told): the
  FX track's gate and blend and a switched-off plug-in's delay moved to
  it, their sound tests unchanged. Then the fader, sends and metronome,
  on Kalibre's own decibels and smoothing (`kf::audio::Smoothed`, JUCE's
  to the last bit). Then Kalibre's own parameters (`kf::audio::Parameter`
  and its knob, switch, choice and whole number, JUCE's values and words
  on values made by chance), shown to JUCE by `OwnProcessor`'s stand-ins;
  the tests' simple devices, the Note Splitter, the 15 JSFX devices,
  Kalibre Drums, Drum Pads, the Clip Launcher, the built-in instruments
  (Kalibre Synth, Kalibre Sampler, Trombolese; their knobs turn the
  stand-ins for now), the Multiband, the Stereo Split, the Container and
  XY Morph, the Hardware Insert, the tests' arpeggiator and sloppy
  library, the family's ReaImGui and gfx tools and every track's source
  moved, with the play
  head, the MIDI effect flag, descriptions, panels, presets and a
  settings-changed signal. Then JUCE's DSP replaced: `kf::dsp`'s
  crossover and FFT, JUCE's samples to the last bit (the Multiband,
  Container and Stereo Split). Still JUCE's: ScaleView and
  Instant Virtual Instrument (JUCE plug-ins from the family's own source,
  in `HostedProcessor`). Then further sets of channels on Kalibre's own
  processor, and the tests' multi-output and sidechain devices on them.
- Layer 3 done (14 December): every built-in device and every track's
  source is Kalibre's own processor, on Kalibre's own buffers, MIDI,
  parameters and DSP, each checked against JUCE's (fingerprints, sound
  to the last bit). Left for layer 4, as they go with the plug-ins: the
  graph's parts and buffers (every plug-in is still a JUCE plug-in, so
  Kalibre's buffers there now would only add a copy per device per
  block), and ScaleView and Instant Virtual Instrument (JUCE plug-ins
  from the family's own source). `juce_dsp` stays linked for the parity
  tests alone. CI from here runs once a layer, at its end.
  Its run (49289426593) failed: fingerprints recorded on the Mac's debug
  build (the Synth, Sampler, Trombolese and Container as seen from outside;
  the Multiband, Stereo Split and Container's sound) didn't hold on Windows
  and Linux, nor the sound's in any release build; and Kalibre's FFT was 4
  results apart from JUCE's on Windows. The sound's fingerprint is held to
  its own build now; the others print what they saw, and the FFT where it
  differs, for layer 4's run to show why.
- Layer 4 begun (14 December): Kalibre's own plug-in description and
  list (`kf::plugins`), JUCE's identifier strings, order and saved XML to
  the letter, on descriptions and changes made by chance. Then the plug-in
  manager on them, with Kalibre's own text, files and XML throughout; JUCE's
  description only where JUCE's formats look for or make a plug-in.
  Then Kalibre's own VST3 and Audio Unit scans (`kal::vst3`, `kal::au`),
  the plug-in manager's by default (`KALIBRE_JUCE_SCAN=on` for JUCE's):
  the same files, identifiers and descriptions as JUCE's, on the test
  plug-ins both ways (from `moduleinfo.json` and by loading) and on every
  plug-in on the musician's Mac that can be described without opening it.
  And a VST3's right-click menu in Kalibre's own hosting, as JUCE's
  hosting gives it, one of the rows that kept that hosting off by default.
  Then plug-ins as Kalibre's own processors (`kf::plugins::Plugin`): Kalibre's
  own VST3 and Audio Unit hosting make one, held for JUCE's graph by
  `OwnProcessor` as the built-in devices are, with a plug-in's parameter
  groups, bypass, offline rendering and description; every "own hosting"
  test passes unchanged both ways. Then CLAP the same, proved with a test
  CLAP written in CLAP's own API (JUCE builds none), against CLAP hosting
  as it was; it found a lost gesture start, fixed. Then their windows: a
  view the system embeds (`kf::ui::NativeChild`: an NSView, a child HWND,
  an X11 window), held straight by a window of Kalibre's own, drawn as
  JUCE's hosting draws it, pixel for pixel; the JUCE editor around it
  (`kal::PluginViewEditor`) stays until the graph is Kalibre's own.
  Then ScaleView as Kalibre's own copy (the musician's choice for the
  family's JUCE plug-ins, ScaleView and Instant Virtual Instrument):
  `kal::ScaleViewDevice` and `kal::ScaleViewPanel`, checked against the
  original, built now into the tests alone: settings byte for byte, sound
  and MIDI to the bit, the same picture (words' edges aside), title, keys
  and menus. Then Instant Virtual Instrument the same: its engine
  (`Source/Engine/Ivi`), its processor (`kal::ivi::IviDevice`: its knobs,
  messages and saved settings the original's to the byte, its sound to the
  bit on the Mac) and its window (`kal::ivi::IviPanel`, on Kalibre's own
  views; its look the original's, a view's own, `View::setLook`), checked
  against the original, built now into the tests alone: laid out alike at
  every width and Text Size, the same words, tips and choices, its
  controls tied to the same settings both ways, its keyboard and zone map
  played alike, the same picture (words' edges aside). Not yet: its
  keyboard played from the computer's letter keys (Kalibre's own windows
  don't yet say when a key is let go). Then Transient Shuffler's drops
  (a ysfx mend: a dropped file goes with the drawing's frame), an Audio
  Unit's latency heard straight from it (at once, apart too), and ARA
  through Kalibre's own VST3 and AU hosting, the test plug-in cancelling
  against JUCE's hosting to silence, in Kalibre and apart. LV2 and LADSPA
  on Linux stay with JUCE's hosting for now, the musician's choice
  (14 December), to come back to after stage 6. Then Kalibre's own VST3
  and AU hosting by default (`KALIBRE_JUCE_HOSTING=on` for JUCE's), its
  rows green but real plug-ins by hand (the UAT), AUv3 and Windows' and
  Linux's CI run; Apple's 20 own Audio Units proved the same both ways.
- Layer 3, the graph's parts (14 December): the plan's buffers Kalibre's;
  the built-in parts and every plug-in of Kalibre's own hosting played
  straight on them (`OwnProcessor::playOwn`, `TimedPlugin::playOwn`),
  JUCE's views only for plug-ins through JUCE's hosting or apart; and the
  sound card's blocks through Kalibre's own player (`OwnPlayer`, live MIDI
  by `kf::midi::Collector`, JUCE's sums with no lock). JUCE's graph and
  player with `KALIBRE_JUCE_GRAPH=on`. Left: the graph's nodes still held
  as JUCE processors (`ParallelGraph` is JUCE's graph underneath, for
  `KALIBRE_JUCE_GRAPH`); that goes with the JUCE holders after the UAT.
- Layer 6 planned (14 December), while a test run went: measured by name
  (`tools/juce_uses.py --everything`, 12,120 uses left; JUCE's core
  library 5,784 of them). Kalibre's own text, files, threads, XML, JSON and
  messages were made and proved against JUCE's in stage 3 (0194), and
  1,082 uses of `kf::String` are in already; what's left is mostly moving
  files onto them, and a few parts still to make. In seven pieces, the
  safest and most mechanical first, each with its tests both ways before
  the next, `[skip ci]` until the layer's end:
  1. **Maths helpers** (about 1,330 uses): `jmax` 438, `jlimit` 304,
     `jmin` 246, `roundToInt` 167, `MathConstants` 68, `Random` 47, and a
     few more. One `kf` maths header with JUCE's own answers where they
     differ from the standard library's: `roundToInt` rounds halves to
     even (it's in `Parameter.h` now; it moves there), `jlimit`'s order
     and its answer when the limits cross (`std::clamp`'s is undefined),
     and `Random` JUCE's generator to the number, so the built-in
     instruments' noise and every sound fingerprint stay put. Each proved against JUCE's on
     random input (halves, crossed limits, huge, not-a-number); then
     moved by a script, folder by folder.
  2. **Time and the system** (about 300): `Time` 231, `SystemStats` 50,
     `RelativeTime`, `Process`. `kf::time` (the high-resolution clock, the
     date, JUCE's words for both where they're shown or put in file
     names) and `kf::system` (the system's name and version, cores,
     memory). Proved against JUCE's formatting.
  3. **Threads and locks** (about 100): `Thread`, `CriticalSection`,
     `SpinLock`, `WaitableEvent`, `ThreadPool`, `AbstractFifo`,
     `WeakReference`. `kf::Thread` and `kf::WaitableEvent` exist; the
     rest the standard library's or a small `kf` spin lock and FIFO. The
     ones the audio thread touches (the engine's spin locks and FIFOs)
     neither allocate nor wait, as now. The graph's workers' real-time
     priority, which 0194 left with JUCE, comes here.
  4. **Memory, streams and archives** (about 300): `MemoryBlock` 164,
     the memory and file streams, `ZipFile`, the GZIP streams. Bytes as
     `std::string`/`std::vector`, `kf::File`'s whole-file reads and
     writes, small `kf` streams where something reads or writes in parts;
     zlib for the archives (the system's on the Mac and Linux, a copy on
     Windows, as JUCE carries its own). A plug-in's state stays a JUCE
     `MemoryBlock` where it meets JUCE's processors until they go (after
     the UAT).
  5. **Network and other programs** (about 80): the MCP server's
     `StreamingSocket`, `DatagramSocket`, `URL`, `ChildProcess`,
     `DynamicLibrary`, JSON's `var` (kf's exists), and OSC (`juce_osc`, 25)
     on Kalibre's own datagrams, its messages byte for byte against
     JUCE's writer and reader.
  6. **The Video tab and the small leftovers**: the Mac's own video
     (AVFoundation) and Windows' (Media Foundation) in place of JUCE's
     `VideoComponent` (JUCE has none on Linux either); the settings files
     and `ValueTree`s of `juce_data_structures` (kf's exist); the change
     messages and timers (`ChangeBroadcaster`, `Timer`, `AsyncUpdater`,
     about 90) on `kf::messages`. `juce_dsp` stays for the parity tests
     alone until layer 7.
  7. **Text and files, folder by folder** (the largest: `String` 2,421,
     `File` 732, `StringArray` 225, JUCE's arrays and ranges): the engine,
     then the app, the tools, the tests last (they keep JUCE as the
     yardstick until layer 7). A use where text meets a JUCE class that's
     still there (a plug-in's name from a JUCE processor, a component's
     title) waits for that class to go; the tool's "edge" column counts
     them (207).
  Not layer 6: `MessageManager` (361, nearly all the tests' waits) and
  JUCE's start-up are layer 7's; the window's and drawing's (about 3,300)
  layer 5's; the audio types and processors' (about 2,100) go with
  JUCE's holders after the UAT (layers 3 and 4).
- Layer 6, piece 1, the maths helpers (14 December): `kf::largest`,
  `kf::smallest`, `kf::limit`, `kf::roundToInt`, `kf::map`,
  `kf::nextPowerOfTwo`, `kf::approximatelyEqual`, `kf::ignoreUnused`,
  `kf::pi` and the other constants, and `kf::Random`
  (`Source/Framework/Maths.h`, docs/framework/maths.md), proved against
  JUCE's (200,000 rounds; 120,000 random numbers from six seeds). Named
  `largest`/`smallest`, not `max`/`min`, which Windows' headers may make
  macros. The app, engine and tools moved by a script that changed code,
  never comments (about 1,000 places; JUCE's uses 12,120 to 11,145). A
  slider of Kalibre's own rounded halves away from zero, unlike JUCE's:
  fixed, its test failing first.
- Layer 6, piece 2, the clock, the date and the computer's details
  (14 December): `kf::time` and `kf::Time` (`Source/Framework/Clock.h`,
  docs/framework/clock.md) read the clocks JUCE reads on each system and
  word dates as JUCE's did; `kf::system` (`System.h`, system.md) the
  system's name, processor, computer's name, counts and environment.
  Proved against JUCE's (20,000 moments from 1900 to 2100), and Kalibre's
  code moved onto them (about 110 places); JUCE's Time is left only where
  a date is handed to a JUCE part (the zip writer, the plug-in list, a
  JSFX's mouse event).
- Layer 6, piece 3, begun (14 December): Kalibre's own locks and lock-free
  queue (`Source/Framework/Locks.h`, docs/framework/locks.md), made as
  JUCE's (a recursive lock with priority inheritance on the Mac and Linux,
  a CRITICAL_SECTION on Windows; the spin lock's 20 tries then yields; the
  queue's sums to the letter, 140,000 random steps alike), and 85 places
  moved; the scoped locks also hold JUCE's locks (a JUCE plug-in's own,
  until it goes). JUCE's `Thread` and `WaitableEvent` are left only in
  the graph's workers: Kalibre's code otherwise runs on `kf::Thread`.
  Then the rest of the piece, the same day: `kf::Thread::startRealtimeThread`
  (JUCE's per system: the Mac's time constraints, Linux's round-robin
  scheduler, Windows' time-critical; five option sets alike to the tick),
  `kf::ThreadPool`, `kf::WeakReference`; the graph's workers, the previews,
  warping and CLAP moved; the benchmark reads memory from the system. No
  JUCE thread, lock, pool or weak reference is left: piece 3 is done.
- Layer 4 done (14 December): its last item, Instant Virtual Instrument's
  keyboard played from the computer's letter keys, on a key let go told by
  Kalibre's own windows as JUCE's (`View::keyStateChanged`,
  `kf::ui::isHeldNow`; each system's key-up, the Mac's modifiers, Linux's
  repeats as JUCE's). LV2 and LADSPA, first left with JUCE by the
  musician's choice, brought back into layer 4 at their asking the same
  day ("include LV2 and LADSPA on Linux from stage 4 too"): LADSPA done,
  Kalibre's own (`kal::ladspa`, docs/framework/ladspa-host.md), every
  answer and sample JUCE's (Linux), JUCE's rules worked out (the Mac);
  LV2's scan and its hosting Kalibre's own too (`kal::lv2`,
  docs/framework/lv2-host.md): found and described as JUCE's to the field,
  opened and played as JUCE's to the sample, its state the same bytes
  either way, its window as JUCE's (Linux's tried by CI). Left for later layers, as they need the graph to
  be Kalibre's own (layer 3's last): the JUCE editor around a plug-in's
  window (`kal::PluginViewEditor`). Build 880's Windows and Linux failures
  fixed; the layer's CI run checks them.
- Layer 5, a combo box's list (15 December): on the Mac the Mac's own
  menu, placed as `NSPopUpButton`'s, closing the open row above; JUCE's
  list on Windows and Linux and with `KALIBRE_JUCE_MENUS=on`. Two tests
  changed with the musician's OK (docs/framework/ui.md).
- Layer 4's LV2 (15 December, from Build 882): a lilv world for each plug-in
  manager, its plug-ins keeping it, as JUCE's format has one each; the
  scan helper and a plug-in helper each their own.
- Layer 5, menus on Windows and Linux (15 December): drawn by Kalibre
  (`kf::ui::DrawnMenu`, docs/framework/drawn-menu.md), JUCE's
  `PopupMenu`'s rules for place, size, lists, keys, pointer and going;
  the default there, the Mac's own kept on the Mac. 8 tests against
  JUCE's; pointer rules checked live on CI (the Mac's screen was locked).
- Layer 5, Open and Save panels on Windows and Linux (15 December):
  Kalibre's own (`OwnFilePanelsWin.cpp`, `OwnFilePanelsLinux.cpp`), the
  default; held against JUCE's code ported into the tests. Neither yet
  shown on its system: CI builds them, the musician tries them.
- Layer 5, Kalibre's own drawing types in its views (15 December): the
  views hold kf's `Rect`, `Point`, `Line`, `Colour`, `Path` and `Stroke`,
  JUCE's sums checked at random; juce_graphics uses 1,461 to 1,094
  (`tools/juce_uses.py --everything`: 11,568 to 11,211). Left at JUCE's
  edges: its editors, windows and `LookAndFeel`; curves, text measuring,
  `Image` and `Font` to come (docs/framework/draw.md).
- Layer 6, piece 4, memory, streams and archives (15 December): kf's
  memory and file streams (`Streams.h`, docs/framework/streams.md), zips
  and gzip (`Zip.h`, docs/framework/zip.md) on Kalibre's own copy of the
  zlib JUCE carries (`codecs/KfZlib.c`, its names `z_…` so the two can
  live in one program; the same on all three systems), and `kf::Time` from
  a date. Proved against JUCE's: 2,000 random stream sequences, squeezed
  bytes at every level, 120 zips to the byte both ways, 1,500 spoilt ones,
  20,000 dates; each test failed first on a deliberate break. Moved: the
  project archive, DAWproject, `.mxl`, Falcon's patches, plug-ins apart's
  whole wire, ARA's archives, CLAP's and AU's state, the MP3 writer and
  base64. JUCE's stream, block and zip names in Source and tools 173 to 40;
  left where bytes meet a JUCE class (a processor's state, `MidiFile`,
  PNG). Two JUCE faults not copied: `skipNextBytes` looping for ever after
  a failed seek, and the gzip reader dropping its last piece of spoilt
  data. When JUCE's fetch goes (layer 7) the zlib sources come with
  Kalibre.
- Layer 6, piece 5, network and other programs (15 December):
  `kf::StreamingSocket` and `kf::DatagramSocket` (`Sockets.h`,
  docs/framework/sockets.md), `kf::osc` (`Osc.h`, osc.md), `kf::ChildProcess`,
  `kf::DynamicLibrary` and `kf::openDocument` (`Programs.h`, programs.md),
  `kf::URL` without downloading (`Url.h`, url.md), and `var`'s readings in
  `kf::json`. Ten tests against JUCE's (3,000 OSC packets to the byte,
  60,000 address matches, sockets talking to JUCE's both ways on
  127.0.0.1, 30,000 addresses), each failing first. Moved: the MCP server,
  OSC surfaces, network MIDI, CLAP's, LADSPA's and LV2's libraries, the
  links, the workspace and crash reports' JSON; `juce_osc` gone from
  Source. Left: drag-and-drop's `var` (JUCE's `Component` asks for it).
  Not as JUCE: a write to a gone peer returns -1 rather than ending the
  program with SIGPIPE; an accepted connection isn't leaked as its listener
  closes; an exit code read twice stays.
- Layer 6, piece 6, the Video tab and the small leftovers (15 December):
  every JUCE `Timer`, `ChangeBroadcaster`/`ChangeListener` and
  `AsyncUpdater` in Source and tools on kf's (about 45 files; an async
  update from the audio thread no longer allocates); `kf::PropertiesFile`
  (`Properties.h`, docs/framework/properties.md) writing JUCE's settings
  file to the byte, at JUCE's place (`kf::folders::settingsFile`), older
  files read; on the Mac `kf::ui::Video` (`VideoMac.mm`, video.md), an
  AVPlayer as JUCE's, and the app no longer links `juce_video` there.
  `ValueTree` had no uses. 11 tests against JUCE's, each failing first on
  a deliberate break. Left: Windows' film (JUCE's DirectShow player, about
  700 lines to port, not buildable here), and `UndoManager` where JUCE's
  attachments need it.
- Layer 6, piece 7 begun, the engine's text and files (15 December): `kf::String`,
  `kf::File` and lists of text (`kf::fromTokens`, `sortNatural` and the rest,
  JUCE's `StringArray`'s answers on 20,000 random rounds) through Source/Engine
  (its row 1,311 to 447 uses, 82 of them at JUCE classes still there);
  `--everything` 11,179 to 10,640. Left at JUCE where the answer would change:
  CLAP's saved id hash, VST3's class names read as Latin-1, AuHost.mm,
  OwnAudioDevice. The app and the tools next.
- Build 890 green on all three (15 December; the Mac on GitHub's third
  try, short of Mac machines). Layer 6, piece 7, the app and the tools,
  part way: Source/App's JUCE text and files 1,325 to 409 uses, tools/ 179
  to 84; it builds, the core and "save" pass; the rest of the tests both
  ways, Windows' and Linux's compiles and the last 370 and 76 uses next.
  The musician chose to wait for layer 6 to be finished before the UAT.
- Layer 6 done, piece 7's app and tools (16 December): the helper's
  part-way work checked (81 test groups both ways, the core's 465, every
  off-Mac line it changed read by eye, KalibreRender's 105 pictures against
  12667e3's: only what moves between any two runs differs; its plug-in
  list byte for byte), and three slips found and fixed: the Windows crash
  reports' and the Windows and Linux patch search's code wouldn't have
  compiled, and the Plug-in Manager's right-click read "juce::File Riffer
  As" (since 0cf85f5, a test now). What kf lacked, added as JUCE's and
  proved on random input (each test failing first): the folder walk with
  what the listing says of each and JUCE's `noCycles` rule for links
  (`findChildFiles` with `FollowSymlinks`, 1,440 walks on 40 trees with
  links and loops of links), `getLinkedTarget`, `findFileSystemRoots` and
  `copyToUTF16`. On them: the library scan (its index unchanged, dates to
  the whole second as JUCE's listing gave them), Final Cut XML import
  (kf's XML), the wavetable's sample and the render tool's plug-in list.
  Left in Source/App, 402 counted, are Kalibre's own `toStdString` (218,
  counted by name; only 15 are JUCE's, each at a JUCE part), comments and
  menu words ("File > Studio"), and JUCE's parts still there: the
  application and menu bar model, the look and feel's overrides, drag and
  drop's `var`, accessibility's text, measuring text with JUCE's glyphs,
  the engine's MIDI device names, `MessageManager` (layer 7). The tools'
  83: `MessageManager`, a JUCE audio device's overrides, a JUCE key press.
  Not copied from JUCE: Windows' `.lnk` shortcuts read through COM
  (nothing asks one). `--everything` 10,640 to 9,665.
- Build 884 (the layer 5 run): Windows didn't build (three of the day's
  slips); on Linux a datagram socket shut while waited on answered 1 (kf read
  the handle before the wait, JUCE after), an LV2 window's flags were read
  before they were set while the plug-in's window was made (JUCE's have the
  same slip: their starting value is now as JUCE's comes out on each
  system), and a drawn menu opened from a JUCE part was told the let-go
  button as still held. Two brand-new drawn-menu checks corrected: JUCE's
  live menu reads the real pointer, which the tests keep away, so they're
  held against JUCE's rule; and a brand-new timer test checks its fixed
  order only when JUCE's own gives it (a busy CI Mac doesn't).
- The plan audited (15 December, read-only: docs/research/STAGE-6-PLAN-AUDIT.md).
  Most of stages 0 to 5b and stage 6's layers 1 to 5 done; open: plug-ins
  apart off by default, defaults with rows not green, CI not running JUCE's
  way, layer 7's removal needing more than zlib, no licence notices shipped.
  **The musician's choice: the UAT comes before layer 7** (which removes
  JUCE's fetch and every `KALIBRE_JUCE_*` way back). Layer 6 is finished
  first, then the work stops for the UAT.
- Layer 6 finished (16 December), Build 892 green on all three. The UAT
  on the Mac (docs/uat/2026-12-16/): most rows work; before layer 7, the
  fixes it lists, first plug-ins' panels blank in the rack with Kalibre's
  own windows (`KALIBRE_JUCE_WINDOWS` draws them) and a crash on quitting
  with a plug-in's panel in the rack (both ways). Layer 7 waits for them.
- The UAT's fixes (16 December), each from a test that failed first, tried
  in a local build with the UAT song, then Build 893 green on all three:
  the rack's plug-ins drawn (`Window::placeHosted` goes round again when
  placing a hosted view lays the window out; the Mac's `NativeChild` tells
  `onFirstPlaced` once it's in a window, so a plug-in in the rack is
  attached); the quit crash, which was Pro-Q 4's CLAP file unloaded with
  its last plug-in while the Mac still held something of it (CLAP files
  now kept loaded, as VST3's are); ⌘W in Battle Pass; the Audio tab placed
  (`uikf::Foreign` follows its part's own place and showing); tips gone
  when the pointer's over another window (`WindowSystem::pointerHere`); an
  open Mac menu bar menu keeping its items as its words change. Left from
  the UAT: the first launch's silence and XO's slow first load, each seen
  once, to try again on a fresh copy. `--everything` 9,706 (Source/App
  1,730, Source/Engine 1,730, Source/Framework 129, Tests/App 5,910,
  tools 207): layer 7 is next, in a new session, and starts by planning
  its pieces here, as layer 6's were (the audit's item 4 names what the
  fetch's removal breaks beyond zlib, item 5 the licences).
- Layer 7 planned (16 December), measured by name (`tools/juce_uses.py
  --everything`, 9,706 uses in 289 files). By JUCE's part, in Source and
  tools (3,796) and in the tests (5,910):

  | JUCE's part | Source and tools | Tests |
  | --- | --- | --- |
  | Views, windows, drawing (`juce_gui_basics`, `juce_graphics`, `juce_gui_extra`, `juce_video`) | 1,510 (the app 1,216: `Theme.cpp` 408, `UiJuce` 452, `DrawJuce` 123) | 1,682 |
  | Sound and MIDI types, processors, devices, formats, MIDI-CI | 1,148 (the engine 918: `OwnAudioDevice` 187, `AuHost.mm` 135, `Vst3Host` 103) | 1,192 |
  | Text, files and the rest of the core, mostly where it meets the two above | 763 | 2,512 |
  | The message loop and start-up (`juce_events`, `juce_data_structures`) | 135 | 389 |
  | JUCE's macros (`JUCE_MAC`, …) | 240 | 135 |

  And beyond the count: the app made by `juce_add_gui_app`, the test
  plug-ins by `juce_add_plugin`, and what's compiled out of JUCE's tree
  (the audit's item 4). JUCE's ways back (`KALIBRE_JUCE_*`, 42 files) go
  with the part each switches: the UAT has passed with Kalibre's own the
  default, which is this decision's rule for deleting them, and a part's
  bridges can't go while its JUCE way is still there (JUCE's windows need
  `UiJuce`). In nine pieces, each a working Kalibre that builds and passes
  on all three, the tests moved off JUCE last in each, `[skip ci]` until
  the layer's end:
  1. **What JUCE's tree gives, Kalibre's own copy.** FLAC 1.5.0, libogg,
     libvorbis, libopus and opusfile (`codecs/Kf*.c`), zlib, the VST3 SDK's
     headers, LV2's libraries (lilv, serd, sord, sratom, the LV2 headers)
     with Kalibre's own settings for them in place of `juce_lv2_config.h`
     and `juce_LV2Resources.h`, and ARA's SDK found without
     `juce_set_ara_sdk_path`. Copied from the JUCE 9.0.5 tree already on
     disk into `ThirdParty/` (about 10 MB of their own source, each with its
     licence and version; nothing downloaded), so the code is the same to
     the byte and the codec and LV2 tests prove it unchanged.
  2. **The system's macros, and CMake making the app.** `JUCE_MAC`,
     `JUCE_WINDOWS`, `JUCE_LINUX` (375) as kf's own (`KF_MAC`, …, from
     `Source/Framework/Platform.h`), by a script. Kalibre.app made by
     Kalibre's own CMake: the bundle, its Info.plist (key for key as JUCE's,
     checked against the one JUCE writes), the icon (made at build by the
     Mac's own `iconutil`), signing as CI does it now; Windows' resources
     (icon, version, the DPI manifest); Linux's folder; the tests and tools
     plain programs. JUCE's modules still linked until piece 9.
  3. **The licences.** A notices file with every library's licence (ARA's
     and ysfx's NOTICE, ysfx's changes marked, Bravura's OFL, JUCE's
     credited for the code that follows it), Kalibre's AGPLv3 and where its
     source is, in the .dmg, .zip and .tar.gz and in About Kalibre.
  4. **The test plug-ins on the SDKs.** The test VST3, AU and LV2 and the
     ARA test plug-in on VST3's, Apple's, LV2's and ARA's own interfaces,
     answering every hosting test as the JUCE-built ones do (both built
     side by side while JUCE is there).
  5. **The sound side**, in three. (a) MIDI and sound types: `MidiMessage`,
     `MidiFile`, `MidiMessageSequence`, `AudioBuffer`, `ADSR`, `BigInteger`,
     `Decibels`, `FloatVectorOperations`, MIDI-CI as kf's, each proved
     against JUCE's (a MIDI file byte for byte, the envelope to the
     sample). (b) The devices: JUCE's `AudioDeviceManager` and device types
     gone, Kalibre's own device manager over its own CoreAudio, WASAPI,
     ALSA, JACK and MIDI, the Audio tab's chooser a view of Kalibre's own
     laid out as JUCE's; `KALIBRE_JUCE_DEVICES` gone. (c) The graph's nodes
     and hosting: nodes held as `kf::audio::Processor` (no
     `juce::AudioProcessor`, `AudioProcessorGraph` or `OwnProcessor`'s JUCE
     half), plug-ins only through Kalibre's own hosts (the format manager,
     `PluginDescription`, `AudioPluginInstance`, `PluginViewEditor` gone),
     the built-in devices' windows off `AudioProcessorEditor`;
     `KALIBRE_JUCE_GRAPH`, `_HOSTING`, `_SCAN` and `_AUDIO_FILES` gone.
  6. **The views**, in three. (a) JUCE's windows way gone
     (`KALIBRE_JUCE_WINDOWS`, `_MENUS`, `_FILE_PANELS`; JUCE's main window,
     menus and file choosers), the JUCE parts still held in Kalibre's
     windows (`kf::ui::Hosted`) replaced, and Windows' film on Media
     Foundation (`KALIBRE_JUCE_VIDEO` gone). (b) Pictures, fonts and text:
     `kf::draw::Image` (PNG read and written by each system's own: ImageIO,
     WIC, Cairo), `Font`, and text measured by Core Text, DirectWrite and
     Pango as JUCE's measures it, proved against JUCE's. (c) The look and
     the bridges: `Theme`'s `LookAndFeel`, `UiJuce`, `DrawJuce`,
     `JuceView`, `Pen`'s JUCE half; Lua's `gfx.showmenu` on Kalibre's
     menus; ysfx's `graphics_view.cpp` replaced by a JSFX drawing view of
     Kalibre's own; drag and drop and accessibility off JUCE.
  7. **Start-up, the message loop and the menu bar.** Kalibre's own
     application on each system (the Mac: `NSApplication` and its delegate,
     opening `.kalibre` files, Quit, one Kalibre at a time; Windows: its
     message pump and a window for posted messages; Linux: a loop over X's
     connection and a wake pipe), kf's timers and messages on it, and the
     menu bar model Kalibre's own; `MessageManager` gone from the app and
     tools. After the views, because JUCE's parts need JUCE's loop while
     they're there (on Linux it can't be shared).
  8. **The tests off JUCE**: what's left in `Tests/App` after each piece's
     own: the parity tests keep Kalibre's half (an API move), waits on kf's
     loop; each framework page records what was proved against JUCE before
     it went.
  9. **JUCE gone**: its fetch out of `cmake/App.cmake`, the last `JUCE_*`
     settings, the CI steps and docs that name `KALIBRE_JUCE_*`, README's
     licence line; `--everything` at 0. First, while JUCE is still
     fetched, one CI run with `KALIBRE_RECORD_REFERENCES=1` on Windows and
     Linux, its `Tests/App/References/` kept as an artifact, and the
     answers kept a file per system (those resting on the system's own
     sines and cosines, `references::perSystem`: the shapes') committed
     from it, so those tests still check Kalibre on every system after.
  The largest are 5 and 6 (each about a third of what's left), then 8.
  Kalibre Player follows: it needs pieces 1 and 2 (its CMake), 5 and 7.
- Layer 7, piece 1 (16 December): what JUCE's download carried that Kalibre
  builds itself is in `ThirdParty/` (`ThirdParty/README.md`): FLAC, libogg,
  libvorbis, libopus and opusfile (`ThirdParty/codecs`), zlib, the VST3 SDK
  (`vst3sdk`) and LV2's headers and libraries (`lv2`, with Kalibre's own
  `lv2_settings.h` in place of JUCE's `juce_lv2_config.h`), the same files
  (about 11 MB, copied from the JUCE 9.0.5 tree on disk, nothing
  downloaded). The codecs and zlib are built from it, Kalibre's hosts and
  JUCE's own hosting code find Kalibre's VST3 and LV2 headers first, and ARA's
  SDK is on Kalibre's own include path. Left with JUCE until its parts go:
  JUCE's test-plug-in helper names its own VST3 copy (piece 4), and lilv,
  serd, sord and sratom are compiled by JUCE's LV2 hosting (piece 5).
  `tools/codec_names.py` reads the new copy and writes the same 1,018 names.
- Layer 7, piece 2 (16 December): JUCE's system names (`JUCE_MAC`,
  `JUCE_WINDOWS`, `JUCE_LINUX`, `JUCE_BSD`, `JUCE_DEBUG`) as Kalibre's own
  (`KF_…`, `Source/Framework/BuiltFor.h`, docs/framework/built-for.md),
  decided as JUCE's are, in 69 files by a script; a test holds each to
  JUCE's on every system (it failed first with `KF_MAC` set wrong). And the
  app made by Kalibre's own CMake (`kalibre_program`, docs/framework/app-build.md):
  Kalibre.app's Info.plist from `Resources/Info.plist.in`, the same as JUCE's
  key for key (compared as JSON), PkgInfo, the icon JUCE made kept as
  `Resources/AppIcon.icns`; on Windows the icon (`Resources/Icon.ico`, made
  from `Icon.png` by the Mac's `sips`, as JUCE's tool wouldn't run alone)
  and version (`Resources/Kalibre.rc.in`, JUCE's `resources.rc`'s words);
  the tests and tools plain programs, each where JUCE put it. JUCE's Open
  Recent menu template is still copied from JUCE's tree until the menu bar
  is Kalibre's (piece 7).
- Layer 7, piece 3 (16 December): the licences. `cmake/Licences.cmake`
  makes `Licences.txt` at configure time from each library's own licence
  file (stopping if one is missing), opened by
  `Resources/licences/README.txt` (Kalibre under the AGPLv3, its source,
  and JUCE credited for the parts that follow JUCE's code); every program
  ships it (in Kalibre.app's Resources, beside the program elsewhere, and
  in CI's packages). About Kalibre now says Kalibre's licence and where its
  source is, with a Licences… button that opens the file; a test failed
  first (no file, no words, no button). ysfx's JSON reader isn't listed:
  only ysfx's own plug-in editor uses it, which Kalibre doesn't build. The
  family's engines with no licence file of their own (AutoCC, Instrument
  Creator, Midi Evolver, Reese Basser, Reverberator, Transient Shuffler,
  Trombolese) are asked of the musician; until then they're under the
  family's line without a name.
- Layer 7, piece 4 (16 December): the test plug-ins on the formats' own
  interfaces (`Tests/Plugin/Own`, docs/framework/test-plugins.md): Kalibre
  Test Plugin as a VST3 (the VST3 SDK), an Audio Unit (Apple's Audio Unit
  SDK, the copy JUCE carried, now `ThirdParty/AudioUnitSDK`) and an LV2
  (LV2's C interface, its `.ttl` files written after building as JUCE's
  helper writes them), and Kalibre ARA Test Plugin as a VST3 on ARA's own
  library. Each was first listed with JUCE's made one on both sides (what
  a host sees, line by line, and what it plays, block by block), then held
  to it: 0 lines differ for each (the VST3 14,654 lines, the LV2 392 and
  58, the ARA VST3 54 and 27), and the ARA one cancels against JUCE's
  through Kalibre, in its process and apart, with the same archive byte
  for byte. The hosting tests now load the own ones (`KALIBRE_TEST_VST3`,
  `_AU`, `_LV2`, `KALIBRE_ARA_TEST_VST3`); JUCE's made ones stay only to
  be compared with until piece 9 (`KALIBRE_JUCE_MADE_*`). One fix on the
  way: the own VST3's window on the Mac paints its own bitmap for its
  layer, as its picture came out half a pixel off under one hosting. The
  ARA plug-in's AU isn't made again (no test loads it). CI at the piece's
  end (the musician's choice), Build 894, failed on all three for two
  things the Mac's tests couldn't see: the own plug-ins said version
  "0.0.0" where JUCE's made ones carry the build's (a local build is
  Build 0, so both said 0 there), and on Linux the own VST3s kept their
  jobs on a thread of their own though the host gave its run loop, where
  JUCE's made ones move them to the host's thread (its `EventHandler`):
  JUCE's hosting was called from the wrong thread and the tests crashed.
  Both now as JUCE's (the version from CMake into the code, Info.plists
  and `moduleinfo.json`; `RunLoopLinux.h`), and the comparison's little
  host gives a run loop on Linux and marks any call from another thread,
  so the comparison itself would show it. Build 895 then passed on
  Windows; its Mac job was cancelled by GitHub part-way (no step failed),
  and on Linux it found three more, past where 894 had crashed: the VST3
  didn't load (the run loop's interface IDs weren't defined in it), the
  LV2's window kept its size when the host's scale changed with no resize
  feature given (JUCE's scale manager sizes its window itself), and the
  LV2's message from note 126 came out a block early (JUCE's message
  thread in a plug-in waits a millisecond between looks; the own one woke
  at once). All three now as JUCE's. Build 896: Windows passed, the Mac
  job was never given a machine (cancelled after 15 minutes' wait), and
  on Linux the LV2 tests crashed: the plug-in's thread, now waking every
  millisecond, woke after the host had unloaded the plug-in. It's now
  stopped and waited for as the plug-in goes, as JUCE's MessageThread is.
- Layer 7, piece 5a (16 December): the MIDI and sound types as kf's,
  each listed beside JUCE's for the same inputs and held to it:
  `kf::midi::Message` (MidiMessage.*: every maker and question on every
  status byte and random bytes, 17,177 lines, 0 differ; it first found
  JUCE's MMC goto fields read 0 when not one), `kf::midi::Sequence` and
  `kf::midi::MidiFile` (MidiFile.*: sequences added, matched, joined and
  cut, files written, read back and read from random and broken bytes,
  10,113 lines, 0 differ), `kf::audio::ADSR` (Envelope.h, 17,950,430
  samples bit for bit), `kf::audio::ScopedNoDenormals` (Denormals.h, the
  register as JUCE's sets it), `gainToDecibels` (Gain.h) and `vec::add`
  (AudioBuffer.*), each shown failing first by breaking it on purpose
  (Tests/App/TestOwnSoundTypes.cpp; core tests in TestMidiMessage.cpp).
  One difference, where JUCE's answer is undefined: a note-on whose
  note-off was deleted lets go of it (JUCE's points at freed memory, and
  read a new event made at the same address in the comparison). Kalibre's
  code moved onto them: MIDI import and export, the browser's preview and
  scan, KalibreRender's library (MidiFile); note names and pitches, the
  VST3 and CLAP hosting's messages, the built-in instruments, the drum
  devices and Morph (Message); every `Decibels`, `FloatVectorOperations`,
  `ADSR` and `ScopedNoDenormals`. Left to 5b and 5c, with what they're
  tied to: the messages put in JUCE's `MidiBuffer` and the MIDI inputs'
  (`MidiInputCallback`, surfaces, sync, network MIDI), `BigInteger`
  (JUCE's `AudioIODevice`'s channels), `AudioChannelSet` and
  `AudioPlayHead` (the graph and hosting). MIDI-CI isn't used by Kalibre:
  the 29 the count gives are Kalibre's own names that are also MIDI-CI's
  (`Reader`, `Writer`, `Device`). JUCE in Kalibre: 9,320 uses.
- Layer 7, piece 5b, first step (16 December): Kalibre's own device
  manager, `kf::audio::DeviceManager` (DeviceManager.*), with the shape
  every card is given (`kf::audio::DeviceType`, `Device`,
  `DeviceCallback`), `Channels` in place of `BigInteger` and the load
  measure (AudioDevice.h), JUCE's `AudioDeviceManager` rule for rule.
  Held to it on made-up cards, one description in both shapes, 33 steps
  and five fresh starts (the default pair that share a rate, the nearest
  rate and size and the second opening when the sizes change, channels
  by hand, a card not there, one that won't open, a kind no longer
  there, a card unplugged, switching kinds, two callbacks summed and a
  long block cut), every line the same, and shown to catch four breaks
  (TestOwnDeviceManager.cpp). One thing JUCE does that looks like a slip
  is kept: a card's error never reaches the callbacks. Next in 5b: the
  cards (OwnAudioDevice) in this shape, the engine, the preview, the
  bench and the tests on it, the Audio tab as Kalibre's own view, JUCE's
  device kinds and `KALIBRE_JUCE_DEVICES` gone. Found on the way: nothing
  writes Audio.xml, so the card chosen in the Audio tab isn't kept from
  one launch to the next (it was so from the start); to be fixed in 5b,
  from a test that fails first.
- Layer 7, piece 5b, second step (16 December): the engine, the sound
  previews and the Audio tab on Kalibre's own device manager; JUCE's
  `AudioDeviceManager`, its device kinds and `KALIBRE_JUCE_DEVICES` gone.
  The cards (OwnAudioDevice) are in kf's shape; the tests that compare them
  with JUCE's CoreAudio, ALSA, JACK and WASAPI see them through a small
  test-side converter (OwnDeviceAsJuce.h), so what they check is unchanged.
  The manager gained JUCE's Test sound and level meters (five more steps,
  the same; a missing fade-in caught). Audio.xml is now written whenever the
  choice changes, from a test that failed first, so the card chosen comes
  back. The Audio tab is Kalibre's own view (AudioSetup), compared with
  JUCE's AudioDeviceSelectorComponent as Kalibre made it, on made-up
  cards: every control, its words, place, offer and choice, in 15 steps,
  every line the same; it found one difference (JUCE looks for cards
  after a kind is chosen, not before) and catches a wrong gap and a wrong
  channel rule. Kept: the Mac's Bluetooth MIDI button (the Mac's own
  pairing window, `kf::midi`). Left out: JUCE's MIDI Output box, because
  nothing in Kalibre ever played to the output chosen there (tracks and
  sync name their own); the MIDI inputs' ticks now say which ports Kalibre
  listens to (all, until one is unticked) rather than JUCE's list, which
  Kalibre never read. Not shown: Control Panel and Reset Device, which
  JUCE offers only for ASIO cards, which Kalibre doesn't use.
  Then (third step): the MIDI port lists the track input menu and the
  Studio panel offer are Kalibre's own (`ownmidi::inputPorts`,
  `outputPorts`), compared with JUCE's name, identifier and order (a
  reversed order caught), and JUCE's outputs, the fallback where a build
  has no MIDI of its own, are gone: there, as with JUCE, there are none.
  `BigInteger` is left only in the engine's stand-in for JUCE's graph
  player, which goes with 5c.
- Layer 7, piece 5c, planned (16 December), measured: the app still has
  JUCE's `AudioBuffer` 370 times (81 files), `MidiBuffer` 164 (50),
  `AudioPluginInstance` 214 (63), `AudioProcessor` 161 (54),
  `AudioChannelSet` 62, `AudioPlayHead` 21, `AudioProcessorGraph` 41 (6),
  and `OwnProcessor`, which hands Kalibre's own devices to JUCE's graph,
  181. Most built-in devices are already `kf::audio::Processor`s; what is
  JUCE's is the graph they sit in, the plug-in side (JUCE's format
  manager, CLAP's host, which is a JUCE plug-in format, the helper's
  stand-in `PluginApart`, `TimedPlugin`, `HostedProcessor`, ARA) and the
  buffers code passes around. In steps, each committed:
  1. The graph's and the audio files' ways back gone (`KALIBRE_JUCE_GRAPH`,
     `KALIBRE_OWN_GRAPH`, `KALIBRE_JUCE_AUDIO_FILES`). A test can still have
     JUCE's graph play the nodes, as the reference the graph tests compare
     with, until step 4.
  2. CLAP hosted by Kalibre's own host, as a `kf::plugins::Plugin`.
  3. The plug-in manager without JUCE's format manager: every host makes a
     `kf::plugins::Plugin`, the scan is Kalibre's own only; `KALIBRE_JUCE_SCAN`
     and `KALIBRE_JUCE_HOSTING` gone (the tests that compare with JUCE's
     open JUCE's formats themselves).
  4. The graph holds `kf::audio::Processor`s, not on JUCE's
     `AudioProcessorGraph`; `OwnProcessor`, `TimedPlugin`'s and
     `PluginApart`'s JUCE halves gone. The graph tests' JUCE references
     are recorded from JUCE's graph before it goes, and compared with
     after.
  5. JUCE's `AudioBuffer`, `MidiBuffer`, `AudioChannelSet` and
     `AudioPlayHead` out of the app; the built-in devices' windows off
     `AudioProcessorEditor`.
- Layer 7, piece 5c, step 1 (16 December): `KALIBRE_JUCE_GRAPH` and
  `KALIBRE_OWN_GRAPH` no longer bring JUCE's graph back (the test, changed
  to say so, failed first on the old code); JUCE's readers and writers,
  `KALIBRE_JUCE_AUDIO_FILES`, gone from `kal::audiofile`.
- Layer 7, piece 5c, steps 2 and 3 (16 December), done as one: the plug-in
  manager keeps a list of Kalibre's own formats (`PluginFormats`: Audio
  Units on the Mac, VST3, LADSPA and LV2 on Linux, CLAP, in JUCE's default
  order), where it kept JUCE's format manager; the scan's helper makes the
  same list. CLAP's finding and opening are functions of its own host now,
  `ClapPluginFormat` (a `juce::AudioPluginFormat`) gone; its folder walk is
  compared with JUCE's `RangedDirectoryIterator` on a made-up folder
  (bundles, deep files, hidden, any case: the same, in the same order; a
  hidden file left out caught). `KALIBRE_JUCE_SCAN` and
  `KALIBRE_JUCE_HOSTING` are gone: the scan comparison asks JUCE's formats
  itself, and the tests that compare hosting ask for JUCE's with
  `vst3::choose (false)` (and the like), which the test program answers
  with JUCE's hosting (`PluginManager::juceHostingForTests`, never set in
  Kalibre). One change: the scan's helper learns what a plug-in sends and
  its channels by opening it with Kalibre's own hosting, not JUCE's (the
  same answers, proved in layer 4). The tests' made-up format moved to the
  new interface (an API move). Plug-ins still come out held for JUCE's
  graph (`juce::AudioPluginInstance`) until step 4.
- Layer 7, piece 5c, step 4, part 1 (16 December): one device type of
  Kalibre's own, named `kal::DeviceInstance` (`kal::Device` is the song's
  device in the model): a `kf::audio::Processor` with its sets of channels
  (JUCE's rules ported, its "next best" layout search included), latency,
  bypass, programs, state, play head, offline, suspension and callback lock,
  and listeners by JUCE's `AudioProcessorListener` names. Proved against
  JUCE's processor in three tests (2,316 answers about sets under eight kinds
  of rule, none differ). `OwnProcessor` holds one and shows it to JUCE, the
  sets kept the same both ways, so callers can move to it a group at a time
  (part 3) while the graph is still JUCE's.
- Layer 7, piece 5c, step 4, part 2 (16 December): the stand-in of a
  plug-in apart is a `kf::plugins::Plugin`, held in `OwnProcessor` as the
  other hosts' plug-ins are, so every device Kalibre plays is now one of
  Kalibre's own behind the same holder (JUCE's hosting remains only for
  tests to compare with). Its window is the holder's panel for its kind.
  Done before part 1, because with it the one device type has only one
  kind of thing to hold. `HostedProcessor` moved to the tests (only the
  IVI comparison used it).
- Layer 7, piece 5c, step 4, part 3 begun (17 December): the device owns
  itself. Every maker gives a `DeviceInstance` (the plug-in manager, every
  format's `create`, the stand-in apart, every built-in device), which owns
  the processor; JUCE's view of it is an `OwnProcessor` it lends
  (`juceFace()`, made when first asked), for the graph's node and the
  windows until they're Kalibre's own. The first group of callers moved:
  the Container, X/Y Morph, the splits, Kalibre Drums, Drum Pads, Offline
  Effects, plug-in pictures, the helper apart, the scan's look at each
  plug-in, the sidechain and ScaleView's start, and `TimedPlugin`, which
  holds the device. The Container and Offline Effects play devices straight
  on Kalibre's own buffers; the others through the face until their
  buffers are Kalibre's (step 5). JUCE's hosting is out of
  `PluginManager::create`: the tests that compare with it ask for it
  themselves (`createByJuceIfAsked`, which a helper a test starts asks
  too; null in Kalibre), so every comparison still has JUCE's half. The
  tests' fake format's plug-in is one of Kalibre's own now, its window the
  panel for its kind (an API move). The engine hears each device itself
  (knobs touched, latency, settings changed), not JUCE's face. Two LV2
  tests caught two slips on the way: the face must outlive the plug-in
  while it's deleted (a plug-in closes its window through its holder, as
  with JUCE's), and a test asking for JUCE's hosting must get JUCE's
  answer even when it's none (JUCE has no LV2 on the Mac). The second
  group: automation, modulators, MIDI learn, Load Again, Random Settings,
  the agents' and ReaScript's parameter calls and the plug-in report hold
  the device's own parameters, not JUCE's stand-ins (which only passed the
  value through). The third: windows opened and found from the device
  (`DeviceInstance::hasEditor`, `getActiveEditor`, `editors::open`), and
  the panels' knobs tied to the device's own parameters through Kalibre's
  own `kf::audio::ParameterAttachment` (proved against JUCE's: the same
  values told and set, the same gestures). What's left of part 3: the
  windows themselves (JUCE's `AudioProcessorEditor` shells), which step 5
  replaces.
- Layer 7, piece 5c, step 4, part 4 (17 December): the graph holds
  Kalibre's own processors, and is no longer JUCE's graph. First JUCE's
  graph's answers were kept as files (`Tests/App/References/graph/`: the
  busy song's two renders, and what it said while parts were prepared,
  connected and taken out), recorded with `KALIBRE_RECORD_REFERENCES=1`
  and checked by a second run, to the last bit. Then `ParallelGraph` holds
  `DeviceInstance` nodes with its own ids and connections (`kal::graph`,
  JUCE's rules and order) and ends (`GraphEnd`); the mixer's parts are
  Kalibre's processors wrapped by `DeviceInstance` (no `OwnProcessor`);
  `TimedPlugin` is a `kf::audio::Processor` around the plug-in's device;
  the engine is a `kf::audio::PlayHead`; the workers join the sound card's
  `os_workgroup_t` themselves; JUCE's player and its sound card stand-in
  are gone from the engine (`OwnPlayer` only, which picks the device's
  channels, as JUCE's player did for a JUCE graph). Bypass and offline
  moved up from `kf::plugins::Plugin` to `kf::audio::Processor`. The graph
  tests compare with the kept files (the Mac to the last bit, elsewhere
  within 1e-5); the player test lets JUCE's player play Kalibre's graph
  through a JUCE processor around it, as before (JUCE's own graph feeds a
  channel the sound card no longer has from whatever its buffer held, so it
  can't be the reference there). What's left of JUCE in the graph's
  neighbours: `pluginOf` lends JUCE's face for the windows and ARA (step
  5).
- Layer 7, piece 5c, step 5 measured and planned (17 December). Left in
  the app: JUCE's `AudioBuffer` 118 times (44 files: the devices' own
  workings, the sample editor, previews, audio editing, Orchestra, the
  export's MP3 writer), `MidiBuffer` 27 outside kf (the devices that sort
  MIDI: Morph, the Lua tools, Kalibre Drums, Drum Pads, the splits),
  `AudioChannelSet` 34 (the VST3 and AU hosts, `OwnProcessor`,
  `PluginApart`), `AudioPlayHead` 1, and the windows: 20 kinds of built-in
  device give their panel as JUCE's `AudioProcessorEditor`, registered on
  `OwnProcessor` (`setPanel`), a hosted plug-in's view goes in a
  `PluginViewEditor`, and the rack, plug-in windows, Orchestra, the
  containers and pictures hold `AudioProcessorEditor`s (110 uses, 38
  files); ARA starts its sessions on JUCE's face (`AraHost`, 7).
  `AudioPluginInstance` (85) and `AudioProcessor` (43) remain only for
  these. In four parts, each built and tested:
  1. **The buffers.** The devices' own workings and the app's sound
     (editing, previews, files, Orchestra) on `kf::audio::Buffer` and
     `kf::midi::Buffer` (proved against JUCE's in layer 6), a file or
     group at a time.
  2. **A device's window of Kalibre's own**, `kal::DevicePanel` (the panel
     a device kind gives, still a JUCE component inside until piece 6),
     registered on `DeviceInstance` by the processor's kind, not on
     `OwnProcessor`; a hosted plug-in's view in one; `editors::open
     (DeviceInstance&)` gives one, and the rack, plug-in windows,
     Orchestra, the containers, the drum machines and pictures hold it.
     `AudioProcessorEditor` gone from the app.
  3. **ARA** started on the device's own plug-in (the VST3 or AU host's
     ARA factory), not JUCE's face.
  4. **The face gone**: `OwnProcessor`, `juceFace`, `pluginOf`,
     `PluginViewEditor` and the `AudioChannelSet`, `AudioPlayHead`,
     `AudioPluginInstance` and `AudioProcessor` uses left in the hosts
     and `PluginApart`; the tests that compared with the face ask JUCE's
     hosting themselves, as the others do.
- Layer 7, piece 5c, step 5, parts 1 and 2 (17 December). The buffers:
  the app's sound and the devices' workings on Kalibre's own (113 changes
  in about 40 files); a whole MIDI message added to Kalibre's MIDI buffer
  as JUCE's `addEvent (const MidiMessage&, int)` (test first). The
  windows: `kal::DevicePanel` ported from JUCE's `AudioProcessorEditor`,
  every rule compared step by step with JUCE's on the same calls; panels
  given by kind on `DeviceInstance` (`setPanel`), which makes them, keeps
  one active as JUCE's processor did, and hears when one goes. JUCE's face
  (`OwnProcessor`) makes no windows now. The VST3, AU, CLAP and LV2 hosts
  hold their device, not its face, to close a plug-in's window as it goes.
  A device with no window of its own gets JUCE's generic list in a panel
  (`editors::GenericPanel`) until the face goes in part 4. JUCE's own
  editors stay only in the tests comparing JUCE's hosting with Kalibre's
  (`editors::JuceOwned`) and in a plug-in apart's helper, which still
  hosts through JUCE until part 4.
  The tests reach a device's window through `testing::openWindow`,
  `activeWindow`, `makeWindow` and `hasWindow` (`Tests/App/MadeDevice.h`),
  which ask the device for Kalibre's hosting and JUCE's processor for
  JUCE's (an API move: JUCE's face for a device opens none now). Each
  panel test was seen to fail with the panel broken on purpose (limits
  taken from a panel with a constrainer of its own; a second panel made
  while one was open); the resize test, brand new, gained the step that
  shows the first. The rack's own strip for a device, `DevicePanel` until
  now, is `RackPanel`. The run of the tests step 5 touches found a plug-in
  apart said to have no window: its helper holds the plug-in through
  JUCE's face and asked that face, which opens none now; the helper asks
  the device behind it (`editors::hasWindow`, `openAny`) and holds either
  kind of window (`editors::AnyOwned`).
- Layer 7, piece 5c, step 5, part 3 (17 December): ARA starts from the
  device (`startAra (DeviceInstance&)`): a plug-in apart's in its helper,
  as before; a plug-in Kalibre hosts from its own ARA factory and joined
  through its own extension (`startAraHere (kf::plugins::Plugin&)`), the
  session holding Kalibre's plug-in or JUCE's, never the face. The engine
  keeps each session's device, not the face, and stops and restarts the
  device itself around ARA's changes. JUCE's way is left for the tests
  comparing JUCE's hosting and for a helper that still hosts through JUCE
  (part 4). The ARA tests start it on the device whenever Kalibre made the
  plug-in, so every comparison with JUCE's hosting (the sound cancelling
  to the sample, the same edit kept, either's edit opening in the other)
  goes through the new way.
- The same run found an LV2 plug-in's window told the rate 48000 where
  JUCE's hosting tells it 0, when the plug-in is prepared without a rate
  set: the window now asks the device, and the device took the rate from
  `prepareToPlay`, which JUCE's processor never does (the graph sets it
  first; the device type's test had set JUCE's by hand). Now JUCE's rule,
  from a test comparing the two that failed first ("…a device prepared to
  play is given no rate by it…"); the graph's node already sets the rate
  first, so what plays is unchanged.
- Layer 7, piece 5c, step 5, part 4 measured and planned (17 December).
  JUCE's face for a device (`OwnProcessor`) is left in the app for the
  engine's `instance()` (38 calls: the Controller, the rack, patches,
  random songs, the render tool), JSFX's export and the Lua tools' holder,
  and the routes ARA and the windows keep for it; the hosts use JUCE's
  `AudioChannelSet` (VST3 13, AU 11, LV2 2, `PluginApart` 5); a plug-in
  apart's helper plays the face (or JUCE's hosting, when a test asks);
  and the tests drive devices through it (`testing::Made`: 114
  `instance` calls, 81 `OwnProcessor`, 88 `AudioProcessor`). In four
  pieces, each built and tested:
  - **4a** the app and engine ask the device: `instance()` and `pluginOf`
    gone, JSFX's export and the Lua tools held by the device.
  - **4b** Kalibre's own channel set (`kf::audio::ChannelSet`: what the
    hosts use of JUCE's, the sets by count and their names), proved
    against JUCE's, and the hosts on it.
  - **4c** the helper plays the device on Kalibre's buffers and hears its
    parameters as Kalibre's; JUCE's hosting there only when a test asks
    (until piece 8).
  - **4d** the tests drive the device; then `OwnProcessor`, its stand-in
    parameters, `juceFace` and the routes kept for it go.
- 4a done (17 December): the engine's `instance()` and `pluginOf` are gone
  (the 152 calls ask `deviceInstance`, the device, whose state, sets of
  channels and parameters they read); `Controller::deviceOf` by JUCE's
  processor is gone; a JSFX's export, its placement and the helpers that
  look inside it, a Lua tool's block and errors, and Instant Virtual
  Instrument's demo take the device, and a JSFX and a Lua tool hold their
  device, not its face. The tests drive the engine's devices the same way;
  where a test's own helpers still take JUCE's processor (Made's face),
  `MadeDevice.h` gives them the device behind it, or its face, until 4d.
- 4b (17 December): `kf::audio::ChannelSet`, JUCE's `AudioChannelSet` ported
  rule for rule, and `kf::audio::coreaudio`, JUCE's `CoreAudioLayouts` (the
  Mac's layout tags), each compared with JUCE's in
  `Tests/App/TestChannelSet.cpp` (every speaker, every named set and count,
  text good and bad, wave masks, every tag, layouts by bitmap, by channel and
  in order, sets built by chance); the Audio Unit and VST3 hosts use them.
  Manual page: `docs/framework/channel-set.md`.
- 4c (17 December): a plug-in apart's helper plays Kalibre's own device, not
  JUCE's face for it: its parameters, play head, state, sets of channels,
  window and ARA the device's (`Played`: `OwnPlayed`, and `JucePlayed` for
  JUCE's hosting when a test asks, until piece 8). What it tells Kalibre is
  what the face told (each set as JUCE's usual one for its count, each
  parameter as its stand-in said it), so Kalibre's side is unchanged.
- 4d (17 December): JUCE's view of a device is out of the app.
  `DeviceInstance::juceFace` is gone, and `OwnProcessor` (with its stand-in
  parameters) moved to `Tests/App/`. Moving every test onto the device now
  would rewrite them twice, since piece 8 takes them off JUCE anyway, so
  the tests' `testing::Made` holds its own view of its device until then
  (an API move). The hosts' `isOwn` and ARA ask the device; the tests ask
  through their own `isOwn` for a view. A device with no window of its own
  had JUCE's generic editor drawn on the view, so first came Kalibre's own,
  `editors::GenericPanel` (`Source/Engine/GenericPanel.cpp`): JUCE's
  `GenericAudioProcessorEditor` ported rule for rule onto the device's
  parameters and a plug-in's groups. It is proved against JUCE's in
  `Tests/App/TestGenericPanel.cpp`: size, every row's control, place and
  words, each control used (the parameter's values and gestures), changes
  shown. That covers a device with every kind of parameter, a plug-in with
  groups in groups, and all 34 of Kalibre's own devices. No differences;
  with the two-step rule broken on purpose, 184,860.
- Step 6 (17 December): no JUCE in Kalibre's own hosts. The VST3, AU and
  CLAP hosts take and give Kalibre's own description
  (`kf::plugins::Description`) and words (`kf::String`), and the plug-in
  manager hands them on without turning them into JUCE's and back. What
  a song or the plug-in list keeps is made exactly as JUCE made it: an
  AU's identifier (its four letters a byte each), names read from the
  system to their first nul, and a CLAP's number, JUCE's hash of its id
  read a byte a letter (a test with accented ids failed first with
  Kalibre's own text hash, which reads UTF-8). The VST3 host held the
  message thread with JUCE's `MessageManagerLock` while it set a plug-in
  up from another thread; Kalibre's own `kf::messages::MessageThreadLock`
  is JUCE's ported step for step, proved against it. Windows' Common Files
  folder joined `kf::File`'s places. Kalibre's hosts are switched on for
  ARA by their own `KALIBRE_HOSTS_ARA`. What's left of JUCE in them is the
  VST3 window's frame (a `DevicePanel`, until the windows' piece). The
  tests that compare with JUCE's hosting keep JUCE's description through
  stand-ins in `Tests/App/MadeDevice.h` (an API move, until piece 8). The
  full run also caught a test of plug-ins apart that held a device after
  its view had let it go (a fault in the tests' own `Made` since 4d):
  `Made::take` hands one over with its view gone first. And 4d's
  every-device test took 6 minutes 42 seconds (past the run's limit): it
  tried twice as many controls as a panel has, each with fixed waits. It
  now tries each control once, and waits until the panel is still and
  past its first look at the parameters (JUCE's 100 ms timer), not a
  fixed time: 3 minutes 40 seconds, 0 differences twice. Kalibre's own
  `kf::ScopedValueSetter` (JUCE's) joined `Locks.h` for the hosts.
- Step 7 (18 December): JUCE's hosting for the tests out of Kalibre.
  Measured first: outside the windows (piece 6), JUCE's plug-in types were
  left only where tests compare with JUCE's hosting, and in ARA. Now the
  test program keeps JUCE's hosting itself (`Tests/App/JucePlayed.h`:
  `testing::setJuceHosting`, `juceIfAsked`, the helper's `JucePlayed` with
  JUCE's info and layouts on the wire, byte for byte as before;
  `Tests/App/JuceEditors.h`: JUCE's editors). Kalibre keeps hooks with no
  JUCE in them: `PluginManager::juceToCompareForTests` (whether it's
  there), `PluginApart::otherPlayedForTests` (what a helper plays then,
  an `apartplayed::Played`, its own header now),
  `apartwindow::Host::open (opener, …)`, and `editors::otherWindows()` (how
  a window asks one that isn't a device's panel). Presets read a
  parameter's kind by JUCE's numbers, written out. The render tool's
  Orchestration Helper picture looked for JUCE's editor, which Kalibre
  hasn't made since 4d; it finds the device's panel now. Left of JUCE's
  plug-in side in Kalibre: ARA, and the windows (`PluginViewEditor` and
  the rest, piece 6).
- Step 8 (18 December): ARA without JUCE. Kalibre's ARA document
  (`AraHost.cpp`) was built on JUCE's ARA host model (`juce_ARAHosting`,
  1,238 lines with its comments). It's Kalibre's own now, `kal::ara` in
  `Source/Engine/AraModel.h`: JUCE's edit guard, its objects (audio
  source, modification, playback region, musical context, region
  sequence), its renderers' lists of regions and its document, ported rule
  for rule onto ARA's own host library (AGPLv3, as JUCE's), down to the
  order things are let go of. ARA's host library is still compiled by
  JUCE's module while that's built; `AraModel.cpp` compiles it once JUCE's
  ARA hosting is gone (piece 9). `AraHost` asks a plug-in for ARA through
  `AraPlugin` (its factory, its join), with no JUCE in it; Kalibre's own
  hosting gives its own, and the tests give JUCE's hosting's
  (`Tests/App/JuceAra.cpp`: JUCE's `createARAFactoryAsync` and
  `bindDocumentToPluginInstance`, ported there). A new test,
  `TestAraModel.cpp`, tells JUCE's model and Kalibre's the same story on
  a pretend plug-in document that writes down every call, and they must
  match call for call; it was proved by breaking Kalibre's twice (an edit
  begun for every change: 58 calls differ; every struct a byte longer: 6
  checks fail). Found on the way, in JUCE's: a plug-in's renderer let go
  while it still holds two or more regions crashes (its list of them is
  changed while it's walked). Kalibre's own never lets one go first, so it
  never met it; Kalibre's copy takes each out instead, from a test that
  crashed first. Left of JUCE's plug-in side in Kalibre:
  `OwnPlugins.h` (JUCE's description to Kalibre's and back), included by
  three files that no longer use it, for step 9 to move into the tests,
  which ends 5c; and the windows (piece 6).
- Step 9 (18 December): the end of 5c. `OwnPlugins.h` moved into the
  tests (`Tests/App/OwnPlugins.h`); no app file used it. No app file
  includes JUCE's plug-in module any more: the 20 that did needed only
  JUCE's window module (`juce_gui_basics`), and the Kontakt drop on the
  Mac JUCE's `NSViewComponent` (`juce_gui_extra`, piece 6's). Found on the
  way: piece 1 had kept Kalibre's own LV2 settings but not the LV2
  standard's own descriptions, which the LV2 host still took from JUCE's
  `juce_LV2Resources.h`. They're built in from Kalibre's own copy of LV2
  now (`Lv2Bundles.h`, by `tools/lv2_bundles.py`, JUCE's script ported),
  held to JUCE's byte for byte by a test that failed first on every file
  (JUCE's script made each tab four spaces). JUCE's plug-in module is still
  built and linked, for the tests' JUCE hosting and ARA's host library,
  until pieces 8 and 9.
- Layer 7, piece 6 measured and planned (18 December). JUCE's window and
  drawing names left in Kalibre's code (not the tests): 1,326, of which the
  bridges hold most (`UiJuce` 322, `Theme`'s look 301, `DrawJuce` 116);
  then the windows' JUCE parts: every built-in device's panel is still a
  JUCE component (`DevicePanel`, 20 kinds, and `GenericPanel` on JUCE's
  sliders and tree), held in Kalibre's windows by `uikf::Foreign`, as are a
  plug-in's view (`PluginViewEditor`, the VST3 frame, the rack's
  `PluginClip`), the menu bar on Windows and Linux (JUCE's
  `MenuBarComponent`) and the Kontakt drop (`NSViewComponent`); pictures
  (`juce::Image` and its PNG, 13 files), text measured by JUCE's shaper
  (`GlyphArrangement`, `juceMeasurer`); Lua's `gfx.showmenu`, ysfx's JUCE
  view for JSFX drawing, drag and drop (`DragAndDropTarget`, 8 files) and
  the screen reader's JUCE half (`AccessibilityHandler`). In eleven steps,
  each built, tested and committed:
  - **6a, the windows' JUCE parts.** (1) JUCE's windows gone
    (`KALIBRE_JUCE_WINDOWS`: JUCE's `DocumentWindow` in the main, settings
    and plug-in windows, the toolbox's box, Battle Pass). (2) JUCE's menus
    gone (`KALIBRE_JUCE_MENUS`, `KALIBRE_OWN_MENUS=off`): every menu and
    combo box list Kalibre's own (the Mac's own on the Mac, drawn on Windows
    and Linux), the menu bar on Windows and Linux a drawn view of Kalibre's
    own, and the menu bar's model Kalibre's own (names and menus, as the
    Mac's menu bar already asks). (3) JUCE's file panels gone
    (`KALIBRE_JUCE_FILE_PANELS`); on Linux with neither kdialog nor zenity,
    where JUCE drew a browser of its own, a drawn panel of Kalibre's own.
    (4) A device's panel a view of Kalibre's own: `DevicePanel` off JUCE's
    component (its limits, corner and scale ported, held to JUCE's as
    now), each built-in device's panel, and `GenericPanel` on Kalibre's
    own controls (its layout and every control's use held to JUCE's as
    now); the rack and the plug-in windows hold them as views, so the
    render tool draws the rack's panels again. (5) A plug-in's own window
    without JUCE: `PluginViewEditor` and the VST3 frame gone (the plug-in's
    view straight in a `kf::ui::NativeChild`), `NativeChild` on each
    system's own embedding (no `NSViewComponent`, `HWNDComponent`,
    `XEmbedComponent`), the rack's `PluginClip`, the Kontakt drop and a
    plug-in apart's window; `uikf::Foreign` gone. (6) Windows' film on
    Media Foundation (`IMFMediaEngine`), `KALIBRE_JUCE_VIDEO` and
    `juce_video` gone, its two tests run on CI's Windows.
  - **6b, pictures and text.** (7) `kf::draw::Image`, PNG read and written
    by each system's own (ImageIO, WIC, Cairo), proved against JUCE's
    reader and writer; the plug-in pictures, the browser, the Lua tools,
    the render tool and the tests' pictures on it. (8) One font type,
    `kf::draw::Font`, and text measured by Core Text, DirectWrite and Pango
    (the measurers the windows already draw with) in place of JUCE's shaper,
    proved against JUCE's widths and carets.
  - **6c, the look and the bridges.** (9) Lua's `gfx.showmenu` on
    Kalibre's menus; JSFX drawing in a view of Kalibre's own in place of
    ysfx's `graphics_view.cpp`. (10) Drag and drop and the screen reader
    off JUCE. (11) The bridges gone: `JuceView` and the rest of `UiJuce`,
    `DrawJuce` (pictures and tests drawn by each system's own canvas),
    `Pen`'s JUCE half, `Theme`'s `LookAndFeel`.
  The largest are 4, 5 and 11.
- Piece 6, step 1 (18 December): JUCE's windows gone. `KALIBRE_JUCE_WINDOWS`
  no longer brings back JUCE's `DocumentWindow` for the main window, the
  settings and plug-in windows, Battle Pass or the toolbox, from a test that
  failed first ("…every window is Kalibre's own…; KALIBRE_JUCE_WINDOWS=on
  no longer brings JUCE's back"). On Linux the app needs its own window's
  headers (X11, Cairo, Pango), as CI has. The tests comparing a settings
  window with JUCE's make JUCE's in the test program
  (`Tests/App/JuceWindows.h`, through `SettingsWindow::otherWindowForTests`)
  until piece 8; tests that allowed JUCE's window when the switch was on
  now ask for Kalibre's (an API move).
- Piece 6, step 2 (18 December): JUCE's menus gone. `KALIBRE_JUCE_MENUS`
  and `KALIBRE_OWN_MENUS` no longer bring back JUCE's `PopupMenu`, from a
  test that failed first ("…KALIBRE_JUCE_MENUS=on and KALIBRE_OWN_MENUS=off
  no longer bring JUCE's back (layer 7)"); the Mac always sets its own menu
  bar. On Windows and Linux the menu bar is Kalibre's own
  (`kf::ui::MenuBar`, JUCE's `MenuBarComponent` ported, its look in
  `Look::menuBarItemWidth`, `drawMenuBarBackground`, `drawMenuBarItem`),
  and `MainView` is no longer JUCE's `MenuBarModel` (`menuBarNames`,
  `menuFor`). Its test against JUCE's on the screen beside it failed first
  (the names after the first drawn off to the left: `draw::Moved` moves by
  minus its offset) and with Right going two along and the pointer not
  switching; the bar's picture is 0 pixels apart. JUCE's own pointer steps
  can't be asked when another window lies over its bar (it asks the system
  which window is at the point): then they're held against its rule. The
  tests comparing menus with JUCE's show it through `Tests/App/JuceMenus.h`
  (`uikf::otherMenusForTests`) until piece 8. Left for piece 7: MenusMac.mm
  still clears JUCE's Mac menu model for `JUCEApplication`.
- Piece 6, step 3 (18 December): JUCE's file panels gone.
  `KALIBRE_JUCE_FILE_PANELS` no longer brings JUCE's `FileChooser` back,
  from a test that failed first ("an Open or Save panel is never JUCE's…").
  The Mac, Windows and Linux with kdialog or zenity were already the
  system's own (layer 5); on Linux with neither, where JUCE drew its own
  browser, Kalibre draws it (`kf::ui::FileBrowser` and
  `kf::ui::FileChooserBox`, JUCE's `FileBrowserComponent`,
  `FileListComponent`, `DirectoryContentsList` and `FileChooserDialogBox`
  ported; docs/framework/file-panel.md), in a window of its own that holds
  the others back (`uikf::showDrawnFilePanel`), its questions Kalibre's.
  Its tests beside JUCE's on the same folder (6 panels, 27 steps; the box's
  buttons, places and questions) failed first: the name box's label 4
  points too wide, the title's height, the Open button 16 too narrow; and
  with a plain sort in place of JUCE's natural one. Added for it: a combo
  box typed into (`ComboBox::setEditableText`, proved against JUCE's and
  failing with its change not told) and JUCE's size words
  (`File::descriptionOfSizeInBytes`). Two differences, both for the
  better: the size and date are drawn in Kalibre's secondary words (JUCE's
  were dark grey on the dark panel), and the window has Kalibre's frame so
  it can be moved. `FilePanels::flagsFor` keeps JUCE's numbers, now
  `FileBrowser`'s. The folder is read when shown, not on a thread.
- Piece 6, step 4, split in two (18 December): **4a**, every device's
  window a view of Kalibre's own, with `GenericPanel`'s JUCE list held as
  one JUCE part inside it for now; **4b**, `GenericPanel` on Kalibre's own
  controls, held to JUCE's as now.
- Piece 6, step 4a (18 December): `kal::DevicePanel` is a
  `kf::ui::View`, its limits, corner and the host's scale ported from
  JUCE's `AudioProcessorEditor` (`kf::ui::BoundsConstrainer` and
  `kf::ui::ResizableCorner`, JUCE's `ComponentBoundsConstrainer` and
  `ResizableCornerComponent`; docs/framework/resizing.md), and every
  built-in device's window with it (the synth, sampler, Trombolese, Drums,
  Drum Pads, Container, Multiband, Stereo Split, X/Y Morph, Scale View,
  the JSFX, the hardware insert, the clip launcher, Instant Virtual
  Instrument, the Lua and gfx tools, the Note Splitter, and a plug-in's
  own, `PluginViewEditor`). The plug-in windows hold the panel straight;
  the rack, a plug-in apart's helper and the tests carry it in JUCE
  (`editors::Carrier`, a drop carrier, so a dragged sound still reaches the
  sampler and the pads) until step 5. Added to every view, each proved
  against JUCE's (`Tests/App/TestResizing.cpp`): a child kept on top
  (`setAlwaysOnTop`), a view watched as it moves and goes
  (`View::Watcher`), the diagonal resize pointer. A panel watched, not
  owned, is `kf::WeakReference<DevicePanel>` (JUCE's `SafePointer`).
  Kontakt's hidden window for the .nki drop is a window of Kalibre's own,
  never given the keys; the drop finds the plug-in's native view in the
  panel (`kf::ui::NativeChild`, where it looked for JUCE's
  `NSViewComponent`), its test moved with it. Found by the generic list's
  test, which failed first: a JUCE part in a view JUCE carries took its
  place only once moved (empty); now at once. The panel parity test, the
  generic list's and the hosting tests changed for the API move only (a
  device's panel read through its own calls, carried for the tests by
  `editors::carry`). Left as JUCE's was, for step 5: the host's scale is
  kept (`DevicePanel::scale()`, compared with JUCE's transform) but not yet
  drawn smaller (JUCE drew the panel scaled; used only for a plug-in that
  can't scale itself, on Windows' rack, in the offline effects strip and a
  helper's window, where the plug-in's own view was clipped either way);
  the offline effects strip takes a plug-in's view out before closing it,
  as before; the Drums' rows take a sound dragged onto them in a window of
  Kalibre's own, not through the rack's panel, as before.
  Its run of the 312 tests it touched, each alone: four failed on the
  API move (a test finding the panel inside its carrier, the container's
  inner panel through `editors::panelOf`, which now sees the rack's carrier
  too) and one on a real change, "own LV2 (0199, layer 4): the plug-in
  deleted with its window open…": the plug-in deleting its open panel
  (0056) left JUCE's carrier standing, where the panel had been JUCE's
  component itself; the carrier now goes with its panel. The fifth, "questions:
  plug-ins in the rack step aside too…", is one of this Mac's known ones.
  The resize corner's new test failed first on a drag by fractions (JUCE
  rounds the whole move, Kalibre's cut it short); fixed from it.
- Piece 6, step 4b (18 December): `GenericPanel` on Kalibre's own tree
  (`kf::ui::TreeView`, JUCE's `TreeView` ported; docs/framework/tree-view.md)
  and controls (`TickBox`, `Button` with JUCE's connected edges,
  `ComboBox`, `Slider`, `Label`), the look's tree from Kalibre's look.
  Held to JUCE's as before, both now in Kalibre's look as in the app (an
  API move: Kalibre's controls take their sizes from Kalibre's look, JUCE's
  from JUCE's default one, which in the test program wasn't Kalibre's): 0
  differences for the device with every kind of parameter, a plug-in's
  groups and all 34 of Kalibre's own devices; the tree alone held to JUCE's
  over 130 steps (`Tests/App/TestTreeView.cpp`). Not ported, as Kalibre
  never uses them: more than one row chosen, dragging rows, keeping which
  are open, lines between rows. Seen side by side
  (`KALIBRE_GENERIC_PICTURES`): the same, but the words a little larger
  than JUCE's (Kalibre's label font is JUCE's 15 points without JUCE's
  default metrics) and a long value not squeezed into its box: for step 8,
  which measures and draws text as JUCE does.
- Piece 6, step 5 measured and planned (18 December). What's left of JUCE
  around a device's window: the rack shows it in `PluginClip`, a JUCE
  component (on the Mac a clipping, scaling native view; on Windows and
  Linux JUCE's transform, the plug-in's own child window cut by a window
  region or an X shape), holding the panel in a JUCE carrier
  (`editors::Carrier`); a plug-in apart's helper shows it in a JUCE window
  (`Overlay`) with the same clip; the plug-in window holds JUCE's editor
  for the tests (`uikf::Foreign`); the swipe watch, the Kontakt drop
  (`NSViewComponent`) and JSFX's view still know JUCE's parts. Kalibre's
  own views can't be drawn shrunk, which the rack needs for its own
  devices. In four parts:
  - **5a. A view's transform**, JUCE's `setTransform` (scaled and moved),
    for Kalibre's views: drawn, found under the pointer, its points and
    area in the window, redrawn and a native child in it placed through
    it; held to JUCE's.
  - **5b. A native child cut and shrunk by what holds it**: the window
    tells a `kf::ui::NativeChild` the part of it that shows and its scale,
    and it cuts itself to that (the Mac: a clipping, scaling view around
    it; Windows: a window region; Linux: an X shape), as `PluginClip` did
    for the rack; the rack's clip a view of Kalibre's own, holding the
    panel itself (no carrier), so the render tool draws its panels again.
  - **5c. A plug-in apart's window Kalibre's own**: the helper's frameless
    window a `kf::ui::Window` (on the Mac in its panel), the clip as in
    the rack; JUCE's editor for the tests held there until piece 8.
  - **5d. The last JUCE holders gone**: the plug-in window's JUCE editor
    (the tests', until piece 8, in the tests' own holder), the swipe
    watch's JUCE areas, the Kontakt drop's `NSViewComponent`, JSFX's;
    `uikf::Foreign` and `editors::Carrier` gone.
- Piece 6, step 5a (18 December): a view's transform, `View::setTransform`
  (`draw::Transform`, `draw::Transformed`), held to JUCE's `setTransform`
  (`Tests/App/TestTransform.cpp`, broken on purpose six ways, each seen to
  fail). Two of JUCE's ways kept that looked like faults: what a shrunk
  view holds isn't cut at its edge (cut once more, its edges were shaded
  fainter than JUCE's), and the cut through a transform is the whole
  pixels around it. One of Kalibre's fixed, from the same test with
  nothing transformed: the window rounded a point half way between two
  away from 0 (JUCE's rounds a half to the even one), so a point at a
  view's very edge found its parent. Run: every allowed app test, each
  alone (728): all pass but the four known on this Mac (the patches kept,
  the two plug-in scans, the rack's step aside); core 473.
- Piece 6, step 5b (18 December): a native child cut and shrunk by what
  holds it. The window tells a hosted view the part of it that shows and
  how much it's shrunk (`Hosted::cutTo`, `Window::shownOf`: every view
  holding it cuts it, every transform over it shrinks it), and
  `kf::ui::NativeChild` cuts itself: on the Mac a clipping view whose
  bounds are scaled around the view the plug-in is in (so the plug-in's
  view is drawn smaller and clicked at its own points, never resized, as
  `PluginClipMac` did); on Windows a window region; on Linux an X shape.
  Every view is told JUCE's `parentHierarchyChanged` (when JUCE tells it,
  kept on top included). The rack's panel holds the device's window in a
  view of its own, shrunk by a transform: no JUCE clip, no carrier; it
  opens the window once it's in one, told by that. A plug-in apart's
  helper is told the part and scale from the same (`showIn` with a JUCE
  part is the tests' until 5d). Questions hide the devices' windows in
  Kalibre's views. Tests: the hook against JUCE's (failed first), what's
  told on every system, the Mac's cut with a red stand-in (broken on
  purpose twice); four tests moved off JUCE's clip. A view carried by JUCE
  (the tests' racks) is told its parents changed when JUCE puts its
  carrier on the desktop or in a part, as JUCE's clip was. Run: every allowed app test, each alone (730): the tests' racks fixed as above; then the failed ones, the piece 6 tests and the apart window's, each alone: all pass but the four known on this Mac (the patches kept, the two plug-in scans, the rack's step aside); core 473.
- Piece 6, step 5c (18 December): a plug-in apart's window on Kalibre's
  own. The helper's window is a bare window of Kalibre's own
  (`Options::bare` on each system: JUCE's peer with no flags on Windows
  and Linux, held to its styles and X properties by tests; on the Mac the
  non-activating panel the helper made itself, now made by `MacWindow`),
  holding the device's panel straight, shrunk by a transform and cut by
  the window as in the rack; keys passed back as Kalibre's own keys; the
  helper's `shown()` (a JUCE part) now `panelShown()`. The tests' JUCE
  editor is held as JUCE's part (`uikf::Foreign`), placed but not shrunk,
  until piece 8. The Mac's bare window and the helper's window ("plug-ins apart: its own window…", Kalibre Synth apart, shown, followed, cut and shrunk) pass here; Windows' and Linux's go to CI.
- Piece 6, step 5d begun (18 December): JUCE's `PluginClip` gone, its
  files now `SwipeWatch*` (the swipe watch, on Kalibre's views only: its
  JUCE areas gone; Linux's X error handler); Theme's questions no longer
  look for it; `PluginApartEditor::showIn` (a JUCE area) gone, the
  helper told only by Kalibre's window. The two tests that used them
  ("plug-ins apart: its own window…" and "…a sideways swipe…") moved to a
  window of Kalibre's own (an API move): the first now expects only the
  part where the half-size plug-in shows, as Kalibre's window tells it.
  Then the tests' JUCE editor out of the app: `PluginWindow` holds a
  device's panel only (the one test that gave it JUCE's hosting's editor,
  "own hosting (0199, layer 4): a plug-in's own window…", holds it in a
  window of Kalibre's own of its own, `JuceEditorWindow`; in a JUCE
  window its picture was a shade off, JUCE's windows being sRGB), and the
  helper shows another window through `apartwindow::Host::Other`, the
  tests' `JuceEditorShown` (`JucePlayed.h`). Left of JUCE's holders:
  `uikf::Foreign` for JSFX's drawing (step 9) and the tests,
  `editors::Carrier` for the tests (piece 8), and Theme's questions
  hiding Foreign views (JSFX's, until step 9).
- Piece 6, step 6 (18 December): Windows' film Kalibre's own, Media
  Foundation's media engine serving frames (`VideoWin.cpp`), drawn into
  the `NativeChild`'s window; opened at once as JUCE's DirectShow one
  (length and size known, a missing file failing); `mfplat` opened when
  wanted, not linked. `KALIBRE_JUCE_VIDEO` gone; `juce_video` linked by the
  tests only. The two film tests run on Windows too, with a plain AVI the
  test writes (DirectShow and Media Foundation both read it). Written
  without a Windows machine: CI's Windows is its first try.
- Piece 6, step 7 begun (18 December): `kf::draw::Image` (a handle to a
  `Picture`, shared until changed) and PNG read and written by Kalibre on
  its own zlib, as libpng does for JUCE, in place of the plan's ImageIO,
  WIC and Cairo: those colour-manage and round premultiplying their own
  ways, so no two systems would read a file alike; one reader matches
  JUCE's libpng to the pixel everywhere. Proved by three tests (JUCE's
  files, Kalibre's files from the same pixels, 41 kinds of PNG made byte by
  byte, broken ones); on the Mac JUCE reads through Core Image, within one
  shade there. Next: the app's pictures moved onto it.
- Step 7, the plug-in pictures (19 December): taken, kept, read for the
  browser and sent by a plug-in apart's helper as `kf::draw::Image`, made
  smaller by its own `rescaled` (an average of what each pixel covers; on
  the Mac within 4 shades of JUCE's on average, exact against sums worked
  by hand: the look needn't match JUCE's) and cut by `clipped`; a view
  Kalibre draws, where the screen can't be read, drawn off the screen by
  the system's own canvas. The Lua tools' font atlas too (white at the
  font's alpha, as JUCE's single-channel image made ARGB). What's left is
  drawn by JUCE's `Graphics` and moves with that drawing: the settings
  windows' snapshot (compared with JUCE's windows to 8 of 255, so with
  step 8's text) and the toolbox's cursors (their icons are JUCE paths
  drawn by JUCE) in step 8; gfx's picture, JSFX's and `theme::deviceColours`
  in step 9.
- Builds 899 to 901 read (19 December): all three systems build; the Mac
  passed but one, Windows and Linux had a dozen between them. Kalibre's
  side had two: a drive's label on Windows asked without its backslash
  (D:\ ), and a font given by JUCE's kind of height turned into points
  by the Mac's 0.85, where JUCE uses the typeface's own ascent and descent
  (`kf::draw::ofHeight`), a pixel out on Linux. The rest were the tests':
  a test's pretend plug-ins left for the next (forgotten before each test
  now), LADSPA and LV2 missing from JUCE's side of the scan comparison,
  the kept graph answers' line ends on Windows (`.gitattributes`), the
  main window's test still counting JUCE's menu bar, JUCE's Windows film
  given no window, CLAP's count on Linux (JUCE's "*.clap" counts case
  there, as Kalibre's), JUCE's LV2 in the tests made before the test
  plug-in's folder was on LV2_PATH, JUCE's X window not yet sent to the
  server when read, and the controls' panels waited for by rounds (42
  minutes on CI's Mac, over Windows' 3-minute watchdog), now by the clock.
- Step 8 begun (19 December): `kf::draw::systemMeasurer()`, each system's
  own (Core Text, DirectWrite, Pango), held to JUCE's shaper over 16 lines
  in 22 fonts: on the Mac within a thousandth of a pixel in width, every
  caret, ascent and descent. One difference kept: bold and italic in a
  typeface with no bold italic (the Mac's Lucida Grande), where JUCE falls
  back to the plain face and loses the bold; Kalibre's keeps it bold and
  slanted, as it draws it (the CC lanes' marks).
- Step 9 begun (19 December): a Lua tool's `gfx.showmenu` is
  `kf::ui::Menu`, shown by `uikf::showAt` beside the script's own view and
  waited for on kf's loop (proved by a test that failed with JUCE's menu);
  a gfx frame is recorded as a `kf::draw::List` and drawn by
  `kf::draw::Image::drawn` (the system's own canvas) over the last frame
  unless the script cleared it; the frame's shapes are JUCE's pixel for
  pixel, its words where JUCE put them across and within a pixel down
  (Core Graphics sets a line's foot on a whole pixel; JUCE softened it over
  two: kept, as every word in Kalibre's own windows since 0197). Found on
  the way: the words' box, as tall as their line, cut a "g" to a "q" on the
  Mac's canvas; now it has room. `theme::deviceColours` for
  `kf::draw::Image`, JUCE's pixel for pixel in all 11 themes (a test broken
  on purpose to see it fail). The gfx view draws on its canvas directly; no
  JUCE left in it but `uikf`'s bridges (step 11). Its words are measured
  by `systemMeasurer`, what draws them, not the app's measurer (the tests'
  stand-in measured bold "WOODWIND" 115 px for 147, and the box cut its D).
  A JSFX's own drawing is `kal::JsfxView` (Source/Engine/JsfxView.cpp), in
  place of ysfx's JUCE `YsfxGraphicsView` (now built only into the tests, to
  compare with): its @gfx on a thread of its own, frames into a
  `kf::draw::Image`, keys, pointer, wheel, focus, cursor, menus
  (`kf::ui::Menu`) and dropped files as ysfx's, Kalibre's drop fix kept.
  Proved: Reverberator, Transient Shuffler, MIDI Production Center and
  Midular drawn 0 pixels apart from ysfx's view, the pointer and buttons
  the same; a test JSFX given F3, Ctrl+A, x and the left arrow got the
  same codes from both (13158, 257, 120, "left"); its menu Kalibre's, item
  by item, the choice answered on the JSFX's thread (tests broken on
  purpose to see them fail). Differences: a frame's repaint answered once
  each (ysfx's coalesced ones could leave a frame counted as waited for);
  the screen's density known before the first paint; a menu asked for as
  the view closes answers 0 at once (ysfx's could wait for ever); cursors
  Kalibre lacks (wait, four-way, north-east) are the arrow, none used by the
  family's JSFX. Two JSFX drawing at once in different views crash in
  SWELL's text (ysfx's issue 44): each view keeps its own JSFX from it,
  and the app has only Kalibre's view, so the test runs them one at a time.
  The Lua tools' keys and held keys are `kf::ui` types and the atlas's
  rectangles `kf::draw`'s: step 9 done (`uikf::Foreign` goes with the
  bridges, step 11).
- Build 902 (19 December, f1ea35b) read on all three. Kalibre's, each from
  the measuring test that failed: Pango (1.44 on) rounds each letter's
  place to a whole pixel unless told not to (up to 12 px from JUCE's on
  CI's Linux), now off, as JUCE never rounded; on Windows italic asks for
  the typeface's own italic, as JUCE's "Italic" style (Windows' oblique
  is Verdana slanted, 4.4 px narrower at 13 px), the line's ascent and
  descent count every font the line is drawn in (the note sign from
  Segoe UI Symbol, as JUCE's line metrics do), and a fallback font is
  drawn from its own file without Windows' bold simulation, as JUCE's
  through HarfBuzz (bold lines were 0.02 of the height wider). The
  tests': the bare window's hints held to JUCE's rule (setWindowType,
  removeWindowDecorations) where the screen has no window manager and
  JUCE wrote none; the test LV2's Brightness, set later on its own
  thread, compared in the block after (JUCE's and Kalibre's land either
  side by chance); the controls' panels looked at again, waiting 600 ms,
  when they differ (a late 100 ms look on CI's Mac); and Windows' film's
  volume: JUCE's DirectShow `getVolume` doesn't look at `get_Volume`'s
  answer, so a silent film gives whatever was in memory; Kalibre's gives
  the volume set (a difference kept).
- Step 10 (19 December): drag and drop and the screen reader off JUCE. The
  one call left to JUCE's drag in the app, the Drum Machine's Drag to
  Timeline, found JUCE's `DragAndDropContainer` through a JUCE component,
  and since step 4 its panel is in Kalibre's own windows, where there's
  none: the drag never began (a test dragging the button onto the
  arrangement in Kalibre's own main window failed first). It's
  `Peer::startDrag` now, the button's picture at 60%, held where it was
  pressed, as JUCE's `startDragging` without a picture; JUCE's also faded
  the picture from 150 px from the pointer to nothing at 400 px, which
  this button (under 150 px) never reaches, so it's left out. Every other
  drag and every drop target was Kalibre's own (`kf::ui::DropTarget`,
  `FileDropTarget`, `Window::startDrag`), and the screen reader is each
  system's own in Kalibre's windows (0197); what's left of JUCE's for both
  is in the bridge that carries Kalibre's views in JUCE's (`JuceView`,
  `DropCarrier`), which goes in step 11.
- Build 903 (19 December, 81842bb): Windows' measuring now JUCE's (the
  fallback's and italic's fixes held); found: on Linux, with Pango's
  rounding off, widths still up to 0.019 pixels apart (Pango keeps a
  glyph's advance in 1/1024ths of a pixel; JUCE asks HarfBuzz at
  1/65536ths of a point), two of 703 rounded up to another whole pixel,
  a text box's chosen words drawn a pixel's edge apart, and the question
  windows a pixel short (their lines were "Ag" measured, a hair under
  the heights of JUCE's fonts, 16 and 18: LookAndFeel_V4's). Fixed: each of Pango's runs shaped again by
  HarfBuzz itself in the font file Pango chose, its font made as JUCE's
  (`exactly` in DrawLinux.cpp; only HarfBuzz's own objects, as JUCE still
  carries its own copy); a question's lines JUCE's fonts' heights
  (`Piece::lineHeight`). On Windows a Lua tool's words had 16% more ink
  and sat up to 0.8 pixels across from JUCE's: DirectWrite's defaults
  snap small words to the pixel grid and darken them; now drawn unsnapped,
  with no gamma or contrast, as JUCE filled its outlines (as Linux's
  `plainWords`). The bare-window test held Kalibre's to Motif's hints
  where the X server didn't know their name (no window manager): JUCE's
  rule then writes none, and the test says so.
- Step 11 begun (19 December): the bridges. First what Kalibre asked
  JUCE's `Desktop` itself: `kf::ui::screens` (`Screens.h`), each system's
  own as JUCE's `Displays` read them (NSScreen; monitors and their work
  areas scaled by their dots per inch and laid out side by side by JUCE's
  `updateToLogical`, ported; XRandR's outputs on Linux, `libxrandr-dev`),
  the pointer, the buttons held and Kalibre in front. Proved: this Mac's
  screen and 4,000 points and rectangles as JUCE's; seven made-up layouts
  of one to three screens at 1 to 2 times laid out and searched by
  JUCE's own code in the test (its private `updateToLogical` reached
  through an explicit instantiation), 0 apart (4,661 with Kalibre's broken
  on purpose). Differences: Linux's scale is Kalibre's own window's
  (GDK_SCALE, else the dots per inch over 96), where JUCE's also reads
  GNOME's settings (dconf, gsettings); and on Linux "in front" is whether
  one of Kalibre's own windows was given the keys last, as JUCE's was of
  its own. The app's main, settings and toolbox windows, Battle Pass,
  IVI's window, the drawn menus and the questions ask it now.
- Step 11, curves and the pen (19 December): `kf::draw::Shape`, JUCE's
  `Path` ported call by call (from juce_Path.cpp: rounded rectangles'
  0.45 corners, ellipses' 0.55, arcs at JUCE's 0.05-radian steps, pies,
  arrows, stars; bounds; `getTransformToScaleToFit`), cut into lines by
  JUCE's `PathFlatteningIterator` (ported, tolerance 0.6) exactly where
  the old `Pen` had JUCE do it, with `kf::draw::Affine` and
  `kf::draw::Placement` (JUCE's `AffineTransform` and
  `RectanglePlacement`) and `heightOf`/`ascentOf` (JUCE's `Font::getHeight`
  and `getAscent`). Proved: 20,000 shapes made by chance (moved, too) cut
  into the same lines point for point, with the same bounds and fits
  (8,166 apart with the tolerance broken, 4,515 bounds and 6,826 fits with
  those broken); LookAndFeel_V4's tick and 20,000 placements the same;
  fonts' heights and ascents within 0.0001. The tick is JUCE's packed
  data unpacked to its floats. `Pen` (`Pen.h`) now takes only Kalibre's
  types; the views' curves (`DeviceRack`, `LibraryView`, `Browser`,
  `ArrangeTools`, `NotationView`, `ToolPicker`, `StereoSplitProcessor`,
  the theme's knobs, combo boxes, tick boxes and menus) are `Shape`s, and
  `theme::font` is Kalibre's font (the theme's label and text box take
  only it). The JUCE half of the theme's look, for the tests' JUCE
  controls, makes JUCE's fonts from it (`jf`). Tests moved with the API:
  JUCE's colours and rectangles in their `Pen` drawing are Kalibre's, and
  their JUCE labels are given `JuceCanvas::fontFor`.
- Step 11, the theme's look (19 December): `theme::LookAndFeel` is a
  `kf::ui::Look` alone. Its own half asked JUCE for: a menu's sizes (now
  LookAndFeel_V4's and V2's sums), a question's fonts (V4's, 18 bold, 16
  and 14 high, by `ofHeight`; the old reading of V2's 15 and 16.5 had been
  a mistake of mine, the test found it), a tip's layout (JUCE's
  `TextLayout` with balanced lines at 10,000 wide, which never wraps: a
  line at each new line, its words' width without trailing spaces, its
  union of bounds kept as JUCE's, `theme::layOutTip`), and the colours
  JUCE's colour ids held (the theme's own, JUCE's scheme's for the rest:
  clear, and the fill at 0.4). Proved against the JUCE half: 266 menu
  sizes, 28 tips, every palette's colours and the fonts, 0 apart; broken
  four ways, each seen to fail. One difference kept: words shrunk to fit a
  small item (a combo box's list under 20 pixels) with a fallback font's
  letters (4 of 270: "♯"): JUCE gives every font in the words the same
  height, where Kalibre's fonts are in points. The tip test found one of
  Kalibre's own: the Mac's measuring laid a tab out to its tab stops (up
  to 21 pixels wider than JUCE, which shapes a tab, a return and a line
  feed in a line as a no-break space); the measuring test now has a tab,
  failed first, and every system's measuring and drawing take a line as
  JUCE's did (`kf::draw::asShaped`). The JUCE half moved to
  `theme::JuceLook` (`Source/App/JuceLook.*`, until the app's JUCE
  application goes in piece 7): LookAndFeel_V4's calls in the theme, the
  device colours of a JUCE picture, and the wiring of Kalibre's views to
  JUCE's clipboard, keys held, modal gate and menus; the palette's change
  tells it through `setPaletteWatcher`. Everything that made the old look
  (the app, the tools, 30 test files) makes a `JuceLook` (an API move).
- Step 11, `UiJuce` split (19 December): what the views ask of the system
  around them is `Source/App/Uikf.*`, Kalibre's half with no JUCE (the
  `Event`, now with Kalibre's `Modifiers`; a view's place; menus shown at a
  place, beside a view or as a list, the drawn menu's system; questions in
  a window of Kalibre's own; file panels; the controls' attachments;
  `screenArea`). `UiJuce.*` is JUCE's half, for the tests and tools: the
  carriers, a menu beside a JUCE Component, JUCE's questions, and
  `ui::setHost` and `ui::present` (from Theme.h) for a JUCE main window.
  The JUCE half tells Kalibre's what it carries through
  `uikf::carriers()` (a carried view's place and menus, questions in a
  JUCE window, plug-ins JUCE holds stepping aside, JUCE's windows told of
  the pointer while a drawn menu's open), set once a JUCE carrier or
  `JuceLook` is made: in Kalibre alone they're empty. Nothing changes for
  what's on the screen: the same calls in the same order (Kalibre's
  messages still ride JUCE's loop until piece 7). `uikf::JuceChildren`
  became `uikf::Children` (no JUCE part was left in one), the questions'
  places and the Mac's menus' Kalibre's rectangles.
- Step 11, the theme's controls (19 December): `Theme.h` includes no
  JUCE. The about 160 places that set a control with JUCE's
  `dontSendNotification` (and the rest) take the control's own (`false`, or
  `Notify::none`, `sync`, `async`: JUCE's `sendNotification` was async,
  and so is Kalibre's default); JUCE's colour ids on a label or text box
  became their own setters; a list's chosen rows are `kf::ui::RowSet`
  and a drag's description Kalibre's words, not JUCE's `SparseSet` and
  `var`; the track colours a `std::vector`; `onScreen()` and its
  `Carrier` gone (a test or the bench carries a control in a
  `uikf::JuceView` itself). The app's own files built unchanged but for
  those calls; the tests' changes are API moves.
- Step 11, the clipboard and the keys held (19 December): the system's
  clipboard Kalibre's own, `kf::ui::systemClipboard()`, JUCE's
  `SystemClipboard` ported (the Mac's general pasteboard, Windows'
  `CF_UNICODETEXT`, X11's CLIPBOARD and PRIMARY selections on the
  windows' connection); the app sets it. Proved: on the Mac 12 kinds of
  words (empty, accents, Japanese, an emoji, line breaks, a tab, 40,000
  characters) copied by one and read by the other each way, 0 apart (3
  with Kalibre's read broken on purpose); on Linux another program's
  five askings answered and its copy read as JUCE's, on CI. A difference
  kept: STRING in Latin-1, X11's rule, where JUCE sent UTF-8's bytes.
  Found on the way, from a test that failed first: the app's modifier
  keys were JUCE's answer always, and JUCE hears only its own windows,
  so a Shift-click in Kalibre's own window read no Shift (Follow's pages,
  Random's tracks added, the rack's Random devices added; a right-click on
  a pad, a split's slot or a morph corner, asked the same way). Now JUCE is asked
  only when a view it carries was told last, as the keys held already
  were (`modifiersToldBy`); the framework test of the app's source
  says so (an API move).
- Step 11, the app's set-up (19 December): what Kalibre's own windows ask
  of the app is set by `uikf::setUpSystem()`, in Kalibre's half (the
  clipboard, the modal gate for the system's file panels, the windows'
  menus); JUCE's modal parts and keys held are carriers JUCE's half sets
  (`modalHeld`, `modalAttempted`, `modalKey`). `JuceLook` is the look
  and those two calls. The same calls in the same order: 79 tests of
  questions, menus, panels and the toolbox as before.
- Step 11, a plug-in apart's window over Kalibre's (19 December), from a
  test that failed first: with JUCE's windows any click in Kalibre told
  the helper to bring the plug-in's window back over (a JUCE global mouse
  listener); in Kalibre's own windows only Kalibre coming forward did, so
  a click in the main window while Kalibre was already in front left the
  plug-in's window behind it. Kalibre's windows count every press
  (`Window::pressesSoFar`); the helper raises it on each. JUCE's listener
  stays for the views JUCE carries (the tests) until the carriers go.
- Step 11, the main view and the settings windows (19 December): `MainView`
  in `MainView.*`, no JUCE (the top bar's timer hears Kalibre's own
  windows, while Kalibre is in front by Kalibre's own `inFront`);
  `MainComponent.*` its JUCE carrier for the tests and tools, which no
  app file includes (it keeps JUCE's global listener for JUCE's
  windows). `SettingsWindow` on Kalibre's rectangles and pictures; its
  `centreAroundComponent` gone (in the app it saw no JUCE window and
  centred on the screen; Battle Pass calls that, `centreWithSize`).
  From tests that failed first: the X/Y Morph's corner windows and the
  splits' slot windows open a step along from Kalibre's window in front,
  as they did with JUCE's windows; since Kalibre's own came in, JUCE saw
  no active window and each opened in the middle of the screen, one on
  top of the other. Kalibre's own `Window::activeWindow()` now.
- Step 11, `Editors.h` split (19 December): Kalibre's half opens and
  closes panels and retires its own windows; the closed windows still
  waiting go at quit by `Retired::letGoOfAll` (JUCE's DeletedAtShutdown
  did it; a new test, proved by breaking it). JUCE's carrier, its
  editors and windows are `Source/App/EditorsJuce.h`, for JUCE's half
  and the tests. Kontakt's drop, swipes, the toolbox, the top bar, the
  rack and the text size ask JUCE only through `uikf::carriers()`.
  A plug-in apart's window too: JUCE's presses are counted with
  Kalibre's (`Window::notePressElsewhere`, from JUCE's half's one global
  listener), and JUCE's window's place and keys come through the
  carriers. No app file outside JUCE's half includes `UiJuce.h`.
- Step 11, MIDI in (19 December): what Kalibre's own MIDI inputs, the
  network session, the control surfaces and sync hand on is
  `kf::midi::Message` (piece 5a's, JUCE's calls one for one), no longer
  JUCE's `MidiMessage`; the tests that play into the engine moved with it
  (an API move). The 71 MIDI, surface, sync and recording tests allowed
  here pass.
- Step 11, JUCE's text and files (19 December): `OwnTypes.h` holds no
  JUCE; its crossings are `OwnTypesJuce.h`, included only by JUCE's half,
  the tests and the tools. The app's and engine's 71 `toJuce` calls into
  what takes Kalibre's own now went, and the rest that handed JUCE's text,
  files, points or tags across (the Kontakt drop, audio files' tags as
  `kf::audio::Metadata`, JSFX's and Lua's messages, UVI's settings read
  by `kf::parseXML`, the Studio panel's Copy through the app's clipboard,
  `PluginManager::create`'s JUCE-text overload).
- Step 11, the folders and JUCE's integers (19 December): `kf::folders`
  gives `kf::File` (it gave JUCE's: the framework's one JUCE file left
  outside its JUCE halves), and the app's and engine's `juce::uint32`,
  `int64`, `uint64` and `uint8` are the standard types kf uses. The 90
  folder, leftovers, crash, backup and device-window tests pass.
- Step 11, lists that own what they hold (19 December): JUCE's
  `OwnedArray` ported as `kf::OwnedArray`, with JUCE's order of deleting
  (one removed taken out first; a range first to last; clearing and the
  list going last to first, which the views count on), proved against
  JUCE's in a test of 36 steps (0 apart; 10 apart with Kalibre's deleting
  from the first, restored). The app's and engine's 26 lists use it;
  147 view and panel tests pass. Then crash reports' times as
  `kf::Time`, JSFX's id as Kalibre's text, the audio writer that took
  JUCE's tags gone (a test's only), JUCE's leak-detector macro off the
  clip launcher; the 95 crash, JSFX, clip, audio file, Studio, notation
  and mixer tests pass.
- Step 11, `using namespace juce` out (19 December): 77 of the app's and
  engine's files no longer open JUCE's names (a script took the line out
  and turned JUCE's integers, waits, checks, `ScopedValueSetter` and
  `MessageManager` calls into kf's; the build found the rest, 97 places).
  JUCE's `LagrangeInterpolator` ported as `kf::dsp::LagrangeInterpolator`
  (the Drum Machine, Clip Launcher, Warp, browser preview and MP3 writer
  resample with it), proved against JUCE's: 91,800 samples at ten speeds,
  past the end as silence or wrapped, added with a gain, five calls in a
  row and a reset, 0 apart (71,413 apart with one of its coefficients
  nudged, restored). Quit by Linux's ⌘Q, Windows' Exit and the main
  window's close button asks `MainView::askedToQuit`, which `Main.cpp`
  points at the app (JUCE's until piece 7). Windows' network MIDI
  announcement is on Kalibre's text, widened as the system wants it, and
  the RTP session's name and port name are `kf::String`: the MIDI step's
  header said so but the Windows and Linux file still said JUCE's, which
  would have failed CI (Mac builds never compile it; found by compiling
  it here alone). The same for Windows' and Linux's Kontakt drop
  (`KontaktDropOther.cpp` still took JUCE's point and text after the drop
  moved to Kalibre's own). The plug-in pictures' JUCE half
  (`PluginPicturesJuce.*`: a JUCE component's picture, the tests' and
  tools') apart from Kalibre's, asked through `uikf::carriers().pictureOf`;
  the per-system grabs on Kalibre's rectangles. JUCE's includes out of
  every header but the JUCE half's. Left with JUCE in the app: the JUCE
  half and `MessageLoop.cpp` (the tests' and tools' loop until piece 8).
- Piece 7, part 1, the app on its own loop (19 December): `kf::app`
  (`Source/Framework/App.*`, docs/framework/app.md), JUCE's
  `JUCEApplicationBase` and each system's `MessageManager` ported: the
  Mac's `NSApplication` with its delegate (Quit asks the app, songs from
  the Finder, a URL, four messages at a time through a run-loop source),
  Windows' hidden window and message pump (WM_QUIT, the plug-in window's
  focus on a click), Linux's poll loop over a socket pair and the watched
  files (`kf::messages::watchFile`, VST3's run loop; JUCE's
  `LinuxEventLoop` for the tests' loop), Ctrl+C. `Main.cpp` is a
  `kf::app::Application`; JUCE's look and tip window are gone from the app
  (`uikf::setUpSystem` called itself; no JUCE view is left in the app).
  The scanner's and a plug-in apart's helpers take the system's loop
  (`useSystemLoop`) and hide their Dock icon (`setDockIconVisible`). The
  tools wait on kf's loop (JUCE's underneath until piece 8). One at a
  time: JUCE's lock was in `~/Library/Caches/com.juce.locks` or
  `/var/tmp` and its broadcast named after the program's path; Kalibre's
  lock is `Kalibre.lock` in its own folder (`kf::folders`) and its
  broadcast named after that, so a test's copy never meets the musician's
  (the difference, chosen). Linux's second copy still hands nothing on,
  as JUCE's (never written there). Proved against JUCE's loop by the same
  scenes run on both, line for line (`Tests/App/TestOwnApp.cpp`, 7 tests):
  each failed with Kalibre's side broken (posts out of order, posts taken
  after quit, arguments unquoted, the lock not taken, the loop 20 ms late
  to deliver: 16 calls of the 50 ms timer in a second to JUCE's 19,
  another program's broadcast taken) and passed restored; the watched
  file's is first run on Linux by CI. The built app started on a scratch
  folder, showed its window, quit in a second when asked as ⌘Q asks, and
  a second copy handed on and ended at once. JUCE's includes left
  Kalibre's headers with it: the tests that still use JUCE include it
  themselves (`Tests/App/JuceForTests.h`, an API move), and JUCE's `DBG`
  is a debug build's `fprintf`. The full allowed app tests, run each
  alone before piece 7 was built: 760 of 766, the others the known ones
  on this Mac. After it, the 169 it touched: 168, and the Build 890 test
  (JUCE's start taking the Mac's menu bar) failed: the guard had gone
  with JUCE's application, but the test program still starts JUCE. The
  guard is JUCE's half's now (`uikf::carriers().beforeMacMenuBar`, set
  by `uikf::guardMacMenuBar`, which the test program calls as it starts:
  the test run alone made no JUCE view to set it). Found in trying the
  whole of JUCE's carriers there instead (`carryByJuce` from the start):
  Kalibre's own combo box's menu then stays open at the end of its test
  ("ui (0197, layer 4): Kalibre's own combo box is clicked…"), where
  JUCE's shuts; set only once a test carries a view by JUCE, it passes.
  The app sets none of the carriers; piece 8's step c, taking JUCE's
  windows out of the tests, ends the question with the carriers.
- Piece 8 planned (19 December), measured (`tools/juce_uses.py
  --everything`: 7,553 uses left in 200 files, 6,496 of them in 90 test
  files, 94 in the two tools, 765 in the app's JUCE half). The most used:
  `juce::String` 384, `File` 109, `Component` 96, `AudioPluginInstance` 62,
  `Image` 55, `PluginDescription` 48, the loop's waits 328. In five steps,
  each building and passing:
  a. **The mechanical part**: the tests' waits, posts, clock and sleeps on
     kf's (`kf::messages::runDispatchLoopUntil`, which runs JUCE's loop
     underneath until e), then their text, files, lists, JSON, XML and
     streams where nothing compares them with JUCE's. (Begun: the waits,
     posts, clock and sleeps, in 65 files; the files that compare the loop
     and the clock with JUCE's left for b. Then the patches', surfaces',
     files' and network MIDI's tests with no JUCE at all; the network MIDI
     test still handed JUCE's MIDI message to Kalibre's own call, which
     Windows' and Linux's builds would have failed on, found by building
     its off-Mac part here.)
  b. **The parity tests keep Kalibre's side**: where a test still asks
     JUCE live, JUCE's answers are recorded first (files in
     `Tests/App/References/<part>/`, as the graph's were in piece 5c, made
     by the test itself while JUCE is there, and checked to fail when
     Kalibre's side is broken), then the test checks Kalibre's against
     them; a property (a timer's rate) is checked on Kalibre's alone. A
     test of thousands of cases made by chance (the XML, JSON and tree
     tests' 4,000 trees each) keeps a fingerprint of each of JUCE's
     answers, a line a case, from the same seed, not the answers whole;
     a difference names the case, which the commit before JUCE went can
     show in full. (Begun, 19 December: the three text tests, the way
     written in docs/framework/README.md, "Proving parity" 6. JUCE's
     `String` reads plain bytes as Latin-1: the `<<` test gives it the same
     characters as Kalibre's, as UTF-8, where before both sides appended
     JUCE's text. Then `kf::OwnedArray`'s, JUCE's log kept whole in
     `Tests/App/References/containers/` (`references::differingWords`).
     Then the two XML tests: each tree from its own seed, one piece of
     code for either side; then the tree, JSON and base 64 tests the
     same way. The kept answers are the Mac's JUCE's: on Windows and
     Linux a difference between JUCE live and the kept file is said, not
     failed (`references::keepText`), as Kalibre answers as the Mac's
     JUCE on every system, the choice made for JSON's "-+3" in layer 5.
     Then the channel set's two, one scene on either set, as the two have
     the same calls; the parameter attachment's; the screens' made-up
     layouts (this computer's own screens can't be kept: after JUCE, that
     test checks Kalibre's answers agree with each other); and the
     shapes' and placements', the shapes' a file per system as they rest
     on the system's sines and cosines (`references::perSystem`; the
     Mac's kept now, Windows' and Linux's from CI before the fetch goes,
     piece 9). Then the text lists' and copies' (60,000 cases; Kalibre's
     `String` keeps broken UTF-8's bytes where JUCE's writes U+FFFD, so
     both sides' answers are written as characters, as the test always
     compared them); the disk's roots and walks, this computer's own (a
     folder's order is the disk's, on Linux a machine's own), ask JUCE
     while it's here and on every system check Kalibre's against the disk
     itself; the theme's look, its colours kept for every system and its
     sizes, tips and fonts a file per system, as they're measured by the
     system's own. Builds 906 and 907 found no Metal on CI's Mac: the
     standard headers' change had put an `#include` inside the shaders'
     text; taken out, from a core test that failed first. Build 907 on
     Linux and Windows: the cases made by chance were each standard
     library's own, now the tests' own (`Tests/App/Chance.h`), the same
     everywhere; strings' and numbers' answers kept per system; tips with
     a character from another font keep JUCE's lines, their sizes let be;
     `Window::activeWindow` only a window its system put in front, one at
     a time; Linux's clipboard and VST3-apart tests corrected for JUCE's
     own Linux ways. On 20 December streams and zips, files, and threads,
     messages and timers on kept answers, per system where the system's
     own answers differ (zips' dates, paths, priorities); Kalibre's
     timers checked against the rate asked for. Build 908: the order of
     draws by chance left to the compiler in a call's arguments (each now
     a step of its own); text lists per system; the shapes kept in short
     and compared within a millionth, as CI's optimised Mac rounds an
     arc's last bits its own way (Apple's joined sine and cosine). The
     network tests on kept answers: OSC made in Kalibre's types, JUCE's
     copies asked while it's here; sockets' and programs' conversations
     JUCE's own, a file per system, Kalibre talking to itself too; a
     system library against the system's own `dlsym`/`GetProcAddress`.
     Then the leftovers: timers, settings files (the changes drawn once
     and made to each side), the film, per system; `kf::String`'s numbers
     cut at JUCE's 48 characters, from a test that failed first. The
     device manager and the Audio tab, per system, the MIDI list by its
     place alone. The sound types: each test one piece of code run on
     either side's types, per system. Build 909's Linux: seven of the
     kept files made per system, JUCE's own answers there being Linux's.
     The pictures: JUCE's files, readings, rescales and device colours
     kept, per system. Most of TestJuceGone: buffers, levels, parameters,
     the resampler, crossover and FFT, maths, moments in one time zone,
     the queue, rectangles, points, colours and paths, each one template
     on either side's types; the MIDI collector's JUCE sums on Kalibre's
     types; this computer's details asked of JUCE only while it's here.
     Left for steps c and d: the tests of JUCE's windows, looks and
     components, and of devices held for JUCE's graph and hosting.)
     Build 905, CI at piece 7's end, failed on Linux on the Engine library
     search's Windows-and-Linux part (JUCE's list calls on a
     `std::vector`); `tools/other_systems.py` now compiles a file's
     Windows or Linux part on the Mac, and found two more, in the MIDI
     devices test's Windows part. Windows failed also on `std::array`
     without its header (JUCE's headers brought it, until step 11);
     `tools/std_includes.py` found 14 files so, now including what they
     use. On the Mac, the resampler's sum inlined left 14 samples a last
     bit apart from JUCE's under CI's Xcode 16 (kept a function of its
     own now, as JUCE's is), and the Morph's and splits' windows were
     placed from their size before the plug-in's (now from the
     plug-in's). Each
     framework page says what was proved against JUCE and where its
     answers are kept.
  c. **The tests' windows**: tests that put Kalibre's views in JUCE's
     windows (`MainComponent`, `JuceView`, `JuceWindows.h`, `JuceMenus.h`)
     use Kalibre's own; `TestOwnUi.cpp` (1,097 uses) is the largest.
     (Begun 20 December: `Tests/App/MainHeld.h` holds the main view in a
     window of Kalibre's own put on no screen, the question asked over it
     and its picture drawn by the system's own canvas; nine files' uses of
     `MainComponent` moved to it. `TestWindow.cpp`, which sends JUCE's
     clicks and keys to the window, comes next. Then TestOwnUi whole:
     Kalibre's own side on kf alone, JUCE's under
     `KALIBRE_TESTS_ASK_JUCE`, which a build can set to 0 to try a file
     without JUCE; what a screen reader hears of a view, a line a view, and
     the pictures, kept (`Tests/App/KeptUi.h`): a picture is off if more
     than 1 pixel in 100 is more than 96 of 255 from JUCE's, or its ground
     or strongest ink is more than 16 from JUCE's (edges smoothed the
     system's own way are fine, the musician's word); `testing::TheLook`
     Kalibre's look, and JUCE's too while it's here. Found: choosing a
     theme no longer told each view since piece 7, fixed in
     `MainView::tellEveryView`. Then the transform, tree, tools,
     modulators, clipboard, fonts and Battle Pass tests. Then TestOwnDraw,
     which found the graphics card drawing the heavy views only in JUCE's
     carrier: Kalibre's own window had drawn them in software since piece
     7 (Builds 905 to 909). The card's drawing is now the window's,
     `kf::gpu::ViewDrawing` (`Source/Framework/GpuView.*`, from a core test
     that failed first), the words in its pictures the system's own;
     TestOwnDraw holds the card to Kalibre's software drawing, and that to
     JUCE's pictures kept, 3 in 1,000 pixels allowed far from them for
     views that big (the piano roll with its notes hollow is 9.8 in
     1,000).)
  d. **The hosting tests' JUCE side** (`JucePlayed.h`, `OwnProcessor.h`,
     `MadeDevice.h`, the ARA host model, the JUCE-made ARA test plug-in):
     recorded as in b. (Begun, 20 December: `testing::Made` hands the
     tests Kalibre's own device, JUCE's face and hosting only through
     `made.juce()` while JUCE is here. Off JUCE: TestOwnState, TestOwnLadspa,
     TestAra, TestApartPlugins, TestFamilyDevices, TestOwnHosting,
     TestOwnLv2, TestJuceGone's device checks, TestNeutral, TestContainer,
     TestRandom, TestUatFound, TestOrchestra, TestPlugins, TestDeviceInstance,
     TestClipLauncher, TestDrumPads, TestAgents, TestWindow, TestDrums,
     TestLibrary, TestPictures, TestKontaktDropMac, TestTrackKinds,
     TestEngine and TestOwnDevices (with its Linux and Windows twins: the
     cards driven as themselves, the device manager Kalibre's own; what
     JUCE says of the Linux tests' own devices and of CI's VB-CABLE kept
     per system, the Mac's own cards asked of JUCE while it's here), and
     TestOwnAudioFiles: its files now written by Kalibre's own writers,
     which gained JUCE's Ogg Vorbis and Opus writers byte for byte
     (`Writer::oggVorbis`, `Writer::opus`; libopusenc 0.3 copied from
     JUCE's own copy), and what JUCE's readers said of each file kept as a
     line a file per system (`References/audio-files/`); MP3, where JUCE's
     own decoder and minimp3 agree only within their rounding, keeps
     Kalibre's exact answers as they were when JUCE's agreed. The tests of
     the musician's own music folders compare only while JUCE is here. TestIvi: Kalibre's copy of
     Instant Virtual Instrument held to the JUCE-made original's answers,
     kept a file per system in `References/ivi/` by `Tests/App/Answers.h`
     (a line for each word and whole number; each run of numbers summed
     up in 16 points and its loudest, held within the test's own share of
     it; on the Mac every run also kept to the last bit, a file per kind
     of build, since an optimised build rounds a sine's last bit its own
     way; the window's four pictures kept as PNGs). The other tests of
     step d use Answers.h too. TestJuceGone: JUCE's answers kept
     (`References/juce-gone/`) for the plug-in descriptions, lists, scans
     and the player; what this computer has installed asked of JUCE only
     while it's here; a named font's word held to where JUCE's ink lay
     (Kalibre's drawn by the system's own drawing now, its edges smoothed
     their own way); the tests of JUCE's own bridge, and the helpers
     `HostedProcessor.cpp` and `JuceAra.cpp`, built only while JUCE is. JUCE's hostings' sound is
     kept as a fingerprint of its samples, a file per system
     (`Tests/App/KeptSound.h`; `References/hosting/`, `lv2/`, `ara/`,
     `family/`), with their MIDI out, latency, descriptions, states and
     knobs in words; their windows' sizes and pictures kept apart for a
     Retina screen and a plain one (`references::onThisScreen`), so CI's Mac
     records its own; a JUCE window's picture once it has settled (the
     Mac's opening animation), and a kept PNG's see-through corners allowed
     2 shades. LV2's tests no longer sit inside JUCE's "hosts LV2" switch.
     What's this computer's own (its LV2 and CLAP folders) is asked of
     JUCE while it's here, not kept. The tests load the JUCE-made test
     plug-ins still; the own-made ones, held to them line by line and
     sample by sample, take their place in e.)
  e. **The test program and the tools on Kalibre's own loop** (done, 20
     December). With no JUCE to ask, the test program starts on
     `kf::app::useSystemLoop` (with JUCE, on JUCE's loop still, to ask it);
     KalibreRender and KalibreBench always do, and draw the main view in a
     window of Kalibre's own on the screen, as the app's (`tools/OwnPictures.h`:
     a view drawn by its window into a picture, written as a PNG), a
     question open over it drawn in its place, a view of its own (the Plug-in
     Manager, a question alone, the toolbox) in a window of its own off the
     screen. The benchmark's window numbers are the system's own drawing now
     (JUCE's software drawing before: not comparable across the change), and
     `ui.type` (JUCE's text box) is gone. The JUCE half (`UiJuce`, `JuceLook`,
     `DrawJuce`, `MainComponent`, `EditorsJuce.h`, `OwnTypesJuce.h`,
     `PluginPicturesJuce`, `MessageLoop`) is out of the app, into
     `Tests/App/JuceSide/`, built only into the test program for the tests
     that still ask JUCE, and deleted with JUCE's fetch (piece 9). The tests
     already load the own-made test plug-ins; the JUCE-made ones are only
     compared with, and those comparisons go with JUCE's plug-in maker.
     Proved by a second build of the tests with `KALIBRE_TESTS_ASK_JUCE=0`
     (`build-nojuce`, from the same local copies: nothing fetched): every
     allowed app test run alone in it, 774, against the kept answers. Found
     by that run: a second start of the system's loop (the loop's own tests
     start it, in a program already on it) left its first message channel
     orphaned: now a second start changes nothing, as JUCE's initialiser;
     the loop's and timers' tests compared JUCE's loop live only, so its
     answers are kept now (`References/app/`); three of step c's tests
     (combo box, label, list) set the look only while JUCE was here; and
     the test plug-in's file time, kept in step d's LV2 answers, changes
     with each build: named "the bundle's time" now. Left open: without
     JUCE the combo box test's first Mac list doesn't open (with JUCE it
     does, each time: JUCE's own window in that test seems to bring the
     program forward): look at it before JUCE goes. The renderer ran whole
     (105 pictures, 20 December); the questions, the parts of the window,
     the themes sheet and the windows drawn alone were looked at.
- Piece 9 (20 December). First the combo box test left open by step e: its
  Mac list without JUCE was not a first-click fault but the test's. After
  Return asks for a list (posted, as JUCE's `showPopupIfNotActive`), the
  test hid it at once; with JUCE its wait for JUCE's menu ran the loop
  between, without JUCE nothing did, so the posted show came after the
  hide and left the box open, and the cleared box's click found it so.
  JUCE's own `ComboBox` does the same in that order (a one-off check: its
  menu shown after `hidePopup`, the box active), so Kalibre's is kept as it
  is; the test waits for Kalibre's list, as its JUCE side did. Breaking
  Kalibre's empty list ("(no choices)") still fails it.
  Then CI's recording run, Build 910 (6f7f687e, `KALIBRE_RECORD_REFERENCES=1`
  on the app tests of the Mac, Windows and Linux, Debug and Release, each
  system's `Tests/App/References/` kept as a download), five more after it
  because each found Windows short of the end: 911 (Windows out of its 1 MB
  stack: 8 MB now, as the Mac and Linux give), 912 (a variable named `near`,
  Windows' macro), 913 (Windows' 3-minute guard on a 3-minute test: 10 now;
  its number-pad Delete named "delete" as JUCE's; a line cut for its "…"
  as JUCE cuts it, the space before it kept), 914 (Windows' JUCE reads a
  minus and a letter as about 4 billion: Kalibre's answer kept there, as
  decided before; a sound device with no name for a moment never taken for
  "none"), and 915, the last with JUCE: 1,142 kept answers brought in
  (Windows' and Linux's from 915, Linux Debug's plain and Release's
  "-linux-release" where they differ, the Linux Debug LV2 window and piano
  roll from Release, where JUCE raced in Debug; CI's Mac's from 914, as
  "-mac-release" where they differ from this Mac's), the Mac's shared ones
  left as the Mac recorded them, and Windows' own copies of three shared
  ones whose every case differs there (`network/json-windows.txt`,
  `network/urls-windows.txt`, `shapes/placements-windows.txt`, found first
  by `refs::file`). Along the way the picture yardstick changed: a pixel
  differs only if it has no match within a pixel either way (`pixelsFarApart`,
  edge smoothing set aside), and of colours as far from the ground the
  commonest is the ink; and a Retina Mac's helper picture was found to be
  half a point off JUCE's, which CI's 1x Mac never showed.
  Then JUCE's fetch out of `cmake/App.cmake`, with JUCE's own compiler
  flags and warnings as Kalibre's (`kalibre_config_flags`,
  `kalibre_warning_flags`: JUCE's `juce_recommended_config_flags` and
  warning list, the same per system and build type), the ARA host library
  built by `AraModel.cpp` alone, the tests' JUCE side deleted (unifdef with
  `KALIBRE_TESTS_ASK_JUCE=0`, then the switch itself), `Tests/App/JuceSide/`
  and JUCE's made test plug-ins (`juce_add_plugin`) with the four tests
  comparing Kalibre's own made ones to them, the tests that only compared
  JUCE's carrier for Kalibre's views, JUCE's question window and JUCE's
  font heights (their Kalibre halves kept); the ARA model's story kept as
  JUCE's (`References/ara/model.txt`, from the day's run where both told
  it alike). `tools/juce_uses.py --everything` taught to skip `/* */`
  comments, raw strings, kf's own names and other libraries' words, then
  at 0. Each framework page's "Parity with JUCE" says where JUCE's answers
  are kept now.
- Build 916, the first CI run with no JUCE at all (20 December). What it
  found, each fixed or explained: Windows didn't build (sord's functions
  declared for a DLL: the LV2 libraries' `*_STATIC` switches now, PUBLIC;
  a `juce::uint64` left in TestEngine). Linux's Debug build wasn't one:
  JUCE's settings had defined `DEBUG`/`_DEBUG` (Debug) and `NDEBUG`
  (Release) for every target built with them; `kalibre_config_flags` does
  now. The scans' kept answers had the test plug-ins' version, which is
  the build's number (914's or 915's against 916's): written "(the
  build's)" now, and the Mac's and Linux's kept answers re-keyed after
  checking each was exactly this Mac's words with the build put back
  (Windows' are left for the next run, whose failing answers print their
  words now). LADSPA's kept descriptions held Build 915's library's file
  time: written "(the library's)". On Linux the test plug-in tells its
  latency from its own thread (as JUCE's plug-ins do there with no host
  run loop), so Kalibre's hosting gets it as a message: the hosting
  tests read it after the messages have run; JUCE's run had made the
  test's thread the plug-in's message thread (a host window's run loop,
  attached and let go before), so it came at once then. Linux's Debug
  Opus: Kalibre's Debug build gives JUCE's Release answers, case for case
  (checked by fingerprint), where JUCE's own Debug build answered 170
  made-up files, 2 openAny files and 74 written files otherwise: JUCE's
  Release answers are Linux's now. Linux Debug's piano roll: its farthest
  colour from the ground was one pixel of a letter's edge, so two
  pictures' inks now agree if they do read from every colour or from
  colours of 3 pixels or more (the floor alone made the Mac's slider and
  label 40 of 255 apart, its single pixels being JUCE's exactly). The
  Mac's timers at 50 ms: held within a fifth and two of JUCE's kept count,
  as at 10 ms, since JUCE's no longer runs in the same second.
- Build 917 (20 December): the Mac green. Windows: the scans' answers
  re-keyed (each of its five exactly JUCE's Build 915 words with the build
  put back); the ARA model's kept story held the Mac's sizes, where three
  of Windows' structs are 4 bytes less (Build 915, asking JUCE live, had
  found Kalibre's the same as JUCE's there): kept as `ara/model-windows.txt`;
  the drawn menu's pointer test waits for a busy machine's look (a test may
  wait for slow CI). Linux: the Opus answers came out as JUCE's Debug
  recording this time and as its Release one in Build 916 (case for case,
  by fingerprint): CI's machines give one set or the other, as JUCE's did,
  so both are kept and either holds (`*-linux-other.txt`). The plug-in's
  right-click menu: with no window open, neither JUCE's hosting nor
  Kalibre's offers a Linux plug-in a run loop (JUCE's only through a
  window's plug frame, as Kalibre's), so the test plug-in hands a value
  it's told off its own thread back with the next audio block; the test
  plays blocks while it waits, as a host's audio does (it passed before
  only because an earlier test's window had left the plug-in taking the
  message thread for its own). Found by the second audit
  (`docs/research/STAGE-6-PLAN-AUDIT-2.md`): Windows' sharp drawing on
  high-resolution screens (per-monitor DPI awareness) was JUCE's to ask
  for, and nothing asked with JUCE gone: `kf::ui::askForSharpScreens`
  asks before the screens are listed or a window made, from a Windows
  test that fails first.
- Build 918 (20 December): Windows didn't build (`askForSharpScreens`
  used in `WindowWin.cpp` without `Screens.h`, which only Windows builds);
  Linux green, its Debug and Release giving the same shine answers (0200);
  the Mac's two failures a busy machine's timing (the helpers' processor
  time at exactly its limit, and a MIDI clock 9 ms late where a plain
  thread's was 6 ms late), both passing in the next run unchanged.
- Build 919 (21 December): **green on all three**, the first run without
  JUCE to be (the Mac 759 tests, Windows 715, Linux's both jobs), Windows'
  shine answers printed and kept. Stage 6's layer 7 is done.
- Build 920 (21 December): green on all three, without shine (0200: each
  system 264 encodes, none apart from shine's kept answers) and with the
  Spectral warp's timing mended (every click within 25 samples).
- Build 897's rerun (16 December): the Mac's buffer sizes were the same
  both ways this time (the extra lines said Kalibre reads 16 to 4096 where
  the device says 15 to 4096, as JUCE); the no-denormals test was already
  corrected; and a timer started from another thread came early on CI's
  Mac. That was JUCE's rule, copied: a new timer was counted down from the
  timer thread's last wake. Now it's given that time back, so it's never
  early, from a test that holds the thread back and failed first.
- Layer 7, piece 5c, step 4 measured and planned (16 December). Every
  device, built-in or plug-in, and those inside Split, Morph, the
  containers and the drum machines, goes about Kalibre as JUCE's
  `AudioPluginInstance` (59 files): the built-in ones and Kalibre's hosted
  plug-ins held by `OwnProcessor`, the plug-in apart's stand-in
  (`PluginApart`) one itself, and every one in the graph wrapped again by
  `TimedPlugin` (automation at its sample). What reads them: the graph,
  the rack and the device windows (JUCE's `AudioProcessorEditor`, 114
  uses), automation, MIDI learn and the reports (JUCE's parameters),
  states, ARA, JSFX and the tools. In four parts, each built and tested:
  1. **One device type of Kalibre's own**, `kal::Device` (where
     `OwnProcessor` is): a `kf::audio::Processor` held with what JUCE's
     plug-in instance gave Kalibre (its description, buses on and off,
     latency, bypass, programs, state, play head, offline, its parameters
     as `kf::audio::Parameter`s, its window). With JUCE's names, so callers
     change type more than words.
  2. **The stand-in apart** a `kf::plugins::Plugin` (its parameters,
     programs and state already pass through its control line), held as
     the other hosts' are; its window as Kalibre's own view.
  3. **Callers moved**, a group at a time: containers and drum machines,
     JSFX, tools and ARA; the rack, device windows and panels (each built-in
     device's panel a `kf::ui::View`, off `AudioProcessorEditor`);
     automation, MIDI learn and the reports; then `TimedPlugin` a
     `kf::audio::Processor` around a device.
  4. **The graph** holds `kf::audio::Processor`s, not on JUCE's
     `AudioProcessorGraph`, with its own input and output ends; before it
     goes, the graph tests' JUCE references (the busy song rendered by
     JUCE's graph) are recorded as files, and compared with after.
