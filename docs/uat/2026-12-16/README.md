# UAT, 16 December 2026: stage 6 ("JUCE gone", 0199), before layer 7

Asked: the full UAT of stage 6, layers 1 to 6, before layer 7 takes JUCE's
download and every `KALIBRE_JUCE_*` switch back out. The Mac only (the
musician's choice: Windows and Linux aren't UATed). Kalibre is **Build 892**
(layer 6's CI run, all green on the three systems, run 49725642344, commit
69f2469), Kalibre-macOS from GitHub Actions, run from a copy (892.0.0).

Run by Claude on the musician's Mac, the musician away from it: no audio
interface and no MIDI keyboard there (their hands' rows are "couldn't
try"), their settings free to be overwritten. The template opened in it
was backed up first and left as it was (checked byte for byte).

The song made for it: "UAT 16 December" (`~/Music/Kalibre`), A minor,
100 BPM, 8 bars looped, Am F C G twice, built through MCP: Drums (XO and
Transient Shuffler), Bass (Kalibre Synth), Piano (Pianoteq 9), Lead
(Serum 2, ValhallaSupermassive, Pro-Q 4 as CLAP), Pad (Kalibre Synth,
AUDelay, AUReverb2); later a film and its sound, and an automation lane.

## What was found, most important first: to fix before layer 7

1. **Plug-ins' panels are blank in the rack** with Kalibre's own windows
   (the default). XO, Transient Shuffler, AUReverb2, Serum 2, Valhalla,
   SINE, at times even Kalibre Synth: an empty box under the panel's
   buttons (01). Taken out of the rack (⧉), the plug-in's own window draws
   (03, 06); put back, that one then draws in the rack, the others beside
   it still blank (04). Once Kalibre Synth drew after the Finder had been
   in front, then blank again. **Back:** `KALIBRE_JUCE_WINDOWS=on` draws
   them (02), though XO's is drawn tiny in a corner of a black box. While
   it happens the main thread is busy in `PluginViewEditor`'s size lambda.
2. **Kalibre crashes when it quits with a plug-in's panel in the rack**
   (the Lead track chosen: Serum 2 and Valhalla), 3 times in 3: by the
   Quit Kalibre menu with Kalibre's own windows, and quit from outside
   with JUCE's. With only Kalibre Synth or nothing in the rack it quits
   cleanly (3 times). The report: `EXC_BAD_ACCESS` in `objc_release`, as
   the autorelease pool is emptied after the Mac's "about to quit" notice
   (`NSApplication terminate:`), with Kalibre's shutdown already begun (its
   5-second safety thread running): something Kalibre's shutdown frees is
   released again by the Mac. **Back:** no, JUCE's windows crash too.
3. **The first launch played no sound**: own devices, the play button lit,
   the playhead stuck at 0.4.958, CPU 0%, and no CoreAudio thread at all
   (`sample`) (07). Quit and opened again it played, with JUCE's devices and
   then with Kalibre's own. Seen once; perhaps the Mac's first-time
   microphone question for a new copy (its log said nothing). A first
   launch of a fresh copy should be tried again.
4. **XO's first load took over 10 minutes** (the agent's `create_track`
   waited, and the Bass behind it). Once, on the copy's first launch; later
   opens of the song took under 45 seconds.
5. **DAW Battle Pass: ⌘W doesn't close it**, though its window has the
   keys (the window's session record says ⌘W closes it; Esc skipping a
   celebration, not the window, is right). The red button closes it.
   Likely the game's view takes every key, so ⌘W never reaches the
   window's `keysLeft` (`SettingsWindow.cpp`).
6. **The browser's Audio tab drew over the browser's own buttons**: its
   rows shifted up, "Output" on top of Sounds and Audio, "Use Every Core"
   over the Input row (05), so a click meant for the sample rate ticked the
   Vienna Instruments MIDI input (unticked again). Both times it was
   opened with Kalibre's own windows (05, 07). **Back:** with
   `KALIBRE_JUCE_WINDOWS=on` it was drawn in place. The device names are
   cut short there too ("MacBoo…").
7. **Tips stay on screen** after the pointer has gone, above other windows
   and the Save panel ("The audio interface…", "Play Chords"), until the
   pointer moves again.
