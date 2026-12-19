# Audit of the own-framework plan: stages 0 to 5b, and stage 6 layers 1 to 5 plus layer 6 pieces 1 to 6

Read-only, 15 December 2026, on `claude/framework-stage-1-layer-7` at 405bc17.
Another agent was editing the working tree at the same time (piece 7, uncommitted), so this audit reads the committed docs plus the code as it stood.
Repo paths are relative to "/Users/kal/Documents/Kalibre Share/Kalibre-git".

Key:
- **done**: done, with evidence.
- **diff**: done differently from the plan.
- **deferred**: deferred on purpose; where it says so is cited.
- **MISSING**: neither done nor deferred anywhere.

## Missing or doubtful, most important first

1. **Stage 1's main promise is built but switched off.** The promise is "Nothing a plug-in does takes Kalibre down".
   - `KALIBRE_PLUGINS_APART` defaults to `none` (Source/Engine/PluginApart.cpp:184).
   - No layer of 0199 turns it on, and there is no per-plug-in "Run Apart" (plugins-apart.md:301 just says "Later"; no code).
   - At 64 samples, 64 synths cost 77% apart against 8% in Kalibre. The "ring early, collect late" fix is open (plugins-apart.md, Speed).
   - FEATURES.md:67 still says "Plug-in sandboxing | Not yet".
   - The musician's top aim, "rock-solid stability", therefore isn't delivered by default. Nothing says when it will be.
2. **The rule "Kalibre's own becomes the default only when every parity row is green" is broken by almost every default.** The parts are devices, graph, hosting, scan, LV2, audio files, card drawing, menus, windows, file panels, DSP and video (section C).
   - 0199 accepts this explicitly only for the by-hand rows, "the UAT's".
   - The musician has since moved the full UAT to another session (agent memory, 15 Dec). The repo doesn't record that: CLAUDE.md and 0199 still say "then the full UAT".
   - 0199 says JUCE's way is deleted only after the UAT. README.md says only "after a release with Kalibre's the default and nothing found wrong by the musician".
   - Layer 7 takes JUCE's fetch out, which deletes every `KALIBRE_JUCE_*` way back. Either the UAT comes before layer 7's removal, or 0199's rule is changed in writing. **A decision is needed before layer 7.**
   - The "new major version after stage 6" choice (no old settings or songs kept) is also only in memory, not in the repo.
3. **CI no longer checks JUCE's way at all.**
   - The plan and README say "CI runs the tests and the benchmark both ways".
   - Since the defaults flipped, no CI step sets any `KALIBRE_JUCE_*`. The "own way" step only adds `KALIBRE_PLUGINS_APART=all` and is `continue-on-error`. Its comment still says "the switches stay off by default" (.github/workflows/build.yml:119-122).
   - So the "switch back" escape hatches are untested.
   - The benchmark still fails no build (`continue-on-error`). That was a stage 0 to-do, and the plan's "a slower or different result fails the build" is still unmet.
4. **Layer 7's fetch removal will break the build in places 0199 doesn't name.** Only zlib is recorded (0199:389, zip.md:78). Also taken straight from JUCE's fetched tree:
   - FLAC, Ogg, Vorbis, Opus and opusfile: `Source/Framework/codecs/Kf*.c` `#include "juce_audio_formats/codecs/…"`.
   - The VST3 SDK headers (Vst3Host.cpp:13-15).
   - The whole LV2 library stack (lilv, serd, sord, sratom). Only JUCE's `juce_LV2SupportLibs.cpp` compiles it.
   - JUCE's own `juce_lv2_config.h` and `juce_LV2Resources.h` (Lv2World.h:17, Lv2Host.cpp:14).
   - ARA through `juce_set_ara_sdk_path`.
   - ysfx's `graphics_view.cpp`, a JUCE component compiled into KalibreApp.
   - Still linked by KalibreApp: `juce_osc`, `juce_dsp`, `juce_audio_utils`, `juce_audio_processors`, `juce_gui_extra` (cmake/App.cmake:436-440).
5. **Licences (layer 7 item).**
   - No licence or notice file is shipped in the .dmg, .zip or .tar.gz. The About box shows none, not even Kalibre's own AGPLv3.
   - MIT, BSD, ISC, zlib, Apache-2.0 (ARA, ysfx: licence plus NOTICE, changes marked) and OFL (Bravura) all need notices with binaries.
   - "Kalibre no longer needs JUCE's licence" is doubtful. About 20 files say they follow JUCE's code "line for line" or "step for step", and KfMp3.c copies JUCE's MP3 decoder's ways. That's fine under AGPLv3, but JUCE's copyright likely has to stay credited in them, and a closed build couldn't use them. See section E.
