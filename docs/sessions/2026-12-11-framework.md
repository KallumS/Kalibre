# 11 December 2026: Kalibre's own framework, the plan and stage 0

On the musician's Mac (Claude Code desktop), after the fixes of 0190
(KallumS/Kalibre#59), on `claude/own-framework-plan` (the plan,
KallumS/Kalibre#60) and `claude/framework-stage-0` (stage 0, 0191).

## Asked

- "Which framework is Kalibre dependent on? Is it just JUCE? I'd like to
  move towards independence … Please can you create a plan." The plan:
  `docs/research/OWN-FRAMEWORK.md`. JUCE does ten jobs for Kalibre (about
  700,000 lines against Kalibre's 80,000); the plug-in standards and a few
  specialists (Signalsmith Stretch, Lua, ysfx, ImGui) stay.
- "Start stage 0, but please bear in mind that the new Kalibre framework
  will require extensive documentation to make it easier for future
  troubleshooting."
- While it was being done: "optimised for large projects containing
  hundreds of tracks and for projects with heavy automation and modulation.
  The UI should feel as snappy and responsive as possible, with rock solid
  stability."

## Done (0191)

- **The manual**, `docs/framework/`: what the framework is for (the four
  aims, with what each means for code and how it's measured), a page for
  each part from `TEMPLATE.md` (every page has "When it goes wrong":
  symptom, cause, what to do), `TROUBLESHOOTING.md` from what the musician
  sees to the part to suspect. A rule in CLAUDE.md: no part without its
  page.
- **`kf::folders`**, the first part (`Source/Framework/Folders.*`): every
  place that kept a file of Kalibre's own asks it (Engine's Audio.xml, the
  plug-in list, scripts, Editing/Studio.json, autosaves, backups, crash
  reports, MCP.json, the library, plug-in pictures, JSFX, the battle pass,
  the settings file). `KALIBRE_FOLDERS` or `useInstead` moves them all.
  Found on the way: a benchmark running over three minutes would have
  autosaved over the musician's own untitled song's autosave; setting
  `HOME` doesn't move anything on the Mac (macOS asks the system).
- **The app tests run in a scratch folder** (`TestAppMain.cpp`).
- **KalibreBench** (`tools/Bench.cpp`), on CI in each Release job.

## Tried on the Mac

- The benchmark, Debug then Release, three times. Before and after each
  run, the 634 files of `~/Library/Application Support/Kalibre` and
  `~/Music/Kalibre` listed: none changed by it. The only file that changed,
  `Data/DAW Battle Pass/progress.lua`, is the open Kalibre's, rewritten
  every 20 seconds with no benchmark running (watched 45 s to be sure).
- The first numbers are in `docs/framework/benchmark.md`. What they say:
  automation and modulation make the same 128 tracks 2.8 times the work;
  adding one track to a 128-track song takes 223 ms of the message thread;
  an edit in the 5,000-track song is shown 122 ms later (7 frames); the
  engine made ready for 5,000 silent tracks takes 2.4 GB.
- A Release build beside the Debug one: `build-release`, with the
  libraries linked in from `build/_deps` (configure with
  `-DFETCHCONTENT_FULLY_DISCONNECTED=ON` and each
  `FETCHCONTENT_SOURCE_DIR_<NAME>`).

## Where it stands

- Not yet run: the whole app test suite with the folders moved (CI runs
  it); the benchmark on Windows and Linux (CI's first run will).
- Next, in the plan's order: stage 1's design (plug-ins in their own
  processes), and the first look at stage 2's leads above (automation's
  cost, the whole-song sync, memory per track).

## Later: the parity aim, and stage 1 begun (0192)

- Asked: "Can we add an aim that every feature currently in Kalibre runs at
  least the same or better than in JUCE, then progress to stage 1". The
  fifth aim, **nothing lost, nothing worse**, is in `docs/framework/README.md`
  ("Proving parity"), the plan, 0191, CLAUDE.md and the page template (a
  parity table on every part's page). On `claude/framework-stage-0`.
- Stage 1's design, 0192: a stand-in in Kalibre (`PluginManager::create`,
  the one place plug-ins are made), the plug-in in a helper; seven layers;
  every feature that goes through a plug-in in a parity list
  (`docs/framework/plugins-apart.md`), all "not yet".
- Layer 1, `kf::apart` (`Source/Framework/Apart.*`, no JUCE, in the new
  `KalibreFramework` library): shared memory, doorbells, the helper, numbered
  calls with deadlines. Tests (`Tests/Framework/TestApart.cpp`, in the core
  tests): 10,000 calls answered right; a crash heard after 0.1 ms; a hung
  helper holds a 3 ms call 3 ms; a late answer never taken for the next;
  the helper ends when Kalibre does. All 360 core tests pass on the Mac.
- Measured on the Mac: a call every 1.33 ms took 41 us typically but 1 ms at
  worst with ordinary threads; `makeRealtime` added, and with real-time
  threads it's 29 us typically, 78 us for 1 in 100, 114 us at worst.
- Next: layer 2, the helper and the stand-in, proved with Kalibre Synth apart
  against together (they must cancel).

## Later still: layer 2, and phase cancellation tests

- Asked: "Start layer 2", and while it was being built: "Can we add to the
  tests a phase cancellation test to ensure that JUCE outputs null with the
  Kalibre framework outputs".
- `kf::apart::Helper::start` takes several lines; a plug-in's helper has
  two, sound and control. The stand-in and the helper,
  `Source/Engine/PluginApart.*`, and their wire, `PluginApartWire.h`. The
  switch is in `PluginManager::create`; the helper flag in Kalibre's,
  the app tests' and the benchmark's `main`.
- Phase cancellation tests (`Tests/App/TestApartPlugins.cpp`), each one
  render turned upside down and added to the other at 64 bits: Kalibre
  Synth alone; a whole song of 4 synth tracks with 6 automation lanes and 2
  LFOs each, through the engine; Arp, Latency (300 samples), Parameter
  Gain, Sidechain and Multi-Out Test. All null exactly on the Mac. Also:
  parameters, words and states across and back; a helper killed is silence
  at once. 6 tests pass; the 15 existing neutral tests and 360 core tests
  still pass. The rule for every framework part that touches sound is in
  `docs/framework/README.md`.
- Found while building it:
  - In a program with no app around it, JUCE's message loop on the Mac
    returns at once, so the helper ended before opening anything. It now
    runs its loop in steps.
  - A parameter set apart read back as set, where in Kalibre it reads back
    rounded to the plug-in's steps: the helper now reads it back after
    applying it.
  - A sidechain or second output couldn't be turned on apart: the buses'
    layout now goes across.
  - **Kalibre Synth's Noise is seeded from the clock**, so any render with
    Noise up differs each time, apart or not, and can't null. The song's
    test leaves Noise alone. Asked whether it should sound the same on
    every render, the musician said: "No, keep it random". So null tests
    leave Noise alone (and anything else random), rather than Kalibre
    changing to suit them.
- Not done: the plug-in's window (layer 3; the rack shows Kalibre's panel
  of its controls apart); what the musician sees when a helper goes (layer
  4); speed (layer 5); Windows and Linux are tested by CI only. The switch
  is off, so nothing changes in Kalibre.

## Layer 3: its window

- Asked: "Move onto step 3".
- On every system the helper shows the plug-in's own window in a frameless
  one kept over Kalibre's place for it (0192's "Layer 3 as built" says why
  not child windows on Windows and Linux). Inside, the rack's own
  `PluginClip`, so it's cut and shrunk as in Kalibre. Where it's shown goes
  through shared memory 60 times a second, never a call. On the Mac an
  `NSPanel` that leaves Kalibre the active app. Keys it doesn't use go back
  to Kalibre; it resizing itself, the rack sizing it, and Windows' VST3
  scaling all go across; its picture (0138) is the helper's.
