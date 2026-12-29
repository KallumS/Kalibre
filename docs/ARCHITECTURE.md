# Architecture

## The shape of it

| | |
| --- | --- |
| `Source/Core/` | The music, with **no JUCE** (decision 0001): tests run in seconds. |
| `Core/TempoMap.*` | Ticks (960 a quarter) to seconds and back through held and ramped tempos; bars through time signatures (0004). |
| `Core/Model.*` | The project as plain data: tracks (folders, returns, the master), versions of clips, MIDI and audio clips, devices, sends, automation, modulators, articulation maps (0003, 0005, 0006). |
| `Core/Edit.*` | Every change as a function, and the undo history (0008). |
| `Core/Roll.*` | The piano roll's mouse rules as a state machine (0009). |
| `Core/Patterns.*` | Drum grid, step sequencer and Euclidean rhythms, read from and written to notes, each only its own (`Note::from`, 0014, 0059). |
| `Core/Harmony.*`, `ScaleModel.h` | Scales, chord names (ScaleView's, unchanged), the chord lane, key finding (0015, 0232). |
| `Core/ChordFinder.*`, `NoteHearing.*`, `NoteMoving.*` | Where the chords are and which key, from how much of each note is in each beat; the notes in a recording; single notes moved inside one (0232, 0233). The app's `Listening` runs the slow two on a thread of its own. `ChordFinder` is copied into Noterator and Miderator, and in Lua into Midi Suggester and Midi Variator: change it here, score it, then copy it. |
| `Core/NoteNames.h` | What a note is called on screen, from one place: middle C (60) is C3, as the musician's keyboard names it (0146). |
| `Core/Playback.*` | A track's clips compiled into MIDI messages and audio regions in seconds, with track and articulation delays (0011, 0013). |
| `Core/Modulation.*` | LFO, envelopes, follower and wavetable state (0012); a modulator played through a span off the audio thread and printed into lanes (0148); lines drawn into a wavetable (0149); shapes by chance (0150). |
| `Core/Capture.*` | The always-on MIDI ring and the last performance (0017). |
| `Core/Notation.*` | Spelling and bar layout for the staff (0020). |
| `Core/Comp.*` | Takes and comping (0029). |
| `Core/MidiLearn.*` | MIDI learn mappings (0032). |
| `Core/Loudness.*` | BS.1770 / R128 loudness, true peak, correlation (0033). |
| `Core/Sync.*`, `ControlSettings.*` | MIDI clock, MTC, clock following; the studio's settings (0034). |
| `Core/Mackie.*` | The Mackie Control protocol (0035). |
| `Core/AudioTools.*` | Peaks, silence, transients (as candidates a sensitivity chooses from, for the Sampler's slices and Split at Transients' question, 0130), audio quantise markers, sample edits, FFT, YIN pitch; a sample's tempo and note (0036, 0044, 0095). |
| `Core/Song.*` | Time edits, sections, ripple, linked clips, track groups (0037; the clip launcher taken out, 0098). |
| `Core/Surround.*` | Speaker gains for quad, 5.1 and 7.1 (0040). |
| `Core/ProjectTools.*` | A project's files, relinking, templates, ID3 tags, Final Cut XML (0041). |
| `Core/Mpe.*` | Note expression and MPE playback (0042); told note by note to a CLAP or VST3 that takes it so (0208, `kf::midi::PerNote`). |
| `Core/RtpMidi.*` | Network MIDI's packets as Apple's session speaks them (RTP-MIDI, AppleMIDI's IN, OK, BY, CK): Kalibre's own session off the Mac, `Engine/NetworkMidiRtp.cpp`, announced on Windows by `NetworkMidiDnsWin.cpp` (0129). |
| `Core/SharedText.h` | Text that copies share: a plug-in's saved state, kept once however many undo steps hold the song (0142). |
| `Core/Platform.h` | The words each system uses: Option-click or Alt+click, the Finder, File Explorer or the file manager, this Mac, PC or computer, the Kalibre menu or File > Settings (0129, 0139); `ui::words()` in Theme.h; `wordsInstead`, the renderer's Mac words. |
| `Core/Toolbox.*` | The tools Control-right-click chooses, each area's, their modes; Split into pieces, Glue, clearing a range, Line's shapes, Time Warp (0092). |
| `Core/Trombolese.*` | Trombolese's voice, ported from its Python (waveguide, reed, geometry), its tables made by its own functions, and each note's partial and slide (0093). |
| `Core/RandomSong.*` | The Random button's song: parts, instruments, effects and loops chosen by chance, music from Ideas (0101). |
| `Core/Mcp.*` | The Model Context Protocol: JSON-RPC in, replies out, tools by name (0099). |
| `Core/Library.*` | The Sounds browser's list: what was scanned, the favourites and folders, in folders or one list, A to Z or shuffled; tempo from a file's name (0094). |
| `Core/Browse.*` | The Plug-ins and Patches tabs' order: headings by type or developer, A to Z, Z to A or shuffled, favourites and ★ Only, kept in `Browser.json` (0185). |
| `Core/WorkClock.*` | The top bar's timer: DAW Battle Pass's active-time clock (0091). |
| `Core/NoteFixer.*` | Note Position & Volume Fixer's engine: where each note is heard in a render, and how loud (0085). |
| `Core/NoteSplit.*` | The Note Splitter's rule: a chord's notes, top to bottom, an output each (0083). |
| `Core/Ideas.*` | Good Idea's engine (Lua, `Engines/good-idea/`, embedded by `cmake/EmbedLua.cmake`): drum grooves and motifs for the Random buttons (0062); Midi Suggester's (`Engines/midi-suggester/`): chords and a bass under a melody, a melody over chords (0100). |
| `Core/Controllers.*` | The MIDI controllers' standard names (0060). |
| `Core/AutoCc.*` | AutoCC's engine, ported from the JSFX: a clip's notes to its CC curves; instrument names to its families (0060). |
| `Core/Hui.*` | The HUI protocol (0043). |
| `Core/Xml.*`, `Core/MusicXml.*` | A small XML reader and writer (Miderator's), and MusicXML in and out (0057). |
| `Core/ProjectFile.*` | `.kalibre` files: JSON with nlohmann/json; the articulation library. |
| `Core/Articulations.*` | Cubase, Logic and Reaticulate articulation maps read (0072). |
| `Core/NoteSelect.*` | Notes chosen by chord degree, beat and line; Explode Chords (0075). |
| `Core/StepInput.*` | Step input's keys and lengths (0076). |
| `Core/DawProject.*` | DAWproject's XML, in and out; the zip is the window's (0077). |
| `Core/NoteTools.*` | Double at the octave, duplicates, numbered names, chord tones, instruments' playable ranges by name, who doubles a note; a track's notes as they play (`songNotes`) (0157); notes given to other tracks (`giveTo`, 0178). |
| `Core/Chords.*` | Chords typed by name, voicings (invert, open, close, fit, voice leading), the harmony lane's regions (0158). |
| `Core/Dynamics.*` | A CC line read as pp to ff and hairpins (0159). |
| `Core/Runs.*` | Runs as one thing: the notes made from a run, through its scale (0161). |
| `Core/TrackPresets.*` | Track presets out and in, Tidy by Name (0162, 0163); instrument families by name, from the Orchestration Helper's names, and a folder gathering its family (0176). |
| `Core/ContextQuantise.*` | Context Quantise (0180): each beat's onsets to the grid they fit, straight, triplet or dotted; notes moved, audio hits as warp markers. |
| `Core/ByLength.*` | Articulations by note length (0179): a map's articulations sorted by name into lengths, and the pick for each note, used by `playback::compile`. |
| `Core/PlayedChords.*` | Play Chords (0177): where played chords go in clips or a range, and a played chord put in place (MIDI fitted, audio cut and transposed, the harmony lane written). |
| `Core/LibraryDb.*` | The library database: settings by library, matched, applied, merged (0164). |
| `Core/FxTracks.*` | FX tracks (0172): an FX track's clips as stretches of seconds, how much of its effect is heard at a moment (fades, overlaps), the FX tracks' order on the master bus. |
| `Source/Script/LuaHost.*` | The `kalibre` Lua API (0019). |
| `Source/Engine/` | The sound: the graph and what's in it, plug-ins' hosting, the audio files, on Kalibre's own framework (`Source/Framework`, `kf`; no JUCE since 0199). |
| `Engine/Engine.*` | The audio graph built from the project, plug-in instances kept across changes, the transport and loop, rendering (0016). |
| `Engine/TrackProcessors.*` | Each track's Source (clips, live input, recording, automation, modulators), Fader and Sends; an FX track's gate and blend (0172); the metronome. |
| `Engine/ClapFormat.*`, `ClapGuiMac.mm` | Hosting CLAP (0021). |
| `Engine/PluginMenu.*` | Every list of plug-ins to choose from: MIDI Effects, Instruments, Audio Effects, each by maker (0131). |
| `Engine/PluginManager.*` | Scanning (each plug-in in a helper: Kalibre run with `--kalibre-scan`; on Windows through `HelperProcessWin.cpp`, 0129), turning plug-ins off and on, and making them (0047). The helper's `controls` mode reads every control for the Random Settings Report (0104). |
| `Engine/MorphProcessor.*` | The X/Y morph (0018), and the latency and gain devices the tests use. |
| `Engine/ContainerProcessor.*` | The Container: plug-ins in a row, each on a band, the mid or the sides (0055). |
| `Engine/MultibandProcessor.*` | The Multiband: 2 to 4 Linkwitz-Riley bands, plug-ins on each, crossovers dragged on a live spectrum (0126). |
| `Engine/StereoSplitProcessor.*` | Stereo Split: Left, Middle, Right by each frequency's place (a short-time Fourier transform), or Middle and Sides; a vectorscope (0127). |
| `Engine/SplitProcessor.*` | What the Multiband and Stereo Split share: the parts, their plug-ins and windows, On, Solo, Volume, delay met, state, a part's column (0126, 0127). |
| `Core/DrumSounds.*` | Whether a sound is a drum, and which: name, folders, length, the hit's shape (0106). |
| `Engine/DrumMachine.*`, `DrumMachineEditor.cpp`; `Core/DrumKit.*` | Kalibre Drums: pads of samples or hosted plug-ins, its own steps from the playhead; the kit as JSON, Random Samples, the pattern as notes (0105). |
| `Engine/DrumPadsDevice.*`, `DrumPadsEditor.cpp`; `Core/DrumPads.*` | Drum Pads: 128 pads, a note each, of samples or hosted plug-ins; volume, pan, mute, solo, choke groups with a 2 ms fade; the kit handed to the audio thread through `Swap`, the pads summed at 64 bits (0128). |
| `Engine/ClipLauncherDevice.*`, `ClipLauncherEditor.cpp`; `Core/ClipLauncher.*` | The Clip Launcher, a Clip Launcher track's fixed instrument (`TrackKind::Launcher`, `edit::isFixed`): a grid of sound files that loop locked to the song's beats while it plays, chosen by the buttons of clips, columns and rows; read into memory, handed over through `Swap`, summed at 64 bits; an arrangement clip dropped in is rendered by the Controller (`clipIntoLauncher`) (0152). |
| `Engine/AraHost.*` | ARA documents for plug-ins like Melodyne (0028). |
| `Engine/AraModel.*` | Kalibre's own ARA document model, `kal::ara` (0199 layer 7, piece 5c, step 8; written again, 0201 step 10). |
| `Engine/SyncDevices.*` | Clock and timecode out, clock in, Ableton Link (0034). |
| `App/WarpMenu.*` | A clip's Warp menu, and Texture's question (0219). |
| `Engine/Warp.*` | Audio in memory, and warping (0022, 0219); what no clip asked for at the last sync is let go of (0103). |
| `Engine/ParallelGraph.*` | The graph played on every performance core: a plan made after each rebuild, nodes taken by the audio thread and workers as their inputs finish (0078). |
| `Engine/AudioFiles.*` | 32-bit float WAV, the one format Kalibre keeps audio in (0079). |
| `Engine/Swap.h` | Handing new data to the audio thread without locks; `peek` is what the audio thread took last, `latest` the newest posted (message thread, 0148). |
| `Engine/Editors.h` | Opening and closing plug-ins' windows, telling the plug-in first (0056); closed windows kept a while (0115). JUCE's carrier for them, the tests', is `App/EditorsJuce.h`. |
| `Engine/LoudnessMatch.h` | Match Loudness: output held to the input's short-term loudness (0056). |
| `Engine/CrashContext.h` | The plug-in the audio thread is in, for the crash report (0073). |
| `Engine/TimedPlugin.h` | Wraps every plug-in in the graph to time it; `Engine::instance` hands out the plug-in inside (0038). On a track armed for MIDI catches what its instrument is played (`MidiTap`, 0064). |
| `Engine/BuiltinInstruments.*`, `HardwareInsert.*` | Kalibre Synth and Sampler (0039); the hardware insert and the interface's channels it shares (0040). |
| `Engine/JsfxDevice.*` | The family's JSFX as devices (AutoCC, Legato Creator, Audio Drawer, Audio Gen among them, 0147, 0153, 0156), run by ysfx (0066): Kalibre's own file drags taken as dropped files, handed to the JSFX's drawing with the pointer's place in the same frame (mended when CMake fetches ysfx, 0199 layer 4); `export_buffer_to_project` (filled in when CMake fetches ysfx) handed to the Controller, which prints it onto a new track (0066 amended); `get_host_placement` answered with the track the engine says it's on (`setJsfxPlacement`, 0153); the sliders a JSFX shows, above its window (`SliderPanel`, 0153), folded to start for a JSFX whose window has its own controls (`JsfxSpec::ownControls`, the Drawers, 0154). |
| `Engine/NoteSplitter.*` | The Note Splitter device, and its outputs' nodes into other tracks' Sources (0083). |
| `Engine/PanLaw.h` | Constant power, sine curves, exactly 0 dB in the middle (0081). |
| `Engine/DeviceInstance.*` | Kalibre's own device type: a processor with its sets of channels (JUCE's rules), latency, bypass, programs, state, listeners (0199 layer 7); `Engine/OwnProcessor.h` shows one to JUCE's graph until the graph holds them. |
| `Engine/Notepad.*` | Notepad: words kept with a track, its settings; the sound untouched (0216). |
| `Engine/ScaleViewDevice.cpp` | ScaleView as Kalibre's own processor, passing the notes on (0093, 0199 layer 4). |
| `Engine/LuaTool/` | The family's ReaScripts as devices (0068): `ImGuiLua` (ReaImGui on Dear ImGui), `ToolSession` (a script's Lua, `reaper` and `host`), `LuaTool` (the processor, the window); `GfxTool` (gfx, for Orchestration Helper). |
| `Engine/SoundOnDisk.h` | An export's sound on the disk between being played and being written, so it isn't held in memory (0246). |
| `Engine/Mp3Writer.*` | MP3 export (0041) through Kalibre's own encoder, `Framework/Mp3Encoder.*`, shine's written again (0200). |
| `Engine/NetworkMidi*` | The Mac's network MIDI session (0043). |
| `Source/App/` | The window (0002). `Controller` owns the project, undo, the selection and every command; the views ask it. |
| `App/TopBar` (and `TransportBar`, along the bottom, 0095), `Arrange`, `LowerZone`, `PianoRoll`, `PatternEditors`, `NotationView`, `DeviceRack`, `Mixer`, `Browser`, `Menus` | What they say. `DeviceRack` holds the modulators' panels too (0148): kind, targets, Print, a `ShapeView` drawn on with the mouse (0149). |
| `App/Surfaces.*`, `StudioPanel.*` | Mackie Control, HUI and OSC; the Studio window's settings (0034, 0035, 0043). |
| `App/SettingsWindows.*` | The Studio window (File > Studio) and the Keys window (Help > Keys…), settings windows of their own (0110). |
| `App/FilePanels*` | The Mac's Open and Save panels placed near the top of the screen, in front of plug-ins' windows (0110). |
| `App/SampleEditor`, `MetersView`, `VideoView`, `OfflineFxView` | The lower zone's sample editor, meters, video, and offline effects (0036, 0044, 0046, 0039). |
| `App/Orchestra.cpp`, `OrchestraDialogs.*` | The Controller's side of the orchestral DAW's ideas (0157-0167): note tools, the harmony lane, runs, presets, library settings, the export queue, Half Time and Quick Sample Record, loading and freezing as needed, Keep Loaded (0170); and the questions they ask (the export queue's window one size, 0170). |
| `App/AudioEditing.cpp`, `Presets.cpp`, `ProjectFiles.cpp`, `NoteFixing.cpp` | More of the Controller: audio commands, presets and A/B, file commands, Fix Note Timings and Volume (0085). |
| `App/LibraryView.*`, `LibraryScanner.*`, `PreviewPlayer.*`, `LibraryFolders.*` | The browser's Sounds tab: the list, the scan of the chosen folders on its own thread, previews made off the audio thread (stretched to the song, MIDI through Kalibre Synth) and handed over through `Swap`, Kalibre > Library Folders… (0094). |
| `App/RandomSongs.cpp` | The Random button's catalogue (plug-ins, Kalibre's own, the Sounds tab's sounds), its Samplers loaded, the song put in place (0101). |
| `App/AgentTools.*`, `McpServer.*` | What AI agents can do (the tools, on the message thread, each an undo step), and Kalibre listening for them on this Mac; `Kalibre --mcp`, the stdio bridge (0099). |
| `App/ToolPicker.*`, `ArrangeTools.cpp`, `PianoRollTools.cpp` | The toolbox at the pointer, its icons and pointers; what each tool does in the arrangement and the piano roll (0092); the piano roll's Run tool, runs drawn as a line with handles (0171). |
| `App/ReaperScripts.*` | The family's REAPER scripts that hand a JSFX its phrase (Midular's importer, MIDI Production Center's loaders), run unchanged with a `reaper` for this song (0093). |
| `App/NoteOptions.h` | Velocity, note chance, random velocity range and random timing: the menu shared by the piano roll, steps and drums (0061). |
| `App/CcLanes.*` | The CC lanes under the piano roll and notation (0060). |
| `App/SwipeWatch.*` | Sideways swipes over the rack, a plug-in's window included (the Mac's own watch; a plug-in apart's helper passes its own on); on Linux X's errors kept from ending Kalibre (0139). The rack's `PluginClip` (0058) went in 0199 layer 7: Kalibre's window cuts and shrinks a plug-in's window itself (`kf::ui::Hosted::cutTo`). |
| `App/NoteSplitterEditor.*` | The Note Splitter's panel: its outputs and their tracks (0083). |
| `App/PluginManagerView.*` | The Plug-in Manager and its window (0047); File As (0069); Take Pictures (0138). |
| `App/PluginPictures.*` | Plug-ins' pictures for the browser (0138): kept in Kalibre's library by maker and name, read from the screen (`PluginPicturesMac.mm`, `PluginPicturesWin.cpp`, `PluginPicturesLinux.cpp`), and `Taker`, which opens, photographs and closes each plug-in in turn. |
| `App/ArticulationManagerView.*` | The Articulation Manager and its window (0072). |
| `App/CrashReports.*` | The crash handler and its reports (0073); on Windows `CrashReportsWin.cpp` (0129); a run that ended unexpectedly noticed, and macOS's own report brought in (0140). |
| `App/BattlePass.*` | DAW Battle Pass (0111): its script, unchanged in `Engines/tools/daw-battle-pass/`, run as a Lua tool that's never a device, with `reaper` answered from the song; unseen until the timer is clicked seven times (`SecretClicks`). |
| `App/Keys.*`, `KeysPanel.*` | Every key as a named command the user can change (0045), in the Keys window. |
| `App/Theme.*` | Colours, sizes, the look (docs/COLOUR.md, docs/apple-hig-review.md); the themes, each a palette that sets every colour (0132). |
| `Tests/` | Core tests (no JUCE); `Tests/App/` engine and window tests. |
| `tools/RenderWindow.cpp` | Draws the window into PNGs on CI (0023). |
| `tools/export-chat.py` | Writes a session's transcript as the chat backup in `docs/sessions/`; a new part's title and description are its next two arguments, and a date after them keeps only what was said from that day on (a session over several days, backed up in parts). |
| `Engines/` | The family's engines, JSFX (with their imports and data) and ReaScripts (`tools/`, `scripts/`), copied from their repositories (`engines.json`, `VENDORED.md`), a few lines of them changed (its "edits", 0205), embedded in the app. `tools/update_engines.py` brings them up to date (docs/UPDATING-ENGINES.md). |
| `Scripts/` | Example scripts. |
| `Resources/` | The app icon: `Icon.svg`, and `Icon.png` drawn from it (0048); `linux/`, what Linux's download holds beside the program: `install.sh`, the `.desktop` entry, the icon and the `.kalibre` file type (0139). |
| `ThirdParty/` | Lua 5.4 (MIT), nlohmann/json (MIT), shine's licence (the LGPL its MP3 encoder follows, 0200), Instant Virtual Instrument's and ScaleView's source (GPL-3.0, 0067, 0093), and the libraries JUCE used to carry. The CLAP SDK, Signalsmith Stretch, minimp3, the ARA SDK, Ableton Link, ysfx (Apache-2.0, 0066) and Dear ImGui (MIT, 0068) are fetched by CMake. |

## How sound flows

    MIDI keyboard ─► Source ─► MIDI effects ─► instruments ─┐
    clips ─────────► Source ── audio clips ─────────────────┴► audio effects ─► Fader ─► folder or master ─┐
                                                                                  └─► Sends ─► returns    │
    FX tracks, one after another (0172): gate ─► their effects ─► fader ─► blend ─► master's effects ◄──┘
                                           └──── dry, and how much of the effect ──┘
    master ─► Cue track's effects and fader (live only, never exported, 0051) ─► out
       └─► a Summing track's recorder (0052)
    MIDI effects ─► Note Splitter ─► its outputs ─► other tracks' Sources, as MIDI played in (0083)

Which thread does what:

    the interface's own thread
      Engine::audioDeviceIOCallback ── the transport, the loop, clock and Link; a block that's too long, in parts (0248)
        └► OwnPlayer::play ── the MIDI that's come in (its Collector), the interface's channels
             └► ParallelGraph::playOwn ── every track, its plug-ins, folders, returns, master
                  ├─ the graph's worker threads: any node whose inputs are ready (0078),
                  │    and tracks nobody's touching, ahead of the block (0204)
                  └─ a plug-in apart: its helper program plays it, the graph waits for it doing other nodes (0192)
        └► hardware inserts' sends added, the last guard, then out to the interface
    the message thread (the window)
      edits ► Controller::apply ► Engine::sync ── new playback lists ──(Swap)──► each Source
      30 times a second ◄──(lists with one writer and one reader)── MIDI being recorded (0248), meters, what's touched
    a writing thread ◄──(the same kind of list)── each audio take, onto the disk as it's played (0220)

Nothing in the first two may allocate, lock or wait on the message thread; `Tests/App/TestEngine.cpp`'s "audio thread" tests count, from the first block.

Processing is 32-bit float; every ─┴► and ─┐ above, where signals meet, is
summed at 64 bits and rounded once (0081).

When the project changes, the controller calls `Engine::sync`: instances
still wanted are kept, new ones made, deactivated ones dropped; the graph is
rewired only when its shape changed; each Source gets new playback lists
through `Swap`. The audio callback moves the transport, works out where the
loop wraps inside the block, and runs the graph: its nodes on every
performance core, each as soon as what feeds it is done (0078).
The steps, each a function, are in `EngineSync.cpp` (0220).

Before an edit, undo or redo is made, the controller stores the settings of
the plug-ins that may have changed since they were last asked, not every
one's (`Controller::storeChangedStates`, `Engine::settingsMayDiffer`, 0220);
a save asks every one (`storeDeviceStates`). `Controller.cpp` is the edits and
choices; recording, files, whole tracks and automation are in
`ControllerRecording.cpp`, `ControllerFiles.cpp`, `ControllerTracks.cpp` and
`ControllerAutomation.cpp`.

## Rules that are easy to break

- **Words on screen that name a key or a place come from `ui::words()`**
  (0129): Option-click is Alt+click on Windows, the Finder is File Explorer,
  the Kalibre menu is File > Settings. Never write "Option", "Command",
  "Finder", "Return" or "this Mac" straight into a string.
- No JUCE in `Source/Core`.
- The audio thread doesn't allocate or lock: data arrives whole through `Swap`.
- What the message thread last gave a track's Source is `data.latest()`, not
  `peek()`: with no audio running (tests, a device not yet started) `peek`
  is older or empty. A modulator's base read from `peek` was wherever the
  last block pushed it (0148).
- A modulator lets go of what it moved when it's removed, switched off or
  printed: `Engine::sync` sets each control back to its base (0148).
- Kalibre's version (0234) is set in `CMakeLists.txt` (`KALIBRE_VERSION_NUMBER`)
  and nothing in the source names one: `KALIBRE_VERSION` ("1.1.0"), and
  `KALIBRE_VERSION_AND_BUILD` ("1.1.0 (Build 974)") where a copy must be told
  from every other. `KALIBRE_BUILD` is CI's run number, and the Mac's
  CFBundleVersion.
- A plug-in's settings can change without a word from it, so an edit that
  takes one away, copies or unloads it asks it first
  (`Controller::keepWhatGoes`, 0220).
- Nothing that isn't a number goes on past the device that made it: each
  plug-in's block is looked at in `TimedPlugin` and silenced (0220). Nor does
  anything 60 dB or more over full scale (`TimedPlugin::mostThatIsSound`, 0239).
- A device that holds plug-ins passes `reset` on to them, or one that broke
  inside it stays broken (0239).
- A file isn't written until its writer says so: `Writer::finish`,
  `audiofile::writeWhole` (0220).
- Where signals meet, they are added at 64 bits and rounded to float once
  (0081): the plan's mix points, a track's clips, the Container. Anything new
  that mixes does the same; a neutrality test (`TestNeutral.cpp`) says so.
- A bypassed plug-in is never called: `TimedPlugin` passes the sound on,
  delayed by its latency (0081). Its own bypass parameter isn't used. A
  switched-off one is stood in for by a `HeldDelay` as long (0086).
- A lane is read for the sound reaching what it moves (0096): the Source
  keeps where the song was (`spans`), and each fader, send and plug-in has
  an `automationDelay`, set by `Engine::lineUpAutomation` after every graph
  rebuild from the graph's own latency count. Anything new that reads a lane
  for a processor after the Source uses `ticksFor` with its delay.
- The loop wraps on the first sample at or after its end (0096), never by
  rounding down.
- A song replaced (Open, New, a template, a DAWproject, Random) calls
  `Engine::newSong` first: devices are numbered from 1 in every song, so an
  instance kept by its number played the next song with the last one's
  settings (0101).
- Automation is drawn sample by sample by the track's Source, which plays
  before everything it moves (0089). A plug-in's block is cut into pieces at
  its lanes' points by `TimedPlugin`; anything that adds automation reads the
  Source's ticks (`ticksFor`, with its delay), never once a block. Lanes
  are read on from where they were (`edit::valueAtTicks` with a hint the
  Data keeps, stage 2 layer 4); a plug-in's values only where its pieces
  start. A modulator is worked out in the same pieces, after the block's
  notes (`TrackSource::modulate`, 0228): one in time with the song from its
  place there (`modulation::valueAt`), never from when it was last run.
- At most 5000 tracks (`edit::maxTracks`, 0175), checked in `Controller::apply` (0088): a change that
  adds tracks some other way (a script, opening a file) checks too.
- A gesture is one `Controller::apply` (one undo step). A tool's drag that shows its change as it goes ends in `Controller::applyLive` (0092).
- In the arrangement with Select (0141): a clip moves by its name bar (`Arrange::nameBarHeight`); lower in a clip, or a lane's bottom half, a drag becomes the Range tool's range (`startRange`); a lane's top half, a box (`clipsInBox`). A press is a drag only once it has moved 3 points. A test that moves a clip drags its name bar.
- A clip dragged down out of the arrangement becomes a drag of its own (`clip:<id>`), and the lower zone goes back to what it showed before the press (the press opened the clip in the editor), so what it's dropped on is there (0152).
- A tool other than Select takes only the left click; right-clicks keep their menus, and Control-right-click is the toolbox's (0092).
- A track's devices stay MIDI effects, instruments, audio effects (`edit::normaliseChain`).
- A Clip Launcher track's launcher is fixed (`edit::isFixed`): `removeDevice` leaves it, `addDevice` takes only audio effects there (0152).
- A folder's tracks follow it in `Project::tracks` (`edit::moveTrack`).
- A plug-in's window is deleted before its instance: the engine keeps a removed node at least a second and a half, and deletes it (`Engine::letGoOfOld`) only once it holds the last reference (JUCE's graph and the plan have let go) and no window of it is open (0110). Never let JUCE's graph be the one to delete a plug-in.
- A plug-in's window in the rack is opened only once its panel is in a window on the screen (`DeviceRack::pluginsNeedAWindow`, on the Mac): a plug-in given a native view with no window set an impossible size and AppKit stopped Kalibre (0110).
- Anything drawn over the plug-ins' windows must be its own window or go through `ui::present`, which hides them meanwhile (those in their own windows too) and puts the question near the top, under the top bar (0110): on the Mac they're native views, drawn above everything Kalibre draws (0056).
- On the Mac nothing Kalibre draws clips a plug-in's window, and a `Viewport` doesn't either: a plug-in in the rack is cut and shrunk by Kalibre's own window (`kf::ui::Hosted::cutTo`, 0058; once JUCE's `PluginClip`).
- A window that closes is emptied and hidden, and handed to `editors::retire`, never deleted at once: macOS sends a scroll's glide to a freed window (0115).
- A device's window is opened and closed with `editors::open` and `editors::close` (0056). It's a `kal::DevicePanel` (0199 layer 7), which tells its device as it goes, so the device will open another; JUCE's hosting's own editors, left only in tests, need the plug-in told first (`editors::close`).
- Graph channels are set before connecting to them: a connection to a channel that doesn't exist yet is silently refused (that cost a render).
- Every colour comes from `Theme.h`; every word is 7:1, in every theme (0132). Read a theme colour when drawing, never keep a copy: a `setColour` on a component is set again in `lookAndFeelChanged`. Words on a track's colour go on `theme::underWords`. A device that draws with colours of its own (a JSFX, a Lua tool) has them turned into the theme's as they reach the screen, `theme::deviceColour` and `deviceColours` (0198): never draw its picture without them.
- The graph's ends take their channel count when it's prepared: prepare it before wiring a different number of outputs (a surround render was silent until it did).
- The wiring's key holds each device node's own number, so a device replaced under the same id is rewired.
- Thousands of tracks (0175): the arrangement makes and updates headers only for rows in sight, and draws only those; the mixer keeps its strips by track (made only for new ones) and updates and meters only those in sight, catching the rest up when scrolled to. Anything new that walks every track on each change or each frame does the same, and never searches the track list inside a loop over it (`Project::track` is a search).
- A DAWproject is read once, by `Controller::readDawProject` (0174), for Open (a new song) and File > Import… > DAWproject Tracks… (added with `presets::insert`, numbered afresh, returns its own, alias links and takes renumbered too).
- FX tracks (0172) are on the master bus: what goes to the master goes into the first FX track's `FxGate`, and the last one's `FxBlend` goes on to the master's entry. The blend gets the wet sound, the dry sound and the amount on separate inputs, so delay compensation lines them up; with no clip it passes the dry sound untouched (a test renders the mix with and without one, sample for sample). Nothing routes, sends or records into an FX track; its clips play nothing (`playback::compile`). The gate reads its clips for the sound passing, `automationDelay` late. An FX clip's own automation (0173) is the track's lanes inside it: `fxtracks::carryAutomation`, in `Controller::apply`, keeps a copy in each clip and puts it back where a moved or new clip lands; anything that changes FX clips outside `apply` calls it too.
- Loading as needed (0167): the engine is synced with `Controller::syncCopy()` when tracks are parked, a copy with their devices off; the song keeps them on. Anything that syncs goes through `syncEngine`, which stores the settings of what's about to be unloaded first.
- Half Time Record (0166) halves `project.tempo` outside the undo history while the take lasts; `finishRecording` puts it back (`endHalfTime`) before the take is applied, so no undo step holds the halved tempo.
- `main` is Kalibre's own (Main.cpp): with `--kalibre-scan` it's the scanner's helper and never starts the app. Test programs that scan do the same.
- A track's `devices` are its active version's; the others' wait in their versions under the same ids, as settings only: the engine makes instances for the playing version alone, keyed by (version, device) (0050, 0103). `Project::device` finds only the playing ones.
- Song versions (0103): the playing one is the `Project`; the other is `otherVersion`, its saved JSON. Their devices share numbers, so a change of `songId` makes the Controller call `Engine::newSong` before syncing. `Controller::storeDeviceStates` before anything that stores or switches.
- The engine's "no jump" position is `noJump` (-1e9), not -1: positions below zero are real (a count-in). With -1, live playback jumped back to -1 s every block.
- A note's chance, velocity range and timing are rolled on the audio thread as each note-on comes up (`playback::roll`); a late one waits in `TrackSource::waiting`, a fixed list, emptied on a jump or stop (0061).
- `ZoneTab`'s numbers are saved in workspaces: 3 (the clip launcher, taken out, 0098) isn't used again.
- A looped clip's content is its loop, from 0 (`patterns::windowOf`): editors write there, not from the offset. Loop Its Content (`edit::loopContent`) moves a MIDI clip's content to offset 0 first.
- The arrangement snaps with `arrangeSnap` (the top bar's Grid), the editors with `snapTick` (the lower zone's) (0070).
- A plug-in's role is `PluginManager::roleOf` (the user's filing, what the scan learned, then the description), never the static `roleFor` alone (0069).
- Nothing important along the bottom but the transport (0095, asked for): the message line stays at the top.
- Kalibre Sampler's slices are found on the audio thread from `candidates`, made when the sample loads: never call `transients` there (it allocates).
- A number shown with no decimals goes through `ui::number`: juce::String's own takes 0 decimals to mean all of them ("502.246 Hz", 0109).
- `paint` changes nothing it's drawn from: the knob panels cut their group boxes and the headings walked down a step each repaint (0109).
- The window (`MainWindow.h`) passes keys that reach it with nothing focused on to `MainView::keyPressed`: after a dialog closes, the shortcuts still work (0109).
- An export of the whole song ends at `Project::songEnd` (the bar after the last clip); `endTick` is the view's, at least 16 bars (0109).
- A message the engine sends itself (`MessageManager::callAsync`) carries `std::weak_ptr<bool> (aliveToken)` and does nothing once it's expired; the Controller clears every engine callback it set (`onDevicePluginChanged`, `onLearned`...) in its destructor. A message can arrive after either has gone: on the Mac a plug-in's "settings changed" arriving after its engine crashed the tests (0108).
- The crash handler may only use calls safe in a signal handler: no allocation, no JUCE (0073).
- DAW Battle Pass (0111): `bp_theory` and `bp_fx` are the family's, unchanged; its window, `bp_game`, `bp_loot` and `bp_watch` are Kalibre's versions in Kalibre's words (`standins` in engines.json, 0112), each saying so at its top, the rules untouched. What Kalibre needs from REAPER goes in `App/BattlePass.cpp`'s `reaper` or in `ImGuiLua.cpp`. Tests and renders never start it (`MainComponent::startBattlePass` is the app's), and set `BattlePass::resourceFolder` so nothing touches the real save.
- Audio Kalibre writes for itself goes through `audiofile::floatWav` (0079); audio brought in that isn't 32-bit float WAV is copied as one.
- Rendering one track (`Engine::renderTrack`, freeze and bounce, 0080) wires only it out; an offline plan leaves out what can't reach the output.
- The graph's nodes play on several threads at once (0078): a processor may not share state with another node unless it's marked `runsAlone`; anything per thread is `thread_local`. Rebuild the graph with `graph.rebuild()` on the message thread, so a plan is made.
- Tracks nobody's touching are played up to 43 ms ahead, by other threads (0204): a processor reads the time from `shared.now()`, never `shared.clock`; to hold every plug-in still, `graph.suspendProcessing`, not the callback lock.
- A JSFX's `get_host_placement` is its track's place in the song (from 0, -1 the master), set by `Engine::sync` after every change (0153); on the audio thread it's read from the JSFX running there (`thread_local`), never through a lock. JSFX that share `gmem` by name (Legato Creator's halves) meet only on one track, in its chain's order; across tracks each uses its own slot.
- Lua is compiled as C++ (0068): include its headers plainly, never inside `extern "C"`, or nothing links.
- The family's scripts in `Engines/` are copies: what Kalibre needs differently goes in its own stand-ins (`Engines/tools/sb_place.lua`, `mc_place.lua`, `gi_place.lua`) or the host, and a fix to a script goes to its repo first. The few lines Kalibre changes in its copies are written in `engines.json`'s "edits", or the next update loses them (0205).
- EEL2's names ignore case: `P_ST` and `p_st` are one variable (0093). `tools/update_engines.py` looks for two spellings in a JSFX.
- A new JSFX isn't run through `@serialize` until a song gives it a state, as in REAPER; ysfx's `file_avail` there is mended to count what's left (cmake/App.cmake).
- A thread that plays the graph, or a plug-in, sets `ScopedNoDenormals` (0142): JUCE's player doesn't, and very small numbers slow processing many times over.
- A `ParallelGraph` helper with nothing to do sleeps after 50 µs (`Plan::park`); anything that makes a node ready goes through `push`, which wakes it, and the block's last node wakes them all (0142). The audio thread never sleeps.
- A plug-in's state, B settings and ARA state are `SharedText` (0142): copies share them, so never change one in place; assign a new one. Hand it to JUCE with `.str()`.
- A plug-in is never deleted in the message that closed its window, anywhere, the picture-taker too (`pictures::Taker::letGo`, 2 s): on the Mac the window's last pieces are released when that message ends, and crashed when the plug-in had gone with them (0140).
- Kalibre's crash handler can be replaced by a plug-in's: `Running.txt` (`crash::markRunning`, `markQuit`) tells the next start a run ended unexpectedly, and `crash::bringInSystemReport` brings in macOS's report when Kalibre wrote none (0140).
- The browser's pictures are held only while shown: anything that changes the Plug-ins tab's rows calls `pictures::letGo` (0144).
- A plug-in's picture is read from the screen, never drawn by Kalibre (its window is a native view Kalibre doesn't draw): `pictures::grab`, with the window in front and the plug-in given time to draw (0138). The browser's list has rows of one height: a picture spans the rows after its plug-in, and anything that reads a row goes through the plug-in's own (`ownerOf`).
- On the Mac's disk names ignore case too: no two files may differ only by case (`Core/Toolbox.h` and `App/ToolPicker.h`, once `ToolBox.h`, 0092).
