# Kalibre's own plug-in hosting: VST3 and AU (`kal::vst3`, `kal::au`)

**In one sentence:** Kalibre opens VST3 plug-ins, and on the Mac Audio
Units, with its own code, straight on the two standards, sounding and
behaving exactly as they did through JUCE's hosting.

**Status:** Kalibre's own, used by default (0199, layer 4), the only one
since layer 7 (`KALIBRE_JUCE_HOSTING` gone), and no JUCE in either
(the VST3 window's frame the last, gone with JUCE's windows in piece 6;
JUCE itself gone in piece 9): each takes and gives Kalibre's own description
(`kf::plugins::Description`) and words (17 December). Open: real plug-ins
beyond Apple's by hand (the UAT), AUv3, and Windows' and Linux's run on CI.
**Code:** `Source/Engine/Vst3Host.*`, `Source/Engine/AuHost.*` (the Mac's
in `AuHost.mm`) · **Tests:** `Tests/App/TestOwnHosting.cpp`, with the test
plug-in `Tests/Plugin/TestPlugin.cpp` · **Decision:** 0192 (layer 6)

## What it does

A plug-in is a file another company made: Kalibre has to load it, tell it
the sample rate and block size, hand it sound and MIDI every block, read
its knobs, keep its settings in the song and show its window. Until now
JUCE's hosting did all of that. This is Kalibre's own, written against the
standards themselves:

- **VST3** (every system): the plug-in's file loaded by hand (a bundle on
  the Mac, a DLL inside the `.vst3` folder on Windows, a `.so` on Linux),
  its two halves (the part that plays and the part with the knobs) made,
  joined and kept in step, using the VST3 SDK's own headers (MIT licensed;
  Kalibre's copy in `ThirdParty/vst3sdk`, the one JUCE carried, since 0199
  layer 7).
- **Audio Units** (the Mac): the unit made from its component through
  Apple's AudioToolbox, its window from its own Cocoa view, an AUv3's view
  controller, or Apple's generic view.

Each gives the plug-in to the rest of Kalibre as a
`juce::AudioPluginInstance`, as Kalibre's CLAP hosting does (0021), so the
engine, the rack, automation and plug-ins apart (0192) treat it as any
other.

**The rule it's built to: the same choices as JUCE's hosting.** Wherever
JUCE's hosting makes a choice a plug-in can hear or keep, this makes the
same one, so a song saved with either opens with the other, and a plug-in
sounds the same with both, bit for bit:

- VST3: MIDI controllers, pitch bend and channel pressure become the
  parameter the plug-in maps them to (else they're dropped); notes keep
  their velocity as a fraction of 127; Kalibre's knob moves go in at the
  block's start; the song's position as JUCE fills it in; the state kept as
  JUCE keeps it (XML, "VST3PluginState", each half's state in base 64);
  parameters filed in the plug-in's own groups, in JUCE's order; its own
  bypass used for a bypassed block; its restart requests answered the same.
- AU: MIDI sent as it comes; knobs set on the unit at once; its state as
  the unit's ClassInfo in a binary property list; its MIDI out at the
  block's start; parameters in its own groups ("clumps"); factory presets
  as programs.

**Why:** a plug-in that misbehaves inside JUCE's hosting can't be fixed by
Kalibre; inside its own, it can. And in the helper of plug-ins apart, this
is the hosting that will run there once proved, with nothing of JUCE's
between Kalibre and the plug-in but its window component.

**Proving it: the test plug-in.** The build makes Kalibre Test Plugin
(VST3 everywhere, AU on the Mac) with the tests, and never installs it
(the AU is made known to the test program only, `au::registerFile`). It
does everything a host has to carry: sound, notes (a sine per note), MIDI
out (each note an octave up), a Gain, a Mode with three choices, an Invert
switch, a Latency of 0, 100 or 300 samples, a sidechain and a second output
(off by default), three programs, a group of two knobs, its state, the
song's position (it adds a trace of the beat to its sound) and a window
that writes its own size. It's played through both hostings and one
turned upside down and added to the other must leave exact silence.

## How to use it

```cpp
String error;
auto p = kal::vst3::create (description, 48000.0, 512, error);   // a .vst3's description
auto u = kal::au::create (description, 48000.0, 512, error);     // "AudioUnit:Effects/aufx,Sub ,Mkr "
if (p == nullptr) showMessage (error);                            // "<name>: <why>", as JUCE words it
kal::vst3::isOwn (*p);                                            // made by Kalibre's hosting
```

Kalibre itself doesn't call these: `PluginManager::create` does, when the
switch is on (below), so the rest of Kalibre needn't know.

## Threads

- `create`, the window, states, programs: the message thread (as with
  JUCE's hosting).
- `processBlock`: the audio thread. Nothing allocates or locks there: the
  parameter changes, events and bus pointers are made room for when it's
  made or prepared. A knob moved on another thread is marked, sent in the
  next block and told to the plug-in's controller on the message thread
  (straight away if it's moved there). The AU's MIDI out arrives during its
  render under a spin lock and is parsed without allocating.
- A plug-in's restart request, from any thread, is done on the message
  thread.
- Made, prepared, let go, opened, or its state kept or set from another
  thread (a bounce, a freeze), the VST3 host holds the message thread still
  first, as JUCE's hosting does with its MessageManagerLock: Kalibre's own
  `kf::messages::MessageThreadLock` ([threads.md](threads.md)), JUCE's way
  step for step.

## Each system

- **Mac**: VST3 from the bundle (`bundleEntry`, `GetPluginFactory`); AU
  through AudioToolbox; windows in an `NSView`.
- **Windows**: VST3 from `Contents/x86_64-win` (or `arm64-win`) inside the
  `.vst3` (`InitDll`); the window in a child `HWND`. No AU.
- **Linux**: VST3 from `Contents/<machine>-linux/<name>.so`
  (`ModuleEntry`); the window by XEmbed, with the run loop a Linux VST3
  window asks of its host (its files watched and timers run on Kalibre's
  message thread). No AU.

As the program ends, once every plug-in is gone, each file is told so
(`bundleExit`, `ExitDll`, `ModuleExit`): `vst3::endFiles`, called by the
app's `shutdown`. Without it Kontakt 8 crashed Kalibre as it quit (UAT 22
December). The files stay loaded.

A plug-in may know its window's size only once it's attached, and ask for it
then (Kontakt 8): `resize` is heard while attaching, and a size it can't give
yet (`getSize` failing) isn't taken as 0.

The window's native holder is the one Kalibre's CLAP hosting already uses
(`clap::makeNativeHost`).

## Switches and settings

- None. `KALIBRE_JUCE_HOSTING`, which opened VST3s and Audio Units with
  JUCE's hosting, is gone (0199 layer 7, piece 5c). Until piece 9 a test
  that compared asked for JUCE's with `vst3::choose (false)` (or `au::`),
  and the test program handed JUCE's hosting in (`testing::setJuceHosting`,
  `Tests/App/JucePlayed.h`); with JUCE gone the tests hold Kalibre's to
  JUCE's answers kept in `Tests/App/References/hosting/`.
- `vst3::choose (bool)`, `au::choose (bool)` and `choose ({})` are left
  from then; Kalibre's own is the only hosting there is.
- Plug-ins apart: Kalibre tells each helper its choice when it opens its
  plug-in, and the helper says which hosting opened it
  (`PluginApart::hostedByKalibre()`).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| "<name>: its file couldn't be loaded" | The `.vst3`'s code for this system isn't there, or won't load (wrong architecture, missing library) | Check the `.vst3` holds the code for this system (Each system, above) |
| "<name>: it has no audio class", "it has no controller" | The file isn't a VST3 effect or instrument Kalibre can make | Check it's an audio plug-in |
| "Cannot find AudioUnit from description" | The AU isn't installed (or, in tests, not registered) | Logic or `auval -a` to see it's known to the Mac |
| A plug-in sounds different from before (with JUCE's hosting) | A choice made differently from JUCE's: a bug here | Run `TestOwnHosting`: it holds Kalibre's to JUCE's kept answers (`Tests/App/References/hosting/`) |
| Its window is blank, or the wrong size | The view wasn't attached (it needs its window on screen first), or the size isn't in its own pixels | The window test with `KALIBRE_OWN_PICTURES=<folder>` keeps its pictures |

Crash reports from inside it name `kal::vst3::(anonymous)::Instance` or
`kal::au::(anonymous)::Instance` with the plug-in's own functions under it.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/hosting/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

Each row is checked by playing or opening the same plug-in through both
hostings (`TestOwnHosting.cpp`). The switch's default changes only when
every row passes on all three systems and by hand with real plug-ins.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Sound, notes, MIDI out, controllers, knobs moved, the song's position | "sound, notes, MIDI out…": cancels to exact silence, the MIDI out event for event | passes | passes (Mac: VST3 and AU) |
| Latency, a sidechain, a second output | "latency, a sidechain and a second output": cancel; the latency told the same | passes | passes (Mac: VST3 and AU) |
| Parameters: names, steps, words both ways, defaults, groups, bypass; programs; buses; MIDI in and out | "parameters, their words, programs and buses" | passes | passes (Mac: VST3 and AU) |
| A knob the plug-in turns itself, told to Kalibre | "a knob the plug-in turns itself" | passes | passes (Mac: VST3 and AU) |
| A latency the plug-in changes while it plays, told to Kalibre, in its helper or not | "own hosting (0199, layer 4): a latency the plug-in changes while it plays…" | passes; an AU's in a helper a second late (the Mac's notice waits for the helper's messages to wake) | passes, within a block (an AU's heard straight from it, `kAudioUnitProperty_Latency`'s own listener) |
| States: the same bytes, each opening in the other | "a state kept by either hosting" | passes | passes (Mac: VST3 and AU) |
| Its window: size, resizing, the picture pixel for pixel, opened again | "its own window" | passes | passes (Mac: VST3 and AU) |
| Its window keeps its size (Apple's views ask to stretch with what holds them: not let to) | "own hosting, AU (UAT 21 December)…" (AUDelay, AUReverb2) | passes | passes; before 21 December each grew for ever |
| Behind an AU's window: white in light mode, the Mac's window colour in dark (its words are drawn for either) | "UAT 21 December: behind an Audio Unit's own window…" (7:1 or more, changed over while open) | white in both | passes (a difference kept, the musician's choice) |
| Apart, in its helper: sound, latency, programs, state; its window | "apart, in its helper…", "apart, its own window" | passes | passes (Mac: VST3 and AU; the test program makes the test AU known in its helpers too) |
| Windows and Linux | CI runs the VST3 tests | passes | to see on CI |
| AUv3 units (made out of Kalibre's process, their view controller) | — | passes | built as JUCE's; not yet tested (the test plug-in is an AUv2) |
| Apple's own Audio Units (20 of them: EQs, filters, dynamics, delays, reverbs, pitch, distortion): knobs, words, state and sound | "own hosting (0199, layer 4): Apple's own Audio Units…" (each cancels to exact silence, the state byte for byte) | passes | passes |
| Other real plug-ins (Kontakt, SINE, Serum, FabFilter, Valhalla…) | by hand on the Mac, then Windows and Linux (the UAT) | passes | to check |
| A plug-in's right-click menu in its window (VST3 `IContextMenu`): its items, a group as a submenu, ticks, greyed ones, at its place in the window; the chosen one told to it | "own hosting, VST3: a plug-in's right-click menu…" (the test plug-in asks as FabFilter's and u-he's do); real plug-ins by hand | passes | passes (Mac); real plug-ins by hand |
| 64-bit processing, note expression, surround layouts beyond mono and stereo (VST3) | — (Kalibre plays at 32 bits, its tracks in stereo; JUCE's hosting drops note expression from a plug-in too) | passes | not used by Kalibre |
| No JUCE in the hosts: Kalibre's own description, words, message-thread lock, ARA switch (`KALIBRE_HOSTS_ARA`) | every row above, run again (0199 layer 7, piece 5c); the lock "messages (0199, layer 7, piece 5c): Kalibre's own lock of the message thread…"; an AU's identifier "AudioUnit:…" as JUCE's wrote it | passes | passes (Mac) |
| Buses on at first: those marked so; when no output is, the main in and out all the same (IHNY-2, which crashed when handed no channels; Kalibre's own, JUCE left them off) | "UAT 22 December: a plug-in that marks none of its outputs on by default…" | not asked | passes |
| An ARA document and its plug-in taken out: the plug-in stopped and its regions taken out, then the plug-in let go of, then the document (`AraSession::leavePlugin`, `Engine::endAra`; ARA allows either order, Dreamtonics' crash the other way) | "UAT 22 December: an ARA plug-in taken out of a song has its document until it's gone itself…" | not asked | passes |
| ARA (Melodyne): the factory from the ARA class of the audio class's name, joined to Kalibre's document through the component (VST3) or the unit's property (AU), in Kalibre and apart | "ARA (0199, layer 4): through Kalibre's own VST3 hosting…" (the test plug-in cancels against JUCE's hosting to silence, the same edit, either's opens in the other); every "ARA" test with `KALIBRE_OWN_HOSTING=vst3,au`; both ways | passes | passes (Mac; the AU by hand with Melodyne) |
| ARA's document model (Kalibre's own, `AraModel.h`): each object made, changed and taken out in an edit, edits only round the outermost guard, regions taken from renderers however that ends, the document and its factory let go in JUCE's order; a renderer let go first takes out each region it holds (JUCE's crashes there with two or more) | "ARA (0199, layer 7, piece 5c, step 8): Kalibre's own ARA document model asks a plug-in's document what JUCE's does…" (call for call on a pretend document, proved by breaking it twice); "…a plug-in's renderer let go while it still holds regions…" (Kalibre's alone; crashed first); every "ARA" test, JUCE's hosting's plug-in now on Kalibre's model too (`Tests/App/JuceAra.cpp`) | passes | passes (Mac) |

## Measures

None yet of its own. KalibreBench's `audio.apart.*` measures will cover
it once plug-ins apart use it.

## History

- 22 December 2026: the files told as the program ends, a window's size known
  only once attached, and an AU's knobs read from the unit as it opens (the
  UAT of 22 December), each from a test that failed first.

- 17 December 2026: no JUCE in either host (0199 layer 7, piece 5c): each
  takes and gives Kalibre's own description, its words are `kf::String`
  (an AU's identifier, names and units made as JUCE's String made them:
  its four letters a byte each, a CFString read to its first nul), the
  VST3 host holds the message thread with Kalibre's own lock, and both
  are switched on for ARA by `KALIBRE_HOSTS_ARA`. The tests that compare
  with JUCE's hosting keep JUCE's description through small stand-ins in
  `Tests/App/MadeDevice.h` (until piece 8).
- 16 December 2026: the only hosting: `KALIBRE_JUCE_HOSTING` gone (0199 layer
  7, piece 5c); the switch's test says so now, and that a test asking still
  gets JUCE's.
- 14 December 2026: **Kalibre's own hosting by default** (0199, layer 4):
  JUCE's with `KALIBRE_JUCE_HOSTING=on`. The test failed first (JUCE's
  hosting by default). Apple's 20 own Audio Units proved the same both
  ways. Every "own hosting", "clap hosting", "ARA", plug-ins apart and
  layer 4 test passes both ways.
- 14 December 2026: ARA through Kalibre's own hosting (0199, layer 4):
  `Plugin::araFactory` and `Plugin::joinAraDocument` (ARA's types kept out
  of kf), asked as JUCE's hosting asks; Kalibre's ARA document
  (`AraHost.cpp`) sets ARA up once per factory as JUCE's does. The test
  failed first (14 checks: the session never ready). JUCE's ARA document
  model (`ARAHostModel`) is still used, for later.
- 14 December 2026: its window is a `kf::plugins::PluginView` (`OwnView`):
  the plug-in's view attached to a `kf::ui::NativeChild` once it's in a
  window (not before: in a helper it was then drawn half a point wider now
  and then), sized as before in the plug-in's own pixels; the AU's view the
  same, white around it as JUCE's hosting's. No JUCE NSViewComponent,
  HWNDComponent or XEmbedComponent.
- 14 December 2026: Kalibre's own VST3 and AU hosting give one of Kalibre's
  own processors (`kf::plugins::Plugin`, held by `kal::OwnProcessor`), no
  longer JUCE's `AudioPluginInstance`; the windows are made for the holder.
  Every "own hosting" test passes unchanged, Kalibre's own way and with
  JUCE's switches; see [plugins.md](plugins.md).
- 11 December 2026: made (0192, layer 6). VST3 on every system and AU on
  the Mac, proved against JUCE's hosting with the test plug-in, in
  Kalibre and (VST3) in a helper; off unless asked.
- 14 December 2026: finding and describing plug-ins too, at the end of
  each file (0199, layer 4), used by the scan by default; see
  [plugins.md](plugins.md). An Audio Unit's description says whether it has
  ARA, as JUCE's does.
- 14 December 2026: a VST3's right-click menu (0199, layer 4): a plug-in
  that asks the host for its menu gets one, shown as Kalibre's own menus
  (the Mac's), laid out as JUCE's lays it out, JUCE's quirks kept (an item
  found by its tag; a group whose start is marked greyed, as the
  standard's always is, greyed). The test plug-in asks for one with note
  126. The test failed first (no menu given), and with a separator left out.
- 14 December 2026: an AU apart, in its helper, cancels against JUCE's
  hosting there, as the VST3 does (the test program makes the test AU
  known in its helpers, as an installed one is known to every program).
  Found on the way, the same with JUCE's hosting, to look into: the test
  AU's latency, changed once it's going, reaches neither hosting (JUCE's
  AU wrapper tells it later, through its messages); the test checks that
  the two agree, and the VST3's 300 samples as before.
- 18 December 2026: Kalibre's own ARA document model (`Source/Engine/AraModel.h`,
  `kal::ara`), JUCE's `ARAHostModel`, `ARAEditGuard` and
  `ARAHostDocumentController` ported rule for rule onto ARA's own host
  library (0199 layer 7, piece 5c, step 8). `AraHost.cpp` is on it, and asks a
  plug-in for its factory and its join through `AraPlugin`; JUCE's hosting
  gives them from the tests (`Tests/App/JuceAra.cpp`, JUCE's
  `createARAFactoryAsync` and `bindDocumentToPluginInstance` ported there).
  A test holds the model to JUCE's call for call on a pretend document.
  Found in JUCE's: a renderer let go while it holds two or more regions
  crashes; Kalibre's takes each out (a test that crashed first).
- 21 December 2026 (0201, step 10): ARA's document model written again:
  Kalibre's hold on an object in the plug-in's document (`InDocument`), the
  regions given to a renderer (`RegionsGiven`) and the document's parts in
  its own words, each object made in an edit by one helper, every call in
  the same order. Its tests pass unchanged.
- 21 December 2026 (0201, step 10): the scan written again in Kalibre's own
  words: a plug-in's number from its id (`idHash`), its moduleinfo.json
  read (`fromModuleInfo`) or its factory asked (`byAsking`), every call to
  the plug-in in the same order. Its tests pass unchanged.