- Tested ("its own window"): placed where the editor is, follows its window,
  cut and shrunk as the rack does, hidden and shown with it, the size it is
  in Kalibre, closed. The helper's pictures of it, whole and cut and shrunk
  to half, looked at: right. 7 apart tests, the window and picture tests
  pass on the Mac.
- `KALIBRE_APART_LOOK=<ms>` holds that test's window open to watch;
  `KALIBRE_APART_PICTURES=<folder>` keeps the helper's pictures.
- Found: "family devices: Transient Shuffler… Print" fails on the
  musician's Mac every time, with or without this: it moves the real mouse
  pointer, which a test run from here isn't allowed to. CI decides.
- Not done: Kontakt's .nki drop onto a plug-in apart (the drop lands on
  Kalibre's side); sideways swipes over a plug-in apart; the window lags
  Kalibre's while it's dragged, by up to a frame or until the drag ends.

### To try on the Mac (once CI has built it)

Quit Kalibre, then start it from Terminal with every plug-in apart:

```sh
KALIBRE_PLUGINS_APART=all /Applications/Kalibre.app/Contents/MacOS/Kalibre
```

1. Add Kontakt, SINE and a small effect to tracks: each window appears in
   the rack where it would, the right size.
2. Scroll the rack sideways, make the lower zone shorter: the windows move,
   shrink and cut as Kalibre's panels do.
