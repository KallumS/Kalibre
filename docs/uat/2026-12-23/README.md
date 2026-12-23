# UAT, 23 December 2026: every device, every function, a whole song

Asked: a full UAT of every device in Kalibre and every function, and a full
song made with MIDI, audio and plug-ins, in the Kalibre the musician had
open: **Build 946** (all green on the three systems). Laid out as
[22 December's](../2026-12-22/README.md) so the two compare. Report first;
the musician chooses what's fixed. The Mac only.

Run by Claude on the musician's Mac, the musician away from it: no audio
interface and no MIDI keyboard ("couldn't try"). No crash, and no crash
report, in one Kalibre that was never quit.
Theme and text size were put back; the search box was cleared. Template,
the song of 16 December and "UAT 22 December" weren't opened.

The song: "UAT 23 December" (`~/Music/Kalibre/UAT 23 December`), 100 BPM, 24
bars, ten tracks (01): Drums (Superior Drummer 3, smartComp3), a loop
(RC-20), Bass (Serum 2, Saturn 2), Piano (Lounge Lizard, Fuse), Pad (Diva,
Pro-R 2, Swarm Reverb), Strings (SINE Player, Smooth Operator), Keys (Kontakt
8, Cluster Delay), Lead (Repro-1, Timeless 3, ValhallaVintageVerb), a vocal
(Pro-Q 4, Pro-C 3), a Hall return (ValhallaFutureVerb) with the lead and vocal
sent to it, Pro-L 2 on the master; sections, and its chords in the chord lane.
"UAT 23 December, devices" beside it holds every one of Kalibre's own devices.

## What was found, most important first

1. **A Kontakt track freezes Kalibre for about 10 seconds every time it's
   chosen** (9.4 s and 10.6 s), whichever lower tab is showing, and about 2
   more on leaving it. Only Kontakt: every other track took 0.15 to 0.6 s. To
   learn whether the plug-in *has* a window, Kalibre makes the whole window
   and throws it away, twice, then makes it a third time to show
   (`Instance::hasWindow`, `Vst3Host.cpp`). About 8 of the 10 seconds is that.
   The same thing once **froze Kalibre for 5 minutes**, adding Kontakt: the
   thrown-away window waited on macOS's "Desktop folder" question.
2. **Automation in Touch doesn't come back** (03). Let go of the fader and the
   last value holds to the song's end (the Bass went from −8 to +6 dB for
   good). The guide says letting go returns to the lane
   (`Controller::writeAutomation` writes no point back).
3. **Exporting every track plays the whole song once for each track**: about
   130 s for ten tracks, where the mix takes 13. A template's worth of tracks
   would take most of an hour or more.
4. **Kalibre works hard at rest**: an empty song 20.6% of a core (17% on 22
   December); 34 device tracks, stopped, 95 to 125%. Reese Basser,
   Reverberator and Waveshape Drawer cost about 12% each doing nothing.
   Kalibre's own devices never rest, by decision 0202.
5. **A knob turned on a device can't be undone**, so ⌘Z then undoes whatever
   came before it: a preset, say.
6. **A track with a send draws its fader, level and send knob on top of each
   other** in the mixer at the lower zone's usual height (02). Taller, it's
   right.
7. **"The Mix at −14 LUFS" in Several at Once isn't another file**: it turns
   up the WAV and MP3 that are ticked, so four ticks made three files and no
   plain mix (04). It also stops short of −14 when the peaks would pass −1 dB,
   and doesn't say so.
8. **The song says "Edited" as soon as it's opened**, three times in three.
   22 December's finding 5 again, by another cause, not yet known.
9. **A new song opens scrolled to where the last one was**: at bar 13, or with
   its only track out of sight (09).
10. **The Loudness panel's numbers don't belong together.** True peak is held
    until Reset, through exports and into the next song; Integrated starts
    again whenever tracks are added. A new empty song read −20.4 LUFS. Once
    the true peak read +27 dBTP; it couldn't be made to happen again, and was
    most likely held from the devices' wildest settings.
11. **Duplicate twice, and the second copy hides the first**: choosing the
    same clip again and duplicating it puts the new one exactly on the last.
12. **Scrolling sideways over the mixer moves the fader or pan** under the
    pointer.
13. **The song just saved was greyed out in the Open panel**, once (07). Open
    again, it could be chosen. The file was whole, and Kalibre's own rule
    would have allowed it, so it's probably the Mac's panel.

### Small things

