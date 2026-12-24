# AI agents in Kalibre (MCP)

Kalibre speaks the [Model Context Protocol](https://modelcontextprotocol.io)
(decision 0099), so an AI agent can work in the song. How to switch it on and
connect Claude: the User Guide, [AI agents (MCP)](USER-GUIDE.md#ai-agents-mcp).

## How it's reached

- **Streamable HTTP**, on this Mac only: `POST http://127.0.0.1:47100/mcp`
  (the port is the Studio window's: File > Studio > AI Agents…), a JSON-RPC message in, its reply as JSON.
  A notification gets `202 Accepted`; `GET` gets `405` (no event stream); a
  request whose `Origin` isn't this Mac's gets `403`.
- **stdio**: `Kalibre --mcp` (the app's own executable,
  `/Applications/Kalibre.app/Contents/MacOS/Kalibre`) reads a message a line
  from stdin, passes it to the Kalibre that's open, and writes its reply as a
  line to stdout. When Kalibre isn't open (or agents aren't let in) each
  request gets an error saying so. The port is read from `MCP.json` in
  Kalibre's folder (Application Support), written while Kalibre listens.
- Protocol versions 2025-06-18, 2025-03-26 and 2024-11-05. Tools only (no
  resources or prompts).

## Conventions

- **Positions are in beats** (quarter notes) from the song's start: bar 2 of
  4/4 starts at beat 4. A note's `start_beat` is from its clip's start.
- **Tracks** by id or by name (any case; "master" is the master); **clips and
  devices** by id. `get_song` lists them all; call it first.
- **Pitches** are MIDI numbers: 60 is middle C (C3, as Kalibre names it everywhere, 0146).
- Every change is **one undo step** ("Agent: …") and said in the message line.
- Everything an agent changes is in the song's **activity log** (0135) as
  "AI agent", apart from what the musician did by hand: each tool that
  changes something by its name, and each undo step it makes.
  A failure comes back as the tool's error (`isError`), saying what to do.

## The tools

| Tool | Does |
| --- | --- |
| `get_song` | Tempo, time signature, loop, cursor, playing; every track (id, name, kind, volume, pan, mute, solo, devices with ids, clips with ids and positions) and the master. |
| `list_plugins` | What can be added: the scanned plug-ins and Kalibre's own devices, with maker, format and kind. `search` narrows it. |
| `create_track` | A track, folder, return, Clip Launcher track (`launcher`) or FX track (`fx`, 0172: its clips switch its audio effects on over the master), after the chosen one; optionally with an `instrument` by name. |
| `update_track` | Name, `volume_db` (-60 to +6), `pan` (-1 to 1), `mute`, `solo`, `armed`. |
| `delete_track` | A track, with its clips and plug-ins. |
| `add_plugin` | A plug-in or Kalibre device onto a track by name; `position` among its kind. |
| `remove_plugin` | A device off its track. |
| `bypass_plugin` | Bypass a device, or bring it back. |
| `get_plugin_parameters` | A device's parameters: index, name, value 0-1, what it reads as. `search` narrows it. |
| `set_plugin_parameter` | A parameter (index or name) to a value 0-1. Like turning the knob: not an undo step of its own. |
| `create_midi_clip` | An empty MIDI clip: `start_beat`, `length_beats`, `name`. |
| `get_clip` | A clip, and a MIDI clip's notes (id, pitch, start, length, velocity). |
| `add_notes` | Notes into a MIDI clip: `pitch`, `start_beat`, `length_beats`, `velocity`. |
| `remove_notes` | Notes by id, or `all`. |
| `edit_clip` | Move (`start_beat`, `track`), trim (`length_beats`), rename, mute. |
| `delete_clip`, `duplicate_clip` | |
| `clip_action` | `reverse`, `invert`, `split_at_transients` (audio; `sensitivity` 0 to 1, higher finds more, else the musician's last choice, 0130), `quantise` (`grid_beats`), `transpose` (`semitones`), `split` (`beat`). |
| `import_audio` | An audio or MIDI file onto a track at a beat; `split_at_transients` for a clip a hit, at `sensitivity` (0130). |
| `transport` | `play`, `stop`, `record`, `go_to_start`, `locate` (`beat`). |
| `set_tempo` | BPM, for the whole song or `from_beat` on. |
| `set_loop` | The loop range in beats, on or off. |
| `undo`, `redo` | |
| (Kalibre Drums) | `add_plugin` with "Kalibre Drums"; notes in clips on General MIDI's drum notes play its pads (0105). |
| (Drum Pads) | `add_plugin` with "Drum Pads"; each note in a clip plays the pad of that note, 0 to 127 (0128). |
| (Clip Launcher) | `create_track` with `kind` "launcher" makes a Clip Launcher track; no tool yet puts clips in it or chooses which play: that's done in its window (0152). |
| `randomise_plugin` | A device's controls by chance, as its Random button (0104): volume, tuning and pitch left alone. One undo step. |
| `song_version` | Plays song version 1 or 2 (making 2, a copy of 1, if there isn't one); one undo step (0103). `get_song` has `song_version` and `song_versions`. |
| `export_mix` | The mix (or `every_track`) to a file; `record_tail`, `second_pass` as Export the Mix's. WAV, AIFF, FLAC or MP3 by the file's ending; any other is refused and nothing is written. |
| `run_script` | Lua against the song, for anything else ([SCRIPTING.md](SCRIPTING.md)); what it prints comes back. |
| `build_template` | A whole setup from a description of one (another DAW's template, read from a screenshot, a track list or the musician's words): `tracks`, each with `name`, `kind` (track, folder, return), `folder` (by name, made once), `instrument`, `delay_ms`, `range` ("G2-A6", middle C is C3), `colour` (#RRGGBB), `sends` (`to` a return by name, `db`). One undo step; each instrument gets its library's settings (0164); an unknown instrument changes nothing (0168). |
| `tidy_by_name` | Orchestral tracks in score order, a folder (the section's bus) for each family (0163). |
| `apply_library_settings` | A track's library settings from the library database: its articulation map, delay, range (0164). |
| `save_template` | The song as a template, `name`, without its music unless `with_music` (0041). |
