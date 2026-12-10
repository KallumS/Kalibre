# UAT, 9 December 2026: the ideas from the orchestral DAW

Asked: make a mock song in the latest Kalibre using the new features
(decisions 0157-0168). Kalibre (a Debug build of this branch) ran on a
virtual screen with JACK's dummy sound card, driven by mouse and keys
(`xdotool`) and, where the musician would use one, an AI agent through MCP;
pictures taken as it went; the exports were measured. What was fixed:
[decision 0169](../../decisions/0169-what-the-orchestral-ideas-uat-found.md).

The song, *Harmony Lane*: D minor, 84 BPM, 8 bars looped, every track
Kalibre Synth. [The mix as exported](uat-song-mix.mp3): −13.4 LUFS, peaks
−0.5 dBFS.

| Track | What's on it |
| --- | --- |
| **Flute** (Woodwinds) | A run in bar 4, A3 to D5 through the song's scale following the chords (over A7: A C♯ E G, then the D), and the tune's second half an octave up. |
| **Horn 1, Horn 2** (Brass) | A held pad in bars 5-8, doubled an octave down; then copied. |
| **Violins 1** (Strings) | The tune, with a CC1 swell, pp < ff > pp. |
| **Violas** (Strings) | Root-position triads, then smoothly voice-led. |
| **Celli** (Strings) | The bass, moved up an octave into a cello's range. |
| **Lead** | Kalibre Synth, nothing to play: it waits unloaded. |
| **Hall** | A return with Reverberator; every instrument sends to it. |

Chords typed on the harmony lane: Dm, Bb, F/A, A7, Dm, Gm, Bb, A7.

## Pictures

| | |
| --- | --- |
| [01](01-remember-library-settings.png) | Track > Library Settings > Remember This Library's Settings…: −40 ms for "Kalibre Synth" |
| [02](02-template-built-by-the-agent.png) | An agent's `build_template`: six tracks, sends to Hall, out of score order; −40 ms on every instrument, from the library settings |
| [03](03-tidied-by-name.png) | Track > Tidy by Name: Woodwinds, Brass, Strings, each a folder, in score order; Lead and Hall left be |
| [04](04-typing-a-chord.png), [05](05-chords-typed.png) | Double-clicking the chord lane, typing F/A; all eight chords, outlined as typed |
| [06](06-harmony-lane-menu-violas-below-their-range.png) | The harmony lane's menu; the Violas' piano roll dims the keys below their C2, and some chord notes sit there |
| [07](07-smooth-voice-leading.png) | Revoice the Notes in the Loop Range > Smooth the Voice Leading: "Revoiced 6 chords", none left below range |
| [08](08-celli-below-their-range.png) | The bass, four notes under a cello's C1, its keys dimmed (Edit > Transpose > Up 12 then) |
| [09](09-violas-chord-tones-by-pitch.png) | View > Chord Tones on Notes and Note Colours > By Pitch: R, b3, 5 on Dm; R, 3, 5 on Bb; F/A's A as 3; A7's C♯ as 3 |
| [10](10-add-a-run-following-the-chords.png), [11](11-the-run-over-a7.png) | Edit > Runs > Add a Run…; seven notes A3 to D5 over A7 |
| [12](12-who-doubles-the-tune.png) | Pointing at the violins' A in bar 5: Flute, Horn and Violas outlined, "Doubled by Flute, Horn, Violas in octaves" |
| [13](13-carry-on-in-the-same-combination.png) | Track > Carry On in the Same Combination: those four armed for MIDI |
| [14](14-recording-at-half-speed.png) | Transport > Record at Half Speed: Tempo 42 while recording, 84 again after |
| [15](15-cc1-as-dynamics.png) | A swell drawn in the CC1 lane, Show as Dynamics: pp, ff, pp and hairpins |
| [16](16-stems-that-add-up.png), [17](17-the-export-queue.png) | File > Export Queue…: the mix, the score, stems that add up, a game loop |
| [18](18-horns-in-octaves.png) | Edit > Double an Octave Down on the horn's pad |
| [19](19-rename-the-chosen-tracks.png) | Horn and its copy Horn 2, renamed together: Horn 1, Horn 2 |
| [20](20-save-a-track-preset.png), [21](21-preset-loaded-into-a-new-song.png) | The Strings folder saved as a track preset, and loaded into a new song: folder, three tracks at −40 ms, the Hall |
| [22](22-playing.png) | Playing: the harmony lane lights each chord as it sounds |
| [23](23-lead-waits-unloaded.png) | Load Instruments Only When Needed: "Unloaded until chosen" under the Lead (after the fixes) |
| [24](24-the-queue-done.png) | The queue done, its clipping warning kept (after the fixes; the master was then turned down 3 dB) |

## What the exports measured