6. **Stage 5b's "after the switch" items have no home.** These are:
   - Wayland windows.
   - AT-SPI (a Linux screen reader; JUCE had none).
   - The Mac window drawing straight into a Metal layer and Windows into a DXGI swap chain (0197's layer 6 design; 5a still copies the card's picture back).
   - TSF on Windows (IMM32 was built instead).

   0197 says they "wait for after the switch". 0199 doesn't list them.
7. **Stage 6 layer 5 is called ended (405bc17), but its plan items are open with no record of where they went.** 0199:66-71 planned:
   - The bridges (`UiJuce`, `DrawJuce`, `JuceView`, `Pen`'s JUCE half) and the look's JUCE half gone. All still there: LookAndFeel in 15 files.
   - `Image` and `Font` as kf's. `juce::Image` is in 13 files and `juce::Font` in 5. Text measuring is still JUCE's shaper (`kal::juceMeasurer`, draw.md:90). draw.md says "to come".
   - Lua's `gfx.showmenu` is still JUCE's `PopupMenu` (Source/Engine/LuaTool/GfxTool.cpp:265-271). Nothing records it.
   - Deleting `KALIBRE_JUCE_WINDOWS` waits for the UAT (see item 2).
8. **Stage 2's speed measure was never taken.** The measure is "more tracks before a dropout than JUCE's, at 64 samples". 0193's last section left it for "the musician's Mac with both switches on". No bench row or graph.md row has it, yet the graph became the default.
9. **Stage 0: "the UAT songs measured too" is not done** and is on no later list.
10. **Stage 3's build-time measure was never re-taken.** The plan's measure was "the clean build no slower". The candidate "JUCE's modules compiled once and shared" was never done or dropped (and becomes moot after layer 7).
11. **Stage 4.**
    - The Ogg tag accents ("cafÃ©") were "to be mended deliberately at layer 6" (0195). They're still Latin-1 (AudioCodecs.cpp:314, 465), and audio-files.md:291 still promises the fix.
    - The plan measures "song loading and waveform drawing faster" (a 200-clip song) were only measured at the reader level (audio-files.md:333-372). No song-level number exists.
12. **dsp.md:75 still says the Windows FFT is "4 results apart"**, and nothing accepts it. The session record (CI run 49302022536, item 2) says this was the test reading past its buffer, corrected. The page was never updated, and no CI pass on Windows is recorded since.
13. **Video.**
    - Windows' film is still JUCE's DirectShow (0199 piece 6: "Left").
    - The Mac's new film has no way back (no switch; the README requires one), and following the playhead is untried.
14. **Docs are stale in many places** (section D). The biggest:
    - CLAUDE.md's "Where it was left" stops at "Stage 6 begun … the Mac's own sound and MIDI devices on by default".
    - OWN-FRAMEWORK.md still says the switches are off by default, own hosting is "off unless `KALIBRE_OWN_HOSTING`", and own ARA hosting is open.
    - FEATURES.md says VST3 and AU are "through JUCE".
    - Framework pages say "no file uses it yet" for parts used in 74 to 149 files.

---

## A. The plan, item by item

### Stage 0: Measure (0191)

| Promised | State | Evidence |
| --- | --- | --- |
| "KalibreBench … up to 256 tracks, 128 with heavy automation and modulators, a 5,000-track song with a 100,000-note clip" | done | tools/Bench.cpp; benchmark.md:61-76; c4327a4 |
| "written to a file CI keeps for every build" | done | build.yml bench-Linux, bench-macOS and bench-Windows artefacts, plus the step summary |
| "`kf::folders`, so the benchmark and the app tests can run … without touching their files" | done | Source/Framework/Folders.*; Tests/App/TestAppMain.cpp:26-34, 85; `KALIBRE_FOLDERS` |
| "the framework's manual, `docs/framework/`", a page per part from TEMPLATE, TROUBLESHOOTING.md | done | Every Source/Framework file maps to a page. Thin spots: AudioMp3.cpp and the codecs/Kf*.c files aren't named on any page; NativeChild*, Heard.h and Weak.h aren't in README's Code cells. folders.md lacks the "Parity" heading and draw.md lacks "Measures" |
| "the UAT songs measured too (they need plug-ins CI doesn't have)" | **MISSING** | Still "to do" in OWN-FRAMEWORK.md; on no later list |
| "a check on CI that fails a build that's much slower" | **MISSING** (deferred with no date) | build.yml Benchmark step is `continue-on-error`; benchmark.md:84-85 says "once there are enough runs" |
| Plan principle: "CI runs the tests and the benchmark both ways" | was done; **now lost** | Only `KALIBRE_PLUGINS_APART=all` runs a second time. No `KALIBRE_JUCE_*` run, no benchmark both ways |

### Stage 1: Plug-ins apart (0192)

| Promised | State | Evidence |
| --- | --- | --- |
| L1, the channel (`kf::apart`) | done | Apart.*; apart-channel.md; fd5599d |
| L2, the helper and stand-in, sound, MIDI, parameters, states, nulled against JUCE's way | done | `PluginApart`; fe83657 |
| L3, windows: "on Windows a reparented window, on Linux reparented" | diff | A frameless window kept over Kalibre's place on all three. Reason in 0192, "Layer 3 as built" (Kontakt risk) |
| L4, crashes, Load Again, the helper's report | done | TestApartPlugins.cpp:392 "a plug-in that crashes stops only itself…" |
| L5, speed, workgroup, shared helpers | done / diff | Sharing: "one helper each, for now", the musician's choice (0192). The speed aim "no more than a few percent higher" is met at 512 samples but **not at 64** (77% against 8%); "ring early, collect late" is open (plugins-apart.md, Speed) |
| L6, own VST3 and AU hosting in the helper | done | Now the default (0199 L4). plugins-apart.md:46 still says "off unless `KALIBRE_OWN_HOSTING`" (stale) |
| L7, ARA apart | done | 5b2ce27; TestAra.cpp |
| "Kalibre's own … ARA hosting" | done (stage 6) | 0199 L4: ARA through own VST3 and AU hosting, the test plug-in cancels |
| Per-plug-in "Run Apart" in the Plug-in Manager | **MISSING** | Only "Later" (plugins-apart.md:301); no code |
| Plug-ins apart made the default | **MISSING** | Default `none`; no layer plans it (item 1 above) |
| CLAP apart; AU apart with a build-made plug-in; Linux helper-window pictures | open, recorded | plugins-apart.md:329, :335; session 2026-12-11-framework "Still open in stage 1" |
| Tests for typed keys passed back, state versions and presets apart | open, recorded | plugins-apart.md:323, :328 ("no test yet") |
| Measure: "no Kalibre crash from … deliberately crashing ones" | done (apart) | as L4 |

### Stage 2: The engine (0193)

| Promised | State | Evidence |
| --- | --- | --- |
| L1, the graph's shape (`kf::graph::shapeOf`) | done | Graph.*; ac20a23 |
| L2, own nodes and connections, swapped whole, a change unheard | done; default since 0199 L2 | ParallelGraph.cpp:386-393 (`KALIBRE_JUCE_GRAPH`); a3349bb |
| L3, "a change rebuilds only what it touched" | done | 25 ms to 5 ms at 2,000 tracks (0193 L3). "Rewiring only the connections that changed" and "a plan that keeps the parts" are deferred ("left for later", 0193) |
| L4, automation read on, modulators glide, nothing allocated | done / diff | Smoothing is 16-sample pieces, not sample by sample (0193 L4, "Not done", with reason) |
| L5, `kf` buffers and events, 64-bit sums | done (finished in stage 6 L3) | kf::events; kf::audio::Buffer; kf::midi::Buffer in ParallelGraph.h |
| L6 devices: CoreAudio and workgroup; WASAPI; ALSA; JACK; CoreMIDI; ALSA MIDI | done; default on all three (0199 L2) | OwnAudioDevice.cpp:45-48; c0e44b4, 6a7de02 |
| L6: ASIO, Windows MIDI Services, PipeWire | diff | Not in Kalibre's JUCE build, so nothing to match. PipeWire goes through ALSA and JACK (0193, "rest so far") |
| Device unplugged on Windows and Linux; MIDI 2.0 names; long sysex; JACK patched elsewhere | deferred to the UAT | 0193 last section; 0199 L1; alsa.md, wasapi.md, winmidi.md rows "not yet checked" |
| Measure: "more tracks before a dropout than JUCE's, at 64 samples" | **MISSING** | Left by 0193 for the musician's Mac; never taken; no parity row |
| Measure: "cancellation tests bit for bit" both ways | done | graph.md:70-78; TestNeutral.cpp |

### Stage 3: Foundation types (0194)

| Promised | State | Evidence |
| --- | --- | --- |
| L1, measured: build time, `tools/juce_uses.py` | done | tools/juce_uses.py; 0194 L1 |
| L2 `kf::String`, L3 `kf::File`, L4 threads, timers and messages, L5 XML, JSON and ValueTree | done | Text.*, Files.*, Threads.*, Messages.*, XmlElement.*, Tree.*, Json.*; 2a78b6f |
| L6, "folder by folder: the engine, then the app's own work, then the views" | done in part; **continued in stage 6 L6 piece 7** (running now) | 0cf85f5, 4c28941. `juce::String` is still in 105 files and `juce::File` in 41 |
| Measure: "the clean build no slower" | **MISSING** | Never re-measured after L1's 231 s |
| "JUCE's modules compiled once and shared … a candidate for layer 6" | **MISSING** (moot after layer 7) | No shared JUCE library in cmake |

### Stage 4: Audio files (0195)

| Promised | State | Evidence |
| --- | --- | --- |
| L1, test set and JUCE's times | done | 165 files (0195 Progress) |
| L2, own WAV and AIFF, read and write | done | AudioFormats.*; 6fd0671 |
| L3, read from memory (`MappedReader`) for the sampler, Warp and waveforms | diff, done | `Reader::openMapped`; `openAny` maps WAV and AIFF (AudioFormats.cpp:584), so every reader through `kal::audiofile::open` is mapped |
| L4, FLAC and Ogg from JUCE's carried BSD source | done | codecs/KfFlac.c, KfOgg.c, KfVorbis.cpp (still compiled out of JUCE's tree: item 4) |
| L5, MP3, M4A and the rest: system decoders, minimp3 elsewhere; Opus | done / diff | Windows uses Windows Media, not Media Foundation (as JUCE; 0195 notes why) |
| L6, switched over, `KALIBRE_JUCE_AUDIO_FILES` "for a few builds, then gone" | done; removal deferred to stage 6 | Engine/AudioFiles.cpp:24-31; cccbdec, e4ecd6c |
| Ogg tags mended "deliberately at layer 6" | **MISSING** | AudioCodecs.cpp:314, 465 still Latin-1 |
| Measure: "waveform drawing and song loading faster" (200-clip song) | **MISSING** at song level | Reader-level numbers only |
| "MP3 writing in place of shine if wanted" | deferred | "a choice for later" (0195 L5); memory: after stage 6 |

