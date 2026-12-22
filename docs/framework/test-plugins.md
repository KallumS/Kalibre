# The test plug-ins (`Tests/Plugin/Own`)

**In one sentence:** the plug-ins Kalibre's build makes for its own tests
(Kalibre Test Plugin as a VST3, an Audio Unit and an LV2, and Kalibre ARA
Test Plugin), written straight on each format's own interface, so the tests
that prove Kalibre's hosting no longer need JUCE to make them.

**Status:** Kalibre's own, no JUCE (0199, layer 7, piece 4); the hosting
tests use them. JUCE's made ones are still built beside them, only to be
compared with, until JUCE's download goes (piece 9).
**Code:** `Tests/Plugin/Own/` · **Tests:** `Tests/App/TestOwnTestPlugins.cpp`,
`TestOwnTestPluginsAu.mm`, `TestOwnTestPluginsLv2.cpp`, `TestAra.cpp` ·
**Decision:** 0199 (layer 7, piece 4); the plug-ins themselves 0192 (layers 6 and 7)

## What it does

Kalibre's hosting (its own VST3, AU, LV2 and ARA hosting, plug-ins apart in
their helpers) is proved by loading a plug-in the build makes and checking
every answer and every sample. Those plug-ins were made by JUCE's plug-in
maker (`juce_add_plugin`, from `Tests/Plugin/TestPlugin.cpp` and
`AraTestPlugin.cpp`), so they would go with JUCE. Here they are again,
written on the formats' own interfaces:

- **`Core.h`**: Kalibre Test Plugin's insides, with no format: its six
  parameters with their rules to the bit (ranges, words, how values are
  stored), its sound (a voice per note, notes echoed an octave up, a
  sidechain and a second output), three programs, its state's bytes.
- **`Vst3.cpp`**: it as a VST3, on the VST3 SDK's interfaces (in
  `ThirdParty/vst3sdk`): its class IDs, Bypass and Program after its own
  six, 2,080 stand-ins for MIDI controllers, its units, its window (drawn
  by `ViewMac.mm`, `ViewWin.cpp`, `ViewLinux.cpp`).
- **`Au.mm`**: it as an Audio Unit, on Apple's Audio Unit SDK
  (`ThirdParty/AudioUnitSDK`): every property in every scope, presets, its
  Cocoa view.
- **`Lv2.cpp`**: it as an LV2 on LV2's C interface: its ports, features,
  state (as text, a base 64 of its own), `patch:Set` messages and window
  rules; its `.ttl` files written after building by `Lv2Recall.cpp`, which
  asks the plug-in through an extension of its own
  (`urn:kalibre:test-plugin:write-bundle`).
- **`AraVst3.cpp`**: Kalibre ARA Test Plugin as a VST3, with ARA's entry
  points and main factory class, on ARA's own library (`ARA_Library`'s
  `PlugIn` classes): it reads each recording on a thread of its own and
  tells the host, reads the tempo and clicks on each beat, keeps a gain for
  each audio modification (its Edit knob moves them, by a timer on the
  message thread every 20 ms), plays its regions itself, and keeps its edit
  in an ARA archive (an 8-byte count, then each modification's ID and
  gain).
- **`Later.cpp`**: a job for later on the plug-in's message thread.
- **`RunLoopLinux.h`**: on Linux, the host's run loop (VST3's
  `Linux::IRunLoop`), from the factory's host context and from a window's
  frame, so that jobs for later run on the host's own thread, not the
  plug-in's.
- **Their version is the build's** (Build 894 says
  "894.0.0", a local build "0.0.0"): in the code (`KT_VERSION`), and in
  the Info.plists and `moduleinfo.json`, which CMake fills in from
  `Tests/Plugin/Own`'s (`@KT_VERSION@`) into `build/OwnTestPlugins`.