3. Click a plug-in's knob, then press Space: the knob turns, Space plays.
4. Move its window out to a window of its own and back.
5. Drag Kalibre's window: the plug-ins follow (a moment late is expected).
6. Switch to another app and back, minimise Kalibre, change Space: the
   plug-ins' windows go and come back with Kalibre's.
7. Save, quit, open the song again: everything sounds and looks as it was.

## Later: CI for layer 3

The push of layer 3 (dd99d96) failed on CI's Linux in one core test,
`apart: a helper that crashes is heard at once…`: the crash was heard (the
call came back Gone at once), but `! rig.helper.running()` was asked
straight after. Linux closes a dying process's files, which is how the
crash is heard, before it becomes a zombie that `waitpid` sees ended, so
the check could come too early. It waits up to 2 s now, as the test of a
helper asked to stop already did. Both Mac jobs of that commit never ran:
GitHub had no Mac runner free and gave up after 15 minutes.

## Layer 4: crashes

Asked: "Move onto the next stage"; the musician chose to finish stage 1
with layer 4 before stage 2.

- **Crash Test** (`test-crash`, `MorphProcessor.cpp`): a gain whose Crash
  parameter makes its next block a bad memory access, only ever played
  apart in the tests.
- The test (`TestApartPlugins.cpp`, "a plug-in that crashes…") failed first:
  no message, no report, and a save after the crash overwrote the
  plug-in's settings with an empty state (a gone stand-in's), a real bug.
- Built: the helper's report where Kalibre names it (`--crash-report`,
  `crash::installForHelper`, Mac/Linux and Windows); the stand-in keeping
  the last state and when each knob last moved; `whyGone`; the message
  line's own button (`Controller::sayWithAction`, `TopBar::actMessage`);
  Load Again (`Controller::loadPluginsAgain`, `Engine::remake`); macOS's
  report of a helper (parent: Kalibre) not brought in as Kalibre's
  (`TestPictures.cpp`, "crash reports: macOS's report of a plug-in's helper…").
- On the Mac: the crash test 5 of 5, all 8 apart tests, neutral 15, plug-in
  windows 2, crash reports and pictures, undo 48, core 360. The message
  line's picture looked at (Load Again at its end). Running "crash" also
  ran the scanner's tests, which look at every Audio Unit installed on
  this Mac and timed out; CI's machines have none, and these tests aren't
  for the musician's Mac.

### To try on the Mac (layer 4)

With `KALIBRE_PLUGINS_APART=all`, once CI builds it:

1. A plug-in that crashes isn't to hand on purpose; Activity Monitor can
   stand in: find a "Kalibre" process using a little CPU (a helper: not the
   one with the window), and Force Quit it. Kalibre plays on; the message
   line says the plug-in stopped ("it was ended") with Load Again.
2. Click Load Again: its sound and window come back, as they were.
3. Does macOS show its own "Kalibre quit unexpectedly" window for a
   helper? It shouldn't for a helper (it has no Dock icon); if it does,
   that's to fix.

## Layer 5: speed (begun)