8. **The Automation menu drew as an empty box** twice, right after its
   words changed (Automate Band 24 Spectral Tilt became Automate Cutoff
   when an agent moved the control) while it was open. The menu held its
   items (the Mac's accessibility list had them); the next time it drew.
9. Build 890 crashed on quit on 15 December, 22:50, inside the Reason
   Rack Plugin's own clean-up as the app exited (`__cxa_finalize`). Not
   seen with Build 892; possibly the plug-in's own fault.

## Fixed the same day

Each from a test that failed first (`Tests/App/TestUatMac.mm`, and tests
named "UAT 16 December" in `TestWindow.cpp`, `TestOwnHosting.cpp`,
`TestBattlePass.cpp` and the framework's `TestWindow.cpp`), then tried in
a local build of the fixes with this song (08, 09):

1. **Rack panels**: drawn (08). Two causes: the window placed a JUCE part
   at an older place (0×0, hidden) when placing it laid the window out
   again; and a plug-in's view was told it was first placed before it was
   in a window, so the plug-in was never attached (black).
2. **The quit crash**: not the panel but **Pro-Q 4**, the Lead track's
   third device (a CLAP): the crash's address was in Pro-Q 4's file, which
   Kalibre unloaded with its last plug-in while the Mac still held
   something of it. A CLAP's file now stays loaded until Kalibre ends, as
   a VST3's does. Build 892's copy crashed 2 times in 2 on quitting the
   song; the fixed build quit cleanly 2 times in 2.
5. **⌘W closes Battle Pass** after Not Now too: Command keys go to the
   window unless the game is being typed in.
6. **The Audio tab** sits under the browser's buttons (08): a JUCE part
   placed by its own calls is put there.
7. **Tips** go when the pointer is over another window, a panel or a
   plug-in's own view (09: shown; gone on moving onto Valhalla).
8. **An open menu bar menu** whose words change keeps its items and shows
   the new words (the Mac's accessibility asks for it again while open).
   Not reproduced by hand; its test does what the Mac did.

Left: 3 (the first launch's silence) and 4 (XO's 10 minutes), each seen
once, to try again on a fresh copy of the next CI build; 9 was the
plug-in's own.

## The list

Status: works / wrong / couldn't try / not tried. "Back" is whether the
switch to JUCE's way makes a wrong one right.

### Starting

| # | What | Status | Notes |
| --- | --- | --- | --- |
| S1 | Build 892 opens; it says 892 | works | 892.0.0 |
| S2 | The menu bar: Kalibre, File, Edit, Track, Transport, Automation, View, Scripts, Help | works | all of them, after the Apple menu; Build 890's held only Kalibre |
| S3 | The musician's own settings still there | not tried | the musician said they may be overwritten |
| S4 | The musician's songs from before open as they were | works | Template.kalibre (9 December): 282 tracks, 262 SINE Players, folders, open in under 40 s; left unchanged |

### A song with real plug-ins

| # | What | Status | Notes |
| --- | --- | --- | --- |
| P1 | Each sounds; its window opens at its size and resizes | wrong in the rack, works in its own window | all sound (the export). Blank in the rack (fix 1). Serum's and SINE's own windows draw at their size; SINE didn't resize from its corner (it may be fixed). Kontakt, Pianoteq's and Pro-Q's windows not opened |
| P2 | Knobs move with automation; saved and opened again as left | works | Automate Cutoff: a lane, three clicks three points; playing, the cutoff went 210, 674, 1720, 3705, 2635, 879, 211 Hz; saved, reopened: lane, points, film back |
| P3 | Melodyne (ARA) | not tried | |
| P4 | AU and VST3 both | works | AUDelay, AUReverb2 (AU), Serum, Valhalla (VST3), Pro-Q (CLAP), all heard in the export. No AUv3 tried |
| P5 | A VST3's right-click menu (Kalibre's own hosting) | not tried | own hosting is off by default |
| P6 | Groups, bypass, sidechain, MIDI between tracks, hardware insert, a plug-in apart | not tried | |
| P7 | Kalibre's own devices; Instant Virtual Instrument | works (devices) | Kalibre Synth sounds and follows automation; IVI not tried |
| P8 | The mix exported and measured | works | mix 1.7 s, each track 8.4 s; mix −9.2 LUFS (the Pad is loud: the song's fault); tracks −20.9, −20.4, −19.6, −16.4, −11.3 LUFS; the mix without the Lead equals the tracks' sum (132 steps RMS, the Piano's own randomness); Drums, Bass, Pad identical run to run |
| P9 | Transient Shuffler: window open while playing | wrong | its panel is blank in the rack (fix 1); it plays |

### Stage 6's "To try on the Mac"

| # | What | Status | Notes |
| --- | --- | --- | --- |
| T1 | The interface, a take, unplugging, a MIDI keyboard, MIDI clock, a control surface | couldn't try | not at the Mac; the MacBook's own speakers played (after fix 3) |
| T2 | Menus: right-clicks, the menu bar's menus, a theme | works | a clip's menu and its Transpose submenu; Reverse, and ⌘Z "Undid Reverse"; File, Track, View, Help, Automation (fix 8); Porcelain and back |
| T3 | Questions: rename; plug-in panels stepping aside | works | Rename the Chosen Tracks…: the name chosen, typed over, Return; "Save the changes?" with SINE's panel stepping aside |
| T4 | Open and Save panels | works | Open (only songs choosable), Save As, Import… (a film), Add Folder… |
| T5 | Combo boxes | works | the sample rate list as wide as its box, 44100 Hz ticked |
| T6 | Instant Virtual Instrument | not tried | |
| T8 | The Video tab | works | a test film with a running clock: 3 at 3 s playing, 5 after a jump to 5.4 s; its sound on its own track. Offset not tried |

### The window's "To try on the Mac"

| # | What | Status | Notes |
| --- | --- | --- | --- |
| W1 | Studio, Keys, Plug-in Manager, Library Folders, Articulation Manager | works | each its own window; Plug-in Manager (417 plug-ins) and Keys close with Esc, Library Folders with ⌘W; Look Again found a new file (51, as `find` counts). Articulation Manager not opened |
| W2–W6 | Arrangement drags, Clip Launcher, Sections tip, drum pads, Lua tools | not tried | |
| W7 | DAW Battle Pass: ⌘W, Esc | wrong | seven clicks open it; Esc skips a celebration (right); ⌘W doesn't close it (fix 5) |
| W8 | A plug-in out of the rack | works | Serum, SINE; ⌘W closes them |
| W9, W11, W13, W15, W17 | Take Pictures, the rack's scroll and drags, the toolbox, Studio's buttons | not tried | |
| W10 | VoiceOver in the main window | works, in part | the Mac's accessibility list names the buttons and tabs, and pressed the save question's Don't Save |
| W12 | A plug-in hides while "Save the changes?" is asked | works | SINE in the rack stepped aside |
| W14 | Themes, Text Size | works (themes) | |
| W16 | Full screen, minimise | works | in and out of full screen with the green button; minimised and back |

### The audit's rows checkable only by hand

| # | What | Status | Notes |
| --- | --- | --- | --- |
| A1 | coremidi: sync and control surfaces | couldn't try | |
| A2 | audio-files: MP3, FLAC, Ogg and the rest | works | five imports, exported: FLAC and AIFF identical to the source (−124 dB, the dither); MP3 −60 dB (the format), lined up to the sample; Ogg and M4A as ffmpeg reads them (−120 dB, −66 dB) |
| A3 | ui: velocity drags in the piano roll | not tried | |
| A4 | files: Move to Trash | works | a preset's Delete… says it goes to the Trash; it left its folder |
| A5 | url and programs: Help > Kalibre on GitHub, Show in Finder | works | Safari opened; the Finder came up |
| A6 | parameter: a plug-in's groups (P6) | not tried | |

Also working: MCP (File > Studio > AI Agents…), which built the whole song;
Save, and "Save the changes?"; Library Folders' Add Folder… with the Mac's
own folder panel. Not a fault: Audio and MIDI Settings… (⌘,) shows the
browser's Audio tab, as the user guide says.

## Pictures

- `01-rack-blank-own-windows.jpg`: fix 1, the rack with Kalibre's own windows
- `02-rack-with-juce-windows.jpg`: the same with `KALIBRE_JUCE_WINDOWS=on`
- `03-serum-own-window.jpg`, `06-sine-own-window.jpg`: out of the rack, drawn
- `04-serum-back-valhalla-blank.jpg`: Serum back in the rack, Valhalla still blank
- `05-audio-tab-over-the-browser-buttons.jpg`: fix 6
- `07-first-launch-stuck-and-audio-tab.jpg`: fix 3, the first launch
  playing with the playhead stuck at 0.4.958 and CPU 0%, and fix 6 again
- `08-fixed-rack-drawn-audio-tab-placed.jpg`: the fixes' local build:
  Serum 2 and Valhalla drawn in the rack, the Audio tab under the buttons
- `09-fixed-tip-shown.jpg`: a tip shown in the fixes' local build