They're about a fiftieth of the size of JUCE's made ones (Debug, the Mac):
the VST3 624 KB (JUCE's 36 MB), the AU 1.1 MB (35 MB), the LV2 572 KB
(34 MB), the ARA VST3 1.7 MB (38 MB).

## How to use it

The tests find them by the build's defines: `KALIBRE_TEST_VST3`,
`KALIBRE_TEST_AU`, `KALIBRE_TEST_LV2` and `KALIBRE_ARA_TEST_VST3` are the
own ones (in `build/test-plugins/`). (`KALIBRE_JUCE_MADE_TEST_VST3` and the
rest named JUCE's made ones until JUCE went, 0199 layer 7, piece 9.)

The comparison tests list everything a host can ask of each (the factory,
buses, every parameter and its words at six values, units, programs, the
window's size, the state's bytes, what the plug-in tells the host and
when; for an AU every property in every scope; for an LV2 its files,
descriptors, features and window; for the ARA one its ARA factory and
entry points), and what each plays (output hashes block by block, notes
and messages out, latency), with JUCE's made one on one side and the own
one on the other. Every line must be the same.

```sh
KALIBRE_FOLDERS=/tmp/scratch ./build/KalibreAppTests_artefacts/Debug/KalibreAppTests "test plug-ins (0199, layer 7)"
KALIBRE_FOLDERS=/tmp/scratch KALIBRE_SHOW_SURFACE=1 ./build/KalibreAppTests_artefacts/Debug/KalibreAppTests "own ARA test VST3"
```

`KALIBRE_SHOW_SURFACE=1` prints JUCE's whole listing (lines starting
`    | `), to read. The ARA one is also held to JUCE's through Kalibre
itself: `ARA (0199, layer 7): Kalibre's own ARA test plug-in plays as
JUCE's made one does…` plays the ARA song with each, in Kalibre and apart,
and they cancel to exact silence and keep the same archive, byte for byte.

## Threads

A parameter changed on the message thread goes to the host at once
(`performEdit`), one changed on the audio thread in the block's output
changes; a change the host made isn't told back. The ARA plug-in's
renderer only tries for its lock (one for readers and writers, reentrant): if
the document is being edited, that block is silent. Its timer and its
"analysis finished" news run on the message thread (`Later.cpp`).

Note 124 makes the VST3's window stay wide however short it's asked to be, as
HALion 7's does. `KALIBRE_TEST_NO_BUS_ON` in the environment has it mark none
of its buses as on by default, as IHNY-2 does. The ARA plug-in's file counts
the documents ended before the plug-in joined to them
(`kalibreAraDocumentsEndedFirst`). Note 125 makes the VST3's window say its size only once it's attached, and
ask for it then, as Kontakt 8's does. The VST3's file counts how often it's
been started and not ended (`kalibreTestStarted`).

## Each system

- The Mac: the message thread is the main thread (Grand Central
  Dispatch's main queue). The views are layer-backed and paint a bitmap
  of their own, so the picture is the same however the host's window is
  made.
- Windows: a hidden window on the thread that loaded the plug-in carries
  jobs for later; each plug-in's window class has its own name
  (`KT_VIEW_CLASS`), so two plug-ins in one process don't share one.
- Linux: a thread of the plug-in's own (looking for jobs every
  millisecond) carries jobs until a host gives the VST3 a run loop (through
  its context, or as Kalibre does through a window's frame); then the host's thread runs them, told
  through a pipe the run loop watches (`RunLoopLinux.h`); windows are X11. ARA isn't built on Linux (as
  Kalibre's ARA hosting isn't, 0129).

## Switches and settings

None in the plug-ins. In the build: `KALIBRE_ARA` (on for the Mac and
Windows) makes the ARA ones. JUCE's made ones are compared with while
they're built; they go in piece 9 with JUCE's download, and the
comparison tests with them (each is recorded here as passing first).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A comparison test lists lines that differ | The own one answers a host differently from JUCE's made one | Run it with `KALIBRE_SHOW_SURFACE=1`, find the line in JUCE's wrapper (`build/_deps/juce-src/modules/juce_audio_plugin_client/`) and copy its rule |
| "from …" shows the same file for both | The system loaded one bundle for both (the same bundle ID): the test compares a plug-in with itself | Each test prints where each was loaded from; the own ones live in `build/test-plugins/` |
| The own VST3's window picture differs from JUCE's by half a pixel now and then (the Mac) | Drawn into a view that isn't layer-backed | `ViewMac.mm` paints its own bitmap for its layer (`updateLayer`) |
| Only CI's runs differ, on the version (`894.0.0` and `0.0.0`) | The version wasn't the build's: a local build is Build 0, so both say 0 on the Mac | `KT_VERSION` from CMake's project version, and the Info.plists and `moduleinfo.json` filled in from it |
| On Linux, the VST3 doesn't load: "undefined symbol …IEventHandler3iidE" | An interface the plug-in asks for whose ID isn't defined in it | `DEF_CLASS_IID` for it in `Vst3.cpp` (the SDK's `vstinitiids.cpp` has only the VST ones) |
| On Linux, a test crashes ("Segmentation fault") just after a host lets go of the test LV2 or VST3 | The plug-in's own thread was left running when its library was unloaded, and woke into code no longer there | `Later.cpp`'s `Loop` is stopped and waited for as the library's statics end, as JUCE's `MessageThread` (Build 896) |
| On Linux, the LV2's message from note 126 comes out in the block that played it, JUCE's in the next | The plug-in's own thread ran the job at once | `Later.cpp` waits a millisecond between looks, as JUCE's `MessageThread` |
| On Linux, the LV2's window at a new scale keeps its old size when the host gave no resize feature | Only the host was asked | `Lv2.cpp`'s `scaleChanged` sizes the view itself, as JUCE's scale manager does |
| On Linux, JUCE's hosting warns "restartComponent from a thread other than the UI thread", or a hosting test crashes | The plug-in ran a job for later on its own thread though the host gave a run loop | `RunLoopLinux.h` hands the jobs to the host's run loop, as JUCE's wrapper does; the comparison marks "(not on the host's thread)" |
| An ARA test hears nothing from the plug-in | Not bound to a document before it was made ready, or the host gave it more buses than it has | As JUCE's: silence when unbound; buses checked as JUCE's `ClientRemappedBuffer` checks them |

ARA's own checks of what a host asks (`ARA_VALIDATE_API_CALLS`) are on in
Debug builds, from ARA's own `ARADebug.c`, as in JUCE's made one.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's made test plug-ins went with JUCE's plug-in maker, and with them these rows' tests. What they proved stays proved: the hosting tests' answers, recorded from JUCE's hosting of JUCE's made plug-ins, now hold Kalibre's own made ones (`Tests/App/References/hosting/`, `lv2/`, `ara/`, `ladspa/`).

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The VST3: factory, buses, parameters, units, programs, window, state | `test plug-ins (0199, layer 7): Kalibre's own test VST3 shows a host everything…` (14,654 lines) | passes | passes, 0 differ |
| The VST3's sound, notes, parameters, latency, bypass, programs, state | `…own test VST3 plays as JUCE's made one does…` (main bus and every bus) | passes | passes, 0 differ |
| The AU: every property, parameters, presets, window | `…own test Audio Unit shows a host everything…` | passes | passes, 0 differ |
| The AU's sound, sidechain, notes, parameters, latency, bypass, presets, state | `…own test Audio Unit plays…` | passes | passes, 0 differ |
| The LV2: files, descriptors, features, state, window | `…own test LV2 shows a host everything…` (392 lines) | passes | passes, 0 differ |
| The LV2's sound, notes, messages, latency, bypass, programs, state | `…own test LV2 plays…` (58 lines) | passes | passes, 0 differ |
| The ARA VST3: factory, buses, parameters, state, ARA factory, entry points | `…own ARA test VST3 shows a host everything…` (54 lines) | passes | passes, 0 differ |
| The ARA VST3 outside ARA: silence, bypass, its knob, state, a bus too many | `…own ARA test VST3 plays as JUCE's made one does outside ARA…` | passes | passes, 0 differ |
| ARA in Kalibre and apart: the same sound, the same archive, each opens the other's | `ARA (0199, layer 7): Kalibre's own ARA test plug-in plays as JUCE's made one does…` | passes | passes, cancels to 0 |
| Every hosting test, with the own ones | `own hosting` (16), `plug-ins apart: ` (18), `ARA` (10), each `own LV2 (0199, layer 4)` test but the plug-in manager's (CI) | passes | passes |

The ARA plug-in's Audio Unit, which JUCE also made, isn't made again:
no test loads it.

## Measures

Sizes above. The plug-ins aren't in the benchmark (they're never shipped).

## History

- 16 December 2026: the VST3 (35c9fd5), the AU (022abd2), the LV2
  (e7c74f5) and the ARA VST3, each held to JUCE's made one line for line
  before the hosting tests were moved onto it (0199, layer 7, piece 4).
- 16 December 2026: from CI's Build 894, the version the build's, and on
  Linux the host's run loop taken as JUCE's wrapper takes it; from Build
  895 (Linux), the run loop's interface IDs, the LV2's window at a new
  scale, and jobs for later a millisecond apart, as JUCE's; from Build 896
  (Linux), that thread stopped and waited for when the plug-in is unloaded.
- 21 December 2026: the test plug-ins' notes in Kalibre's own words, and
  where a note said a part was done as JUCE's, said what it does instead;
  the LV2's state text written afresh (40,000 cases the same as before, damaged text
  included), its bundle writer asked by a name of Kalibre's own, and the
  VST3s' halves joined by a message of Kalibre's own (0201, step 11). The
  words saved songs carry ("jucePluginState", "JUCEPrivateData",
  "juceProgramParameter") stay, as data: songs and real plug-ins hold them.