Asked: "Start layer 5". Measured first, in KalibreBench (new: the same
songs with every Kalibre Synth apart, late blocks, each helper's memory).
Release, on the Mac: 64 tracks at 64 samples went from 12% in Kalibre to
87% apart; the automated 128-track song from 60% to 165%, with 224 blocks
late. A first run was spoiled by a game playing beside it (every number,
in Kalibre too, several times worse); the musician closed it.

Timing one call's parts: ~32 us for the helper to wake, 9 us playing,
22 us for the answer to wake Kalibre. Most of it waiting, so:

- **The graph's threads lend their wait.** `Caller::call` runs
  `kf::apart::whileWaiting` while it has something to do; the graph sets it
  to run the next ready node, which can be another helper's call, so
  helpers beside each other play at once. A test first: four busy devices
  apart on one thread, 414 ms against 404 in Kalibre (failed); now 123 ms.
  TimedPlugin's CPU meter leaves the lent time out, and puts the crash
  report's plug-in name back.
- **An automated block in one call.** TimedPlugin's pieces (0089) were a
  call each, 16 a block; now one, with the cuts as changes (parameter −1:
  a cut only). Test first: 16 calls (failed), now 1, and it cancels bit for
  bit against the synth in Kalibre.
- **Waits that sleep.** The Mac's `poll` counted whole milliseconds, so a
  caller looked again and yielded for the last millisecond of each call: a
  kqueue now, timed to the microsecond. Windows the same with a
  high-resolution waitable timer (the channel page had it down for layer
  5). Test first (with a temporary switch back to the old wait): 96 ms of
  the thread's processor time for 252 ms of calls (failed); now 3.7 ms.
  Windows is for CI to prove.

After (Release, quiet Mac): the automated song 125%, **none late**; 64
tracks at 512 samples 21% → 17%; at 64 samples unchanged (85%), as the
cost there is waking 64 processes 750 times a second. Only fewer helpers
lessen that: sharing, still to come, with the Mac's audio workgroup.

Checked on the Mac: "plug-ins apart" 10, "multi-core" 5, "neutral" 15,
the core's "apart" 8. CI on #62 for layer 4: everything passed but one
macOS run's 0142 timing test (processor time against time taken), which
passed in the other run of the same commit: a busy CI machine.

### The Mac's audio workgroup

A workgroup belongs to one process, and JUCE plays through a private
device made for Kalibre's (`_JucePrivateAggregateDevice_<pid>`), so the
helper can't find it itself. A probe showed a Mac app outside the App Store
can offer a port by name (`bootstrap_check_in`) and a child find it
(`bootstrap_look_up`), as Chrome does. So Kalibre offers its workgroup's
port (`os_workgroup_copy_port`), Prepare carries the name and a number that
moves with each device start, the helper asks and makes it its own
(`os_workgroup_create_with_port`), and its playing thread joins before each
block (`PluginApartWorkgroup.*`). Test first: with the name not sent, "not
joined" (failed); sent, joined (the default output's workgroup, as nothing
plays in tests). "plug-ins apart" 11, "multi-core" 5 pass; Kalibre and
KalibreBench build.

### To try on the Mac (layer 5)

With `KALIBRE_PLUGINS_APART=all`, once CI builds it: a song with a dozen
plug-ins, the buffer at 64 or 128 samples. Does it play without crackles,
as with the switch off? Activity Monitor's CPU for Kalibre and its helpers,
against the switch off.

### Sharing helpers: one each, for now

Put to the musician with the numbers: a helper is about 25 MB; sharing
would save that but little time (a playing thread each still to wake), and
one crash would stop every plug-in in the helper (all of a song's Kontakts,
shared by developer). Answered: "One each for now". Recorded in 0192;
layer 5 done. Next: layer 6, Kalibre's own VST3 and AU hosting in the
helper, proved against JUCE's in the same helper.

## Later: one branch

#60 (the plan) had conflicts with `main` once #59 was merged: both added
change lines under 11 December. Fixed by keeping both; #61 and #63 had the
same. Then the musician: "Can we keep all layers on one branch? So main and
a branch your work in". `main`, the plan, stage 0 and the Transient
Shuffler fix merged into `claude/framework-stage-1` (conflicts only in the
change log, the decisions list and the session log: both sides kept); #62
now goes to `main`, and #60, #61 and #63 are closed with a note pointing
to it. Checked after: core 362, "plug-ins apart" 11, "family devices" 22,
the Kontakt drop 1, "neutral" 15; Kalibre built. CLAUDE.md has the rule.


## Layer 6: Kalibre's own VST3 and AU hosting

#62 merged ("I've merged it. Move onto layer 6"); the one working branch
is now `claude/framework-stage-1-layer-6`, pull request #64.

**A test plug-in first.** Kalibre Test Plugin (`Tests/Plugin/TestPlugin.cpp`),
built with the tests as a VST3 and, on the Mac, an AU, and never installed
(checked: nothing in `~/Library/Audio/Plug-Ins`). It carries everything a
host must: sound, notes, MIDI out, parameters of each kind and a group of
them, latency (0, 100 or 300 samples), a sidechain, a second output,
programs, its state, the song's position, and a window that writes its own
size. A knob it turns itself (the top note turns Width) tests the way back.