- **Stems that add up**: within the song, the stems and The Rest added
  together are the 24-bit mix to its rounding (2e-7). After the song's end
  they differ by −73 dB: the mix was made with Record the Tail, the stems
  with a fixed tail.
- **The game loop**: 8 bars exactly (22.857 s), loop points 0 to its last
  sample, equal to the range plus its tail folded round (to 24-bit
  rounding); the jump from its last sample to its first (0.011) is no
  bigger than an ordinary step (0.009).
- **The score**: six parts; the violins' swell as pp, crescendo, ff,
  diminuendo, pp.

## What was used

Track > Library Settings (Remember), Track Delay…; an AI agent's
`build_template`, `add_notes`, `set_tempo`, `set_loop`, `run_script` (the
key), `update_track` (mixing); Track > Tidy by Name; the harmony lane
(double-click, type, right-click, revoice); the piano roll; playable
ranges; Edit > Transpose; View > Chord Tones on Notes and Note Colours;
Edit > Runs > Add a Run…; pointing at a note; Track > Carry On in the Same
Combination; Transport > Record at Half Speed; the CC1 lane drawn, Show as
Dynamics; File > Export Queue…; Track > Load Instruments Only When Needed;
File > Track Presets (save, load into a new song); Edit > Double an Octave
Down, Remove Duplicate Notes; Track > Duplicate Several Times…, Rename the
Chosen Tracks…; Undo; Save, Open; Play on JACK.

Not tried: **Quick Sample Record** and a take of **Half Time Record**
need notes played in; this computer has no MIDI at all, and no tool can
play notes in (their tests do). **Freeze Tracks When the Computer Is
Busy** needs a busy computer.

## Every finding

**Fixed** (decision 0169), each with a test that failed first:

| # | Found | Done |
| --- | --- | --- |
| 1 | Settings kept between songs (note colours, chord tones, loading as needed, and the older transient sensitivity and activity log) weren't read back when Kalibre started: the file was read through a pointer into a temporary already gone. | The parsed file is kept while it's read. |
| 2 | The export queue's last message ("Did every export…") covered the mix's warning that it clipped by 2.5 dB. | What an export warns of is kept in the queue's last message. |
| 3 | The queue's notation took only the tracks chosen at the time (Carry On had chosen four): the Celli were missing. | The queue's notation is every track with notes. |
| 4 | Stems That Add Up wrote silent files for the Lead (nothing to play) and the Hall (a return heard through what sends to it), the reverb idling at 1e-16. | Anything under −120 dBFS isn't a file of its own. |
| 5 | Duplicate Several Times left the original as "Horn" beside "Horn 2". | The original becomes Horn 1. |
| 6 | Remember This Library's Settings… offered the track's name ("Lead") for the library. | The instrument's name first ("Kalibre Synth"). |
| 7 | A track waiting unloaded had no sign of it. | "Unloaded until chosen" under its name. |
| 8 | Revoicing with no clip chosen would have revoiced every pitched clip, a melody's single notes too (moved to the nearest octave of the note before). | A single note isn't a chord: left alone. |
| 9 | Taking an export out of the queue said nothing. | "Took "Stems" out of the export queue", with Undo. |

**Seen, small, left as they are** (say if any should change):

| # | Found |
| --- | --- |
| 10 | Clicking where the queue's Add an Export… had been, once the list grew wider, pressed Take the Last One Out: the buttons move with the list. A person sees them; it says so now (9) and Undo brings it back. **Since fixed, as the musician asked (0170):** the window is one size and its buttons stay put. |
| 11 | After Transpose, or a run added above the view, the piano roll doesn't scroll to show the notes. **Since fixed, as the musician asked (0170):** it scrolls to notes moved or added out of view. |
| 12 | A7's C♯ is spelt D♭ in D minor (Kalibre spells chromatic notes from the song's scale). |
| 13 | The track header's right-click menu doesn't have the new track items (Library Settings, Playable Range…, Carry On); they're in the Track menu. **The musician's answer: leave it so (0170).** |
| 14 | The window is busy while the queue exports, with no progress shown until it's done. |
| 15 | Five Kalibre Synths at 0 dB clip the mix: mixed down (−9 dB each, master −3 dB). |
| 16 | The run's seven notes over four beats: 4/7 of a beat apart, so the score squares them. A run that long is better in fewer beats. |

## Where it stands

Every feature that can be tried here made the song together: an agent's
template, library settings, Tidy by Name, typed chords and revoicing, chord
tones and colours, ranges, a run following the harmony, doublers, Carry
On, half-speed recording, dynamics from CC1, track presets, loading as
needed, and the export queue with stems that add up and a seamless loop.
To try on the Mac: Quick Sample Record and Half Time Record with a
keyboard, freezing when busy.
