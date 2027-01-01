# Updating the family's engines

Kalibre carries twenty-four of your own projects inside it: JSFX, ReaScripts, two
JUCE plug-ins and a port of Trombolese. Each is a copy of one commit of its
repository. When a repository moves on, Kalibre doesn't follow by itself: the
copy has to be brought in, checked, built and tested. This page says how, and
what can need more than a copy.

## The short version

Ask Claude: *"Update Midular in Kalibre"*, or *"Update all the engines"*. That
runs the tool below, makes whatever changes it points to, runs the tests, and
pushes, so the Mac build has it.

## The tool

```sh
python3 tools/update_engines.py                  # which have new commits
python3 tools/update_engines.py check Midular    # what an update would bring, nothing changed
python3 tools/update_engines.py update Midular   # bring it in
python3 tools/update_engines.py update all       # every engine with new commits
python3 tools/update_engines.py update "MIDI Production Center" --ref main   # from another branch
```

It reads `Engines/engines.json`: for each engine, its repository and branch,
the exact commit Kalibre has, which file there becomes which file here (some
go to two places), and what to watch. An update copies the files, records the
new commit there and in `Engines/VENDORED.md`, and prints a **LOOK** for each
thing a copy can't take care of. Then build and test as in `CLAUDE.md`, deal
with each LOOK, and commit.

The copies are the scripts unchanged (their own themes and fades are for REAPER,
and Kalibre tells them so: 0210). Should Kalibre need to change a few lines of a copy, each is in `engines.json` under the engine's `"edits"`, by the file
here: `was`, `now` and `why`. An update makes them again after copying; when
the lines it looks for have changed, it says LOOK: make the change by hand and
write the new lines there.

Its checks:

| It looks for | Why |
| --- | --- |
| A JSFX slider gone, renumbered or renamed | Songs, automation and MIDI learn hold sliders by number |
| Two spellings of one name in a JSFX (`P_ST`, `p_st`) | EEL2 ignores case: they're one variable. MIDI Production Center's pads were all empty because of it (decision 0093) |
| A `reaper.` or `ImGui.` call Kalibre doesn't answer | The scripts run on Kalibre's stand-ins for REAPER and ReaImGui; a missing one stops the script |
| A REAPER-facing file changed that Kalibre replaces with its own (`gi_place.lua`, `sb_place.lua`, `mc_place.lua`) | Kalibre's version must make the same change |
| The plug-in host Kalibre's was adapted from changed (Starting Blocks' plugin branch, Orchestration Helper's Mac app) | The same fix may be wanted here |
| A new file beside the ones carried (a new import, module or source file) | It may need carrying, or adding to the build |
| A file gone from the repository | Kalibre keeps its old copy until told otherwise |
| Trombolese's model changed | It's a port, not a copy: see below |

## By kind

**JSFX** (Midi Evolver, Transient Shuffler, Reese Basser, Reverberator,
Instrument Creator, Midular, MIDI Production Center, AutoCC, Legato Creator, Audio Drawer, Filter Drawer, EQ Drawer, Waveshape Drawer, Audio Gen, Audio Visualizer). Usually a copy. Legato Creator has no `main`, and Audio Drawer's `main` (since 31 December 2026) is kept the same as its first branch: their `ref` in `engines.json` is the branch GitHub shows first, `ccr-e1aa53e4-3cytjx` and `ccr-b3194c5b-duj9aq`. Starting Blocks and Starting Blocks Notation come from `plugin`. AutoCC's engine is also ported to `Core/AutoCc.cpp` for the piano roll's Auto button (0060): the tool says when AutoCC.jsfx changed, so the port can follow. New
sliders at the end are safe; moving or removing one changes what saved songs
mean. Midular's importer and MIDI Production Center's loaders are REAPER
scripts run by `Source/App/ReaperScripts.cpp`, which answers about sixty
REAPER functions; a new one is a few lines there.