**The VST3 host** (`Source/Engine/Vst3Host.*`), written after reading JUCE's
hosting line by line, making its choices one by one. Found while proving
it, each by a test that failed:
- JUCE tells the plug-in's controller of a knob at once on the message
  thread; Kalibre's waited (a program chosen didn't null: 0.16 left).
- The build passed the test plug-in's path as an unevaluated expression
  (`GENEX_EVAL`).
- JUCE files parameters in the plug-in's groups and uses its own bypass;
  Kalibre's had neither (a check on the bypass and on the groups).
- JUCE resets for `kReloadComponent` and sets up again for `kIoChanged`;
  Kalibre's had it the other way round. Also matched: `setDirty`,
  `notifyProgramListChange`, `kParamTitlesChanged`, and performEdit
  setting the controller when it hasn't set itself.

Each test was also shown to catch a fault put in on purpose: the song's
position a quarter beat off (0.000075 left), the helper ignoring the
choice, the plug-in not told of a resize, every parameter at the top
level, the AU's MIDI out dropped, both ways back for a knob cut.

**The window**: the plug-in's view in the native holder Kalibre's CLAP
hosting has; sized in its own pixels; resizing within its limits; its
own resize requests answered. Pictures of the test plug-in's window from
both hostings are the same, pixel for pixel. The stand-in no longer passes
on a VST3 window's least size of 0 (JUCE warned).

**Chosen, and the helper told**: `KALIBRE_OWN_HOSTING=vst3` (or `au`),
off by default; the helper's Open request carries the choice and its
answer says which hosting opened the plug-in. Apart, the VST3 nulls
against JUCE's in the same helper, latency 300 both ways.

**The AU host** (`Source/Engine/AuHost.*`, the Mac's in `AuHost.mm`),
likewise from JUCE's: buses, layouts, clumps, factory presets, ClassInfo
state, host callbacks, MIDI out parsed without allocating, Cocoa, AUv3 and
generic views. The test AU is registered in the test program only
(`au::registerFile`). Every in-process test runs for both kinds.

Checked on the Mac: "own hosting" 9 tests, "plug-ins apart" 11; every
target built. CI builds Windows and Linux.

### To try on the Mac (layer 6)

With `KALIBRE_OWN_HOSTING=vst3,au` (Terminal: `KALIBRE_OWN_HOSTING=vst3,au
open -a Kalibre`): open a song with Kontakt, SINE and a few effects. Do
they sound, look and save as with the switch off? A song saved one way,
opened the other?

## Layer 7: ARA apart, begun

Celemony's own ARA IPC library is an unreleased draft (ARA_Library's
`develop`, not in SDK 2.3), and it waits forever for a crashed helper. Put
to the musician: "Kalibre's own, no draft". So Kalibre passes every ARA call
between processes itself.

