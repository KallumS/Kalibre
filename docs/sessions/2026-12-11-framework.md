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
