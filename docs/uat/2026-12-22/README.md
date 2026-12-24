# UAT, 22 December 2026: the first Kalibre with no JUCE, under the GPL v3

Asked: the full UAT of the finished framework, the same list as
[16 December's](../2026-12-16/README.md) so the two compare row by row, then
the 27 things "To try on the Mac" at the end of
[`docs/sessions/2026-12-14-juce-gone.md`](../../sessions/2026-12-14-juce-gone.md).
Report first; the musician chooses what's fixed. The Mac only. Kalibre is
**Build 935** (all green on the three systems, run 50929024506, commit
e48eb819), Kalibre-macOS from GitHub Actions, run from a copy.

Run by Claude on the musician's Mac, the musician away from it: no audio
interface and no MIDI keyboard ("couldn't try"). Template.kalibre and the
song of 16 December were opened and left as they were (checked byte for
byte at the end).

The song made for it: "UAT 22 December" (`~/Music/Kalibre/UAT 22 December`),
100 BPM, 8 bars: Drums, Bass, Piano, Lead, Pad, Strings (SINE Player, Pro-R 2)
and Keys (Kontakt 8, Fuse Compressor), then 14 tracks holding Kalibre's own
and the family's devices, a film and its sound.

Then, asked the same day, every installed plug-in was opened one at a time:
[PLUG-INS.md](PLUG-INS.md).

## What was found, most important first

**1 to 7 were fixed the same day**, each from a test that failed first
("UAT 22 December: …"); 8 belongs to the speed work that comes next. What
each turned out to be is under it.

1. **Kontakt 8's window is a black dot**, 10 points by 10, in the rack (02)
   and in a window of its own; every time, and choosing another tab doesn't
   help. Kalibre also stops for several seconds the first time it's shown.
   Run apart, in a helper, Kontakt draws whole (03). Likely (not proved):
   its size is read before it's ready, and not read again for a plug-in that
   can be told the screen's scale (`Vst3Host.cpp`, `attach`). Not opened on
   16 December, so not known to be new.
   **Fixed**: its size was read before it was in the window, and the size it
   asks for as it's put there was missed; both are heard now, in the rack
   and in a window of its own. Tried with the real Kontakt.
2. **Kalibre crashes as it quits once Kontakt's panel has been shown**: 3
   times in 3, once with its song already closed. With Kontakt loaded but
   never shown it quit cleanly, 2 times in 2, and run apart, once. The
   reports are in Kontakt's own clean-up (`QApplication`, `kqueue_reactor`)
   as the program ends. No song was harmed; the next start says Kalibre quit
   unexpectedly.
   **Fixed**: a VST3 is meant to be told when the program that loaded it
   ends, and Kalibre never told any (JUCE's hosting did). Kontakt then
   cleaned up too late. Real Kontakt, its panel shown: ended cleanly 2
   times in 2, where it had crashed every time.
3. **MP3 exports are 1 dB louder than the song** (0.9 to 1.0 dB, the same
   all through), so a loud mix can distort. Otherwise the encoder is very
   good. LAME's own is at 0.0 dB. WAV, AIFF and FLAC are exact. Kalibre's
   encoder was made to write shine's bytes exactly (0200), so shine's
   exports were probably louder too.
   **Fixed**: exactly 9/8 too loud, one number in shine's sums. Now within
   0.01 dB at every rate and bitrate. Found on the way and fixed: a 32 kHz
   song exported at 192 kbps came out as a broken file (frames a byte
   short), shine's fault too. The encoder can still write shine's exact
   bytes when a test asks, so none of the kept answers changed.
4. **XO is drawn tiny in the corner of a black box in the rack** (04), every
   time it's first shown, run apart too. After another tab and back it fills
   its box, the tiny picture still stuck in the corner (05). Its own window
   is right. On 16 December this was seen only with JUCE's windows.
   **Fixed**: XO draws with the graphics card (OpenGL), at the size it's
   shrunk to, on a surface left full size. The surface is made the size
   it's shrunk to, and follows as the rack grows. Sharp, first time, with
   the real XO.
5. **A song can say "Edited" as soon as it's opened**, so quitting asks to
   save when nothing was changed. "UAT 22 December" did; Template and the
   song of 16 December didn't. A plug-in tells Kalibre it changed just after
   it loads (`onDevicePluginChanged`); which one isn't known yet.
   **Fixed**: not a plug-in after all. Kalibre Drums and Drum Pads read
   their samples again when the sound card runs at another rate than 48 kHz,
   and said their settings had changed.
6. **An AI agent asking for an Ogg or Opus export gets a WAV with the wrong
   ending**, and is told it worked (`export_mix`). Kalibre exports WAV, AIFF,
   FLAC and MP3 only; the musician's own Export window offers just those.
   **Fixed**: it's told Kalibre exports WAV, AIFF, FLAC or MP3, and
   nothing is written.
7. **AUReverb2's mix reads 50% when it's really 0.5%**, until it's moved or
   read again. Its sound is right. Apple's reverb says one starting value
   and uses another; Kalibre shows the one it says.
   **Fixed**: every Audio Unit's knobs are read from the unit as it opens.
   14 knobs of 5 Apple units had been wrong, not only this one.
8. **Kalibre works hard at rest**: 17% of a core with an empty song, 45%
   with the Lead's plug-ins, about a whole core with this song's 21 tracks
   and nothing playing. No one device accounts for it. For the speed work,
   next in the musician's order.

Seen, perhaps meant: while the Export or Import window is open, Kalibre's
own devices' panels in the rack go blank along with the plug-ins', and come
back after.

## Against 16 December

| 16 December's fault | Now |
| --- | --- |
| 1. Plug-ins blank in the rack | mended for all but Kontakt and XO (findings 1 and 4) |
| 2. Crash on quitting with Serum, Valhalla and Pro-Q 4 | mended; Kontakt's is another (finding 2) |
| 3. First launch silent | didn't happen: a fresh copy played at once |
| 4. XO's first load, 10 minutes | didn't happen: 3.9 s |
| 5. ⌘W in DAW Battle Pass | mended |
| 6. Audio tab over the browser's buttons | mended; its device names are still cut short ("MacBoo…") |
| 7. Tips staying | mended |
| 8. Automation menu an empty box | not seen |
| 9. Reason Rack's crash on quitting | not tried |

Template opened in 3.9 s (under 40 s then). The song of 16 December opened
in 3.3 s; its Drums, Piano, Lead and Pad measure as then to 0.1 dB. The
Bass is −21.9 LUFS where the table then says −20.4, measured before its
cutoff was automated.

## The list

Status: works / wrong / couldn't try / not tried. "Finding" is the list above.

### Starting

| # | What | 16 Dec | Now | Notes |
| --- | --- | --- | --- | --- |
| S1 | It opens and says its build | works | works | 935 |
| S2 | The menu bar | works | works | every menu |
| S3 | The musician's own settings | not tried | works | kept |
| S4 | Songs from before | works | works | Template (282 tracks); 16 December's, all devices back. One sound file missing: its film's, from a scratch folder since cleared; the message says so |

### A song with real plug-ins

| # | What | 16 Dec | Now | Notes |
| --- | --- | --- | --- | --- |
| P1 | Each sounds; its window opens at its size and resizes | wrong in the rack | wrong for Kontakt and XO | findings 1, 4. Drawn in the rack: Serum 2, Valhalla, SINE, Pro-R 2, Saturn 2, Pianoteq 9, Smooth Operator, Fuse, Pro-Q 4, AUDelay, AUReverb2. Pro-R 2's own window resizes; SINE's doesn't, as before. SINE and Kontakt had no patch loaded, so weren't heard |
| P2 | Automation; saved and opened again | works | works | Saturn 2's Drive followed its lane; lane, sidechain, group and film back after opening again |
| P3 | Melodyne (ARA) | not tried | couldn't try | not on this Mac |
| P4 | AU, VST3 and CLAP | works | works | no AUv3 tried |
| P5 | A VST3's right-click menu | not tried | not tried | |
| P6 | Groups, bypass, sidechain, MIDI between tracks, hardware insert, a plug-in apart | not tried | works, in part | a group mutes together; bypass is exact; the sidechain is chosen and kept, its effect on the sound not proved. **Apart** (all of them): Drums, Bass, Pad and the film's sound exact, Piano and Lead within their own run-to-run differences; Valhalla's helper made to crash: Kalibre went on, said so (09), and Load Again brought it back. MIDI between tracks not tried; hardware insert couldn't |
| P7 | Kalibre's own devices; Instant Virtual Instrument | works (devices) | works | 29 devices drawn in the rack; IVI in T6 |
| P8 | The mix exported and measured | works | works, but MP3 | mix 2.4 s; finding 3 |
| P9 | Transient Shuffler | wrong | works | drawn in the rack |

### Stage 6's "To try on the Mac"

| # | What | 16 Dec | Now | Notes |
| --- | --- | --- | --- | --- |
| T1 | Interface, a take, a MIDI keyboard, clock, a control surface | couldn't try | couldn't try | the MacBook's speakers played |
| T2 | Menus, a theme | works | works | clip, track, device, I/O; Porcelain and back (10) |
| T3 | Questions; panels stepping aside | works | works | rename by double-click; the save question |
| T4 | Open and Save panels | works | works | Import, Import Video, Export, Archive |
| T5 | Combo boxes | works | works | the sample rate list |
| T6 | Instant Virtual Instrument | not tried | works, in part | 06: Load Demo Sound, its keyboard, the zone map, Staccato. Not tried: Export SFZ…, its Text Size keys, playing from the computer's keys, a dropped sample |
| T8 | The Video tab | works | works | follows within 1 to 2 frames, jumps with the ruler (08). Offset not tried |

### The window's "To try on the Mac"

| # | What | 16 Dec | Now | Notes |
| --- | --- | --- | --- | --- |
| W1 | Settings windows | works | works | Keys and the Articulation Manager close with Esc, the Plug-in Manager and Library Folders with ⌘W. Studio not opened |
| W2–W6 | Arrangement drags, Clip Launcher, Sections tip, drum pads, Lua tools | not tried | not tried | a Lua script run by an agent works |
| W7 | DAW Battle Pass: ⌘W | wrong | works | |
| W8 | A plug-in out of the rack | works | works, but Kontakt | Pro-R 2, SINE, XO; ⌘W closes them |
| W9, W11, W13, W15, W17 | Take Pictures, the rack's scroll and drags, the toolbox, Studio's buttons | not tried | not tried | |
| W10 | VoiceOver | works, in part | works, in part | the Mac's list names the buttons; VoiceOver itself not turned on |
| W12 | A plug-in hides while a question is asked | works | works | |
| W14 | Themes, Text Size | works (themes) | works | 125% and back |
| W16 | Full screen, minimise | works | works (full screen) | minimise not tried |

### The audit's rows

| # | What | 16 Dec | Now | Notes |
| --- | --- | --- | --- | --- |
| A1 | Sync and control surfaces | couldn't try | couldn't try | |
| A2 | Sound files | works | works, but MP3 export | imports lined up: WAV, AIFF, FLAC, MP3, Opus. No Ogg Vorbis file tried. Finding 3 |
| A3 | Velocity drags in the piano roll | not tried | works | note drags and undo too |
| A4 | Move to Trash | works | not tried | |
| A5 | GitHub link, Show in Finder | works | not tried | |
| A6 | A plug-in's parameter groups | not tried | not tried | |

### New since then (the numbers of "To try on the Mac")

| # | What | Now | Notes |
| --- | --- | --- | --- |
| 9 | The Audio tab | works, in part | in place; choosing and testing an interface couldn't be tried |
| 10 | Shift-clicks | works, in part | Follow turns to Page; the two Randoms not tried |
| 11 | Copy and paste with other apps | not tried | |
| 12 | A plug-in apart's window stays in front | not tried | |
| 13 | X/Y Morph's and Multiband's windows a step along | not tried | both draw in the rack |
| 14 | Start and quit | works, in part | save asked, Cancel and Don't Save right; finding 2. Not tried: ⌘Q itself (its menu item was used), logging out, a song opened from the Finder while Kalibre is open |
| 15, 16 | VoiceOver to the list's end; long messages | not tried | |
| 17 | Themes change every view | works | |
| 18 | Drawing by the graphics card | not judged | no huge clip tried |
| 19, 20, 21 | ASWG tags, a program renamed apart, tabs in words | not tried | |
| 22 | MP3 export | wrong | finding 3 |
| 23 | Spectral warping's timing | not tried by hand | its tests pass |
| 24 | The look | works | 01 |
| 25 | The licence | works | GPL v3; "Affero" appears only in the GPL's own section 13 |
| 26 | Sound files and zips | works, in part | Archive's zip is whole, film included; Collect works. Ogg and Opus exports don't exist (finding 6). LV2: none on this Mac |
| 27 | Everything rewritten | as the findings say | |

## Pictures

- `01-opened-the-look.jpg`: Build 935 as it opens
- `02-kontakt-tiny.jpg`: finding 1; `03-kontakt-apart-draws.jpg`: run apart
- `04-xo-tiny.jpg`, `05-xo-after-another-tab.jpg`: finding 4
- `06-instant-virtual-instrument.jpg`: with its demo sound
- `07-saturn-automated.jpg`: the automation lane
- `08-film-follows.jpg`: the film while playing
- `09-a-plug-in-apart-stopped.jpg`: Valhalla's helper gone, Load Again
- `10-porcelain-and-the-mixer.jpg`: another theme
