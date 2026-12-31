# 0068. The family's ReaScripts as devices

## Context

The rest of the repos asked for as devices (0066, 0067): Starting Blocks,
Starting Blocks Notation, Midi Catalogue and Orchestration Helper. All four
are REAPER Lua scripts with windows of their own: the first three drawn with
ReaImGui, Orchestration Helper with REAPER's gfx. Their repos' branches
helped (the user's pointer): Starting Blocks and its Notation each have a
`plugin` branch that already runs the window script, unchanged, as a JUCE
plug-in (an embedded Lua, a stand-in for ReaImGui on Dear ImGui, drawn with
JUCE, its block played out of MIDI out); Orchestration Helper carries a Mac
app (`macos/host.c`, `mac.m`) that does the same for gfx. Midi Catalogue has
no such branch, but is written the way Starting Blocks is.

## Decision

- **The scripts unchanged**, copied into `Engines/tools/<tool>/` and
  embedded in the app with the other engines (`cmake/EmbedLua.cmake`); a
  script's `dofile` of its own files finds them there.
- **One host for the three ReaImGui tools** (`Engine/LuaTool/`), from the
  plugin branch: `ImGuiLua.cpp` (ReaImGui's Lua API on Dear ImGui 1.91.9b,
  fetched by CMake, with the three things Midi Catalogue also uses added),
  `ToolSession` (the Lua state, `reaper`, `host`), and `LuaTool.cpp` (the
  processor, its window, the JUCE drawing of ImGui's triangles). What's
  different from the plug-in: the block reaches the audio thread through a
  `Swap`, not a lock; the tool is a `LuaToolSpec`, not a build of its own.
- **Kalibre's own place stand-ins** (`Engines/tools/sb_place.lua`,
  `mc_place.lua`), the same functions as the REAPER ones: Audition and Play
  with the Song through the device's MIDI out, to the instrument after it;
  **Insert at Cursor** puts the block on the device's track at the playhead
  as a MIDI clip, and Midi Catalogue's block across a section as a new track
  per instrument, named for it, under the device's track, all one undo step
  (`Controller::placeToolBlock`). Export MIDI File writes to Music/<tool>.
  No dragging out: the clip is put there directly.
- **Orchestration Helper through a port of its Mac host** (`GfxTool.cpp`):
  the same gfx and reaper calls with the same meanings, one per device
  instead of one per program, drawn into a picture with JUCE, its menus
  JUCE's. A reference beside the track: everything passes through it.
- **The window is Kalibre's**: a script that would close itself (Esc in Midi
  Catalogue, the close box) keeps running; its settings (REAPER's ExtState)
  are saved with the project, and a loaded project starts the script again
  so it reads them, as REAPER does.
- **Lua is built as C++** (as the plugin branch builds it), so an error
  raised inside ImGui unwinds cleanly; Kalibre's own Lua code includes
  Lua's headers without `extern "C"`.
- Add > Kalibre: Starting Blocks, Starting Blocks Notation, Midi Catalogue,
  Orchestration Helper, each a MIDI effect.

## Consequences

Tested: each script starts and draws without an error; the three play their
block through MIDI out; settings come back from the saved state; Insert at
Cursor (through the real stand-ins) makes the clip at the playhead with the
notes in place, and Midi Catalogue's parts a track each, both undone in one
step. Rendered in the rack (renders 23), and Orchestration Helper with
"trombone" typed into its search box.

Some words in the scripts are REAPER's still, because the scripts are
unchanged: Midi Catalogue's Audition tip speaks of the virtual keyboard,
its Export tip of REAPER's resource folder, "the edit cursor" means the
playhead. Changing them belongs in their own repos.

## Amended 22 November (0111)

`ImGuiLua.cpp` has what DAW Battle Pass also uses: child windows, disabled
items, text input, the clipboard, the foreground draw list, paths, clip
rectangles, more shapes, and bold fonts. A tool can add to its `reaper`
(`LuaToolSpec::extendReaper`).

## Amended 30 December: Starting Blocks 2.10 and its Notation 1.7

The two share one window now, `sb_window.lua`, the same file in both
repositories (Starting Blocks' own decision 0013). Each tool's folder here
carries its copy, listed in `engines.json`: without it neither opens, and the
"lua tools" test says so.

`sb_place.lua`, Kalibre's own, follows the plug-ins' and the window:

- **Export MIDI File** checks that the file was written and closed, and takes
  half a file away.
- **Insert at Cursor** that puts nothing in the song says the block couldn't be
  inserted. It said "No track is selected", which is never why here: the block
  goes on the device's own track.
- `cursor` and `timeSig`, asked every frame, were there already. They answer
  what the audio thread last heard, so they cost nothing.

The plug-ins stopped making a MIDI buffer in every block on the audio thread.
Kalibre's player (`LuaTool.cpp`) didn't: its buffer is kept, and made big
enough before playing.

The window looks at the time signature only when it draws. With it closed, a
block keeps the bar it was last given, as before.

## Amended 31 December: Orchestration Helper 1.4

A plain copy, its four files unchanged. Its Mac app now takes typed and pasted
letters past ASCII; Kalibre's `GfxView` already hands typed ones on as REAPER
does (`'u'` over the code point), so nothing there changed. Pasting into the
script isn't there, as before.

⌘D (Ctrl+D) is the script's while its window has the keys: it keeps the page,
and doesn't reach Kalibre's Duplicate. Anywhere else it's Duplicate.

Its favourites and recent pages are ExtState, which REAPER keeps for the whole
program and Kalibre with each device in the song. The musician wants the same
favourites and recent pages in every song (31 December), so those two settings
are Kalibre's own: `favourites.txt` and `recent.txt` in `Data/Orchestration
Helper` in `kf::folders::support()`, a page a line (`GfxTool.cpp`,
`sharedFile`). They aren't written in the song, and Undo doesn't touch them.

The script reads both lists once, when it starts, and writes the whole
list back. With two of them open, the second to write would lose what the first
added. So Kalibre compares the favourites a script writes with those it last
knew, and adds or removes only that. Of the recent pages it takes the one just
visited, puts it before everyone's and keeps eight; an empty list is Clear
Recent, and clears them for every song.

A window opened after the favourites changed elsewhere starts its script again,
so it shows them as they are. Recent pages alone don't do that: they change at
every page, and starting again would lose the page the window was on. A list
that can't be read is never written over. Favourites that can't be saved are
said; recent pages aren't, as they're written at every visit.