Done and pushed: Kalibre ARA Test Plugin and Kalibre's first ARA test
(`TestAra.cpp`, passes in Kalibre's process). Two fixes to the ARA host:
it calls `notifyModelUpdates` every 100 ms (the plug-in's news never
reached Kalibre before), and it gives the plug-in's own archive ID.

Written but not committed (it fails until the work below lands): the test
"ARA apart: in its helper, the test plug-in cancels against it in Kalibre…"
in `Tests/App/TestAra.cpp` on the Mac.

**The design, to build next** (`Source/Engine/AraApart.*`):
- A third line, "back", from the helper to Kalibre: its own memory and two
  doorbells handed over like the others. In the helper, an `apart::Caller`
  with the bells swapped and a mutex, since the main thread and analysis
  threads share it. In Kalibre, an `apart::Answerer` on a thread of its own.
- Kalibre to the helper: a new `wire::Op::Ara` on the control line,
  carrying the call's number and its arguments. Refs on either side are
  opaque 64-bit numbers. Each property record is written field by field,
  within its `structSize`.
- In Kalibre: `PluginApart::getARAClient()` gives a stand-in factory, with
  fields from the helper's real one. It has no-op initialize/uninitialize,
  and its createDocumentControllerWithDocument uses a thread_local "making
  for" stand-in. That makes a stand-in document controller whose interface
  forwards about 60 calls. AraHost binds a stand-in through
  `araapart::bind` (JUCE only binds a VST3 or AU in its own process).
  The bind gives a stand-in extension for the playback renderer, editor
  renderer and editor view.
- In the helper: the real factory, from JUCE's `createARAFactoryAsync`.
  The host interfaces (audio access, archiving, content access, model
  update, playback) forward over the back line. Readers record the
  source's channels and sample size; content readers record their kind.
  Binding goes through `IPlugInEntryPoint2` (VST3) or
  `kAudioUnitProperty_ARAPlugInExtensionBindingWithRoles` (AU), as JUCE does.
- Threads: the helper's analysis-thread calls are answered on Kalibre's
  back-line thread. Its main-thread calls go to Kalibre's message thread,
  or are answered at once if that thread is waiting in
  `PluginApart::control` (a flag); a job taken by one is skipped by the other.
- A crash: control and back-line calls return Gone, the stand-ins answer
  nothing, and Kalibre never waits.
- Found, not changed: the engine binds ARA after preparing the plug-in,
  and ends a session while it's prepared. ARA forbids both. Check by hand
  with Melodyne.

## 12 December: CI first, then layer 7 built

CI fixed first (the musician's ask): Windows' `Rectangle` (merged in #64);
on Linux the own-hosted window held as JUCE's hosting holds it, and put
back where Kalibre shows it when it moves; the window test's backdrop with
room for the window made bigger; the test in a helper waiting for it to
be drawn. Work goes on `claude/framework-stage-1-layer-7` (#65).

**Layer 7 as built** (0192, "Layer 7 as built"): not the design above.
Forwarding ~60 ARA calls both ways, each with its own threads, was the
most fragile thing in stage 1, and a hang in it would be Kalibre's. Kalibre
already keeps everything an ARA session needs in its own model, so the
session itself runs in the helper (the same `AraHost` code), and Kalibre
sends it an `AraLayout` (the track's clips, tempo and bars) on the control
line when the song changes. Back come readiness, news (a counter) and the
archive. Still Kalibre's own, no draft. Given up: nothing the musician
sees; Kalibre can't call the plug-in's ARA interface itself (it never did).
The bind-while-prepared bug is fixed on the way: the session binds, and
ends, with the plug-in stopped (`WhilePluginStopped`; ending, in Kalibre's
process too, from the audit below).

**The parity list's "not yet"s, each tested both ways** (`TestApartPlugins.cpp`):
freezing a track; a plug-in that can't be opened, its words; programs; a
knob the plug-in turns itself; last touched and MIDI learn; a file dropped
on its window (the Mac); sideways swipes (Kalibre's side). Two were built
for it: `wire::Op::DropFile` (the helper drops it on the plug-in's own
view) and swipes passed from the helper (`wire::Window::swipes`, the Mac's
events watched in the helper as in Kalibre; elsewhere its wheel). Kalibre
Test Plugin takes a dropped file into its state, for the test.

**CI both ways**: every app test runs a second time with
`KALIBRE_PLUGINS_APART=all` and `KALIBRE_OWN_HOSTING` on all three systems,
not blocking yet; its failures go to the run's summary.

### The audit of layers 1 to 7

An independent read of the docs against the code found, and these were fixed
with a test each: a control call made after one that missed its deadline
could have the late answer land over its request (it now waits for it,
`Caller::catchUp`); a hung ARA helper held Kalibre's window 2 s in every
2.05 s (it's now asked at most every 2 s, for 0.25 s); Load Again lost an
ARA plug-in's edits made since the last save; the helper released its
plug-in, or joined it to ARA, while a block might still be playing (it
now waits, `stop()`), and Kalibre's process ended a session with the
plug-in playing. Also: the helper checks the channel is Kalibre's own
(magic and version); the MIDI a plug-in answers with never grows its buffer
on the audio thread; the pages' stale lines.

### The UAT

A five-track song with every plug-in apart, in a Release build:
[`docs/uat/2026-12-12/`](../uat/2026-12-12/README.md). Everything played
and cancelled against the same song in Kalibre (Serum aside: it starts at
a random phase). Pianoteq 9.2.1 aborted Kalibre twice in Kalibre's process
as the next track was added, and never apart: to try by hand.

### Stage 2, layer 2 begun

Behind `KALIBRE_OWN_GRAPH`: JUCE's graph is never prepared, so it only
holds the nodes and connections; `ParallelGraph` prepares each node when
JUCE's graph would have and plays every block (no handover block). Proved
here, on the Mac, by two new tests: the same prepare and release steps both
ways, and a busy song rendered sample for sample the same. CI's "own way"
pass now runs every app test with it too. Then the rest of layer 2: Kalibre
holds the parts and connections itself (`GraphNode`; a test runs the same
add, connect and take-out steps both ways and they agree line for line),
and a new plan takes on the delay lines, so a part added while playing
isn't heard (with JUCE's graph the test heard it at full scale). Five
"own graph" tests pass on the Mac. To read on CI: the own-way pass with it
on.

Then layer 3, measured first (KalibreBench `--changes`, new: a moved note
and fader beside the added track, at 128 and 2,000 tracks). The time went
on writing the wiring out as text (17 ms at 2,000 tracks, every change),
making every track's data again (5 ms), and the graph's ten-a-second check,
text too (10 ms). Now numbers, and a track's data made again only when
something it's made from changed. A note moved at 2,000 tracks: 25 ms to
5 ms. JUCE's graph took 11.4 s to add a track there (it rebuilds itself
twice for each plug-in); Kalibre's own, 26 ms. Two "quick changes" tests:
which tracks a change remakes (they failed on the old engine: every change
remade all of them), and a song changed ten times rendering the same as
one loaded fresh. CI also caught two of mine: Linux wanted `<cstddef>` in
`Graph.h`, and the file-drop test read the plug-in's state wrongly (the
drop itself worked). Then layer 4 (asked: "run the rest of the layers for stage 2"): profiled
the automated song (KalibreBench `--automation`, new): the lanes' search
for their place every sample was the biggest thing in it, more than the
synth. Now read on from where they were (a core test: the same to the
bit), and a plug-in's values only at its pieces' starts: 47.5% to 31% of
real time. Modulators glide through the block in pieces (a test: a 4 Hz
LFO's jump 0.033 to 0.001; it failed first). Then CI's Linux run showed
Kalibre's own VST3 window apart blank where JUCE's drew: it attached only
once its holder showed; now as soon as the holder's window exists, as JUCE's
does. Then layer 5: a test counting every allocation on the audio thread
(the Mac allocator's logger) while a busy song plays: none, but with a
burst of 2,000 controller moves in a block, 10 (MIDI buffers growing).
Now each track's room is made from its song beforehand (`kf::events`, new,
with its page), passed down the plan and to plug-ins in pieces; past it,
left out and counted. Both ways: none, nothing left out. (On this Mac the
plug-in scan tests time out: they open the musician's installed plug-ins
too; not from this change.) Then layer 6, begun with the Mac:
`kf::coreaudio` and a device kind for JUCE's manager behind
`KALIBRE_OWN_DEVICES`; tested against JUCE's on this Mac (speakers and
microphone: same names, rates, sizes; 188 blocks a second at 256, latency
1,364 both ways, workgroup on). Still to do in layer 6: listed in 0193.

12 December, after it ("carry on with the rest of layer 6"): on the Mac, an
input on another device joined as JUCE joins it (the speakers and the
microphone: latency 1,800 in and 1,289 out, as JUCE's), devices followed in
and out and a rate changed elsewhere followed (a private stand-in device
unplugged while playing: quiet, told once, off the list, and the device
manager moved to the speakers); then CoreMIDI (`kf::coremidi`: the same 5
inputs and 4 outputs by the same names and identifiers as JUCE's, 12 kinds
of message heard whole beside JUCE's input, a 300-byte system exclusive
among them, clock held by CoreMIDI to within 0.13 ms), the engine, sync and
surfaces through it with the switch on; sync and surface tests still pass.
Then Linux, built and tested on CI only (no Linux here): `kf::alsa` and
`kf::jack`, their tests making an ALSA test device and a JACK server of
their own. Windows (WASAPI) waits: CI's Windows machines have no sound
device to test it on. One device test failed once on this Mac right after a
build, and passed in four runs after; and CI's macOS once had "ARA apart"
0.127 apart on reopening (stage 1; not seen again).

Then the rest of stage 2 (the musician: "a virtual sound card on CI", then
"finish up everything for stage 2"): `kf::wasapi`, with CI's Windows job
installing VB-CABLE so it can be played and heard; `kf::winmidi` and
`kf::alsamidi`, the MIDI tests moved to `TestOwnMidi.cpp` to run on all
three systems (7 pass on this Mac). Windows and Linux are built and tested
on CI only. CI's runs for c0e44b4 showed two real faults, both fixed: on
Linux a crashed helper's core dump kept Kalibre from hearing of the crash
for 4.9 s (helpers now ask for none), and the audio-thread test's own
counter could recurse and crash ("Bus error" on CI's Mac). Two timing
tests (a hung helper at 8.65 ms on CI's Mac, against 5) and one Linux
picture test failed. The picture test's "drawn" picture on JUCE's side was
a file browser left open on CI's screen by another test (`file:///tmp/`),
not the plug-in: the test now counts only a picture showing the test
plug-in. Which test leaves that browser open isn't found yet (something
revealing a file in /tmp). On this Mac the same test shows Kalibre's own
hosting drawing the plug-in up to 4 shades in 255 off JUCE's, speckled:
colour matching on the wide-colour screen (CI's Mac matches exactly); not
seen, but not the same, so on stage 1's list.

### Stage 2 green on every system (12 December)

The rest of layer 6 on CI: Kalibre's own ALSA and WASAPI were missing five
of JUCE's sample rates (24, 64, 128, 256 and 512 kHz), now there; CI's
Windows machine has VB-CABLE and allows recording, and the tests find the
cable by the name this version gives it. The Mac's allocation counter
didn't count on CI's macOS 15 (no allocator logger there, and its own check
optimised away in Release): it wraps each malloc zone there now, and its
check can't be removed. Timed MIDI clock is held to JUCE's own timing,
measured the same way, not a fixed 2 ms (CI's Mac ran 5.6 ms late).
Build b2ce0c5: macOS, Windows, Linux and Linux tests all pass.

Once (two runs, then not again), CI's Mac opened its virtual device at 15
samples for Kalibre and 16 for JUCE, and the latencies differed by one; the
test now prints the sizes each offered (the device's range is 15 to 4096,
both lists start at 16), to read if it comes back.

The "Kalibre's own way" pass (every app test with plug-ins apart and
Kalibre's own hosting, not failing the job) fails the same three tests on
every system, all stage 1's: a plug-in turned off by hand gives no "turned
off" message when it's apart (TestPlugins.cpp:270); a plug-in taken out
isn't held for deletion while its window is open (TestTrackKinds.cpp:1185);
Take Pictures' plug-in window and plug-in go in the wrong order and too
close together (TestPictures.cpp:167-169). On stage 1's list below.

Fixed the same day, at the musician's asking:
- **Turned off, apart.** Kalibre sent the plug-in to its helper before
  asking whether it was turned off, and the helper, with its own list,
  loaded it. Now it's asked first, in Kalibre (`PluginManager::create`).
  The test scans this Mac's own Audio Units too and runs past its minute
  here, apart or not: checked on CI.
- **Held while held.** Not plug-ins apart but Kalibre's own graph: the test
  took for granted that a graph keeps a plug-in taken out until its next
  block, as JUCE's does. Kalibre's own lets go once its plan is replaced,
  which waits for any block still playing the old one, so it may go then.
  The test now asks which graph it has; the window part is unchanged.
- **Take Pictures, apart.** Two things. On the Mac and Windows the picture
  was read from the screen, which gives Kalibre's window under the
  helper's: now the helper is asked for its window's picture (its
  `WindowPicture`, there since layer 3 but not used here); Linux reads the
  screen as before. And the plug-in and its window are in the helper, which
  ends whole: neither is ever deleted, so the order test, there, checks
  that nothing of it was deleted in Kalibre.

### Still open in stage 1

- CLAP apart and AU apart have no test plug-in made by the build in a
  helper (the test AU is registered only in Kalibre's process).
- No test yet for typed keys passed back from a helper (Space plays), nor
  for state versions and presets apart.
- `triggerAsyncUpdate` on the audio thread when a helper's latency
  changes or it goes (rare; JUCE posts a message under a lock).
- Kalibre's own hosting doesn't do ARA yet (JUCE's does, apart or not).
- Speed at small blocks (below).

### To try on the Mac (layer 7)

1. With `KALIBRE_PLUGINS_APART=all`: Melodyne on an audio track, Use ARA,
   edit a note, save, close, open: the edit is there.
2. The same, with the rack scrolled sideways by two fingers over Melodyne's
   window.
3. Kontakt apart: drop an .nki from the browser's Patches tab.