- The Clip Launcher's grid is too short to read at the usual height (05).
- The sample editor doesn't show a clip that's Reversed from its menu
  backwards. (Its own Reverse button's work it does show.)
- A search that finds nothing leaves an empty list with no words.
- Names cut short in the browser: "By Ty…", "All Ite…", "Shuffl…", "MacBook…";
  Hardware Insert's "Out…", and its gain reads "0.0000000 dB".
- "−0.00" on the Sampler's Tune and the Container's pans.
- "Init" stays ticked in Factory Presets after the knobs have changed.
- X/Y Morph's Load Plug-in menu opens at the foot of the screen, three rows
  showing.
- Strips scrolled into view while stopped flash an old meter reading.
- Send To acts on one track when several are chosen.
- An unfreeze Kalibre does for itself takes a step in Undo.
- Final Cut XML is offered as "Song", not the song's name. A DAWproject leaves
  out the sections and typed chords.
- Two identical maps for the SINE violins in the Articulation Manager.
- File > Open can be chosen again behind the Open panel.
- An AI agent's list of plug-ins has Kalibre Sampler and Kalibre Synth twice.
- The playhead was at 2.4.240 after New, once.

### Worth asking the musician

- Drums and Steps show only what was drawn in them, so a drum part played or
  brought in looks empty there. The guide says so; is it what's wanted?
- The chord lane empties when its clips are muted or another track is soloed:
  it shows what's heard. Meant, but it surprises.

## Against 22 December

| 22 December's fault | Now |
| --- | --- |
| 1. Kontakt's window a black dot | mended: draws whole in the rack; but see finding 1 |
| 2. Crash on quitting after Kontakt | not tried: the musician's Kalibre wasn't to be quit |
| 3. MP3 1 dB loud | not measured again; the MP3 is whole, 320 kb/s, its title written in |
| 4. XO tiny | not tried |
| 5. "Edited" on opening | back, another cause (finding 8) |
| 6. An agent's Ogg export | not tried |
| 7. AUReverb2's mix | not tried |
| 8. Works hard at rest | no better: 20.6% empty (17%), finding 4 |

| Measured | 22 Dec | Now |
| --- | --- | --- |
| The song's mix | 8 bars, 21 tracks: 2.4 s | 24 bars, 10 tracks: 62.5 s of music in 12.5 s |
| The mix | | −19.8 LUFS, −3.4 dBTP before the Hall; peak −1.5 dB after; no bad samples |
| Playing | | 27 to 38% on the CPU meter, a moment's 100% on first playing |

## The list

Status: works / wrong / couldn't try / not tried. "Finding" is the list above.

### Starting

| # | What | 22 Dec | Now | Notes |
| --- | --- | --- | --- | --- |
| S1 | It opens and says its build | works | works | About: 946 |
| S2 | The menu bar | works | works, in part | every menu listed, most items used: below |
| S3 | The musician's own settings | works | works | |
| S4 | Songs from before | works | not tried | only this UAT's songs were opened; they came back the same, 3 times |

### A song with real plug-ins

| # | What | 22 Dec | Now | Notes |
| --- | --- | --- | --- | --- |
| P1 | Each sounds; its window opens | wrong for Kontakt and XO | works, but finding 1 | 21 plug-ins in the song. Superior Drummer took 71 s to load once, 69 of them waiting on macOS's question about removable volumes |
| P2 | Automation; saved and opened again | works | wrong in Touch | finding 2. Latch, Write and Trim not tried |
| P3 | Melodyne (ARA) | couldn't try | couldn't try | not on this Mac |
| P4 | AU, VST3 and CLAP | works | works | |
| P5 | A VST3's right-click menu | not tried | not tried | |
| P6 | Groups, bypass, sidechain, hardware insert, a plug-in apart | works, in part | works, in part | bypass; Hardware Insert's panel. The rest not tried |
| P7 | Kalibre's own devices; Instant Virtual Instrument | works | works | all 33 panels draw; ordinary and extreme settings exported, no bad samples; 55 devices removed and undone, the same, 0.08 s at most each; saved and opened, settings the same |
| P8 | The mix exported and measured | works, but MP3 | works | finding 7 for Several at Once |
| P9 | Transient Shuffler | works | works | |

### Every function

| What | Now | Notes |
| --- | --- | --- |
| Notes: choose all, transpose, humanise, quantise, context quantise, legato, double an octave, join, duplicate | works | each checked note by note; seven undos gave back the very same notes. Runs, Give the Chosen Notes To, Play Chords to Revoice not tried |
| Editors: Piano Roll, Drums, Steps, Euclidean, Notation | works | drawn in, and Random |
| Sample editor: Reverse, fades, Invert, Remove DC, Spectrum, Normalise, Strip Silence | works | the file on disk untouched |
| Clips: duplicate, alias, bounce in place, detect chords, split, glue, mute, draw, erase | works | finding 11; every one undone exactly |
| Tracks: track, folder, return, summing, launcher, FX, cue; freeze and unfreeze; the second song version | works | freezing by itself when the computer's busy works too |
| Sections, Chord and Tempo lanes | works | a section duplicated moves the song along. A tempo curve not drawn |
| Mixer, meters, sends, mute, solo, loop, click | works | findings 6, 10, 12 |
| Clip Launcher | works | in time (06) |
| Browser: Plug-ins, Patches, Sounds, Audio; dragging in | works | Presets has none saved to show |
| Export: WAV, MP3, MIDI, MusicXML, DAWproject, Final Cut | works | the DAWproject came back in with every track, plug-in, level and note |
| Collect, Archive, backups | works | the zip is whole. Opening a backup or autosave not tried |
| New Random Song | works | seven tracks of the musician's plug-ins, in time, no crash |
| Settings: Audio, Keys, Library Folders, Song Details, Articulation Manager, Studio | works | opened, drawn, closed with ⌘W |
| Themes, text size | works | three themes of eleven (08); 150%, 75% and back |
| Recording, a MIDI keyboard, Capture MIDI, clock, control surfaces | couldn't try | nothing plugged in; the Mac's microphone left alone, as it would record the room |
| Capture Audio, punch, ramp the tempo, MIDI learn, track presets, templates saved, workspaces, scripts from the menu, film, relink, Melodyne | not tried | |

### "To try on the Mac"

Seen on the way: themes on every device, the lit notes and samples, adding and
removing animations, Kontakt's and the plug-ins' windows in the rack. Items
that need an interface, a keyboard or VoiceOver are still the musician's.

## Pictures

- `01-the-song.jpg`: the song, opened again
- `02-a-send-squeezes-the-strip.jpg`: finding 6
- `03-touch-stays-where-it-was-left.jpg`: finding 2
- `04-several-at-once.jpg`: finding 7
- `05-launcher-grid-small.jpg`, `06-launcher-playing.jpg`
- `07-the-song-greyed-out.jpg`: finding 13
- `08-porcelain.jpg`
- `09-new-song-out-of-view.jpg`: finding 9
