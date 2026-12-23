# The engines, and where they came from

To bring one up to date: `python3 tools/update_engines.py` (docs/UPDATING-ENGINES.md).
The exact commits and which file goes where are in `engines.json`; this table is
the same, for reading.

Copied from their own repositories, as Miderator does (its decision 0003):
fix them there, then copy them here again and update this table. Unchanged
(a change Kalibre needs in its copy alone would be written in `engines.json`,
"edits", and made again by the tool at each update; there are none since 0210). Embedded in the app by `cmake/EmbedLua.cmake`; run by
`Source/Core/Ideas.cpp` through the Lua 5.4 Kalibre already carries.

| Folder | Repository | Commit | Files |
| --- | --- | --- | --- |
| `good-idea/` | KallumS/Good-Idea | 9d190d1 | gi_theory.lua, gi_idea.lua |
| `midi-suggester/` | KallumS/Midi-Suggester | 7514bb4 | ms_theory.lua, ms_read.lua, ms_harmony.lua, ms_melody.lua (decision 0100) |
| `jsfx/` | KallumS/Midi-Evolver | 1881e40 | Midi Evolver.jsfx |
| `jsfx/` | KallumS/Transient-Shuffler | b9878bb | Transient Shuffler.jsfx (TransientShuffler.jsfx) |
| `jsfx/` | KallumS/Reese-Basser | 649cce0 | Reese Basser.jsfx (ReeseBasser.jsfx) |
| `jsfx/` | KallumS/Reverberator | 145dfb0 | Reverberator.jsfx |
| `jsfx/` | KallumS/Instrument-Creator | 6c235a6 | Instrument Creator.jsfx (Instrument-Creator.jsfx) |
| `jsfx/midular/`, `jsfx/Data/midular/` | KallumS/Midular | 6b02dd3 | Midular.jsfx, midular_core/engine/ui.jsfx-inc; its demo phrase, Data/midular/default.txt |
| `jsfx/midi-production-center/` | KallumS/MIDI-Production-Center, `main` (its fix branch merged in) | 9c7f649 | MIDI_Production_Center.jsfx, mpc_core/engine/ui.jsfx-inc |
| `jsfx/` | KallumS/AutoCC | 8e000ed | AutoCC.jsfx (decision 0147) |
| `jsfx/legato-creator/` | KallumS/Legato-Creator, `ccr-e1aa53e4-3cytjx` branch (it has no `main` yet) | 8ac067e | Legato Creator MIDI.jsfx, Legato Creator.jsfx (decision 0153) |
| `jsfx/audio-drawer/` | KallumS/Audio-Drawer, `ccr-b3194c5b-duj9aq` branch (it has no `main` yet) | 7ee25c5 | Audio Drawer.jsfx, ad_wave/voice/ui.jsfx-inc (decision 0153) |
| `jsfx/filter-drawer/` | KallumS/Filter-Drawer, `main` (its work branch merged in, 8 December) | 028879d | Filter Drawer.jsfx, fd_curve.jsfx-inc, fd_dsp.jsfx-inc, fd_ui.jsfx-inc (decision 0154) |
| `jsfx/eq-drawer/` | KallumS/EQ-Drawer, `main` (its work branch merged in, 8 December) | 8aa5742 | EQ Drawer.jsfx, ed_curve.jsfx-inc, ed_bands.jsfx-inc, ed_dsp.jsfx-inc, ed_ui.jsfx-inc (decision 0154) |
| `jsfx/waveshape-drawer/` | KallumS/Waveshape-Drawer, `main` (its work branch merged in, 8 and 9 December) | 34c6983 | Waveshape Drawer.jsfx, ws_curve.jsfx-inc, ws_dsp.jsfx-inc, ws_ui.jsfx-inc (decision 0154) |
| `jsfx/audio-gen/` | KallumS/Audio-Gen, `main` (its work branch merged in, 8 December) | 6ef53f2 | Audio Gen.jsfx, ag_eq/voice/listen/ui.jsfx-inc (decision 0156) |
| `scripts/midular/` | KallumS/Midular | 6b02dd3 | Scripts/midular_import.lua |
| `scripts/midi-production-center/` | KallumS/MIDI-Production-Center | c5d1e61 | the three loader scripts |
| `tools/starting-blocks/` | KallumS/Starting-Blocks, `plugin` branch | 7a8e0d4 | Starting Blocks.lua, sb_engine.lua, sb_look.lua, sb_midi.lua; `tools/imgui.lua` from its plugin/lua |
| `tools/starting-blocks-notation/` | KallumS/Starting-Blocks-Notation, `plugin` branch | eb1aa61 | Starting Blocks Notation.lua, sb_look.lua, sb_draw.lua, sb_engine.lua, sb_glyphs.lua (and its OFL notice), sb_midi.lua, sb_notate.lua |
| `tools/midi-catalogue/` | KallumS/Midi-Catalogue | 950ec3f | Midi Catalogue.lua, mc_look.lua, mc_catalogue.lua, mc_midi.lua, mc_orchestra.lua, mc_theory.lua |
| `tools/good-idea/` | KallumS/Good-Idea | 9d190d1 | Good Idea.lua, gi_idea.lua, gi_look.lua, gi_theory.lua, gi_midi.lua (its gi_place.lua replaced by Kalibre's `tools/gi_place.lua`, decision 0093) |
| `tools/daw-battle-pass/` | KallumS/DAW-Battle-Pass | b8811fe | bp_theory.lua, bp_fx.lua unchanged; DAW Battle Pass.lua, bp_game.lua, bp_loot.lua, bp_watch.lua in Kalibre's words, REAPER's start-up option taken out (decision 0112); its `reaper` calls answered by Kalibre's `App/BattlePass.cpp` (0111) |
| `tools/orchestration-helper/` | KallumS/Orchestration-Helper | b5a89c0 | Orchestration Helper.lua, orchestration_look.lua, orchestration_data.lua, orchestration_composers.lua |

The JSFX are run by ysfx (fetched by CMake, decision 0066), through a device
adapted from the wrapper the plugin branches of Reese Basser, Reverberator
and Instrument Creator share (`plugin/source/JsfxPlugin.cpp`).

The ReaScripts (`tools/`, decision 0068) are run by `Source/Engine/LuaTool/`,
adapted from the Starting Blocks plugin branch's host and Orchestration
Helper's Mac app. Their REAPER placement files are not copied: Kalibre's own
stand-ins, `tools/sb_place.lua`, `tools/mc_place.lua` and `tools/gi_place.lua`, take their place.

Midular's importer and MIDI Production Center's loaders (`scripts/`, decision
0093) are run by `Source/App/ReaperScripts.cpp`, with a `reaper` that answers
about the song in Kalibre.

MIDI Production Center comes from its `fix-pad-stride-case` branch until that
is merged: EEL2's names ignore case, and the pad stride (`P_ST`) was the
stutter switch (`p_st`), so every pad was one empty pad; two functions mixed a
region's `S, E` with a note's `s, e` the same way (its ADR 0010). Once merged,
take it from `main`.
