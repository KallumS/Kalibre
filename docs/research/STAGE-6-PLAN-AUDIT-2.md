# Audit of the own-framework plan, part 2: after stage 6 (JUCE gone)

Read-only audit, 20 December 2026, on `claude/framework-stage-1-layer-7` at c16b01fa. I read only what is committed (`git show HEAD:`). Counts come from a copy of HEAD unpacked in a scratch folder (`python3 -B -I tools/juce_uses.py`). Nothing was built, run as a test, or edited. Repo paths are relative to "/Users/kal/Documents/Kalibre Share/Kalibre-git".

Sources: docs/research/OWN-FRAMEWORK.md, decisions 0191 to 0199 (0199's Progress list up to "Build 916"), docs/framework/*.md, docs/research/STAGE-6-PLAN-AUDIT.md (15 December), docs/uat/2026-12-16/README.md and docs/sessions/2026-12-14-juce-gone.md ("Left, in order").

Key:
- **done**: done, with evidence.
- **diff**: done, but differently from the plan.
- **deferred**: put off on purpose, and the place that says so is cited.
- **MISSING**: neither done nor put off anywhere.
- **doubtful**: the evidence points to a problem nobody has checked yet.

## Missing or doubtful, most important first

1. **No CI run has passed without JUCE yet.**
   - Build 916, the first run with no JUCE, failed on all three systems. Its fixes are in 0199's Progress ("Build 916…").
   - The next run, on 670465ad, was still in progress when I looked (`gh run list`: run 50686040382 in progress; 50679649810 failed).
   - CLAUDE.md:205 says "CI again until green".
   - Windows' kept scan answers are still to be re-keyed from that next run (0199 Progress, Build 916).
   - Until a run is green, "JUCE gone" isn't proved on Windows and Linux.
2. **On Windows, Kalibre probably no longer asks for sharp drawing on high-resolution screens (doubtful).**
   - Layer 7's piece 2 promised "Windows' resources (icon, version, the DPI manifest)" (0199, the layer 7 plan, piece 2).
   - Resources/Kalibre.rc.in has the icon and version but no manifest, and no `.manifest` file is in cmake or Resources.
   - Nothing in Source calls `SetProcessDpiAwareness*` (searched "awareness", "DpiAwareness", "PerMonitor").
   - JUCE switched it on itself while it was linked. Source/Engine/Vst3Host.cpp:1661 still relies on that: "JUCE's per-monitor DPI awareness, on by default and never turned off".
   - With nothing switching it on, Windows treats the program as not DPI-aware: blurry, stretched windows, and a plug-in's right-click menu placed wrongly. CI's 96-DPI runners can't show this, and no Windows machine has tried Kalibre.
3. **Stage 1's main promise is still off by default.** The promise is "Nothing a plug-in does takes Kalibre down".
   - `KALIBRE_PLUGINS_APART` still defaults to `"none"` (Source/Engine/PluginApart.cpp:203).
   - Per-plug-in "Run Apart" is still only "Later" (plugins-apart.md:336).
   - Small blocks are still slow apart (64 synths at 64 samples: 77% against 8%). "Ring early, collect late" is still "the next step" (plugins-apart.md:314-323).
   - docs/FEATURES.md:69 still says "Plug-in sandboxing | Not yet". No plan names a date. Unchanged since the first audit.
4. **JUCE's way back was deleted while many by-hand checks had never been done, and the pages now say they all were.**
   - The UAT on 16 December was Mac-only, run by Claude with the musician away (UAT README:4-12).
   - Not checked there: the interface, unplugging, the MIDI keyboard, sync and surfaces (T1, A1: "couldn't try"). Not tried: Melodyne, IVI, groups, sidechains and plug-ins apart (P3, P6, T6). Windows and Linux "aren't UATed".
   - Rows still "not yet checked" or "to check": alsa.md:83-84, alsamidi.md:74, jack.md:80, wasapi.md:89, winmidi.md:78, vst3-host.md:163-166, plugins.md:143-150, lv2-host.md:170, 179.
   - 0199 accepts this in writing ("the UAT has passed with Kalibre's own the default, which is this decision's rule", the layer 7 plan). But 54 framework pages now open their parity table with "Every row below was checked with JUCE's side asked live…", which contradicts those rows.
   - With JUCE gone, those rows can now only be checked by hand, against memory of how it was.
5. **Five promised measures were never taken.**
   - Stage 2: more tracks than JUCE before a dropout at 64 samples. coreaudio.md:96-97 still says "None yet… once it can be chosen by default". It has been the default since 14 December.
   - Stage 3: the clean build no slower. Only the 231 s baseline exists (0194:83).
   - Stage 4: song loading and waveform drawing faster. Only reader-level numbers exist.
   - Stage 0: the UAT songs measured; a benchmark that fails a slower build. The Benchmark steps are still `continue-on-error`: build.yml:136, 216, 381.
   - Stage 5a: frames a second have not been re-measured since the card's drawing moved into Kalibre's own window. Builds 905 to 909 drew in software only (gpu.md:9-12); gpu.md's speed row is from 13 December.
6. **Dead JUCE-era code is left in the app and engine (section 5).**
   - `uikf::Carriers` (Source/App/Uikf.h:254-293) and its ~20 call sites. Also `otherMenusForTests` (Uikf.cpp:71), `SettingsWindow::otherWindowForTests` (SettingsWindow.cpp:102-113), `PluginManager::juceToCompareForTests`/`juceAskedFor` (PluginManager.cpp:71, 931-943), `PluginApart::otherPlayedForTests` (PluginApart.cpp:193, 1065) and `apartwindow::Host::Other` (PluginApartWindow.cpp:341, 520-534).
   - Nothing sets any of them: no setter in Tests or tools since `Tests/App/JuceSide/` was deleted.
   - Comments still point to deleted files ("until piece 8", `UiJuce.h`, `JucePlayed.h`, `PluginPicturesJuce.cpp`).
7. **The licence notices have small gaps.**
   - Kalibre's own copies of ScaleView and Instant Virtual Instrument (GPL-3.0, built into the app, cmake/App.cmake:384-396) aren't named in Licences.txt (cmake/Licences.cmake:55 lists the other family devices).
   - Seven family engines with no licence file are still "asked of the musician" (0199 piece 3; session "Left, in order": "Ask the musician about the family engines with no licence file").
   - The ysfx notice says "Changed by Kalibre in two places" (Licences.cmake:50). App.cmake:168-224 makes three changes (0093, 0094, 0153). Apache-2.0 asks for changed files to be marked.
   - ThirdParty/README.md:3-4 points to `docs/THIRD-PARTY-NOTICES.md`, which doesn't exist.
   - 88 Source files say they follow JUCE's code (they "port" it or follow it "line for line", "step for step" or "rule for rule"). None carries JUCE's copyright line; JUCE is credited only once, in Resources/licences/README.txt:15-20. That's the owner's call, not a legal finding.
8. **Work promised "after the switch" or "for later" still has no home in any plan (section 4).**
   - From 0197: Wayland, AT-SPI, drawing straight into a Metal layer or a DXGI swap chain, and TSF.
   - From stage 2's plan (OWN-FRAMEWORK.md:226-229): ASIO, Windows MIDI Services and PipeWire.
   - Also: the graph rewiring only what changed (0193:85), shared helpers (0192:122-129), and per-plug-in Run Apart.
9. **Ogg tags with accents still read as "cafÃ©".** This was promised for layer 6: audio-files.md:308 still says "Deliberately mended once Kalibre's is the default (layer 6)". The code still reads them a byte per letter (Source/Framework/AudioCodecs.cpp:318, 469).
10. **Two of the musician's choices exist only in session notes and memory.**
    - "A new major version after stage 6" (old settings and songs needn't keep working): every session prompt says "write the choice into 0199" (e.g. docs/sessions/2026-12-19-step-11-prompt.md:21), but 0199 doesn't contain it.
    - The musician's after-stage-6 order (shine, the libraries left from JUCE, nlohmann/json, the DSP, OSC and video parts, then Stretch) is only in the session record's "Left, in order" and in memory.
11. **Many docs still describe JUCE as present (section 1, item 14).**
    - Worst: OWN-FRAMEWORK.md (unchanged since 14 December), framework/README.md (status cells, the aims row, "Proving parity" 3, 5 and 6), FEATURES.md:19 ("AU and VST3 through JUCE"), draw.md, gpu.md and ui.md's status.
    - 16 docs still give the path `Tests/App/JuceSide/…`, which was deleted.
    - Docs that disagree with the code or the UAT: graph.md:68 says a looped song "JUCE's graph plays it", while ParallelGraph.cpp:841 makes it silent. video.md:102 says following the playhead is "not yet tried by hand", while UAT T8 says it works.
12. **Smaller loose ends.**
    - A Python cache file is committed: `tools/__pycache__/juce_uses.cpython-314.pyc` (added in fc6cf60f, not ignored).
    - `tools/juce_uses.py --ui` still reports "102 JUCE's window side… in 21 files" where `--everything` says 0: the older modes count Kalibre's own names that are the same as JUCE's.
    - 0199's Progress list ends out of order: "Build 897's rerun" and "piece 5c, step 4 measured and planned" come after "Build 916".

---

## 1. The first audit's open items, now

| # (first audit) | Plain summary | Now | Evidence |
| --- | --- | --- | --- |
| 1 Plug-ins apart off | Still off by default, no plan | **MISSING** (unchanged) | PluginApart.cpp:203; plugins-apart.md:327-337; FEATURES.md:69 |
| 2 Defaults with rows not green; UAT before layer 7 | The UAT happened, then the way back was deleted with by-hand rows open | **diff**, accepted in 0199 | 0199 Progress, "The plan audited… the musician's choice: the UAT comes before layer 7"; docs/uat/2026-12-16/README.md:4-12, 114-166. The rows listed in item 4 above are still "not yet checked" |
| 2b The new-major-version choice only in memory | Still not in 0199 | **MISSING** | Only in the session prompts, e.g. 2026-12-19-step-11-prompt.md:21 ("write the choice into 0199") |
| 2c framework/README says JUCE goes "after a release…" | JUCE went after the UAT, with no release; README unchanged | **doc stale** | framework/README.md:27 and :151 ("JUCE's way removed a release later") |
| 3 CI no longer runs JUCE's way | Moot now: JUCE's answers are kept as files instead | **diff / done** | framework/README.md:152-163; Tests/App/References/; Builds 910 to 915 recorded them (0199 piece 9) |
| 3b The benchmark fails no build | Still records only | **MISSING** | build.yml:136, 216, 381 `continue-on-error`; benchmark.md:83-86 |
| 3c The CI "own way" comment | Still says the switches stay off by default | **stale** | build.yml:119-121 (and the same text at :200-202, :357-359) |
| 4 Removing the download breaks more than zlib | Everything JUCE carried is now in ThirdParty/ | **done** | 21f21e44; ThirdParty/README.md table; App.cmake:62-73, 428 (LV2 libraries as `KalibreLv2Libs`); ARA built by AraModel.cpp (0199 piece 9); ysfx's JUCE view no longer built (App.cmake:156-159, 225-226) |
| 5 Licences | Licences.txt made at configure time, shipped in all three packages and in About | **done**, with gaps (item 7 above) | cmake/Licences.cmake; App.cmake:273-274, 500-507; build.yml:151 (Linux), the Windows Package step's `Copy-Item … Licences.txt`; the Mac's app Resources via `MACOSX_PACKAGE_LOCATION`; Source/App/Menus.cpp:60-95 (Licences… button); README.md:283-286 |
| 6 Stage 5b's "after the switch" | Still homeless | **MISSING** | Only in 0197:69-73, 420-429 and ui.md:521. No later plan names them |
| 7 Layer 5's bridges, Image, Font, gfx.showmenu | All done in layer 7 piece 6 | **done** | Steps 7-11 (c5128105, 988204c2, 41f019be, ee2b9675). `--everything` at 0. GfxTool.cpp:272-274 is Kalibre's own menu. `LookAndFeel` in Theme.cpp is now Kalibre's own `theme::LookAndFeel`, a `kf::ui::Look` (0199 step 11) |
| 8 Stage 2's dropout measure | Never taken | **MISSING** | coreaudio.md:96-97; no bench row |
| 9 The UAT songs measured | Never | **MISSING** | OWN-FRAMEWORK.md:148-151 still "Still to do" |
| 10 Build time | Never re-taken | **MISSING** | only 0194:83 (231 s) |
| 11a The Ogg tag accents | Not mended | **MISSING** | AudioCodecs.cpp:318, 469; audio-files.md:308 |
| 11b A song-level loading measure | None | **MISSING** | reader-level only (audio-files.md, Measures) |
| 12 dsp.md's Windows FFT "4 results apart" | The page still says so | **stale / unaccepted** | dsp.md:99 ("on Windows 4 results apart (layer 3's CI run; where, printed by the test next run)") |
| 13a Windows' film | Media Foundation, Kalibre's own | **done** | db6665ae; Source/Framework/VideoWin.cpp; video.md:4-8 |
| 13b Following the playhead | The UAT says it works; the page says it's untried | **done, doc stale** | UAT README:141 (T8 works) against video.md:102. video.md:103 still says Windows' film is a "first run on CI (Build 900 or after)"; 0199's Build 902 notes show it ran |
| 14 Docs stale | Partly fixed | **partly** | CLAUDE.md is current to piece 9 (CLAUDE.md:94-206). README's licence line is fixed. The rest is below |

### C. Parity tables, rows still not green

Plain summary: the by-hand rows the first audit listed are still open, and the "to see on CI" rows were never updated from the runs that have happened since.

- Still "not yet checked" (by hand): alsa.md:83-84; alsamidi.md:74; jack.md:80; wasapi.md:89; winmidi.md:78; coremidi (sync and surfaces, UAT A1 "couldn't try").
- "To see on CI" or "first tried", never updated though Builds 899 to 916 ran there:
  - app-build.md:88 (Windows' icon and version)
  - app.md:125 (Linux's watched file)
  - files.md:150 (Move to Trash)
  - vst3-host.md:163 (Windows and Linux)
  - audio-files.md:340 (MP3 through Windows Media)
  - lv2-host.md:179
- Other open rows:
  - vst3-host.md:164 (AUv3 "not yet tested") and :166 (real plug-ins "to check")
  - plugins.md:143-150
  - lv2-host.md:170 (song position, "as JUCE's, untested")
  - audio-files.md:344 ("copied, not proved")
  - parameter.md:95 (groups "not yet")
  - programs.md:92 and url.md:65 (not tried by a test)
  - ui.md:854-855 (`ui.settingsWindow` and `ui.type` "not yet"; `ui.type` itself was removed in piece 8, step e, 0199)
- graph.md:72-76: three rows still say "passes (Mac)" only.
- ui.md still has no parity rows for layer 7's windows (main, settings, plug-in, pop-up). The parity table (ui.md:800-938) mentions only `ui.settingsWindow`.

### D. Docs that disagree with the code (examples, with lines)

- **OWN-FRAMEWORK.md**, last changed 4bb87d08, 14 December:
  - :168 "off unless `KALIBRE_OWN_HOSTING`"
  - :172 "Still open: Kalibre's own ARA hosting" (done in 0199 layer 4)
  - :213 "The switches stay off by default"
  - :240-241 "Layer 6 is moving the code…"
  - :297 "Kalibre no longer needs JUCE's licence", with no word that code following JUCE's is used under the AGPLv3 (README.txt:15-20 says so)
  - :40-45 licence cells still blank (VST3, ARA, Link, Signalsmith)
  - :50 shine "Replace in stage 4"
  - Stage 6 isn't marked done anywhere in it.
- **framework/README.md** (changed 20 December, still stale):
  - :27 "JUCE's the default… both ways on CI"
  - :41 plug-ins apart (fine), :55 parameter "shown to JUCE by `OwnProcessor`'s stand-ins; the devices move onto it next"
  - :60 "held for JUCE's graph"
  - :61 "not yet handed to the graph's nodes"
  - :62 "move in 5b and 5c"
  - :88 "JUCE's behind `KALIBRE_JUCE_AUDIO_FILES=on`"
  - :89 draw "JUCE's `Graphics` still makes the pixels, the graphics card next", with a `Tests/App/JuceSide/` path
  - :90 "`KALIBRE_SOFTWARE_DRAWING=on` for JUCE's alone"
  - :91 ui "JUCE's behind `KALIBRE_JUCE_WINDOWS=on`"
  - :96 graph "JUCE's graph still holds the nodes"
  - :92-95 four rows with no Status cell
  - :108-113 says the framework "may use JUCE while a part is half-way"
  - :143-151 "Both ways on CI" and "removed a release later"
  - :160-162 `KALIBRE_TESTS_ASK_JUCE` described as live
  - 13 framework files aren't named in README's Code cells: AudioMp3, AudioSource, AudioWriting, BluetoothMidiMac, Clipboard(Mac), NativeChild{Linux,Mac,Win}, Screens(Mac), Shape, Weak. AudioMp3 is on no page at all.
- **FEATURES.md**, last changed 16 December:
  - :19 "AU and VST3 through JUCE"
  - :69 sandboxing "Not yet", with no word of the switch
- **draw.md**:
  - :6-9 "JUCE's `Graphics` makes the pixels"
  - :13 a JuceSide path
  - :166 "None yet: `JuceCanvas` is the only drawer"
  - no "JUCE gone" note in its parity section
- **gpu.md**:15: "the tests' JUCE carrier's `CardDrawing` (`Tests/App/JuceSide/…`) shares its renderer until step e"; no "JUCE gone" note.
- **ui.md**:
  - :8-21 "half-way… Layer 2 has begun… carried on screen by JUCE's Component"
  - :30 a JuceSide path
  - :97, :212, :217 and :462 describe `KALIBRE_JUCE_WINDOWS=on` as live (in "What it does", not History)
- **device-manager.md**:132: "record again… while JUCE is still there"; the page has no Parity section.
- **Troubleshooting advice that can't be followed now**:
  - midi-collector.md:72 "Compare with `KALIBRE_JUCE_GRAPH=on`"
  - vst3-host.md:136 "The same plug-in with the switch off"
  - graph.md:68 "a loop… so JUCE's graph plays it" (the code: ParallelGraph.cpp:841 `if (shape.loop) { install (nullptr); return; }   // a loop: silence`)
  - plugins-apart.md:331-333 "unless a test asked for JUCE's to compare with"
  - plugins-apart.md:46 "off unless `KALIBRE_OWN_HOSTING`"
- **Pages naming the deleted `Tests/App/JuceSide/` as if present**: README, draw, drawn-menu, file-panel, files, gpu, parameter-attachment, text, threads, ui, video, xml-json (and CLAUDE.md:198, :202 as history, which is fine).
- **ThirdParty**:
  - ThirdParty/InstantVirtualInstrument/README.md:3-5 says "Kalibre compiles it into its app library". App.cmake:393-395 says it isn't built since piece 9.
  - ThirdParty/README.md:3-4 points to a missing notices file.
- **The session record's "Left, in order"** still has the item about Build 910 "…waits in a stash" (the deletion is committed, f100ec12).

### E. Licences (re-checked)

Plain summary: the notices file now exists and ships everywhere. Only the gaps in item 7 above remain. Everything else on the first audit's list is in Licences.cmake:31-56, including ARA's NOTICE, Bravura's OFL and Lua's text.

## 2. What was planned after the first audit

### Layer 6, the pieces still open on 15 December

| Piece | Promised | State | Evidence |
| --- | --- | --- | --- |
| 6's leftovers | Windows' film on Media Foundation; `UndoManager` | **done** | db6665ae (VideoWin.cpp). No JUCE `UndoManager` is left (`--everything` 0); the text box has its own undo (TextBox.h:188) |
| 7 | Text and files, folder by folder | **done** | 572156c9 (16 December); then step 11's text and files (0199) |

### Layer 7, pieces 1 to 9 (0199, "Layer 7 planned")

| Piece | Promised | State | Evidence |
| --- | --- | --- | --- |
| 1 | FLAC, Ogg, Vorbis, Opus, opusfile, zlib, the VST3 SDK, LV2's libraries, ARA found without JUCE, copied into ThirdParty/ with licence and version | **done** | 21f21e44; ThirdParty/README.md; App.cmake:62-73, 428; libopusenc added in piece 8 (ThirdParty/README.md table) |
| 2 | `KF_MAC` etc.; the app made by Kalibre's own CMake (bundle, Info.plist key for key, icon, signing; Windows' icon, version **and DPI manifest**; Linux's folder) | **done, one part MISSING** | 5c27433f; BuiltFor.h; App.cmake:488-530; Resources/Info.plist.in, Kalibre.rc.in, AppIcon.icns, Resources/linux. No DPI manifest, and nothing at run time either (item 2 above). Signing is CI's ad-hoc `codesign` (build.yml Mac Package step). No entitlements, "JUCE's file was empty" (app-build.md:26) |
| 3 | A notices file in the .dmg, .zip, .tar.gz and About; ARA's and ysfx's NOTICE; ysfx's changes marked; Bravura's OFL; JUCE credited; Kalibre's AGPLv3 and its source | **done, with gaps** | ca2ec822; see section 1, item 5, and item 7 above |
| 4 | The test VST3, AU, LV2 and ARA plug-ins on the formats' own interfaces, held to JUCE's made ones | **done** | 35c9fd56, 022abd27, e7c74f55, 3ec99451, 83b131e7; Tests/Plugin/Own/. The ARA plug-in's AU wasn't made again ("no test loads it", 0199 piece 4) |
| 5a | MIDI and sound types as kf's | **done** | 7ac92363 |
| 5b | Kalibre's own device manager and Audio tab; `KALIBRE_JUCE_DEVICES` gone | **done** | 4d5665e4, 508ca7ea, 130c4518 |
| 5c | The graph's nodes Kalibre's own; plug-ins only through Kalibre's hosts; `PluginViewEditor` gone; GRAPH, HOSTING, SCAN and AUDIO_FILES switches gone | **done / diff** | 2f828128 … 16bcc16e. `PluginViewEditor` survives as a name: it is now a Kalibre `DevicePanel` with no JUCE in it (Source/Engine/PluginViewEditor.h:27) |
| 6 | JUCE's windows, menus and panels gone; device panels and plug-in windows without JUCE; Image, Font and measuring; the look and the bridges gone; `gfx.showmenu`; JSFX's view; drag and drop and accessibility | **done** | 9d6e3018 … ee2b9675 (steps 1 to 11) |
| 7 | Kalibre's own app and loop on each system; the menu bar model; `MessageManager` gone | **done** | ee2b9675, b9de7937; Source/Framework/App*.cpp; app.md |
| 8 | The tests off JUCE, JUCE's answers kept; "each framework page records what was proved against JUCE before it went" | **done, mostly** | 107835ec, 4fc6a3e0 and others. 54 pages carry the "JUCE gone (… piece 9 …)" note. draw.md, gpu.md and device-manager.md don't have it (device-manager.md has no Parity section). On several pages the note contradicts the page's own open rows (item 4 above) |
| 9 | The fetch out; the last `JUCE_*` settings; the CI steps and docs naming `KALIBRE_JUCE_*`; README's licence line; `--everything` at 0; the recording run first | **done, with leftovers** | f100ec12. No JUCE in App.cmake's fetches (App.cmake:52-264). No `KALIBRE_JUCE_` in .github. README.md:283-286. `--everything` is 0 "in 0 files" (run on HEAD). Recording Builds 910 to 915 (0199 piece 9). Left: docs still naming the switches as live (section 1D); `JUCE_MSVC`/`JUCE_CDECL` still defined for the JUCE-modified codec sources (Source/Framework/codecs/CodecSettings.h:16-19, needed); CI not yet green (item 1 above) |

A note on "at 0": piece 9 also "taught" `--everything` to skip `/* */` comments, raw strings, kf's own names and other libraries' words (0199 piece 9). The zero is real for code, and a text search confirms it: there are no `#include <juce…>` lines, and the only `juce::` left in Source are in comments (AudioTools.h:5, Lv2Instance.cpp:2043, OwnMidi.h:63, PluginApartWire.h:14, 54, CoreMidi.h:43).

## 3. Each stage's measure (OWN-FRAMEWORK.md)

| Stage | Measure | Taken? | Where |
| --- | --- | --- | --- |
| 0 | The benchmark on songs it makes, kept by CI for every build | **yes** | tools/Bench.cpp; build.yml bench-* uploads |
| 0 | The UAT songs measured | **no** | OWN-FRAMEWORK.md:148-151 |
| 0 / plan | "A slower or different result fails the build" | **no** | build.yml:136, 216, 381; benchmark.md:83-86 |
| 1 | No Kalibre crash from crashing plug-ins | **yes, apart only** (apart is off by default) | TestApartPlugins.cpp; PluginApart.cpp:203 |
| 1 | Time per block "no more than a few percent higher" | **met at 512 samples, not at 64** | plugins-apart.md:268-269, 304-305, 319-323 |
| 2 | Cancellation tests bit for bit | **yes** | graph.md:72-79 (kept renders, "the Mac to the last bit, elsewhere within 1e-5", 0199 5c step 4 part 4) |
| 2 | More tracks than JUCE before a dropout at 64 samples | **no** | coreaudio.md:96-97 |
| 2 | A rebuild never heard | **yes (Mac)** | graph.md:75 |
| 3 | Build time | **no** (baseline only) | 0194:83 |
| 4 | Every test file read the same | **yes**, bar the Windows Media row | audio-files.md:332-346, :340 |
| 4 | Waveform drawing and song loading faster | **reader level only** | audio-files.md, Measures |
| 5a | Frames a second at 5,000 tracks | **yes on 13 December**; not re-taken in Kalibre's own window after piece 7/8 | gpu.md speed row; benchmark.md:89-99 says builds from before piece 8 step e "aren't comparable" |
| 5b | `ui.*` against JUCE | **partly**: `ui.settingsWindow` and `ui.type` "not yet" (ui.md:854-855), and `ui.type` has since been removed | 0199 piece 8 e |
| 6 | `--everything` going down to 0 | **yes** | scratch run on HEAD: 0 |

## 4. Promised "after stage 6", "after the switch" or "for later": is there a home?

| Item | Where promised | Home now |
| --- | --- | --- |
| Wayland windows; AT-SPI; drawing straight into Metal or DXGI; TSF | 0197:69-73, 420-429; ui.md:521 | **None** |
| ASIO, Windows MIDI Services, PipeWire (the plan's device list) | OWN-FRAMEWORK.md:226-229; 0193 "not in Kalibre's JUCE build" | **None** |
| The graph rewiring only what changed, and a plan that keeps its parts | 0193:85-86 | **None** |
| Shared helpers | 0192:122-129 ("an option for later") | **None** |
| Per-plug-in Run Apart; plug-ins apart by default; ring early, collect late | plugins-apart.md:314-337 | **None** (the page only) |
| LV2 and LADSPA by Kalibre's own | 0199 layer 4 ("after stage 6"), brought back the same day | **done** (layer 4) |
| JUCE's ways deleted, the graph's JUCE holders, `PluginViewEditor`'s JUCE shell, all "after the UAT" | 0199 layers 3 and 4 | **done** (layer 7, 5c and 6) |
| shine replaced | 0195:71-72 ("a choice for later"); OWN-FRAMEWORK.md:50 | The musician's after-stage-6 order, first; only in the session record's "Left, in order" and memory |
| The libraries left from JUCE (ThirdParty/codecs, zlib, the VST3 SDK, LV2) | — | The same order, second; same place |
| nlohmann/json | OWN-FRAMEWORK.md:49 ("Replace later, maybe") | The same order, third |
| Kalibre's own DSP, OSC and video parts (JUCE's ports) | — | The same order, fourth |
| Signalsmith Stretch, "only if it can be improved" | OWN-FRAMEWORK.md:45 | The same order, last |
| New major version (old settings and songs needn't work) | session prompts | **Not in 0199**, as the prompts asked |
| Ogg tag accents mended | 0195; audio-files.md:308 | **None** |
| Text input "by hand in the languages the musician uses" | 0197 layer 5 | **None** recorded |
| UAT leftovers: first launch silent, XO's slow first load, the untried rows | UAT README; session "Left, in order" | Session record only |
| The family engines with no licence file | 0199 piece 3 | Session record: "Ask the musician" |
| Kalibre Player following each layer (needs pieces 1, 2, 5, 7) | 0199 Consequences and the layer 7 plan | Not checkable in this repo |

## 5. Stale comments and dead branches left in code

Plain summary: the app and engine still carry hooks for a "JUCE half" in the tests. The JUCE half is gone, so nothing sets these hooks and the branches never run. Many comments still say "until piece 8" or point to files that were deleted.

**Hooks nothing sets** (I searched Tests and tools for every setter and found none):
- `uikf::Carriers`, Source/App/Uikf.h:254-293, and its header comment, Uikf.h:4-5: "what JUCE still carries (the tests' JUCE windows, until piece 8) is UiJuce.h's".
- Call sites of those carriers:
  - DeviceRack.cpp:179, 1394
  - KontaktDropMac.mm:112-118
  - MainView.cpp:245-248
  - MenusMac.mm:439 (`beforeMacMenuBar`, for JUCE's menu bar "where JUCE started")
  - PluginPictures.cpp:196
  - SwipeWatch.cpp:35-41
  - Theme.cpp:1032-1107
  - ToolPicker.cpp:375
  - TopBar.cpp:173
  - Uikf.cpp:44, 221, 342, 467-478, 746-759
  - PluginApartWindow.cpp:154-157, 190, 247
- `otherMenusForTests` (Uikf.h:118-124; Uikf.cpp:71, 115-140).
- `SettingsWindow::otherWindowForTests` (SettingsWindow.h:95-96; SettingsWindow.cpp:102-113).
- `PluginManager::juceToCompareForTests` and `juceAskedFor` (PluginManager.h:141-143; PluginManager.cpp:71, 931-943): always false now.
- `PluginApart::otherPlayedForTests` (PluginApart.h:98; PluginApart.cpp:193, 1064-1065; PluginApartPlayed.h:6-7 "Tests/App/JucePlayed.h, until piece 8").
- `apartwindow::Host::Other` (PluginApartWindow.cpp:341, 520-534; .h:52, 69).
- The hosts' `chosen()`/`choose()`, "JUCE's only when a test asks" (AuHost.mm:1620, Vst3Host.cpp:1714, LadspaHost.cpp:434, Lv2Instance.cpp:3293). The choice is still sent over the apart wire (PluginApart.cpp:1054-1058). The one test that still passes `false`, `apartNullsAgainstJuce` (Tests/App/TestOwnHosting.cpp:447-503), now only makes Kalibre's side, so its "JUCE's hosting" print branches are dead.

**Comments naming what's gone:**
- DeviceInstance.h:10-11, 136 ("until piece 8")
- DevicePanel.h:10 ("until step 5"), :77 (`editors::Carrier`)
- DeviceRack.h:48 ("until stage 6 (uikf::Foreign)")
- PluginWindow.cpp:14-15
- Window.h:191; Window.cpp:450
- Ui.h:621
- Core's AudioTools.h:5 ("hand it a juce::AudioBuffer")
- PluginApartWire.h:14, 54
- OwnMidi.h:63; CoreMidi.h:43
- Uikf.cpp:467 ("UiJuce.cpp"); Uikf.h:285 ("PluginPicturesJuce.cpp")
- AudioCodecs.cpp:6 and Zip.h:12 ("the copy JUCE carries", present tense)

**Tests still written against JUCE's presence** (harmless, but stale wording; 100 matching lines in all):
- Tests that set the removed switches to show they do nothing: TestJuceGone.cpp:40-59, 165, 235, 2017-2020, 3024-3056; TestDrawnMenus.cpp:494-519; TestOwnHosting.cpp:1189-1224; TestOwnLv2.cpp:660-700; TestOwnFilePanels.cpp:142, 160, 198.
- "While JUCE is here" in about 35 test files, e.g. References.h:140, 228, 278; KeptUi.h:191; MadeDevice.h:5-12; TestOwnLeftovers.cpp:233, 467, 912.

**Build and tools:**
- build.yml:119-121 (and :200-202, :357-359): "the switches stay off by default until this is green".
- `tools/__pycache__/juce_uses.cpython-314.pyc` is committed.
- tools/juce_uses.py:53 still names `KALIBRE_JUCE_AUDIO_FILES`, and its `--ui`, `--audio` and stage-3 modes count Kalibre's own same-named types (the `--ui` total is 102).
- tools/nojuce.py ("checks a file builds without JUCE", CLAUDE.md:186) has nothing left to check.

No Source file includes a JUCE header, and no CI step sets a `KALIBRE_JUCE_*` switch.
