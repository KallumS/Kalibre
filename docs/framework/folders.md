# Folders (`kf::folders`)

**In one sentence:** where Kalibre keeps its own files, asked in one place,
so one switch can move all of them.

**Status:** Kalibre's own, on Kalibre's own files (`kf::File`, since 0199
layer 7, piece 6, step 11; JUCE's `File` built the path before).
**Code:** `Source/Framework/Folders.h`, `Folders.cpp` · **Tests:** the app
tests run inside it (below) · **Decision:** 0191

## What it does

Kalibre keeps a folder of its own: settings, the plug-in list, autosaves and
backups of songs with no file yet, scripts, templates, track presets, crash
reports, the sounds library's index, plug-in pictures. Before 0191, a dozen
places in Kalibre each worked out where that folder is. Now they all ask
`kf::folders::support()`.

That made one thing possible that matters for troubleshooting and
measuring: **moving every one of them at once**. The benchmark and the app's
tests move them into a scratch folder, so running either on the musician's
Mac can't touch their settings, plug-in list or autosaves. (Before, the app
tests wrote to the real ones: they weren't run on the Mac for that reason.)

| Folder | Mac | Windows | Linux |
| --- | --- | --- | --- |
| `support()`, Kalibre's own | `~/Library/Application Support/Kalibre` | `%APPDATA%\Kalibre` | `~/.config/Kalibre` (or where `~/.config/user-dirs.dirs` says) |
| `music()`, where a new song is saved | `~/Music/Kalibre` | `Music\Kalibre` | `~/Music/Kalibre` (or where `~/.config/user-dirs.dirs` says) |
| `settingsFile()`, the window's settings (`kf::PropertiesFile`, [properties.md](properties.md)) | `support()`/`Kalibre.settings` | `support()\Kalibre.settings` | `~/Kalibre/Kalibre.settings`, where JUCE's `PropertiesFile` always put it (moved: `support()`/`Kalibre.settings`) |

What's in `support()`: `Audio.xml` (the audio device), `Plug-ins.xml` and
`Plug-in Scan.log` (0047), `Editing.json`, `Studio.json`, `Browser.json`,
`Kalibre.settings` (the window's choices), `Patches.json`, `Patch Maps.json`,
`Library Index.json`, `Library Settings.json`, `MCP.json` (0099), and the
folders `Autosave`, `Backups`, `Scripts`, `Templates`, `Track Presets`,
`Workspaces`, `JSFX`, `Data` (the Lua tools' own: DAW Battle Pass's progress, Orchestration Helper's favourites and recent pages), `Plug-in Pictures`
(0138), `Crash Reports` (0073).

Not here: **other apps' folders** (REAPER's, Kontakt's, SINE's, UVI's,
which Kalibre reads to find patches, 0183), and folders the musician picks
in a file panel. Those stay where those apps and the musician keep them.

## How to use it

```cpp
#include "Folders.h"

auto list = kf::folders::support().getChildFile ("Plug-ins.xml");
auto songs = kf::folders::music();

kf::folders::useInstead (scratch);   // everything under scratch/Support and scratch/Music
kf::folders::useInstead ({});        // back where they belong
if (kf::folders::movedTo() != kf::File()) { /* moved for a test or the benchmark */ }
```

Neither call makes the folder: whatever writes into it creates it, as
before. A new place in Kalibre that keeps a file of Kalibre's own must ask
`support()`, never `File::getSpecialLocation` itself, or the switch misses
it and a test or the benchmark writes the musician's real file.

## Threads

Message thread and helper threads. Not the audio thread: it reads the
environment and builds paths, which allocates.

## Each system

- **Mac**: JUCE's "application data" folder is `~/Library`, so
  `Application Support` is added. Setting `HOME` does **not** move it (macOS
  asks the system, not the environment, for the home folder): use
  `KALIBRE_FOLDERS`.
- **Windows**: `%APPDATA%` (roaming). `useInstead` sets the variable with
  `_putenv_s`.
- **Linux**: `~/.config`, unless `~/.config/user-dirs.dirs` names another (JUCE reads that file, not the `XDG_CONFIG_HOME` environment variable). One file differs, kept
  as it always was so nobody's settings move: `Kalibre.settings` is in
  `~/Kalibre`, not `~/.config/Kalibre`, unless moved.

## Switches and settings

- **`KALIBRE_FOLDERS`** (environment variable): when set, `support()` is
  `$KALIBRE_FOLDERS/Support` and `music()` is `$KALIBRE_FOLDERS/Music`.
  Set before Kalibre starts, it runs the whole app on a fresh set of
  settings without touching the real ones: a clean first start, or a
  musician's problem reproduced with a copy of their folder:

  ```sh
  KALIBRE_FOLDERS=/tmp/kalibre-try /Applications/Kalibre.app/Contents/MacOS/Kalibre
  ```

- `useInstead` sets the same variable, so the helper processes Kalibre
  starts (the plug-in scanner, 0047) follow it.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Kalibre starts with no plug-ins, no settings, as if new | `KALIBRE_FOLDERS` is set in the environment it was started from | Unset it; `launchctl getenv KALIBRE_FOLDERS` on the Mac |
| A test or the benchmark changed the musician's real files | Something keeps a file of Kalibre's without asking `support()` | Search for `getSpecialLocation` with `userApplicationDataDirectory` or `userMusicDirectory` outside `Source/Framework`; route it here |
| The plug-in scanner's helper writes to the real folder during a test | The helper was started before `useInstead` | Call `useInstead` first in `main`, as `TestAppMain.cpp` and `Bench.cpp` do |

Known exceptions, each with a reason: the Lua tools' `reaper.GetResourcePath`
for gfx tools (`GfxTool.cpp`) uses `~/Library/Kalibre/<tool>` on the Mac
(without Application Support), and a Lua tool's own music folder
(`ToolSession.cpp`) is `~/Music/<tool>`: both are where those tools expect
them, and both are left as they were.

## Measures

None of its own. It is what lets the [benchmark](benchmark.md) run on the
musician's Mac: on 11 December 2026 the real folder's 634 files were listed
before and after a run, and none had changed (the only file that did,
`Data/DAW Battle Pass/progress.lua`, was the open Kalibre's, saved every
20 seconds whether or not the benchmark ran).

## History

- 19 December 2026 (0199 layer 7, piece 6, step 11): `support()`, `music()`,
  `settingsFile()`, `movedTo()` and `useInstead` take and give `kf::File`,
  not JUCE's; no JUCE in `Folders.*`.
- 11 December 2026: made (0191). Every place that worked out Kalibre's
  folder asks here; the app tests and the benchmark run in a scratch
  folder.
- 15 December 2026 (0199, layer 6, piece 6): `settingsFile()`, the place JUCE's
  `PropertiesFile` gave `Kalibre.settings`, now that Kalibre writes it itself.