**ReaImGui windows** (Starting Blocks, Starting Blocks Notation, Midi
Catalogue, Good Idea) and **Orchestration Helper** (gfx). The window scripts
are copied unchanged; their placement files are Kalibre's own (`Engines/tools/
*_place.lua`). A new ReaImGui call goes into `Source/Engine/LuaTool/
ImGuiLua.cpp`. Good Idea's engine is also used by the pattern editors' Random
buttons (`Engines/good-idea/`): the tool updates both copies. Midi Suggester's
engine (`Engines/midi-suggester/`, kind `lua-engine`, decision 0100) is run by
`Core/Ideas` for the top bar's Random: after updating it, run the core tests
(`ideas: Midi Suggester's engine...` and `random song: ...`).

**JUCE plug-ins** (Instant Virtual Instrument, ScaleView). Both are
Kalibre's own copies since stage 6 (0199, layer 4), as JUCE goes. The tool
still syncs each original into `ThirdParty/`. The originals are JUCE plug-ins,
so since JUCE went (0199 layer 7, piece 9) nothing builds them: the tests
hold the copies to the originals' answers kept in `Tests/App/References/ivi/`
and `family/`. When an original changes, those answers are the original's
before the change; record the new ones with the original built with JUCE
outside Kalibre (or, simpler, change the copy and its kept answers together,
saying in the commit which of the original's commits they follow).

**Instant Virtual Instrument**'s copy is `Source/Engine/Ivi/`: its engine
(the original's `Core/`, file for file, on Kalibre's buffers, FFT and
words), `IviProcessor.cpp` (its processor and knobs, `Plugin/
PluginProcessor.cpp` and `Parameters.cpp`) and `IviPanel.cpp` (its window,
`Plugin/PluginEditor.cpp`, `Views.cpp` and `Theme.cpp`). When the original
changes, make the same change in the copy (a file of the original maps to
the file of the same name) until `Tests/App/TestIvi.cpp` passes: the
sound to the bit, the settings to the byte, the window's layout, words and
picture. A change those tests don't cover gets a test there first.

**ScaleView** is Kalibre's own copy since stage 6 (0199, layer 4), as JUCE
goes: `Source/Engine/ScaleViewDevice.cpp` (its processor) and
`ScaleViewPanel.cpp` (its window). The tool still syncs the original into
`ThirdParty/ScaleView`; its answers are kept in `Tests/App/References/family/`
(`Tests/App/TestFamilyDevices.cpp`, "stage 6 (0199, layer 4):
ScaleView…"). When the original changes, make the same change in the copy
until those tests pass; a change they don't cover gets a test there first.
Its `ScaleModel.h` is also Kalibre's own chord reader
(`Source/Core/ScaleModel.h`), used by the copy: both copies move together,
or the two halves of the app read chords differently. Its `HeldNotes.h` (what's
sounding, and when a chord has settled, 0249) is `Source/Core/HeldNotes.h`, the
same file too.

**Trombolese** is the exception: Kalibre runs a C++ translation of its Python
model (`Source/Core/Trombolese.cpp`), checked against the Python's own renders
sample by sample. When its model changes:

1. Only numbers (tuning, geometry, the reed's settings): run
   `tools/trombolese_reference.py` with a checkout of the new version, put its
   tables in `Source/Core/TromboleseTables.inc` and its renders in
   `Tests/fixtures/trombolese/`, then remake the note table with
   `tools/TromboleseCalibrate.cpp` (about fifteen minutes). The tests then
   show whether the port still matches.
2. The physics (the waveguide, the reed, the geometry's shape): make the same
   change in `Trombolese.cpp`, then step 1. The test compares the first 50 ms
   sample by sample and fails until the C++ does exactly what the Python does.

## When a fix belongs to the repository

A bug in an engine is fixed in its own repository first, then copied in
(`CLAUDE.md`'s rule). Until it's merged there, Kalibre can take it from the
fix's branch: set `ref` in `engines.json` to the branch (Midi
Suggester does now, `claude/review-fixes`, built on its pull requests 9 and 10), and back to `main` once merged.

MIDI Production Center is held back on purpose: its `ref` is the merged branch
`fix/stuck-and-lost-notes`, which is its version 1.4. From 1.5 its scripts make
tracks and MIDI items, which Kalibre's stand-in for REAPER doesn't do yet. Once
it does, set `ref` to `main`. Until then, don't delete that branch.