### Stage 5a: Heavy views on the card (0196)

| Promised | State | Evidence |
| --- | --- | --- |
| L1, measured on screen (`screen.*`) | done | 491e22f; benchmark.md:210-212 |
| L2, `kf::draw` with the arrangement, piano roll and meters through it | done | 93d0979 |
| L3 Metal, L4 Direct3D 11 | done | GpuMetal.mm, GpuD3D11.cpp |
| L5 "Vulkan on Linux" | diff | OpenGL 3.3 through EGL. Reason in 0196 L5 ("far more code … OpenGL is what every desktop draws with") |
| L6, the card by default, `KALIBRE_SOFTWARE_DRAWING` for a few builds | done | 740cdb4; the switch is still there (fine until layer 7) |
| Measure: fps at 5,000 tracks | done | Arrangement 1.40 ms median against JUCE's 1.38; piano roll 48 ms against 220 (gpu.md:146-147) |

### Stage 5b: The rest of the window (0197)

| Promised | State | Evidence |
| --- | --- | --- |
| L1, counted and measured, the screen reader's count | done | `--ui`; app test "ui (0197, layer 1)" |
| L2, `kf::ui` views | done | Ui.*; every view moved (0197 L2, 14 Dec) |
| L3, menus "shown by each system's own (NSMenu, Win32 popup menus, Linux drawn)" | diff | Mac: NSMenu. Windows: **drawn by Kalibre, not Win32 menus** (0199 L5, `DrawnMenu`, "as JUCE's PopupMenu"). No record says why Win32's own was dropped |
| L3, questions inside the main window | done | `QuestionView`; 0199 L5 own modal window |
| L3, file panels: "Windows' IFileDialog; Linux's through the desktop portal" | diff | Windows' own dialog. Linux uses **zenity or kdialog, as JUCE's, not the portal** (0199 L5; ui.md:702). The reason ("as JUCE's") is implied |
| L4, controls | done | Controls.*, side-by-side tests |
| L5, text input "macOS NSTextInputClient, Windows' TSF, IBus and XIM" | diff | Windows: IMM32, as JUCE's peer, **not TSF**. Linux: XIM. TSF is in no later plan |
| L5, "laid out by each system's own (Core Text, DirectWrite, HarfBuzz/FreeType)" | diff, partly | Drawing is system-native. A text box's layout still goes through JUCE's shaper (`kal::juceMeasurer`, draw.md:90) |
| L5, "by hand in the languages the musician uses" | deferred to the UAT (implied) | No by-hand row recorded as done |
| L6, windows: "NSWindow drawing straight into a Metal layer … DXGI swap chain … X11 and Wayland with EGL" | diff / **orphaned** | Mac: MacCanvas (Core Graphics). Windows: a bitmap. Linux: X11 with Cairo. Metal layer, swap chain and Wayland were "after the switch" (0197 L6). On no later list |
| L6, screen readers: NSAccessibility, UIA, AT-SPI | done / **orphaned** | Mac and Windows done. AT-SPI was "left for after the switch" (JUCE had none), on no later list |
| L6, high DPI, drag and drop, full screen | done | 0197 L6 |
| L7, switched over: settings windows, browser, main window, `KALIBRE_JUCE_WINDOWS` | done | 891bd28; SettingsWindow.cpp:181-190. **No parity rows** for the layer 7 windows in ui.md |
| Lua `gfx.showmenu` (left as JUCE's in L3, "only layer 6 can take") | **MISSING** | Still a JUCE PopupMenu (GfxTool.cpp:265); in no 0199 layer |

### Stage 6 (0199), layers 1 to 5

| Promised | State | Evidence |
| --- | --- | --- |
| L1, measured, open rows gathered | done | 0199 table and L1 Progress |
| L2, own graph, devices (all three), hosting and Mac menus by default; `KALIBRE_JUCE_*` switches | done | Every switch exists in code (GRAPH, DEVICES, HOSTING, MENUS, WINDOWS, FILE_PANELS, AUDIO_FILES, SCAN). By-hand rows deferred to the UAT (0199 L2) |
| L3, built-in devices as Kalibre's own processors, kf buffers and MIDI, JUCE's DSP replaced | done | OwnProcessor, kf::dsp. "Graph's nodes as Kalibre's own processors" is deferred "after the UAT" (0199 L3, graph's parts). `juce_dsp` stays linked for the parity tests (layer 7) |
| L4, own descriptions, list and scan; CLAP, VST3 and AU own; LV2 and LADSPA; ARA; plug-in window a native child | done / diff | 694c50b, 4aa0c7c; `KALIBRE_JUCE_SCAN`. `juce::PluginDescription` stays where JUCE's formats need it (stated). `kal::PluginViewEditor`, the JUCE shell, is deferred until the graph is Kalibre's own (0199 L4) |
| L4, ScaleView and IVI as Kalibre's own copies | done | Source/Engine/ScaleView*, Source/Engine/Ivi |
| L5, questions in Kalibre's own window | done | `Window::addModal` |
| L5, menus on Windows and Linux in Kalibre's own window | done | DrawnMenu.*; 73f43b2 |
| L5, file panels (Mac, Windows, Linux) | done | OwnFilePanelsMac.mm, Win.cpp, Linux.cpp. Windows and Linux are **never shown on a real system** (0199) |
| L5, kf `Rectangle`, `Colour`; `Image`, `Font` | partly | Rect, Point, Line, Colour, Path and Stroke done (99513be). **Image, Font, curves and text measuring not done** |
| L5, bridges and the look's JUCE half gone; `KALIBRE_JUCE_WINDOWS` deleted | **not done** | The deletion waits for the UAT by 0199's rule. The bridges can't go while JUCE's way remains, but nothing records that |

### Stage 6 layer 6, pieces 1 to 6

| Piece | State | Evidence and what's left |
| --- | --- | --- |
| 1 maths | done | Maths.h, maths.md; f18151d |
| 2 time and system | done | Clock.h, System.h; d8e7ab4. JUCE `Time` stays where handed to JUCE parts (zip writer: since moved; plug-in list; JSFX) |
| 3 threads and locks, real-time priority | done | Locks.h, Threads.*; a159642, 9b24c07, e326676. "No JUCE thread left" |
| 4 memory, streams, zip | done / diff | Streams.h, Zip.h, codecs/KfZlib.c; 87b7e5f. Plan said "the system's zlib on Mac and Linux"; built as Kalibre's own copy everywhere (stated). Not yet built by MSVC (session record) |
| 5 network, OSC, programs | done | Sockets.h, Osc.h, Programs.h, Url.h; e87be3f. `juce_osc` still linked (cmake/App.cmake:436) for tests |
| 6 Video and small leftovers | partly | Mac video, timers, change messages and PropertiesFile done (d6033cd). **Windows' film still JUCE's** ("Left", 0199), `UndoManager` left |

---

## B. Deferred, and where it says so (for the record)

- By-hand rows (real sound cards, unplugging, MIDI 2.0, sysex, sync and surfaces, real plug-ins, AUv3, Melodyne, menus, panels and windows on Windows and Linux): "the UAT" (0199 L1 and L2, the pages' history). **The UAT itself is now unscheduled in the repo** (item 2).
- JUCE's ways deleted, the graph's JUCE holders, `PluginViewEditor`: after the UAT (0199 L3 and L4).
- shine, nlohmann/json, Stretch: after stage 6 (agent memory only; OWN-FRAMEWORK says "replace later, maybe" and "keep for now").
- Windows' film, `UndoManager`: "Left" (0199 piece 6), no layer named.

## C. Parity tables: rows not green on parts that are already the default

The rule (README.md): the default only when the list is all green.

| Part (default?) | Rows not green | Accepted where |
| --- | --- | --- |
| alsa (yes) | :81 dropout recovery, :82 a real card's sound: "not yet checked" | 0199 L2 ("the musician's OK") |
| alsamidi (yes) | :72 MIDI 2.0 names | 0199 L2 |
| jack (yes) | :78 patched elsewhere | 0199 L2 |
| wasapi (yes) | :87 unplugged or rate changed | 0199 L2 |
| winmidi (yes) | :76 long sysex | 0199 L2 |
| coremidi (yes) | :101 sync and control surfaces by hand | coremidi.md:78; 0199:107 |
| graph (yes) | :71-75, :77 "passes (Mac)" only; :76 no pass state; "Layer 2 as built" features (bypass, sidechains, MIDI between tracks, hardware insert, plug-ins apart in it, `audio.*` no worse) have no rows | 0199 L2 only for by-hand rows. **Mac-only rows and the missing speed row are not accepted** |
| vst3-host (yes) | :150 Windows and Linux "to see on CI", :151 AUv3 "not yet tested", :153 real plug-ins, :154 right-click menu by hand, :156 ARA with Melodyne by hand | 0199:230-231. **The page itself, :137-138, says the default changes only when every row passes**: self-contradiction |
| plugins (scan and hosting, yes) | :131, :134, :138 Windows and Linux folders, real plug-ins, windows "to check" | only implicitly |
| lv2-host (yes, Linux) | :168 song position "untested"; :177 Linux window "first tried there" | **none** |
| audio-files (yes) | :310 MP3 through Windows Media "to be seen on CI"; :314 "copied, not proved"; Opus over 8 channels | **none** |
| dsp (yes, no switch) | :75 Windows FFT "4 results apart" (likely a stale row; item 12); :77 sound passes in the Mac's debug build only | **none** |
| gpu (yes) | pixel differences | 0196; 0197:132 (the musician's word). Speed now within noise |
| drawn-menu (yes, Windows and Linux) | :84 HiDPI "not yet tried"; :101-103 differences; never run on a real machine | pixels only (0197:132); the rest **none** |
| ui (Mac menus, windows, file panels yes) | :703-704 by hand; :709 `ui.settingsWindow` and :710 `ui.type` "not yet" (contradicted by :738's 0.078 ms); :721 velocity drags not held to JUCE's; :744-750 no pass state; **no rows at all for layer 7's windows** (main, settings, plug-in, pop-up) | partly ui.md:631 ("stage 6's UAT"); pixels 0197:132 |
| video (Mac yes, no switch back) | :100 following the playhead "not yet tried"; :101 Windows still JUCE's | **none** |
| files (in use) | :121 Move to Trash "to be seen on CI" | none |
| url, programs (in use) | "by hand, not tried by a test" | none |
| parameter (in use) | :91 groups of parameters "not yet" | none |

Fully green: coreaudio, ladspa-host, midi-collector, events, midi-buffer, processor, system, gain, maths, sockets, osc, streams, zip, threads, locks, clock.

Deliberate non-matches, documented: xml-json DTD entities; properties' unread keys.

**Defaults that break the rule with no acceptance anywhere:** lv2-host, audio-files, dsp, drawn-menu (beyond pixels), the ui layer 7 windows, video, and the graph's Mac-only rows.

## D. Docs that disagree with each other or with the code

- **CLAUDE.md "Where it was left"**: stage 6 only to "the Mac's own sound and MIDI devices on by default". Layers 2 to 5 and pieces 1 to 6 are missing. It says "then the full UAT", which the musician moved to another session. The build line lists only JUCE, CLAP and Stretch as fetched; minimp3, shine, Link, ARA, ysfx and ImGui are fetched too.
- **OWN-FRAMEWORK.md**:
  - Stage 1: L6 "off unless `KALIBRE_OWN_HOSTING`" (that switch is gone from Source); "Still open: Kalibre's own ARA hosting" (done in 0199 L4).
  - Stage 2: "The switches stay off by default" (now on).
  - Stage 3: "Layer 6 is moving the code … every built-in device's state first" (stale).
  - Licence table: VST3 SDK (MIT), ARA (Apache-2.0), Link (GPL-2.0+) and Signalsmith (MIT) left blank. It omits minimp3, the Xiph codecs, zlib, lilv and family, Signalsmith Linear, WDL and EEL2, stb, dr_libs, asio, Bravura (OFL), and the three AGPL family engines.
- **FEATURES.md**:
  - :19 "AU and VST3 through JUCE" (Kalibre's own by default).
  - :64 "JUCE asks Core Audio".
  - :67 "Plug-in sandboxing | Not yet" (built, off).
  - No rows at all for Kalibre's own hosting, own graph and devices, card drawing, own windows and panels, own audio files.
- **framework/README.md**:
  - Says CI and the benchmark run "both ways"; they don't.
  - Says JUCE's way goes "after a release"; 0199 says "after the UAT".
  - The status cell for drawn-menu is empty.
  - Rows for files and text say "no file uses it yet"; midi-buffer and parameter rows are stale.
- **Pages stale against the code:**
  - text.md:8 and files.md:8 "no file uses it yet" (used in 149 and 74 files).
  - apart-channel.md:7-8, :111 "nothing uses it yet" (PluginApart uses it).
  - audio-buffer.md:9, :74 and midi-buffer.md:7-8, :66 "not yet handed to the graph's nodes".
  - events.md:7-8 "still JUCE's MidiBuffer".
  - parameter.md:8-9 "devices move onto it one at a time" (done).
  - processor.md:10-13 contradicts itself; :29, :69 stale.
  - coreaudio.md:6-7, :43 and coremidi.md:7-8 "Off unless `KALIBRE_OWN_DEVICES=on`" (contradicting their own Switches sections). The Switches sections of alsa, alsamidi, jack, wasapi and winmidi still say "Off, JUCE's".
  - graph.md:82, :92-93 "behind `KALIBRE_OWN_GRAPH` … default JUCE's".
  - vst3-host.md:156 says to run with `KALIBRE_OWN_HOSTING` (gone).
  - plugins-apart.md:46 the same.
  - ui.md: status :8-21 "Layer 2 has begun"; :478 "Nothing uses it yet"; :637 Windows and Linux menus "JUCE's until stage 6's layer 5"; :646 "the main window isn't switched yet"; :76, :696, :706 `KALIBRE_OWN_MENUS=on`; `KALIBRE_JUCE_FILE_PANELS` missing from its Switches section.
  - draw.md:128 "None yet: JuceCanvas is the only drawer" (Mac, D2D and Cairo canvases exist).
  - xml-json.md:11, :123 "the app's settings, plug-in list … still use JUCE's" (moved).
  - audio-files.md "Waits for layer 4" and "mended at layer 6" rows.
  - dsp.md:75 (item 12).
  - locks.md "85 places" (now about 97).
  - coreaudio and coremidi history quote a test name that has since changed ("on the Mac …" is now "… on every system").
- **Code comments**: Source/Framework/Menu.h:8 and Source/App/MainWindow.h:35 describe `KALIBRE_OWN_MENUS=on` as opt-in. The build.yml:119-122 comment says the switches stay off by default.
- **Session record** 2026-12-14-juce-gone.md "Left, in order" (:843-856) is stale: it lists layer 4's CI run and "Layer 5 begun: a combo box's list…", both done.
- **ThirdParty/InstantVirtualInstrument/README.md** says it's compiled into the app; it's built into the tests only now (App.cmake:390-395).
- **README.md:283** says "Licence: AGPLv3, as JUCE's open-source licence is." (needs rewording once JUCE goes).

## E. Licences (layer 7's item), read-only

Kalibre itself is AGPLv3 (LICENSE). Nothing below is incompatible with AGPLv3 Kalibre. The copyleft parts are Link (GPL-2.0+), shine (LGPL v2), and the family's code (GPL-3.0 or AGPL-3.0).

| Component | From | Licence (its own file) | In repo? | Note |
| --- | --- | --- | --- | --- |
| JUCE 9.0.5 | fetch, cmake/App.cmake:9 | AGPLv3 or commercial | fetch | Goes at layer 7; see the ported code below |
| FLAC 1.5.0, libogg 1.3.6, libvorbis 1.3.7, libopus 1.6.1, opusfile | JUCE's tree, used by codecs/Kf*.c | BSD | fetch only | **Must be vendored or fetched from xiph before layer 7** |
| zlib 1.3.2 | JUCE's tree, codecs/KfZlib.c | zlib | fetch only | Recorded for layer 7 (zip.md:78) |
| VST3 SDK pluginterfaces | JUCE's tree | MIT (Steinberg) | fetch only | **Breaks without JUCE**; needs an MIT notice |
| lilv, serd, sord, sratom, lv2 | JUCE's tree, compiled only by JUCE | ISC | fetch only | **Breaks without JUCE**; ISC notices |
| juce_lv2_config.h, juce_LV2Resources.h | JUCE | AGPLv3 or commercial | fetch | Gone: Kalibre's own settings (piece 1) and `Lv2Bundles.h`, written from `ThirdParty/lv2` (0199 layer 7, piece 5c, step 9) |
| minimp3 4d4fc5c | fetch | CC0 | fetch | KfMp3.c is modified with JUCE's decoder's ways (JUCE-derived) |
| CLAP 1.2.9 | fetch | MIT | fetch | notice |
| ARA SDK 2.3.0 | fetch | Apache-2.0, plus NOTICE.txt | fetch | Licence and NOTICE must ship |
| Signalsmith Stretch 1.4.0, Signalsmith Linear 0.6.4 | fetch (Linear by Stretch's CMake) | MIT | fetch | Linear isn't named in the docs |
| Ableton Link 4.1.1 (with asio standalone) | fetch | GPL-2.0+ (asio: Boost 1.0) | fetch | Fine under AGPLv3; a closed build needs Ableton's licence |
| shine ab5e352 | fetch, static | LGPL v2 ("Library GPL") | fetch | Fine under AGPLv3; a closed build needs relinkable objects plus a source offer |
| ysfx v0.0.47 (WDL/EEL2, dr_libs, stb, json inside) | fetch, patched at configure | Apache-2.0 (WDL zlib-style, stb MIT or PD) | fetch | Apache §4b: Kalibre's patches (App.cmake:126-228) aren't marked as changed |
| Dear ImGui 1.91.9b | fetch | MIT | fetch | notice |
| Lua 5.4.7 | ThirdParty/lua | MIT (inside lua.h only) | yes | Provenance not pinned |
| nlohmann/json 3.12.0 | ThirdParty/nlohmann | MIT | yes | Provenance not pinned (LICENSE says 2013-2026) |
| Instant Virtual Instrument, ScaleView | ThirdParty/ (tests only); app copies in Source/Engine | GPL-3.0 | yes | Same author |
| Family engines (Engines/) | vendored, embedded by cmake/EmbedLua.cmake | GPL-3.0; **AGPL-3.0** for audio-gen, audio-drawer and waveshape-drawer | yes, but not embedded | Six JSFX (AutoCC, Instrument Creator, Midi Evolver, Reese Basser, Reverberator, Transient Shuffler), good-idea, imgui.lua and Trombolese have **no licence file** |
| Bravura outlines (sb_glyphs.lua) | Engines/tools/starting-blocks-notation | SIL OFL 1.1 | yes | The OFL text must go with it; it isn't embedded |

What that means for shipping without JUCE:
1. Nothing ships licence texts today. A THIRD-PARTY-NOTICES file needs copying into all three packages, plus a "Licences" item in About. Apache-2.0 also needs ARA's and ysfx's NOTICE and the changed-files marks. Kalibre's own AGPLv3 text and source location should ship too.
2. The codecs, VST3 SDK and LV2 stack must come from somewhere other than JUCE's fetch.
3. About 20 files follow JUCE's code "line for line" or "step for step": TextBox, Controls, Window, Messages, XmlElement, Json, Properties, Base64, Streams, Zip, Dsp, Gain, Wasapi, AudioSystem, AudioCodecs, AudioMp3, Vst3Host, Lv2Instance, AudioFiles, AccessWin.
   - Under AGPLv3 that's allowed, but JUCE's copyright notice should probably stay credited in them.
   - The plan's "Kalibre no longer needs JUCE's licence" holds only for AGPLv3 builds. 0199 and OWN-FRAMEWORK.md should say so.
4. 0191's note ("shine is LGPL, Link and the family's devices GPL") misses that three family engines are AGPL-3.0 and that several have no licence file at all. That's the owner's call, since they're the musician's own repos, but recipients can't tell.
